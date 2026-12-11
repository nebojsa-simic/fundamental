# Design

## Context

The config module loads three cascading sources into separate `HashMap`s
(`cli_map`, `env_map`, `ini_map`). Lookup is by key only. The INI parser stores
pointers into the owned, destructively-modified `ini_buffer`, so key and value
strings already have a lifetime tied to the `Config`; enumeration must expose
those same strings rather than copies.

The `HashMap` struct is publicly defined, but its bucket/chain layout is an
implementation detail. Walking it from `config.c` would couple two modules to
the same internal representation.

**Verified consumer context (spike: read fundamental-cli#1 and both `fun.ini`
files).** fundamental-cli's manifest is explicitly flat: "No sections: the config
parser ignores section headers, so a section would be decorative. Flat keys are
the parser's native dialect and each dependency value is self-describing." The
current parser drops `[section]` headers as lines without `=` and stores keys
flat (`src/config/iniParser.c`), so enumeration returns the same flat keys the
consumer will write. Section-qualified keys are not needed and are out of scope.

## Goals / Non-Goals

**Goals:**
- A caller can visit every INI key/value pair without re-reading the file.
- Command-line and environment values are never visited.
- Early stop is supported and reports success.
- The lifetime of visited strings is explicit in the header callers read.

**Non-Goals:**
- Enumerating the cascade (CLI + env + INI). The issue only needs INI keys.
- Section support. The consumer contract forbids sections and the parser keeps
  flat keys, so there is nothing to qualify.
- Preserving source line order.
- Writing INI changes (tracked separately in issue #7).

## Decisions

### D1: Callback-based `fun_config_for_each_ini()`

```c
typedef bool (*FunConfigIniEachFn)(String key, String value, void *context);

CanReturnError(size_t)
fun_config_for_each_ini(Config *config, FunConfigIniEachFn each, void *context);
```

Returning `false` from the visitor stops iteration. The `size_tResult` counts
the pairs visited, including the pair that stopped the walk, and reports
`ERROR_CODE_NO_ERROR` for both a full and a partial walk. A NULL `config` or
visitor reports `ERROR_CODE_NULL_POINTER`. This follows the callback style of
`fun_json_for_each()` but uses a plain `bool` return so early stop is a normal
result instead of a special error code. Order stays unspecified, matching the
requirement.

### D2: Add `fun_hashmap_for_each()` as the traversal primitive

```c
typedef bool (*HashMapEachFunction)(const void *key, const void *value,
                                    void *context);

ErrorResult fun_hashmap_for_each(const HashMap *map,
                                 HashMapEachFunction fn, void *context);
```

`config.c` bridges this to `FunConfigIniEachFn` by dereferencing the stored
`char *` key/value slots. Iteration uses the public `HashMapEntry` values, so
the bucket/chain layout stays inside `hashmap.c`. The callback receives pointers
to the map's stored key/value (not copies), preserving the config lifetime
contract, and must not mutate the map: the walk reads `entry->next` after the
callback returns, so removing an entry would be a use-after-free.

### D3: Report the visited count

The count lets callers and tests distinguish a full walk from an early stop
without adding an out-parameter. It deliberately includes the pair on which the
visitor returned `false`, so `count == visited pairs` always holds.

### D4: Test through a real INI fixture in the executable directory

`fun_config_load()` locates `{exe_dir}/{app}.ini`. Tests in this repo already
declare internal symbols extern when needed (for example `fun_ini_parse` and
`fun_arch_set_envp`), so the config test also declares
`fun_platform_get_executable_dir` and writes a fixture for a unique app name
(`cfgenumfixture`, file `cfgenumfixture.ini`) next to the test binary with C
`fopen`. The test loads it, runs the enumeration assertions, and removes it with
`remove()`. This exercises
the real load path (not just `fun_ini_parse`), so comments, blank lines, quoted
values, `key=value` without spaces, duplicate keys, empty keys and malformed
lines are verified end to end. The unique app name keeps other config tests from
observing the fixture.

## Risks / Trade-offs

- **Adding a public hashmap API for one consumer.** Small and reusable; it keeps
  hashmap iteration from leaking into every module that stores strings. The
  alternative (walking buckets in `config.c`) is worse coupling.
- **Fixture file written next to the test binary.** Created and removed inside
  the enumeration test group, under a name no other test uses; `fopen`/`remove`
  are portable and already used by the file-exists suite.
- **Unspecified order.** Callers that need a sorted manifest must sort the keys
  themselves; the issue explicitly leaves order unspecified.
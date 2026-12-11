# Proposal

## Why

`fundamental-cli` must list the dependency keys present in a project's `fun.ini`
for its install and list commands (fundamental-cli#1). The config module can
look a key up but offers no way to walk the keys that actually exist, so a
caller cannot discover them without either parsing the INI file a second time
or reaching into the config's internal `HashMap`. Both are undesirable: a second
parser can disagree with the library, and the internal storage is not a stable
contract.

The consumer contract is flat: fundamental-cli#1 specifies "No sections: the
config parser ignores section headers, so a section would be decorative. Flat
keys are the parser's native dialect and each dependency value is
self-describing." The existing parser already behaves this way — `[section]`
headers are treated as ignorable lines and keys are stored flat. Enumeration
therefore visits flat keys, which is exactly what the consumer needs.

## What Changes

- Add `fun_config_for_each_ini()`, which visits every key/value pair loaded from
  the INI source in unspecified order. CLI and environment values are excluded.
- The visitor can stop iteration early by returning `false`; stopping early is
  a successful result, not an error. The returned count includes the pair that
  stopped the walk.
- Document that keys and values passed to the visitor are owned by the `Config`
  and stay valid until `fun_config_destroy()`.
- Add `fun_hashmap_for_each()` as the generic traversal primitive the config
  module uses, so the config module does not read hashmap internals directly.
- Add config and hashmap tests covering a fixture with comments, blank lines,
  quoted values, `key=value` without spaces, a malformed line, an empty key and
  a duplicate key, plus early stop, NULL arguments, CLI-override preservation,
  exclusion of CLI/environment values, and a config with no usable INI source
  (missing file or zero valid pairs).

## Capabilities

### New Capabilities

(none)

### Modified Capabilities

- `config`: the module can enumerate the key/value pairs loaded from the INI
  file, with an early-stop contract, NULL-argument errors, and a documented
  key/value lifetime.
- `collections`: the HashMap can visit every stored entry through a visitor
  callback that may stop the walk early (the existing capability already owns
  `Hash Map Associative Storage`).

## Impact

- `include/fundamental/config/config.h` (new type and function declaration)
- `src/config/config.c` (implementation over the INI map)
- `include/fundamental/hashmap/hashmap.h`, `src/hashmap/hashmap.c` (generic
  `fun_hashmap_for_each()` traversal)
- `.opencode/skills/fundamental-config.md` (usage example) and
  `.opencode/skills/fundamental-collections.md` (replace the documented
  hashmap-iteration API that never existed with the real one)
- `tests/config`, `tests/hashmap` (new tests)
- `tests/config/build-linux-amd64.sh`, `tests/hashmap/build-linux-amd64.sh`
  (link the console/string sources these suites already used)
- No behaviour change for existing readers; `fundamental-cli` re-vendors and
  passes its smoke tests.
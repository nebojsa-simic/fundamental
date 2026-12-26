# Spec Delta

## MODIFIED Requirements

### Requirement: Persist a Single INI Key

`fun_config_set_ini(Config *config, String key, String value)` SHALL persist a key/value pair to the Config's INI file. Every matching line SHALL have its value replaced unless its raw value token already matches the requested value (trim/unquote comparison); when no line matches, a line SHALL be appended. Both outcomes SHALL succeed and result `value` SHALL be `true` when one or more matching lines existed (including an all-equal no-op), `false` when appended.

#### Scenario: Update an existing key

- **WHEN** the INI file contains `fundamental = github:owner/repo@v1#sha256=aa`
- **AND** `fun_config_set_ini(config, "fundamental", "github:owner/repo@v2#sha256=bb")` is called
- **THEN** the call succeeds and its result value is `true`
- **AND** the file on disk contains `fundamental = github:owner/repo@v2#sha256=bb`

#### Scenario: Append an absent key

- **WHEN** the INI file has no line for `extra`
- **AND** `fun_config_set_ini(config, "extra", "value")` is called
- **THEN** the call succeeds and its result value is `false`
- **AND** the file gains exactly one line for `extra`

#### Scenario: Replace an empty value in place

- **WHEN** the INI file contains `k =` and no other formatting around the empty value
- **AND** `fun_config_set_ini(config, "k", "v")` is called
- **THEN** the line becomes `k =v`
- **AND** the value reads back as `v`

#### Scenario: Reject NULL arguments

- **WHEN** `fun_config_set_ini()` is called with a NULL `Config`
- **OR** with a NULL key
- **OR** with a NULL value
- **THEN** it returns `ERROR_CODE_NULL_POINTER`
- **AND** the INI file is unchanged

### Requirement: Byte Preservation Outside the Changed Value

A write SHALL change only the value token of each matched line. Leading indentation, spacing around `=`, trailing whitespace, all comment lines, all unrelated key lines, blank lines, the order of lines and every line ending SHALL remain byte-identical. When every old and new value token has the same length, the file SHALL keep its length and differ only inside those tokens.

#### Scenario: Only one line differs in a mixed file

- **WHEN** a file with mixed CRLF and LF endings, comment lines and unrelated keys is updated once with a value of the same length as the one it replaces
- **THEN** exactly one line differs from the original
- **AND** every other byte equals the original byte at the same position

#### Scenario: Formatting around the value is kept

- **WHEN** the file contains `   port\t =  8080   ` and the value is set to `9090`
- **THEN** the line becomes `   port\t =  9090   `
- **AND** the leading indentation, spacing around `=` and trailing spaces are unchanged

#### Scenario: Every duplicate keeps its own formatting

- **WHEN** the file contains `k = 1` and `  k\t=\t2 ` and the value is set to `9`
- **THEN** the lines become `k = 9` and `  k\t=\t9 `
- **AND** the leading indentation, spacing around `=` and trailing space are unchanged on each line

#### Scenario: Whole-line comments are untouched

- **WHEN** the file contains `; keep me` and `# and me` lines
- **THEN** both lines are byte-identical after any write

#### Scenario: Bytes after a NUL are preserved

- **WHEN** the file text contains a NUL byte followed by further bytes
- **AND** a key that appears before the NUL is written
- **THEN** the bytes after the NUL are unchanged
- **AND** only the value token before the NUL changes

### Requirement: Idempotent Write

When every matching line already matches, the call SHALL succeed without modifying the file, creating a temporary file or replacing it. Value equality SHALL use raw value-token comparison: surrounding spaces and tabs are trimmed and one pair of surrounding double quotes is removed, for every matched line including raw-matched lines the reader cannot parse (overlong key, value or line). When only some matching lines differ, only those value tokens SHALL be rewritten.

#### Scenario: Same value is a no-op

- **WHEN** the file contains `mode = fast` and the value `fast` is set again
- **THEN** the call succeeds with result value `true`
- **AND** the file is byte-identical

#### Scenario: Quoted value is not needlessly rewritten

- **WHEN** the file contains `title = "My App"` and the value `My App` is set
- **THEN** the file is byte-identical, keeping the quotes

#### Scenario: Mixed duplicate lines rewrite only the differing ones

- **WHEN** the file contains `k = fast` and `k = slow` and the value `fast` is set
- **THEN** the first line stays byte-identical as `k = fast`
- **AND** the second line becomes `k = fast`

#### Scenario: No-op does not require directory write access

- **WHEN** every matching line already reads back identically
- **AND** the target's directory does not allow creating files
- **THEN** the call succeeds with result value `true`
- **AND** the file is byte-identical

#### Scenario: Same text under another key still appends

- **WHEN** the key is not present in any line
- **THEN** the value is appended even if the same text appears on another key

#### Scenario: Identical raw-matched line is a no-op

- **WHEN** the file contains an overlong-key line whose raw value token reads back as the requested value under trim/unquote comparison
- **AND** the same key is set to that value
- **THEN** the call succeeds with result value `true`
- **AND** the file is byte-identical and no temporary file is created

### Requirement: Value Round-Trip

The written value SHALL read back through the INI parser as supplied when the line fits the reader entry bounds (`CONFIG_INI_KEY_MAX`, `CONFIG_INI_VALUE_MAX`, `CONFIG_INI_LINE_MAX`). Values containing `=`, internal spaces, and an empty value SHALL round-trip. A value starting and ending with `"` SHALL get one extra quote pair so quote stripping yields the caller's value; ordinary values are written verbatim. Overlong raw lines follow Write Matching Uses Raw Line Rules.

#### Scenario: Value containing equals sign

- **WHEN** the value `CFLAGS = -DFOO=1` is set for key `tail`
- **THEN** the value reads back as `CFLAGS = -DFOO=1`

#### Scenario: Value with internal spaces

- **WHEN** the value `My Application` is set
- **THEN** the value reads back as `My Application`

#### Scenario: Empty value

- **WHEN** the empty string is set as the value
- **THEN** the key exists with an empty value on reload

#### Scenario: Quote-wrapped value

- **WHEN** the value `"hi"` is set
- **THEN** the file holds `""hi""` for that line
- **AND** the value reads back as `"hi"`

#### Scenario: Values the dialect cannot represent are rejected

- **WHEN** the value begins with a space or tab
- **OR** ends with a space or tab
- **OR** contains a CR or LF
- **THEN** the call returns `ERROR_CODE_CONFIG_PARSE_ERROR`
- **AND** the file is byte-identical

### Requirement: Distinguishable Write Failures

A failed write SHALL report a non-zero code: `ERROR_CODE_CONFIG_INI_NOT_FOUND` for a missing INI file or symbolic link, and `ERROR_CODE_CONFIG_INI_WRITE_FAILED` for a non-regular target or a failure of reading, temporary-file creation, streaming, flushing, replacement or durability. The module SHALL NOT create an INI file that does not exist, every failure before replacement SHALL leave the target byte-identical, and no file or result size SHALL produce a size-cap error.

#### Scenario: No INI file was loaded

- **WHEN** no INI file was readable when the Config was loaded
- **AND** `fun_config_set_ini()` is called
- **THEN** it returns `ERROR_CODE_CONFIG_INI_NOT_FOUND`
- **AND** no file is created

#### Scenario: File removed after load

- **WHEN** the INI file was loaded and is then deleted before the write
- **THEN** the call returns `ERROR_CODE_CONFIG_INI_NOT_FOUND`
- **AND** no file is created

#### Scenario: File removed between the read and the platform write

- **WHEN** the INI file disappears after the source open/scan/transform passes begin but before the platform replacement, including between passes or immediately before replacement
- **THEN** the call returns `ERROR_CODE_CONFIG_INI_NOT_FOUND`
- **AND** no file is created
- **AND** no temporary file remains

#### Scenario: File larger than the module buffer

- **WHEN** an INI file larger than the former 64 KiB module buffer is updated with a new value for a matching key
- **THEN** the call succeeds with result value `true` and no size-cap error
- **AND** the rewritten file remains larger than 64 KiB and keeps its original length when the old and new value tokens have the same length

#### Scenario: Result would exceed the module buffer

- **WHEN** an INI file just under 64 KiB gains an appended key and the rewritten result is larger than the former 64 KiB module buffer
- **THEN** the call succeeds with result value `false` and no size-cap error
- **AND** the new line is present and the file is larger than 64 KiB

#### Scenario: Size query fails for another reason

- **WHEN** a pre-write target read or no-follow classification fails for a reason other than a missing path or symbolic link
- **THEN** the call returns `ERROR_CODE_CONFIG_INI_WRITE_FAILED`
- **AND** the target is untouched
- **AND** no temporary file remains

#### Scenario: Platform write failure

- **WHEN** streaming, flushing or the platform replacement reports a failure after the temporary file was opened
- **THEN** the call returns `ERROR_CODE_CONFIG_INI_WRITE_FAILED`
- **AND** the target is byte-identical
- **AND** the temporary file is removed

### Requirement: Duplicate INI Keys Keep the First Value

When an INI file contains the same key more than once, the config module SHALL silently keep the first value on read and ignore later occurrences, reporting no error, logging nothing and invoking no callback. The write path (`fun_config_set_ini`) SHALL update every matching line, so a value written to a duplicated key reads back through the first occurrence.

#### Scenario: First occurrence wins

- **WHEN** the INI file contains `key = first` followed later by `key = second`
- **THEN** `fun_config_get_string` returns `first`
- **AND** no error is reported

#### Scenario: Write updates every duplicate

- **WHEN** the INI file contains `key = first` followed later by `key = second`
- **AND** `fun_config_set_ini(config, "key", "written")` is called
- **THEN** the call succeeds with result value `true`
- **AND** both lines become `key = written`
- **AND** a fresh load returns `written` for `key`

### Requirement: Exact Key Matching for Writes

The config module SHALL match a `fun_config_set_ini` key only when a line's key equals the requested key byte for byte after trimming the line's leading whitespace and the key's trailing whitespace. A key that another key has as a prefix SHALL NOT match it. Every matching line whose raw value token differs from the requested value under trim/unquote comparison SHALL be rewritten, including duplicates; lines whose raw token already equals it remain unchanged (Idempotent Write).

#### Scenario: Prefix key is not matched

- **WHEN** the file contains `fundamental_extra = keep` and no line for `fundamental`
- **AND** `fun_config_set_ini(config, "fundamental", "v2")` is called
- **THEN** the `fundamental_extra` line is unchanged
- **AND** a new `fundamental` line is appended

#### Scenario: Only the last duplicate line is rewritten

- **WHEN** earlier duplicates already read back as requested (`k = 9`) and only the last duplicate differs (`k = 1`)
- **AND** `fun_config_set_ini(config, "k", "9")` is called
- **THEN** only that last duplicate line is modified, becoming `k = 9`
- **AND** each earlier `k = 9` line remains byte-identical because it already reads back as `9`, while every matching line whose value differs is rewritten

#### Scenario: Every duplicate line is rewritten

- **WHEN** the file contains `k = 1` followed later by `k = 2`
- **AND** `fun_config_set_ini(config, "k", "9")` is called
- **THEN** both lines become `k = 9`
- **AND** the reader returns `9`

#### Scenario: Keys are case-sensitive

- **WHEN** the file contains `Host = localhost` and no line for `host`
- **AND** `fun_config_set_ini(config, "host", "remote")` is called
- **THEN** `Host = localhost` is unchanged
- **AND** a new `host` line is appended

### Requirement: INI Target Must Be a Regular File

Config INI reads and writes SHALL operate only on regular files reached without following a symbolic link. A symbolic link, directory, FIFO, socket or device at the INI path SHALL be treated as absent for reads and as a write failure for writes, SHALL never block, and SHALL NOT be written through, replaced or unlinked at open or at the pre-replacement no-follow classification. A concurrent swap between that classification and replacement is a narrow race outside this guarantee.

#### Scenario: Symlinked INI is ignored

- **WHEN** `{executable_dir}/{app_name}.ini` is a symbolic link to a readable file
- **AND** a config is loaded
- **THEN** the linked file's content is not parsed
- **AND** `fun_config_set_ini()` does not write through the link
- **AND** the symbolic link and its destination remain unchanged

#### Scenario: Non-regular INI does not block

- **WHEN** the INI path is a FIFO with no reader
- **AND** a config is loaded or `fun_config_set_ini()` is called
- **THEN** the call returns without blocking
- **AND** the load treats the INI source as absent
- **AND** the write reports a write failure without replacing or removing the FIFO

#### Scenario: Size query rejects a directory

- **WHEN** the INI path resolves to a directory
- **AND** `fun_config_set_ini()` classifies the path
- **THEN** it reports `ERROR_CODE_CONFIG_INI_WRITE_FAILED`
- **AND** the directory is not replaced or removed

#### Scenario: Target swapped for a symbolic link before replacement

- **WHEN** a regular INI file is loaded and read and the path is then replaced by a symbolic link before the pre-replacement classification
- **THEN** `fun_config_set_ini()` returns `ERROR_CODE_CONFIG_INI_NOT_FOUND`
- **AND** the symbolic link and its destination remain unchanged
- **AND** no temporary file remains

#### Scenario: Target swapped for a non-regular path before replacement

- **WHEN** a regular INI file is loaded and read and the path is then replaced by a directory or FIFO before the pre-replacement classification
- **THEN** `fun_config_set_ini()` returns `ERROR_CODE_CONFIG_INI_WRITE_FAILED`
- **AND** that path is not replaced or removed
- **AND** no temporary file remains

## ADDED Requirements

### Requirement: Streaming INI Rewrite Without a Size Cap

`fun_config_set_ini` SHALL process the source incrementally through a streaming line transform and SHALL NOT load the whole INI file into a single memory buffer or impose a whole-file write cap. Files and rewritten results larger than the former 64 KiB cap SHALL be written, and the write path SHALL NOT be bounded by the read/parse `CONFIG_INI_MAX_BYTES` cap. The >64 KiB rewrite and append cases are recorded under Distinguishable Write Failures as size-removal checks.

#### Scenario: Write past the read/parse cap

- **WHEN** the INI file is larger than `CONFIG_INI_MAX_BYTES`
- **AND** `fun_config_set_ini()` updates a key near the start of the file, leaving the rewritten result larger than `CONFIG_INI_MAX_BYTES`
- **THEN** the call succeeds
- **AND** the entire file, including bytes past `CONFIG_INI_MAX_BYTES`, is preserved outside the changed value token

### Requirement: Write Matching Uses Raw Line Rules

The write path SHALL match with raw INI line rules rather than reader entry bounds: lines whose key exceeds `CONFIG_INI_KEY_MAX`, value exceeds `CONFIG_INI_VALUE_MAX`, or length exceeds `CONFIG_INI_LINE_MAX` SHALL still match and rewrite on a key match. An overlong-key line stays reader-invisible; a shortened line within bounds may become readable. Value equality uses raw trim/unquote comparison, so an identical token is a no-op. Matching/rewriting SHALL stream without whole-line buffering.

#### Scenario: Overlong key line is matched and rewritten

- **WHEN** the file contains a line with a key longer than `CONFIG_INI_KEY_MAX` and the same key is set to a new value
- **THEN** that line's value token is replaced
- **AND** the rest of the line is byte-identical
- **AND** a fresh load still ignores the overlong key

#### Scenario: Identical overlong line value is a no-op

- **WHEN** the file contains a line with a key longer than `CONFIG_INI_KEY_MAX` whose value token is `"fast"` and the same key is set to `fast`
- **THEN** the call succeeds with result value `true`
- **AND** the file is byte-identical
- **AND** no temporary file is created

#### Scenario: Overlong value line is rewritten

- **WHEN** a matching line has a value longer than `CONFIG_INI_VALUE_MAX` and a short value is set
- **THEN** the value token is replaced with the encoded value
- **AND** formatting outside the value token is preserved
- **AND** a fresh load reads back the short value because the rewritten line now fits the reader bounds

#### Scenario: Line longer than the carry buffer is rewritten

- **WHEN** the file contains a matching line longer than `CONFIG_INI_LINE_MAX` and the key is set to a short new value
- **THEN** the line is matched and its value token is replaced
- **AND** a fresh load reads back the new value when the rewritten line fits the carry buffer
- **AND** every unrelated line, including other lines longer than `CONFIG_INI_LINE_MAX`, is preserved byte-for-byte

### Requirement: Atomic INI Replacement

A changed write SHALL be written to an exclusively created temporary file in the target's directory, flushed, and atomically substituted for the target. The target SHALL hold either its original bytes or the complete rewritten file, never a partial write. Every failure before substitution SHALL leave the target byte-identical and remove the temporary file, including on Windows when the copied target DACL lacks `DELETE` and the directory lacks delete-child rights.

#### Scenario: Successful replacement leaves no temporary file

- **WHEN** a key is successfully written
- **THEN** the target contains the complete rewritten file
- **AND** no temporary file created by the write remains in the target's directory
- **AND** other directory entries are unchanged

#### Scenario: Readers never observe partial content

- **WHEN** another reader opens the target while a changed write is between its flushed temporary file and the atomic replacement
- **THEN** the reader observes the complete old file
- **AND** after the replacement the reader observes the complete new file
- **AND** never a partially written file

#### Scenario: Directory write access is required

- **WHEN** the target file itself is readable and writable but its directory denies creating files
- **THEN** the call returns `ERROR_CODE_CONFIG_INI_WRITE_FAILED`
- **AND** the target is byte-identical
- **AND** no temporary file remains

#### Scenario: Windows cleanup with a non-deletable target DACL

- **WHEN** on Windows the target DACL allows read/write but not `DELETE`, the target directory allows creating files but not deleting children, and replacement fails
- **THEN** the write returns `ERROR_CODE_CONFIG_INI_WRITE_FAILED`
- **AND** the target is byte-identical
- **AND** no `.funi-<pid>-<attempt>.tmp` remains in the target directory

#### Scenario: Stream or flush failure cleans up

- **WHEN** reading the source, writing the temporary file or flushing the temporary file fails
- **THEN** the call returns `ERROR_CODE_CONFIG_INI_WRITE_FAILED`
- **AND** the target is byte-identical
- **AND** the temporary file is removed

### Requirement: Temporary File Naming and Limits

The temporary file SHALL be created in the target's directory as `.funi-<pid>-<attempt>.tmp`, with decimal `<pid>` and `<attempt>` `0`..`63`; the basename is at most 23 bytes. An attempt is rejected with `ERROR_CODE_CONFIG_INI_WRITE_FAILED` before creation when the directory prefix plus that attempt's actual basename is `>= CONFIG_INI_PATH_MAX` (260) excluding NUL, on every platform including Linux. Only an exclusive-create collision advances the attempt; 64 collisions fail.

#### Scenario: Temporary filename format and component length

- **WHEN** a changed write creates its temporary file
- **THEN** the basename matches `.funi-<pid>-<attempt>.tmp` with the current process id and an attempt from `0` to `63`
- **AND** the basename length is at most 23 bytes
- **AND** the file is in the target's directory

#### Scenario: Existing candidate collision retries the next attempt

- **WHEN** a sentinel file already exists at `.funi-<pid>-0.tmp` in the target's directory
- **AND** a changed write runs in that process
- **THEN** the write uses `.funi-<pid>-1.tmp` and succeeds
- **AND** the sentinel file is byte-identical and is not followed or overwritten
- **AND** no temporary file created by the write remains

#### Scenario: Collision exhaustion fails cleanly

- **WHEN** files already exist at every candidate `.funi-<pid>-0.tmp` through `.funi-<pid>-63.tmp`
- **THEN** the write returns `ERROR_CODE_CONFIG_INI_WRITE_FAILED`
- **AND** the target and all 64 pre-existing files are byte-identical

#### Scenario: Temporary path reaches the portable limit

- **WHEN** for the attempted candidate the target's directory prefix plus that attempt's actual basename length excluding NUL is greater than or equal to `CONFIG_INI_PATH_MAX` (260)
- **THEN** the write returns `ERROR_CODE_CONFIG_INI_WRITE_FAILED` before creating that temporary file
- **AND** the target is byte-identical
- **AND** no temporary file remains
- **AND** this 260-byte check applies on Linux as well as Windows, independent of Linux `PATH_MAX`

#### Scenario: Existing candidate symbolic link is never followed

- **WHEN** a symbolic link already exists at `.funi-<pid>-0.tmp` and points to a victim file
- **AND** a changed write runs in that process
- **THEN** the write does not open through or modify the link or the victim
- **AND** the write uses `.funi-<pid>-1.tmp` and succeeds
- **AND** the target holds the complete rewritten file and no temporary file created by the write remains

#### Scenario: Existing candidate directory is a collision

- **WHEN** a directory already exists at `.funi-<pid>-0.tmp` in the target's directory
- **AND** a changed write runs in that process
- **THEN** the write treats that candidate as a collision without modifying the directory
- **AND** the write uses `.funi-<pid>-1.tmp` and succeeds

#### Scenario: Stale temporary file after a crash

- **WHEN** a previous crashed process with a different pid left `.funi-<other-pid>-0.tmp` with sentinel bytes in the target's directory
- **THEN** config loading ignores that temporary file
- **AND** a changed write uses its own pid-based candidate, succeeds, and replaces the target
- **AND** the stale file is byte-identical and does not block the write

### Requirement: Post-Replacement Directory Sync Failure

On Linux, after the atomic rename the target's directory SHALL be synced so the replacement is durable. Directory-sync errors `EINVAL`, `ENOTSUP`/`EOPNOTSUPP` and `ENOSYS` SHALL be tolerated as unsupported and report success. Other directory-sync errors, such as `EIO` or `ENOSPC`, SHALL return `ERROR_CODE_CONFIG_INI_WRITE_FAILED` even though the target already holds the complete rewritten file; no temporary file remains.

#### Scenario: Directory sync failure is reported after replacement

- **WHEN** the atomic rename succeeds and the directory sync fails with a non-unsupported error such as `EIO`
- **THEN** the call returns `ERROR_CODE_CONFIG_INI_WRITE_FAILED`
- **AND** the target contains the complete rewritten file
- **AND** no temporary file remains

#### Scenario: Unsupported directory sync error is tolerated

- **WHEN** the atomic rename succeeds and the directory sync reports `EINVAL`, `ENOTSUP`, `EOPNOTSUPP` or `ENOSYS`
- **THEN** the call succeeds with result value `true`
- **AND** the target contains the complete rewritten file
- **AND** no temporary file remains

#### Scenario: Retry after directory sync failure succeeds as a no-op

- **WHEN** the caller retries the same key/value write after a directory-sync failure was reported
- **THEN** the retry reads the rewritten file, sees every matching line already reads back identically, and succeeds with result value `true`
- **AND** it creates no temporary file, performs no replacement and performs no directory sync
- **AND** the directory entry from the earlier rename remains unsynced until some other operation syncs it

### Requirement: Replacement Preserves Target Metadata

Replacing the INI file SHALL preserve platform target metadata. On Windows, `ReplaceFileW` SHALL preserve the target's attributes and ACLs, including hidden. On Linux, `fchmod` SHALL apply the target's full mode bits (`st_mode & 07777`) to the temporary file, and `fchown` to the target's uid/gid SHALL be attempted first and ignored on failure; an unprivileged caller therefore gets a replacement owned by the caller, while a successful privileged `fchown` preserves the owner.

#### Scenario: Windows attributes and ACLs are preserved

- **WHEN** a hidden regular INI file with access-control entries is replaced on Windows
- **THEN** the replacement remains hidden
- **AND** the access-control entries are preserved
- **AND** the content is updated

#### Scenario: Linux permission mode is preserved

- **WHEN** a regular INI file with mode `0640` is replaced on Linux
- **THEN** the replacement has mode `0640`
- **AND** the content is updated

#### Scenario: Linux special mode bits are preserved

- **WHEN** a regular INI file with a mode including a special bit within `07777` is replaced on Linux
- **THEN** the replacement has the same `st_mode & 07777` bits
- **AND** the content is updated

#### Scenario: Unprivileged Linux replacement changes owner to caller

- **WHEN** an unprivileged caller replaces an INI file owned by another user in a directory writable by the caller
- **THEN** the replacement is owned by the caller
- **AND** the permission mode is preserved

#### Scenario: Privileged Linux replacement preserves owner

- **WHEN** a privileged caller whose `fchown` succeeds replaces an INI file owned by another user
- **THEN** the replacement keeps the original owner uid and gid
- **AND** the permission mode is preserved

#### Scenario: Linux fchown failure still preserves mode

- **WHEN** `fchown` on the temporary file fails
- **THEN** the write still succeeds
- **AND** the replacement is owned by the caller
- **AND** the permission mode is preserved

### Requirement: Windows Temporary File ACL Restriction

On Windows, a changed write's temporary INI file SHALL use the DACL of the already-open source file handle (not re-read from the path) so the temporary file never has a broader ACL than the source while it exists.

#### Scenario: Windows temporary file never has a broader ACL than the target

- **WHEN** a changed write creates a temporary file for a hidden regular INI file with a restricted DACL on Windows
- **THEN** the temporary file's DACL matches the target's DACL while it exists, including after close and before replacement
- **AND** the temporary file's content is not readable with a broader ACL than the target

#### Scenario: Windows target path swap does not broaden the temporary file ACL

- **WHEN** on Windows the target path is swapped to a permissive file after the source is opened and before the temporary file is created, then restored before replacement
- **THEN** the temporary file's DACL matches the opened source file, not the swapped path
- **AND** the temporary file is removed on a subsequent failure without exposing rewritten content

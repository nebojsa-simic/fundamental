# Spec Delta: config

## ADDED Requirements

### Requirement: Remove INI Key Lines

`fun_config_remove_ini(Config *config, String key)` SHALL remove every line matching `key` under the raw-line matching rules of `fun_config_set_ini`, and succeed. A success result SHALL have `value` `true` when at least one line was removed and `false` when no line matched. Each removed line SHALL be deleted together with its line ending; an unterminated final matching line SHALL lose only its own bytes.

#### Scenario: Remove an existing key line

- **WHEN** the INI file contains `name = demo\nmode = fast\n`
- **AND** `fun_config_remove_ini(config, "mode")` is called
- **THEN** the call succeeds with result value `true`
- **AND** the file contains exactly `name = demo\n`

#### Scenario: Remove every duplicate line

- **WHEN** the INI file contains `dup = one\nkeep = x\n  dup\t=\t2 \n`
- **AND** `fun_config_remove_ini(config, "dup")` is called
- **THEN** the call succeeds with result value `true`
- **AND** both matching lines are removed with their line endings
- **AND** the file contains exactly `keep = x\n`

#### Scenario: Remove an unterminated final line

- **WHEN** the INI file contains `keep = yes\nfinal = x` with no trailing newline
- **AND** `fun_config_remove_ini(config, "final")` is called
- **THEN** the call succeeds with result value `true`
- **AND** the file contains exactly `keep = yes\n`
- **AND** the preceding line keeps its line ending

#### Scenario: Only matching key lines are removed

- **WHEN** the file contains `fundamental_extra = keep`, `  ; fundamental = old`, `fundamental` without `=`, and `fundamental = v1`
- **AND** `fun_config_remove_ini(config, "fundamental")` is called
- **THEN** only `fundamental = v1` is removed
- **AND** the prefix key, indented comment and malformed lines are byte-identical
- **AND** the call succeeds with result value `true`

#### Scenario: Raw-line matching removes an overlong-key line

- **WHEN** the file contains a line whose key exceeds `CONFIG_INI_KEY_MAX` and that exact key is removed
- **AND** no other line matches the key
- **THEN** the overlong-key line is removed with its line ending
- **AND** the call succeeds with result value `true`

#### Scenario: Removing the only line leaves an empty file

- **WHEN** the INI file contains only `only = value\n`
- **AND** `fun_config_remove_ini(config, "only")` is called
- **THEN** the call succeeds with result value `true`
- **AND** the file exists and is empty

#### Scenario: Remove lines with an empty value

- **WHEN** the INI file contains `k =\nkeep = 1\nk=` (the final `k=` is unterminated)
- **AND** `fun_config_remove_ini(config, "k")` is called
- **THEN** the call succeeds with result value `true`
- **AND** the first `k =` line is removed together with its line ending
- **AND** the unterminated final `k=` removes only its own bytes
- **AND** the file contains exactly `keep = 1\n`

### Requirement: Remove INI Request Validation and No-Match No-op

`fun_config_remove_ini()` SHALL reject a NULL `Config` or NULL `key` with `ERROR_CODE_NULL_POINTER` and reject keys that fail the `fun_config_set_ini` key dialect rules with `ERROR_CODE_CONFIG_PARSE_ERROR`, leaving the file byte-identical. When no line matches, it SHALL succeed with `value` `false`, leave the file byte-identical, create no temporary file and not require directory write permission.

#### Scenario: Reject NULL arguments

- **WHEN** `fun_config_remove_ini()` is called with a NULL `Config`
- **THEN** it returns `ERROR_CODE_NULL_POINTER`
- **WHEN** it is called with a valid `Config` and a NULL `key`
- **THEN** it returns `ERROR_CODE_NULL_POINTER`
- **AND** the INI file is byte-identical

#### Scenario: Reject keys the dialect cannot represent

- **WHEN** the key is empty, all whitespace, padded with a space or tab, contains `=`, contains CR or LF, or begins with `;` or `#`
- **THEN** `fun_config_remove_ini()` returns `ERROR_CODE_CONFIG_PARSE_ERROR`
- **AND** the INI file is byte-identical
- **AND** no temporary file is created

#### Scenario: No matching line is a no-op

- **WHEN** the file contains only `other = value`
- **AND** `fun_config_remove_ini(config, "missing")` is called
- **THEN** the call succeeds with result value `false`
- **AND** the file is byte-identical and no temporary file is created

#### Scenario: No-match removal does not require directory write access

- **WHEN** the key is absent from the INI file and the target's directory does not allow creating files
- **THEN** `fun_config_remove_ini()` succeeds with result value `false`
- **AND** the file is byte-identical

### Requirement: Remove Preserves Unmatched Bytes and Line Endings

A removal SHALL remove exactly the byte range of each matched line and leave every other byte unchanged in order, including comments, blank lines, unrelated keys, leading indentation, spacing around `=`, trailing whitespace, mixed CRLF/LF line endings and bytes after a NUL byte. A removed CRLF line SHALL remove its `\r\n` ending so no stray `\r` or joined line remains.

#### Scenario: Mixed file keeps every unmatched byte

- **WHEN** the file contains mixed CRLF and LF endings, a comment, a blank line, an unrelated key with formatting, `drop = 1\r\n`, and `after = 2\n`
- **AND** `fun_config_remove_ini(config, "drop")` is called
- **THEN** the result equals the original file with exactly the `drop = 1\r\n` range spliced out
- **AND** the remaining bytes are byte-identical in order with all other lines and line endings unchanged

#### Scenario: CRLF line removal does not leave a stray carriage return

- **WHEN** the file contains `keep = a\r\ndrop = b\r\nafter = c\r\n`
- **AND** `fun_config_remove_ini(config, "drop")` is called
- **THEN** the file contains exactly `keep = a\r\nafter = c\r\n`

#### Scenario: Bytes after a NUL are preserved

- **WHEN** the file text contains a removed matching line before a NUL byte followed by further bytes
- **AND** that key is removed
- **THEN** the matching line is removed from the visible portion
- **AND** the bytes after the NUL are unchanged

### Requirement: Remove INI Error Contract

A removal SHALL follow the `fun_config_set_ini` error contract: `ERROR_CODE_CONFIG_INI_NOT_FOUND` for missing, linked or uncaptured paths (at open or discovered by validation or replacement); `ERROR_CODE_CONFIG_INI_WRITE_FAILED` for non-regular targets and all other read, stream, temp, validation, replacement and post-replacement failures. Failures before replacement leave the target byte-identical and no temporary file.

#### Scenario: Missing, linked or uncaptured INI path

- **WHEN** no INI path was captured, the file is missing, or the target is a symbolic link
- **AND** `fun_config_remove_ini()` is called
- **THEN** it returns `ERROR_CODE_CONFIG_INI_NOT_FOUND`
- **AND** no file or link destination is created or modified

#### Scenario: Non-regular target

- **WHEN** the INI path is a directory or a FIFO with no reader
- **AND** `fun_config_remove_ini()` is called
- **THEN** it returns `ERROR_CODE_CONFIG_INI_WRITE_FAILED` without blocking
- **AND** that path is not replaced or removed

#### Scenario: Failure before replacement leaves the target untouched

- **WHEN** reading the source, writing or flushing the temporary file, a non-missing/non-link target validation (such as a directory or FIFO swap or injected I/O error) or replacement fails
- **THEN** `fun_config_remove_ini()` returns `ERROR_CODE_CONFIG_INI_WRITE_FAILED`
- **AND** the target is byte-identical and no temporary file remains

#### Scenario: Target removed before replacement reports NOT_FOUND

- **WHEN** the INI file was loaded and scanned and is then deleted before the pre-replacement classification or replacement
- **AND** `fun_config_remove_ini()` is called
- **THEN** it returns `ERROR_CODE_CONFIG_INI_NOT_FOUND`
- **AND** no file is created and no temporary file remains

#### Scenario: Target swapped for a symbolic link before replacement

- **WHEN** a regular INI file is loaded and scanned and the path is then replaced by a symbolic link before the pre-replacement classification
- **AND** `fun_config_remove_ini()` is called
- **THEN** it returns `ERROR_CODE_CONFIG_INI_NOT_FOUND`
- **AND** the symbolic link and its destination remain unchanged
- **AND** no temporary file remains

#### Scenario: Target swapped for a non-regular path before replacement

- **WHEN** a regular INI file is loaded and scanned and the path is then replaced by a directory or FIFO before the pre-replacement classification
- **AND** `fun_config_remove_ini()` is called
- **THEN** it returns `ERROR_CODE_CONFIG_INI_WRITE_FAILED`
- **AND** that path is not replaced or removed
- **AND** no temporary file remains

### Requirement: Remove INI Post-Replacement Failure Reporting

A removal that has already substituted the target SHALL report post-replacement failures using `fun_config_set_ini` semantics: a non-unsupported directory-sync failure reports `ERROR_CODE_CONFIG_INI_WRITE_FAILED`, and a source-close failure after replacement reports `WRITE_FAILED` with result value `false`, even though the target already holds the complete removal result. No temporary file remains, and an unsupported directory-sync error is tolerated as success.

#### Scenario: Directory sync failure is reported after replacement

- **WHEN** the atomic rename succeeds and the directory sync fails with a non-unsupported error such as `EIO`
- **THEN** `fun_config_remove_ini()` returns `ERROR_CODE_CONFIG_INI_WRITE_FAILED`
- **AND** the target contains the complete removal result and no temporary file remains
- **AND** retrying the same key returns success with result value `false` without creating a temporary file, replacing the target or syncing the directory

#### Scenario: Unsupported directory sync error is tolerated

- **WHEN** the atomic rename succeeds and the directory sync reports `EINVAL`, `ENOTSUP`, `EOPNOTSUPP` or `ENOSYS`
- **THEN** the call succeeds with result value `true`
- **AND** the target contains the complete removal result and no temporary file remains

#### Scenario: Source close failure after replacement returns WRITE_FAILED

- **WHEN** replacement succeeds and closing the source file handle then fails
- **THEN** `fun_config_remove_ini()` returns `ERROR_CODE_CONFIG_INI_WRITE_FAILED` with result value `false`
- **AND** the target holds the complete removal result and no temporary file remains

### Requirement: Remove INI Atomic Replacement

A changed removal SHALL use the same atomic temporary-file replacement, temporary naming, metadata and ACL preservation and directory-sync rules as `fun_config_set_ini`, without loading the whole file into one buffer. It SHALL never create a missing target and SHALL leave no temporary file behind on success or failure.

#### Scenario: Successful removal leaves no temporary file

- **WHEN** a matching line is successfully removed
- **THEN** the target holds the complete result
- **AND** no temporary file remains in the target's directory
- **AND** the target metadata rules of `fun_config_set_ini` are preserved

#### Scenario: Removal uses the set_ini temporary naming rules

- **WHEN** a changed removal creates its temporary file
- **THEN** the basename matches `.funi-<pid>-<attempt>.tmp` with attempt `0`..`63` in the target's directory
- **AND** a pre-existing candidate file or symbolic link is treated as a collision without being modified or followed

### Requirement: Remove INI Stream Invalidation

A successful `fun_config_remove_ini()` SHALL apply the same lazy stream invalidation and stale-snapshot rules as a successful `fun_config_set_ini()`, for both result `true` and `false`: close an open handle, keep complete or absent caches stale, reset an incomplete cache to reopen the post-removal file on the next miss, and clear a sticky error. Failed removals leave stream, cache and position untouched; close failures match `fun_config_set_ini()`.

#### Scenario: Cached removed key stays stale until re-initialisation

- **WHEN** the INI file has `keep = yes` and a getter or drain cached that pair
- **AND** `fun_config_remove_ini(config, "keep")` succeeds with result value `true`
- **THEN** `fun_config_get_string(config, "keep")` still returns `yes`
- **AND** after destroy-and-re-init it reports `ERROR_CODE_CONFIG_KEY_NOT_FOUND`

#### Scenario: Incomplete cache reopens the post-removal file

- **WHEN** a getter cached `first = one` and stopped before `second = two`, and `second` is removed successfully
- **THEN** `fun_config_get_string(config, "first")` still returns `one`
- **AND** `fun_config_get_string(config, "second")` reports `ERROR_CODE_CONFIG_KEY_NOT_FOUND`

#### Scenario: Failed removal leaves the stream untouched

- **WHEN** a lazy lookup stopped mid-file and `fun_config_remove_ini()` fails validation, path or replacement
- **THEN** the stream stays at its previous position and the cache is unchanged
- **AND** the result error is the failure error with value `false`

#### Scenario: Successful no-match removal clears a sticky error like a write

- **WHEN** an incomplete cache has a stored sticky lazy error
- **AND** `fun_config_remove_ini()` succeeds with value `false` because the key is absent
- **THEN** the sticky error is cleared and an uncached key reopens the current file on the next miss

#### Scenario: Close failure with handle still open aborts removal invalidation

- **WHEN** the lazy INI handle is open, a removal succeeds, and closing the handle fails leaving `FileHandle.is_open` true
- **THEN** the removal result carries the close error with value `false`
- **AND** the stream, handle, cache and position remain intact with the close error sticky
- **AND** a later successful `fun_config_set_ini()` or `fun_config_remove_ini()` whose close succeeds completes invalidation and returns success

#### Scenario: Close failure after handle reset still completes removal invalidation

- **WHEN** the lazy INI handle is open, a removal succeeds, and closing the handle fails after resetting the handle (`FileHandle.is_open` false)
- **THEN** the removal result carries the close error with value `false`
- **AND** normal invalidation completes (complete cache stays complete; incomplete cache resets to reopen the post-removal file on the next miss) and sticky is cleared
- **AND** a later write or remove does not retry close on the already-closed handle

### Requirement: Line-Numbered INI Scan

`fun_config_for_each_ini_line(Config *config, FunConfigIniLineFn each, void *context)` SHALL stream the INI file in file order and invoke `each` once for every physical line reached before a NUL byte or the byte cap. Each `FunConfigIniLine` SHALL carry a 1-based `line` and a kind: ENTRY with parsed `key`, `value` and a `duplicate` flag for later occurrences of a key, or IGNORED with a reason. Returning `false` SHALL stop early successfully with the count including the stopping line.

#### Scenario: Mixed file yields entries and ignored lines in file order

- **WHEN** the INI file contains a comment, a blank line, `name = demo`, `dup = one`, `dup = two` and a malformed line
- **AND** `fun_config_for_each_ini_line()` is called with a visitor returning `true`
- **THEN** records arrive in file order with 1-based line numbers matching each physical line
- **AND** ENTRY records include both `dup` occurrences, the second marked `duplicate` and the first not
- **AND** the comment, blank and malformed lines are IGNORED records with their reasons

#### Scenario: Stop early

- **WHEN** the visitor returns `false` on the second record
- **THEN** no further records are delivered
- **AND** the call succeeds and its result value is `2`

#### Scenario: Reject NULL arguments

- **WHEN** `fun_config_for_each_ini_line()` is called with a NULL `Config` or a NULL visitor
- **THEN** it returns `ERROR_CODE_NULL_POINTER`

### Requirement: Line Scanner Reasons and Reader Parity

The line scanner SHALL classify IGNORED reasons as blank, comment, malformed (no `=`), empty key, key too long, value too long or line too long. ENTRY parsing and bounds SHALL follow the reader: trimmed/unquoted values, `CONFIG_INI_KEY_MAX`, `CONFIG_INI_VALUE_MAX`, the `CONFIG_INI_LINE_MAX` carry/resync rule, the `CONFIG_INI_MAX_BYTES` cap, CRLF as one ending and NUL ending the scan like EOF. Line numbers SHALL cover discarded, final whitespace-only and overlong unterminated lines.

#### Scenario: Ignored reasons distinguish valid ignorable lines

- **WHEN** the file contains a blank line, a CRLF-only blank line, an indented `; comment`, a line with no `=`, a line with an empty key and an overlong-key line
- **THEN** the blank lines are IGNORED as blank (a CRLF blank line is not malformed)
- **AND** the comment line is IGNORED as comment
- **AND** the remaining lines are IGNORED as malformed, empty key and key too long respectively

#### Scenario: Overlong value and overlong line reasons

- **WHEN** the file contains a value longer than `CONFIG_INI_VALUE_MAX` and a line longer than `CONFIG_INI_LINE_MAX`, followed by a valid entry
- **THEN** those lines are IGNORED as value too long and line too long
- **AND** the valid entry is reported with the line number following the discarded lines

#### Scenario: NUL ends the scan like EOF

- **WHEN** the file contains `first = 1\n` and a NUL byte followed by further lines
- **THEN** only the line before the NUL is reported
- **AND** no record is produced for bytes after the NUL

#### Scenario: Mid-line NUL yields the partial final line

- **WHEN** the file contains `first = 1\npartial = x` followed immediately by a NUL byte and then `\nsecond = 2\n`
- **THEN** line 1 is an ENTRY with key `first` and value `1`
- **AND** line 2 is an ENTRY with key `partial` and value `x` from the bytes before the NUL
- **AND** no record is produced for bytes after the NUL

#### Scenario: Final unterminated overlong line is reported

- **WHEN** the file ends with a line longer than `CONFIG_INI_LINE_MAX` and no trailing newline
- **THEN** that final line is reported as IGNORED with reason line too long and its 1-based line number

#### Scenario: Whitespace-only unterminated final line is blank

- **WHEN** the file contains exactly `"   "` with no newline
- **THEN** the scan reports one IGNORED BLANK record on line 1
- **AND** an empty file reports zero records instead

#### Scenario: Byte cap stops scanning

- **WHEN** the INI input totals more than `CONFIG_INI_MAX_BYTES`
- **THEN** bytes past the cap are not parsed
- **AND** no record starts at or after the cap

#### Scenario: Entry key and value follow reader parsing

- **WHEN** the file contains `  key\t=\t" quoted " `
- **THEN** the ENTRY has key `key` and value ` quoted ` (trimmed and unquoted)

#### Scenario: Duplicate flags are case-sensitive

- **WHEN** the file contains `Host = localhost`, `host = remote` and `Host = again` on separate lines
- **THEN** the first `Host` entry and the `host` entry are distinct keys and both have `duplicate` false
- **AND** the second `Host` entry has `duplicate` true

### Requirement: Line Scanner Lazy Open, Absence, Errors and Isolation

The line scanner SHALL NOT open the INI file during `fun_config_init()`. Each call SHALL lazily open the current captured path, treat missing, linked, non-regular or uncaptured paths as absent with zero records and success, close its handle on every return path, and report open, stream-setup, read, close or allocation errors without altering the Config's lazy stream, cache, sticky error or retired pointers. Record `key`/`value` pointers are valid only until the callback returns.

#### Scenario: Scanner opens lazily and reads the current file

- **WHEN** the INI file exists at initialization and is atomically replaced with different content before the first scan
- **THEN** initialization opened nothing
- **AND** the scan reports the replacement file's lines

#### Scenario: Missing, linked, non-regular or uncaptured path is absent

- **WHEN** the captured path is missing, a symbolic link, a directory or a FIFO, or no path was captured
- **THEN** the scan succeeds with zero records and does not block
- **AND** a linked destination or existing non-regular path is not modified

#### Scenario: Open or read failure is reported without touching lazy state

- **WHEN** the INI file exists but cannot be opened or read
- **THEN** the scan returns that error with the count of records delivered before the failure
- **AND** its handle is closed and the Config's lazy cache, stream position and sticky error are unchanged

#### Scenario: Stream setup failure closes the handle and is reported

- **WHEN** the INI file opens but stream setup fails
- **THEN** the scan closes the handle and returns the setup error
- **AND** the Config's lazy cache, stream position and sticky error are unchanged

#### Scenario: Duplicate tracking allocation failure is reported

- **WHEN** the scan-local duplicate map creation or key copy allocation fails, or map insertion fails with `ERROR_CODE_HASHMAP_FULL`
- **THEN** the scan stops and returns that exact allocation or hash-map error
- **AND** the result count equals the records delivered before the failing line
- **AND** the handle is closed and the Config's lazy state is unchanged

#### Scenario: Close failure is reported when no earlier error exists

- **WHEN** scanning succeeds or stops early and closing the scanner's handle fails
- **THEN** the scan returns that close error with the count of records already delivered
- **AND** when an earlier open, read or allocation error exists, that error takes precedence

#### Scenario: Scanner leaves retired INI pointers intact

- **WHEN** an in-place lazy reload has retired earlier INI key and value buffers and a previously returned pointer to them was captured
- **AND** `fun_config_for_each_ini_line()` scans the file
- **THEN** the retired key and value bytes at the captured pointers still equal the old strings until `fun_config_destroy()`
- **AND** the Config's lazy cache, stream position and sticky error are unchanged

#### Scenario: Record strings copied in the callback survive

- **WHEN** the visitor copies a record's `key` and `value` during the callback while scanning continues to later records
- **THEN** the copies still equal the original key and value after the scan returns

### Requirement: INI Validation Issues

`fun_config_validate_ini(Config *config, FunConfigIniIssueFn each, void *context)` SHALL report, in file order with 1-based line numbers, every duplicate key on each later occurrence with its `key` and every problem ignored line: malformed, empty key, key too long, value too long or line too long. Blank and comment lines SHALL NOT be issues. Returning `false` SHALL stop early successfully with the count including the stopping issue; NULL arguments return `ERROR_CODE_NULL_POINTER`.

#### Scenario: Validation reports duplicate and problem lines in order

- **WHEN** the file contains `dup = one`, a comment, a blank line, `dup = two`, a malformed line and a line with an overlong value
- **AND** `fun_config_validate_ini()` is called with a visitor returning `true`
- **THEN** issues are duplicate key on the second `dup` line, malformed line and value too long with their 1-based line numbers
- **AND** the comment and blank line produce no issue
- **AND** the duplicate issue carries key `dup` so the caller can format `fun.ini:<line>: ...`

#### Scenario: Clean file has no issues

- **WHEN** the file contains only comments, blank lines and unique within-bounds entries
- **THEN** `fun_config_validate_ini()` succeeds with zero issues and never invokes the visitor

#### Scenario: Third duplicate is reported again

- **WHEN** the file contains `k = 1`, `k = 2` and `k = 3` on separate lines
- **THEN** duplicate-key issues are reported for both the second and third occurrences with their own line numbers

#### Scenario: Validation early stop

- **WHEN** the visitor returns `false` on the first issue
- **THEN** no further issues are delivered and the result value is `1`

#### Scenario: Validation rejects NULL arguments

- **WHEN** `fun_config_validate_ini()` is called with a NULL `Config` or NULL visitor
- **THEN** it returns `ERROR_CODE_NULL_POINTER`

### Requirement: INI Validation Errors, Isolation and Lifetime

`fun_config_validate_ini()` SHALL use the scanner's lazy open, absence, handle closing and read-only isolation without altering the Config's lazy stream, cache, sticky error or retired pointers. Missing, linked, non-regular or uncaptured paths yield zero issues and success; open, setup, read, close or allocation errors pass through unchanged with the count of issues delivered before the error. `FunConfigIniIssue.key` is valid only until the callback returns.

#### Scenario: Validation reports scan failure after delivered issues

- **WHEN** the INI file becomes unreadable or the scan fails mid-file after one issue was delivered
- **THEN** `fun_config_validate_ini()` returns that error with result count `1`
- **AND** the handle is closed and the Config's lazy cache, stream position and sticky error are unchanged

#### Scenario: Validation absent paths

- **WHEN** the captured path is missing, a symbolic link, a directory or a FIFO, or no path was captured
- **THEN** validation succeeds with zero issues and invokes no visitor

#### Scenario: Validation open failure passes through

- **WHEN** the INI file exists but cannot be opened
- **THEN** validation returns that open error with zero issues

#### Scenario: Validation stream setup failure passes through

- **WHEN** the INI file opens but stream setup fails
- **THEN** validation returns that setup error with zero issues
- **AND** the handle is closed and the Config's lazy state is unchanged

#### Scenario: Validation close failure passes through

- **WHEN** validation succeeds or stops early and closing the scanner's handle fails
- **THEN** validation returns that close error with the count of issues already delivered
- **AND** when an earlier open, read or allocation error exists, that error takes precedence

#### Scenario: Validation issue key copy survives

- **WHEN** the visitor receives a duplicate-key issue, copies `issue.key` into its own storage during the callback, and validation continues to later issues
- **THEN** the copied key still equals the repeated key after the callback returns and after validation finishes

#### Scenario: Validation leaves retired INI pointers intact

- **WHEN** an in-place lazy reload has retired earlier INI key and value buffers and a previously returned pointer to them was captured
- **AND** `fun_config_validate_ini()` validates the file
- **THEN** the retired key and value bytes at the captured pointers still equal the old strings until `fun_config_destroy()`
- **AND** the Config's lazy cache, stream position and sticky error are unchanged

## MODIFIED Requirements

### Requirement: Duplicate INI Keys Keep the First Value

When an INI file contains the same key more than once, cascade reads SHALL silently keep the first value and ignore later occurrences: getters and `fun_config_has()` report no error and `fun_config_for_each_ini()` visits the key once with its first value, with no duplicate diagnostic for later occurrences. `fun_config_set_ini()` SHALL update and `fun_config_remove_ini()` SHALL remove every matching duplicate line. Duplicates are exposed only by the opt-in scanner and validation helper.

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

#### Scenario: Remove deletes every duplicate line

- **WHEN** the INI file contains `key = first` followed later by `key = second`
- **AND** `fun_config_remove_ini(config, "key")` is called
- **THEN** the call succeeds with result value `true`
- **AND** both lines are removed
- **AND** a fresh load reports `ERROR_CODE_CONFIG_KEY_NOT_FOUND` for `key`

#### Scenario: Scanner reports both duplicate lines

- **WHEN** the INI file contains `key = first` followed by `key = second`
- **AND** `fun_config_for_each_ini_line()` is called
- **THEN** both physical lines are ENTRY records with their 1-based line numbers
- **AND** the second occurrence has `duplicate` true and the first false
- **AND** cascade read accessors still return `first`

#### Scenario: Validation reports the later duplicate occurrence

- **WHEN** the INI file contains `key = first` followed by `key = second`
- **AND** `fun_config_validate_ini()` is called
- **THEN** exactly one duplicate-key issue is reported on the second line's 1-based line number with key `key`
- **AND** no issue is reported for the first line
- **AND** cascade read accessors still return `first`

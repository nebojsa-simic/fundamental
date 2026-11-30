# archive Specification

## Purpose

Read ustar/POSIX tar archives from memory, expose their entries (including PAX
long names), and extract selected files and directories into a target directory
with path-traversal protection and statistics.

## Requirements

### Requirement: Iterate tar entries
The system SHALL parse an in-memory ustar tar archive as 512-byte headers
followed by data padded to a multiple of 512 bytes, yielding each entry's path
(name joined with prefix when present), type, size, and data location.

#### Scenario: Enumerate entries
- **WHEN** a tar archive containing regular files and directories is iterated
- **THEN** each entry is yielded with its path, type, size, and data location

#### Scenario: Name prefix
- **WHEN** a ustar header uses the prefix field together with the name field
- **THEN** the entry path is the prefix joined with the name using a slash

#### Scenario: End of archive
- **WHEN** a zero header block or the exact end of the buffer is reached
- **THEN** iteration reports that there are no more entries

### Requirement: Validate tar headers
The system SHALL verify each header's unsigned checksum, require the ustar
magic, reject a base-256 numeric field, and reject a header whose data plus
512-byte padding extends past the buffer. A partial trailing header that is not
a zero block SHALL be rejected.

#### Scenario: Bad checksum
- **WHEN** a header checksum does not match its header bytes
- **THEN** iteration fails with a tar-invalid error

#### Scenario: Invalid numeric field
- **WHEN** a header contains a non-octal size or mode field
- **THEN** iteration fails with a tar-invalid error

#### Scenario: Missing ustar magic
- **WHEN** a header does not contain the ustar magic
- **THEN** iteration fails with a tar-invalid error

#### Scenario: Truncated data or padding
- **WHEN** an entry's data plus 512-byte padding extends past the buffer
- **THEN** iteration fails with a tar-invalid error

#### Scenario: Partial trailing header
- **WHEN** fewer than 512 bytes remain and they are not an all-zero block
- **THEN** iteration fails with a tar-invalid error

#### Scenario: GNU long-name entry
- **WHEN** a GNU long-name or long-link typeflag is encountered
- **THEN** iteration fails with a tar-invalid error

### Requirement: Handle PAX headers
The system SHALL skip global PAX (`g`) headers without yielding them and, for a
per-file PAX (`x`) header, SHALL parse `path=` and `size=` records. It SHALL
expose the `path=` value as a separate alternate name alongside the ustar header
name, without merging them, and SHALL apply the `size=` value to the next
entry's size and data offset.

#### Scenario: Global header skipped
- **WHEN** an archive begins with a global PAX header followed by a regular entry
- **THEN** the global header is not yielded and the regular entry is yielded

#### Scenario: Long path kept separate
- **WHEN** a per-file PAX header carries a `path=` value before an entry
- **THEN** the entry exposes the ustar header name and the PAX path as two distinct names

#### Scenario: Size override
- **WHEN** a per-file PAX header carries a `size=` value before an entry
- **THEN** that size is used to locate the entry's data and the following header

#### Scenario: Malformed PAX record
- **WHEN** a per-file PAX data block is truncated or malformed
- **THEN** iteration fails with a tar-invalid error

#### Scenario: Multiple per-file PAX headers
- **WHEN** two per-file PAX headers precede one entry
- **THEN** the later header's values override the earlier ones

### Requirement: Generic archive reader interface
The system SHALL provide an archive-reader abstraction with a next-entry
operation, and extraction SHALL operate against that abstraction rather than a
tar-specific reader.

#### Scenario: Extract through the generic interface
- **WHEN** entries are provided by any reader implementation and extraction is requested
- **THEN** extraction reads entries through the generic reader and writes them to disk

### Requirement: Map entry paths
The system SHALL accept an optional path-mapping callback that receives the
alternate name and the header name separately and writes a NUL-terminated
destination-relative path. When no mapper is supplied, the alternate name is
used when present, otherwise the header name. A mapper error SHALL abort
extraction; an empty mapped path SHALL skip the entry.

#### Scenario: Strip a root directory
- **WHEN** a mapper removes the first path component from an entry path
- **THEN** the entry is written relative to the target directory without that component

#### Scenario: Default name
- **WHEN** no mapper is supplied and an entry has a PAX path
- **THEN** the PAX path is used as the destination-relative path

#### Scenario: Mapping error aborts
- **WHEN** the mapper returns an error for an entry
- **THEN** extraction stops and returns that error

#### Scenario: Empty mapped path
- **WHEN** the mapper produces an empty path for an entry
- **THEN** that entry is skipped and counted as skipped

### Requirement: Filter entries by path
The system SHALL accept an optional caller predicate over the mapped path and
SHALL extract only entries for which the predicate returns true; rejected
entries SHALL be counted as skipped.

#### Scenario: Predicate accepts a subset
- **WHEN** a predicate accepts only paths starting with `src/`
- **THEN** only those entries are extracted and the rest are counted as skipped

### Requirement: Extract regular files and directories
The system SHALL create directory entries and SHALL write regular-file entries
to the target directory, creating missing parent directories. Extracting a
regular file SHALL truncate an existing file before writing, so the destination
content matches the entry exactly.

#### Scenario: File with missing parents
- **WHEN** a regular file entry is extracted with a nested path whose parent directories do not exist
- **THEN** the parent directories are created and the file is written with its data

#### Scenario: Overwrite existing file
- **WHEN** a regular file entry is extracted over an existing longer file
- **THEN** the existing file is truncated and its content equals the entry data

#### Scenario: Directory entry
- **WHEN** a directory entry is extracted
- **THEN** the directory is created under the target directory

### Requirement: Create empty regular files
The system SHALL create a zero-length file for a regular-file entry whose size
is zero.

#### Scenario: Zero-byte file
- **WHEN** a regular-file entry declares size zero
- **THEN** an empty file is created at the mapped path

### Requirement: Skip non-regular entries
The system SHALL skip symlink, hardlink, and unknown entry types without
creating anything, and SHALL count them as skipped. Such entries SHALL NOT be
subjected to path-safety rejection.

#### Scenario: Symlink skipped
- **WHEN** a symlink or hardlink entry is encountered
- **THEN** no filesystem object is created for it and it is counted as skipped

### Requirement: Reject unsafe paths
For entries that would be extracted (directories and regular files only after
mapping, filtering, and type checks), the system SHALL abort extraction with a
path-unsafe error when the mapped path is absolute, begins with a drive letter,
is a UNC path, or contains a `..` component. Both `/` and `\` separators SHALL
be recognized.

#### Scenario: Parent traversal
- **WHEN** a mapped path contains a `..` component separated by `/` or `\`
- **THEN** extraction stops and returns a path-unsafe error

#### Scenario: Absolute or rooted path
- **WHEN** a mapped path begins with `/` or `\`
- **THEN** extraction stops and returns a path-unsafe error

#### Scenario: Drive letter or UNC path
- **WHEN** a mapped path begins with a drive letter or is a UNC path
- **THEN** extraction stops and returns a path-unsafe error

#### Scenario: Unsafe path on a skipped entry
- **WHEN** a symlink entry or a filtered-out entry has an unsafe mapped path
- **THEN** it is skipped without a path-unsafe error because nothing is written

### Requirement: Report extraction statistics
The system SHALL report the counts of regular files written (including
zero-byte files), explicit directory entries created (implicit parents are not
counted), entries skipped, and total bytes written. Skipped entries are those
filtered out, mapped to an empty path, or of a non-regular type; PAX structural
headers are not counted. On abort the statistics reflect work completed so far.

#### Scenario: Statistics after extraction
- **WHEN** an archive with files, directories, and skipped entries is extracted successfully
- **THEN** the reported counts and byte total match what was written and skipped

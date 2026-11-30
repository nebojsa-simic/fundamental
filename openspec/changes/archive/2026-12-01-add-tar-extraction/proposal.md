# Proposal

## Why

The library can decompress a `.tar.gz` (see the archived `add-gzip-decompression`
change) but cannot read the tar container or write its entries to disk. `fun
init` needs to extract selected directories from a downloaded fundamental
release archive. This change adds tar parsing and extraction into files.

## What Changes

- Add a new `archive` module:
  - Parse ustar/POSIX tar headers (512-byte blocks, checksum, name+prefix, size,
    type) and iterate entries from an in-memory tar.
  - Handle PAX: skip global (`g`) headers and apply per-file (`x`) `path=` and
    `size=` overrides, exposing the long path as a separate "alternate name"
    alongside the ustar header name.
  - Expose a format-agnostic reader interface (vtable) so future archive
    formats can reuse extraction.
  - Extract regular files and directories into a target directory, creating
    parent directories and truncating existing files, with a caller
    path-mapper, a caller filter, and extraction statistics.
  - Skip symlinks, hardlinks, and unknown entry types.
  - Reject unsafe paths (absolute, drive-letter, or `..` components) by
    aborting the extraction.
- Add `StringWithLength` to the string module: `{ length, data }` where
  `length` is first and `data` may reference non-NUL-terminated bytes.
- Add `fun_filesystem_create_file` to create/truncate a zero-length file, so
  empty regular files in an archive are created (a zero-byte write is a no-op).
- Add an `untar` demo that extracts an input `.tar` into a directory.
- Add error codes for tar/archive failures.

## Capabilities

### New Capabilities
- `archive`: ustar/PAX tar entry iteration, a generic reader interface, and
  filtered, path-mapped extraction to disk with statistics and traversal
  protection.

### Modified Capabilities
- `string`: add the `StringWithLength` length-carrying view type.
- `filesystem`: add creation of empty (zero-length) files.

## Impact

- New public headers: `include/fundamental/archive/archive.h`; add
  `StringWithLength` to `include/fundamental/string/string.h`; add
  `fun_filesystem_create_file` to `include/fundamental/filesystem/filesystem.h`.
- New sources: `src/archive/{tar,extract}.c`, `src/filesystem/file_create.c`,
  `arch/filesystem/windows-amd64/file_create.c`.
- New error codes: `ERROR_CODE_ARCHIVE_*` in `include/fundamental/error/error.h`
  (310-312, avoiding existing ranges).
- New tests: `tests/archive/` (Windows).
- New demo: `demos/untar/` (Windows).
- Linux build/test and Linux `file_create` arch are out of scope for this
  change, as requested.
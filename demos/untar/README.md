# untar

Extracts a `.tar` archive into a directory using the Fundamental `archive`
module (ustar/PAX reader + generic extraction) and library file I/O.

## Build

```bat
build-windows-amd64.bat
```

## Run

```bat
untar.exe input.tar [dest-dir]
```

`dest-dir` defaults to the current directory. Regular files and directories are
extracted; symlinks, hardlinks, and unknown entry types are skipped. The demo
prints the number of files/directories written, entries skipped, and total bytes
written.

To decompress a `.tar.gz` first, use the `gzip-decompress` demo.
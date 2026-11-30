# gzip-decompress

Decompresses a `.tar.gz` file into a `.tar` file using the Fundamental
`compression` module and library file I/O.

## Build

```bat
build-windows-amd64.bat
```

## Run

```bat
gzip-decompress.exe input.tar.gz output.tar
```

The uncompressed size is taken from the gzip ISIZE trailer, the input is
decompressed into a single buffer, and the result is written to `output.tar`.
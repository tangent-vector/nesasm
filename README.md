# nesasm

A small C++ program that assembles a sample NES ROM from scratch. It builds the
iNES header, the program code (including interrupt handlers), the pattern
tables and a name table, and writes the result to a file named `output.nes`.

The program takes no arguments.

## Requirements (Windows)

- [CMake](https://cmake.org/) 3.21 or newer (required for the `Visual Studio 17 2022` generator)
- Visual Studio 2022 with the "Desktop development with C++" workload
- Git

## Build

From a clean checkout, in PowerShell at the repository root:

```powershell
cmake -S . -B rom-build -G "Visual Studio 17 2022" -A x64
cmake --build rom-build --config Debug
```

This produces `rom-build\Debug\nesasm.exe`. The compiler may print a C4996
warning about `fopen`; it is harmless.

## Run

Run the executable from inside `rom-build`:

```powershell
cd rom-build
.\Debug\nesasm.exe
```

The program writes `output.nes` to the current working directory, so with the
commands above the ROM is `rom-build\output.nes`. Running the program from a
different directory writes `output.nes` there instead. The directory must be
writable.

The ROM is an iNES file: it starts with the bytes `4E 45 53 1A` ("NES" followed
by 0x1A). Open it in any NES emulator to view it.

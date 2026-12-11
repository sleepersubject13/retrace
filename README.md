
# RETRACE

> Version control for the physical world.

RETRACE is an open-source, offline-first computer vision application
designed to record physical disassembly processes and assist users
with reassembly through visual state comparison.

The project combines real-time computer vision, concurrent processing,
physical state tracking, and portable session histories.

## Objectives

- Automatically detect meaningful physical changes.
- Record and replay physical state histories.
- Assist users with visual reassembly verification.
- Enable portable and shareable repair sessions.
- Operate entirely offline.
- Support Windows and Linux.

## Technology Stack

### Core Engine

- [Modern C++20](https://cppreference.com/cpp/20)
- [OpenCV](https://opencv.org/)
- [Qt 6](https://www.qt.io/development/qt-framework/qt6)
- [SQLite](https://www.sqlite.org/)
- [CMake](https://cmake.org/)
- [Ninja](https://ninja-build.org/)

### Companion Tools

- [Nim](https://nim-lang.org/)
- [Nimble](https://github.com/nim-lang/nimble)

## Development Status

RETRACE is currently in early development.

## Architecture

The C++ subsystem will handle frame acquisition, concurrent processing,
computer vision, physical state management, and the desktop interface.

The Nim subsystem will handle session inspection, integrity validation,
export, portability, and command-line tooling.

Both subsystems will communicate through a documented, versioned
session format.


## Building from Source

### C++ Core

```bash
cmake --preset debug
cmake --build --preset debug
ctest --preset debug
```

Run the application:

```bash
./build/debug/apps/retrace/retrace
```

### Nim CLI

```bash
cd cli
mkdir -p bin
nimble build
nimble test
```

Run the CLI:

```bash
./bin/retrace-cli --help
```

## Contributing

Contributions are welcome. Please read
[CONTRIBUTING.md](CONTRIBUTING.md) for development guidelines,
coding conventions, and the branching strategy.

## License

RETRACE is distributed under the [MIT License](LICENSE).


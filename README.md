# RETRACE

[![C++ CI](https://github.com/sleepersubject13/retrace/actions/workflows/cxx-ci.yml/badge.svg?branch=dev)](https://github.com/sleepersubject13/retrace/actions/workflows/cxx-ci.yml)
[![Nim CI](https://github.com/sleepersubject13/retrace/actions/workflows/nim-ci.yml/badge.svg?branch=dev)](https://github.com/sleepersubject13/retrace/actions/workflows/nim-ci.yml)
![C++20](https://img.shields.io/badge/C%2B%2B-20-00599C?logo=cplusplus&logoColor=white)
![Nim](https://img.shields.io/badge/Nim-FFD700?logo=nim&logoColor=black)
![OpenCV](https://img.shields.io/badge/OpenCV-4.x-5C3EE8?logo=opencv&logoColor=white)
![CMake](https://img.shields.io/badge/CMake-3.25%2B-064F8C?logo=cmake&logoColor=white)
[![License: MIT](https://img.shields.io/badge/License-MIT-green)](LICENSE)

> Version control for the real world :)

Ever taken something apart and forgotten how to put it back together?

That is the problem I want to explore with RETRACE. Taking a device apart is often easier than remembering where every screw, cable and component belongs. Photos help, but going through dozens of them during reassembly can be tedious.

RETRACE is an open-source, offline-first computer vision project that aims to record how physical objects change during disassembly and use that history to assist with reassembly.

The idea is inspired by software version control: what if we could revisit the previous states of a physical object, compare them with its current state and work our way backwards?

## Objectives

- Detect meaningful physical changes using computer vision.
- Record and revisit the different stages of disassembly.
- Assist with reassembly through visual comparison of recorded states.
- Make repair sessions portable and shareable.
- Work without an internet connection or cloud service.
- Support Linux and Windows.

## Current Progress

RETRACE is still in early development. It can now open video files, acquire individual frames and display them in a simple playback window.

The C++ core handles image ownership, frame sequence numbers and acquisition timestamps. Video acquisition sits behind a common interface so that other sources, such as webcams, can be introduced later without rewriting the processing engine.

The initial Nim companion CLI is also in place, with basic command handling and its own tests.

The next step is to separate frame acquisition from processing and build a bounded, thread-safe frame queue. Actual physical change detection and reassembly assistance are still ahead of us.

## Technology Stack

### Currently in Use

| Technology | Purpose |
| --- | --- |
| [C++20](https://en.cppreference.com/w/cpp/20) | Core engine, resource management and frame acquisition |
| [OpenCV](https://opencv.org/) | Image representation, video decoding and basic playback |
| [CMake](https://cmake.org/) | C++ build configuration |
| [Ninja](https://ninja-build.org/) | C++ builds |
| [CTest](https://cmake.org/cmake/help/latest/manual/ctest.1.html) | Automated C++ tests |
| [Nim](https://nim-lang.org/) | Companion command-line tools |
| [Nimble](https://github.com/nim-lang/nimble) | Nim builds and package management |
| [GitHub Actions](https://github.com/features/actions) | Continuous integration |

### Planned

- [Qt 6](https://www.qt.io/development/qt-framework/qt6) for the desktop application.
- [SQLite](https://www.sqlite.org/) for local session and state history storage.

## Architecture

RETRACE is split into two independently buildable subsystems.

The C++ subsystem handles frame acquisition and image ownership today. It will eventually handle concurrent processing, image alignment, physical change detection, state tracking and the desktop interface.

The Nim subsystem will focus on inspecting, validating, exporting and exchanging recorded sessions. The two subsystems will communicate through a documented, versioned session format that has yet to be implemented.

### Current Frame Acquisition Pipeline

```mermaid
flowchart TD
    A[Video file] --> B[VideoFileFrameSource]
    B --> C[Move-only Frame]
    C --> D[Playback application]
    D --> E[OpenCV HighGUI window]
```

The core library does not directly depend on HighGUI. Graphical playback belongs to the application layer, allowing the core to remain usable without a graphical interface.

Frames currently clone their input images to give each newly constructed frame independent pixel storage. Frames are move-only to discourage accidental copying. OpenCV matrix aliases can still share mutable pixels, so callers must respect the read-only access convention.

## Project Structure

```text
retrace/
├── .github/workflows/       # Continuous integration
├── apps/retrace/            # C++ application and playback
├── core/
│   ├── include/retrace/     # Public C++ headers
│   ├── src/                # Core implementation
│   └── tests/              # C++ automated tests
├── cli/
│   ├── src/                # Nim companion CLI
│   └── tests/              # Nim unit tests
├── cmake/                  # Shared CMake configuration
├── CMakeLists.txt
├── CMakePresets.json
├── CONTRIBUTING.md
├── LICENSE
└── README.md
```

C++ implementation files use `.cxx`, headers use `.hxx`, and generated header templates use `.hxx.in`.

## Building from Source

### Requirements

- A C++20-compatible compiler (GCC, Clang or MSVC).
- CMake 3.25 or newer.
- Ninja for the supplied presets.
- OpenCV 4.x with the core, videoio and highgui modules.
- Nim and Nimble for the companion CLI (independent of the C++ build).

For development, clang-format and clang-tidy are recommended. Valgrind is useful for memory diagnostics on Linux.

### Clone the Repository

```bash
git clone https://github.com/sleepersubject13/retrace.git
cd retrace
git switch dev
```

The `dev` branch contains integrated development work; ongoing features may still be on separate branches.

### Linux / WSL2

Install the C++ dependencies on Ubuntu:

```bash
sudo apt-get update
sudo apt-get install build-essential cmake ninja-build pkg-config libopencv-dev
```

Configure and build the Debug configuration:

```bash
cmake --preset debug
cmake --build --preset debug
```

Run the automated tests:

```bash
ctest --preset debug
```

For an optimized Release build:

```bash
cmake --preset release
cmake --build --preset release
ctest --preset release
```

Native Windows builds use MSVC and OpenCV through vcpkg in the updated CI workflow. Cross-platform validation of the frame acquisition changes is pending.

### Playing a Video

After building, run:

```bash
./build/debug/apps/retrace/retrace path/to/video.mp4
```

The playback window supports the following controls:

| Key | Action |
| --- | --- |
| Space | Pause or resume playback |
| Q | Quit playback |
| Escape | Quit playback |

The terminal also displays basic video information, including the frame rate, resolution, channel count and pixel data size.

A working graphical environment and a compatible video decoding backend are required. On WSL2, graphical playback requires WSLg or another suitable display setup.

The player is a development tool, not a general-purpose media player. Audio and precise variable-frame-rate timing are not supported yet.

### Generating a Test Video

If you have FFmpeg with the libx264 encoder installed, you can generate a short video rather than downloading one:

```bash
mkdir -p recordings

ffmpeg -f lavfi \
    -i testsrc2=size=1280x720:rate=30 \
    -t 15 \
    -c:v libx264 \
    -pix_fmt yuv420p \
    recordings/test_video.mp4
```

Play it with RETRACE:

```bash
./build/debug/apps/retrace/retrace recordings/test_video.mp4
```

Local recordings and build outputs are excluded from version control.

### Nim CLI

From the repository root:

```bash
cd cli
mkdir -p bin
nimble build
nimble test
```

Display the available commands:

```bash
./bin/retrace-cli --help
```

Display the CLI version:

```bash
./bin/retrace-cli --version
```

## Testing and Code Quality

The C++ tests cover image memory and regions of interest, frame ownership and metadata, move semantics, invalid input and video file acquisition. The expanded suite also includes checks for the application's command-line arguments.

Video acquisition tests generate a small fixture locally rather than relying on downloaded footage or a physical camera. The Nim CLI has separate tests for command handling and invalid arguments.

To check C++ formatting from the repository root:

```bash
find core apps -type f \
    \( -name '*.cxx' -o -name '*.hxx' \) -print0 | \
    xargs -0 -r clang-format --dry-run --Werror
```

After configuring the Debug build, run static analysis:

```bash
find core apps -type f -name '*.cxx' -print0 | \
    xargs -0 -r clang-tidy -p build/debug
```

## Roadmap

- [x] C++ and Nim project foundation
- [x] CMake build configuration and automated testing
- [x] OpenCV integration
- [x] Image memory and ownership experiments
- [x] Move-only frame abstraction
- [x] Common frame source interface
- [x] Video file acquisition
- [x] Basic video playback implementation
- [ ] Complete cross-platform validation of frame acquisition and playback
- [ ] Bounded, thread-safe frame queue
- [ ] Concurrent frame acquisition and processing
- [ ] Live camera acquisition
- [ ] Workspace calibration and image alignment
- [ ] Physical change detection
- [ ] Physical state history and local persistence
- [ ] Portable session format
- [ ] Nim session inspection and integrity validation
- [ ] Visual reassembly assistance
- [ ] Qt 6 desktop application
- [ ] Performance optimization and production readiness

## Contributing

If computer vision, systems programming or the idea behind RETRACE interests you, feel free to explore the code, open an issue or submit a pull request.

Please read [CONTRIBUTING.md](CONTRIBUTING.md) for the development setup, coding conventions and branching strategy. Feature pull requests should target `dev`.

## License

RETRACE is distributed under the [MIT License](LICENSE).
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

RETRACE currently works with recorded video. It can acquire and display frames, correct lens distortion using an existing camera calibration profile, and align incoming frames against a reference image of a physical workspace.

The C++ engine separates video acquisition from processing through a bounded, thread-safe queue. It supports blocking, dropping the oldest buffered frame, and dropping incoming frames under load. Queue occupancy, memory use, frame latency and sequence integrity are measured, with a separate benchmark executable for comparing the three policies.

The computer vision engine supports chessboard-based intrinsic camera calibration, reusable undistortion maps, versioned calibration profiles, and automatic workspace registration using ORB feature matching and RANSAC homography estimation. An experimental playback mode displays the original and registered frames side by side, handles tracking loss and recovery, and allows the reference to be replaced during playback.

The Nim companion CLI builds independently and currently provides basic command handling. Actual physical change detection, persistent state history and reassembly guidance are still ahead of us.

Registration is most suitable for approximately planar, textured scenes with modest viewpoint changes. Large viewpoint changes, parallax, occlusion and lighting changes may cause tracking failure or inaccurate alignment. Real-world evaluation is ongoing.

## Technology Stack

### Currently in Use

| Technology | Purpose |
| --- | --- |
| [C++20](https://en.cppreference.com/w/cpp/20) | Core engine, resource management, concurrency and computer vision |
| [OpenCV](https://opencv.org/) | Video decoding, camera calibration, feature matching and image registration |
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

The C++ subsystem handles frame ownership, concurrent acquisition, camera calibration, image registration and playback. Future work will add physical change detection, state tracking and a desktop interface.

The Nim subsystem will focus on inspecting, validating, exporting and exchanging recorded sessions. The two subsystems will eventually communicate through a documented, versioned session format.

### Frame acquisition and registration pipeline

```mermaid
flowchart TD
    A[Video file] --> B[VideoFileFrameSource]
    B --> C[Frame producer thread]
    C --> D[Bounded frame queue]
    D --> E[Consumer thread]
    E --> F[Optional lens correction]
    F --> G[ORB feature matching]
    H[Reference descriptors] --> G
    G --> I[RANSAC homography]
    I --> J{Registration succeeds?}
    J -->|Yes| K[Aligned image and validity mask]
    J -->|No| L[Tracking loss]
    K --> M[Playback window]
    L --> M
```

With registration disabled, the consumer displays the original video frames directly.

The core library does not directly depend on HighGUI. Graphical playback belongs to the application layer, allowing the core to remain usable without a graphical interface.

Frames clone their input images to give each newly constructed frame independent pixel storage. Frames are move-only to discourage accidental copying. OpenCV matrix aliases can still share mutable pixels, so callers must respect the read-only access convention.

Registration runs on the consumer thread in the current implementation. This keeps the first integration simple and makes it possible to measure the processing cost before introducing further concurrency.

## Project Structure

```text
retrace/
├── .github/workflows/       # Continuous integration
├── apps/
│   ├── retrace/            # C++ application and playback
│   └── benchmark/          # Concurrent pipeline benchmark
├── core/
│   ├── include/retrace/     # Camera, concurrency, calibration and registration APIs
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
- OpenCV 4.x with the core, videoio, highgui, imgproc, calib3d and features2d modules.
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

Native Windows CI uses MSVC and OpenCV through vcpkg. See the [C++ CI workflow](.github/workflows/cxx-ci.yml) for the current Windows dependency configuration. Check the Actions results for the validation status of a particular commit.

### Playing a Video

After building, run:

```bash
./build/debug/apps/retrace/retrace path/to/video.mp4
```

To enable experimental workspace registration:

```bash
./build/debug/apps/retrace/retrace path/to/video.mp4 --register
```

RETRACE selects the first image with sufficient features as its reference. Subsequent frames are aligned to that reference when enough mutually matching features and geometrically consistent correspondences are available.

If you already have a RETRACE calibration profile for the same camera and recording resolution, you can load it:

```bash
./build/debug/apps/retrace/retrace path/to/video.mp4 --calibration path/to/profile.yml
```

The calibration option also enables registration. Profile creation is currently available through the C++ calibration API, not a dedicated CLI command.

| Key | Action |
| --- | --- |
| Space | Pause or resume playback |
| Q / Escape | Quit playback |
| 1 | Original view |
| 2 | Registered view |
| 3 | Side-by-side comparison |
| R | Capture the current frame as a new reference |
| M | Toggle the validity mask |

The last five controls apply when registration is enabled. The validity mask identifies pixels supported by the source and reference images. Failed registration produces a tracking-loss display rather than showing an outdated aligned frame.

On exit, the player reports playback throughput, frame accounting, queue occupancy, backpressure and frame retrieval latency. Registration mode also reports successful and failed registrations, inlier agreement, reprojection error, image overlap and registration processing time.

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

The automated C++ tests cover image memory and ownership, frame acquisition, concurrent queue behavior, producer cancellation, queue policies and accounting, camera calibration, undistortion, calibration profile persistence, geometric registration, ORB registration and application-level playback registration logic.

The video acquisition and computer vision tests generate fixtures locally rather than relying on downloaded footage or a physical camera. The Nim CLI has separate tests for command handling and invalid arguments. CI builds and tests C++ in Debug and Release and validates the Nim CLI independently.

### Concurrent pipeline benchmark

Build the Release configuration, then run:

```bash
./build/release/apps/benchmark/retrace_benchmark
```

The benchmark exercises nine synthetic workloads: throughput, balanced and overloaded scenarios for each of the three queue policies. It reports consumed frames, dropped frames, sequence integrity, latency and memory usage, and exits unsuccessfully if its accounting checks fail.

The benchmark measures the acquisition pipeline, not the full computer vision engine. Real-world registration performance is evaluated separately through registration-aware playback.

### Formatting and static analysis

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

ThreadSanitizer and Valgrind have also been used to validate the concurrent pipeline during development.

## Roadmap

- [x] C++ and Nim project foundation
- [x] CMake build configuration and automated testing
- [x] OpenCV integration
- [x] Move-only frame abstraction and common frame source interface
- [x] Video file acquisition and playback
- [x] Bounded, thread-safe frame queue and concurrent acquisition
- [x] Queue overflow policies, performance instrumentation and benchmark
- [x] Chessboard-based camera calibration and lens distortion correction
- [x] Versioned calibration profiles
- [x] Homography estimation and automatic ORB registration
- [x] Experimental registration-aware video playback
- [ ] Real-world registration validation and cross-platform verification
- [ ] Physical change detection in aligned images
- [ ] Temporal confirmation of meaningful changes
- [ ] Live camera acquisition and user-facing calibration workflow
- [ ] Persistent physical state history and portable session format
- [ ] Nim session inspection and integrity validation
- [ ] Visual reassembly assistance
- [ ] Qt 6 desktop application
- [ ] Performance optimization and production readiness

## Contributing

If computer vision, systems programming or the idea behind RETRACE interests you, feel free to explore the code, open an issue or submit a pull request.

Please read [CONTRIBUTING.md](CONTRIBUTING.md) for the development setup, coding conventions and branching strategy. Feature pull requests should target `dev`.

## License

RETRACE is distributed under the [MIT License](LICENSE).

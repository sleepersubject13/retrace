# Contributing to RETRACE

Thank you for your interest in contributing to RETRACE.

RETRACE aims to provide an offline-first, cross-platform application
for recording physical state histories and assisting with reassembly.

## Development Requirements

### C++ Subsystem

- A C++20-compatible compiler
- CMake 3.25 or newer
- Ninja
- clang-format
- clang-tidy

### Nim Subsystem

- Nim 2.0.0 or newer
- Nimble
- A compatible native C compiler

## Building the C++ Subsystem

From the repository root:

```bash
cmake --preset debug
cmake --build --preset debug
ctest --preset debug
```

For a Release build:

```bash
cmake --preset release
cmake --build --preset release
ctest --preset release
```

## Building the Nim Subsystem

```bash
cd cli
mkdir -p bin
nimble build
nimble test
```

## Coding Conventions

- Use `.cxx` for C++ implementation files.
- Use `.hxx` for C++ header files.
- Use `.hxx.in` for generated header templates.
- Follow the repository's clang-format configuration.
- Prefer RAII and explicit resource ownership.
- Avoid unnecessary dynamic allocations and abstractions.
- Document important lifetime and thread-safety guarantees.
- Introduce automated tests for new functionality.

## Branching Strategy

- `main`: Stable releases.
- `dev`: Integration branch.
- `feature/*`: New functionality.
- `fix/*`: Bug fixes.
- `docs/*`: Documentation improvements.

Create branches from `dev` and submit pull requests targeting `dev`.

## Pull Requests

Pull requests should:

1. Explain the problem being addressed.
2. Describe the proposed implementation.
3. Include appropriate automated tests.
4. Pass all applicable CI checks.
5. Avoid unrelated changes.

## Design Philosophy

Prefer correctness, simplicity, maintainability and measurable
performance over unnecessary complexity.

Architectural decisions should be justified by practical requirements.

## License

By contributing to RETRACE, you agree that your contributions
will be distributed under the project's MIT License.
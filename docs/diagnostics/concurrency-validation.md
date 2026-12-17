
# Concurrency Validation

## Overview

RETRACE's concurrent acquisition infrastructure was
evaluated using functional tests, repeated execution,
ThreadSanitizer and Valgrind Helgrind.

## ThreadSanitizer

The project was compiled with:

- -fsanitize=thread
- -fno-omit-frame-pointer
- -g
- -O1

The sanitizer was configured with:

TSAN_OPTIONS="halt_on_error=1:exitcode=66"

### Results

| Test | Result |
|---|---|
| Bounded frame queue | PASS |
| Frame producer | PASS |
| Frame pipeline | PASS |
| Timed frame retrieval | PASS |
| Frame queue statistics | PASS |
| Frame queue policies | PASS |

Total tests: 6
Failed tests: 0
Execution time: 6.67 seconds

No data races were reported during these executions.

## Helgrind Investigation

### Environment

- Valgrind 3.26.0
- libstdc++.so.6.0.35
- Linux under WSL2

### Initial Observation

During development of the frame producer tests,
Helgrind reported a possible data race involving
std::promise<void> and std::future<void>.

The conflicting accesses occurred within the standard
library's future shared-state implementation.

### Isolation

A standalone reproducer was constructed using only
standard C++ facilities:

- std::promise<void>
- std::future<void>
- std::jthread
- std::future::wait_for()
- std::future::get()

The reproducer contained no RETRACE or OpenCV code.

### Reproduction Results

All 100 iterations completed successfully.

Helgrind reported:

100 errors from 1 contexts

The reported conflicting accesses involved:

- std::__future_base::_State_baseV2::wait()
- std::__future_base::_State_baseV2::_M_do_set()

This reproduced the original warning pattern
independently of RETRACE.

### Assessment

The C++20 specification establishes synchronization
between successful publication of a shared-state result
and successful detection of the resulting ready state.

Reference:

https://timsong-cpp.github.io/cppwp/std20/futures.state

The warning is assessed as a likely Helgrind false
positive involving recognition of the installed
standard library's synchronization mechanism.

This assessment is supported by the independent
reproducer and successful ThreadSanitizer execution
of RETRACE's concurrency test suite.

No production synchronization changes or additional
Helgrind suppressions were introduced as a result
of this particular warning.

## Limitations

Dynamic concurrency analysis does not prove the
absence of data races across every possible execution.

External libraries may not be fully instrumented.

The precise internal cause of the Helgrind warning
has not been independently established.

Additional diagnostics should be performed as
the concurrent architecture evolves.


## Valgrind Memcheck

All six concurrency test executables were evaluated
using Valgrind Memcheck with full leak checking.

| Test | Memory errors | Definite leaks | Indirect leaks | Possible leaks |
|---|---:|---:|---:|---:|
| Bounded frame queue | 0 | 0 | 0 | 0 |
| Frame producer | 0 | 0 | 0 | 0 |
| Frame pipeline | 0 | 0 | 0 | 0 |
| Timed frame retrieval | 0 | 0 | 0 | 0 |
| Frame queue statistics | 0 | 0 | 0 | 0 |
| Frame queue policies | 0 | 0 | 0 | 0 |

No Memcheck errors were suppressed.

All six executables reported zero definite,
indirect and possible memory leaks.

## Independent Reproducer: ThreadSanitizer

The standalone promise/future reproducer was also
compiled with ThreadSanitizer.

All 100 iterations completed successfully without
reported sanitizer errors.

This provides additional evidence supporting the
assessment that the original Helgrind warning is
a likely false positive involving standard library
synchronization.

These results apply to the tested execution paths
and do not establish universal memory or thread safety.


## Full Helgrind Test Suite

All six concurrency test executables were evaluated
using Valgrind Helgrind 3.26.0.

| Test | Unsuppressed errors | Error contexts |
|---|---:|---:|
| Bounded frame queue | 0 | 0 |
| Frame producer | 2 | 1 |
| Frame pipeline | 0 | 0 |
| Timed frame retrieval | 0 | 0 |
| Frame queue statistics | 0 | 0 |
| Frame queue policies | 0 | 0 |

The frame producer warning is consistent with the
previously investigated promise/future synchronization
warning, which was independently reproduced outside RETRACE.

Five of the six executables completed without
unsuppressed Helgrind errors.

All six executables passed ThreadSanitizer and Memcheck.
The standalone promise/future reproducer also completed
100 iterations under ThreadSanitizer without reported errors.

## Validation Summary

- Debug and Release functional tests passed.
- Repeated concurrency stress tests passed.
- All 18 Debug and Release benchmark configurations passed.
- Six concurrency executables passed ThreadSanitizer.
- Six concurrency executables passed Memcheck.
- No definite, indirect or possible memory leaks were reported.
- Five concurrency executables reported no unsuppressed
  Helgrind errors.
- The outstanding promise/future warning was reproduced
  independently of RETRACE.

These results provide evidence of memory and concurrency
correctness across the exercised execution paths.

They do not constitute a formal proof of thread safety
or memory safety.


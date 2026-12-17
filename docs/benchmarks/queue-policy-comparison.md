
# Concurrent Frame Queue Policy Benchmarks

## Overview

This benchmark evaluates RETRACE's concurrent frame
acquisition pipeline under three synthetic workloads
and three queue overflow policies.

The benchmark uses the actual RETRACE core library,
including OpenCV image cloning, frame ownership transfers,
thread synchronization and queue instrumentation.

## Configuration

- Resolution: 1280 x 720
- Pixel format: 8-bit BGR
- Source frames per experiment: 300
- Queue capacity: 4
- Platform: Linux under WSL2
- Build configurations: Debug and Release

## Workloads

| Workload | Producer rate | Consumer service interval |
|---|---:|---:|
| Throughput | Unpaced | 0 ms |
| Balanced | 30 FPS | 16.67 ms |
| Overloaded | 60 FPS | 33.33 ms |

Producer rates are nominal. Actual acquisition rates
depend on allocation, scheduling and backpressure.

## Reproduction

From the repository root:

```bash
cmake --preset release
cmake --build --preset release
ctest --preset release --output-on-failure

./build/release/apps/benchmark/retrace_benchmark
```

Use the debug preset and corresponding executable
to reproduce the Debug measurements.

## Debug Results

| Workload | Policy | Consumed FPS | Consumed | Dropped | Avg latency (ms) | Max latency (ms) |
|---|---|---:|---:|---:|---:|---:|
| Throughput | Block | 2077.95 | 300 | 0 | 0.39 | 8.70 |
| Balanced | Block | 29.82 | 300 | 0 | 0.66 | 1.35 |
| Overloaded | Block | 29.72 | 300 | 0 | 164.95 | 168.69 |
| Throughput | Drop oldest | 2555.28 | 300 | 0 | 0.41 | 4.68 |
| Balanced | Drop oldest | 29.84 | 300 | 0 | 0.62 | 1.40 |
| Overloaded | Drop oldest | 29.73 | 155 | 145 | 59.28 | 113.42 |
| Throughput | Drop newest | 3413.75 | 300 | 0 | 0.33 | 4.29 |
| Balanced | Drop newest | 29.82 | 300 | 0 | 0.61 | 1.97 |
| Overloaded | Drop newest | 29.75 | 155 | 145 | 124.52 | 134.88 |

All nine Debug configurations passed validation.

## Release Results

| Workload | Policy | Consumed FPS | Consumed | Dropped | Avg latency (ms) | Max latency (ms) |
|---|---|---:|---:|---:|---:|---:|
| Throughput | Block | 3578.99 | 300 | 0 | 0.27 | 5.28 |
| Balanced | Block | 29.85 | 300 | 0 | 0.71 | 1.67 |
| Overloaded | Block | 29.66 | 300 | 0 | 165.31 | 173.15 |
| Throughput | Drop oldest | 2575.37 | 300 | 0 | 0.43 | 20.28 |
| Balanced | Drop oldest | 29.81 | 300 | 0 | 0.64 | 1.42 |
| Overloaded | Drop oldest | 29.78 | 155 | 145 | 59.96 | 118.70 |
| Throughput | Drop newest | 2989.67 | 300 | 0 | 0.37 | 5.33 |
| Balanced | Drop newest | 29.82 | 300 | 0 | 0.61 | 1.04 |
| Overloaded | Drop newest | 29.70 | 155 | 145 | 124.46 | 139.20 |

All nine Release configurations passed validation.

All 13 registered Release CTest tests passed.

## Overloaded Workload Analysis

The blocking policy preserved all 300 source frames
but slowed acquisition through producer backpressure.

The drop-oldest policy reduced average frame retrieval
latency from 165.31 ms to 59.96 ms in the Release run,
a reduction of approximately 63.73%.

Both non-blocking overflow policies discarded 145 frames.
Drop-oldest achieved approximately 51.82% lower average
retrieval latency than drop-newest.

Peak committed queued pixel memory remained within
10.55 MiB in all overloaded workloads.

## Design Implications

Blocking is appropriate for recorded video analysis,
where preserving every source frame is desirable.

Drop-oldest is appropriate for live acquisition scenarios
where frame freshness is more important than preserving
every individual frame.

Drop-newest preserves previously accepted work while
allowing the producer to continue acquiring frames.

## Limitations

- Results represent one recorded run per build configuration.
- Synthetic acquisition does not measure video decoding.
- Consumer delays simulate work rather than execute vision algorithms.
- Retrieval latency is not camera-to-screen latency.
- Queued pixel memory excludes process-wide memory overhead.
- Queue peaks describe committed states, not transient replacements.
- The unpaced workload is short and sensitive to scheduling noise.
- The benchmark processes a fixed frame count, not a fixed duration.
- Hardware information and repeated-run statistics should accompany
  future published performance claims.
- Validation does not prove the absence of data races.


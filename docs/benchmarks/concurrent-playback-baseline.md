
# Concurrent Playback Performance Baseline

## Overview

Initial performance measurements of RETRACE's bounded concurrent
frame acquisition pipeline.

## Environment

- Platform: Linux under WSL2
- Build configuration: Debug
- Application version: RETRACE v0.1.0
- Computer vision library: OpenCV
- Acquisition source: Local video file
- Queue policy: Blocking FIFO

## Test Input

| Parameter | Value |
|---|---:|
| Resolution | 1280 x 720 |
| Pixel format | 8-bit BGR |
| Source frame rate | 30 FPS |
| Nominal duration | 15 seconds |
| Expected frame count | 450 |
| Bytes per decoded frame | 2,764,800 |
| Queue capacity | 4 |
| Retrieval timeout | 10 ms |

## Reproduction

Generate the test video:

```bash
mkdir -p recordings

ffmpeg \
    -f lavfi \
    -i testsrc2=size=1280x720:rate=30 \
    -t 15 \
    -c:v libx264 \
    -pix_fmt yuv420p \
    recordings/test_video.mp4
```

Configure and build:

```bash
cmake --preset debug
cmake --build --preset debug
```

Execute:

```bash
./build/debug/apps/retrace/retrace \
    recordings/test_video.mp4
```

Allow playback to finish without pausing.

## Measured Results

| Metric | Result |
|---|---:|
| Session duration | 15.90 s |
| Paused duration | 0.00 s |
| Active playback FPS | 28.31 |
| Playback rate relative to target | 94.36% |
| Frames enqueued | 450 |
| Frames dequeued | 450 |
| Frames displayed | 450 |
| Frames dropped | 0 |
| Rejected pushes | 0 |
| Frames remaining | 0 |
| Sequence discontinuities | 0 |
| Missing intermediate sequence IDs | 0 |
| Non-increasing sequence IDs | 0 |
| Queue accounting | PASS |
| Queue high-water mark | 4 |
| Peak queue occupancy | 100% |
| Peak queued pixel memory | 10.55 MiB |
| Producer wait count | 442 |
| Total producer wait time | 14.52 s |
| Average producer wait | 32.86 ms |
| Retrieval timeouts | 7 |
| Average frame retrieval latency | 172.18 ms |
| Maximum frame retrieval latency | 179.58 ms |

## Observations

The pipeline delivered all 450 expected frames without observed
sequence discontinuities or intentional frame loss.

The queue reached its configured capacity without exceeding it.
Producer backpressure prevented unbounded frame accumulation.

Playback achieved 94.36% of the target frame rate. Cumulative
frame scheduling overhead is a possible contributor to the
difference between nominal and measured playback duration.

The observed frame latency is consistent with a frequently
full queue and producer backpressure.

## Limitations

- These measurements represent a single playback session.
- The application was built using the Debug configuration.
- Results are not representative of maximum decoder throughput.
- Queued pixel memory excludes decoder buffers and frames held
  outside the queue.
- Frame retrieval latency is not camera-to-screen latency.
- Displayed frame counts represent successful display submissions,
  rather than measured physical monitor refreshes.
- Further Release-build benchmarks and repeated measurements
  are required before drawing general performance conclusions.

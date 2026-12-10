#!/usr/bin/env python3
"""Model two-slot callback queue under arbitrary recording lengths."""
from collections import deque
from pathlib import Path

SOURCE = Path(__file__).resolve().parents[1] / "src" / "main.cpp"
source = SOURCE.read_text()
assert "M5.Mic.setBufferReleaseCallback(nullptr, onMicrophoneBlock)" in source
assert "captureCompleted.fetch_add(samples" in source
assert "captureReserved.store(next + count" in source
assert "while (M5.Mic.isRecording()" not in source

LIMIT = 16_000 * 30
CHUNK = 1024

def simulate(stop_at):
    # The first two buffers are queued before capture starts.
    queue = deque([(0, CHUNK), (CHUNK, CHUNK)])
    reserved = 2 * CHUNK
    completed = 0
    while queue and completed < stop_at:
        offset, count = queue.popleft()
        assert offset == completed, (offset, completed)
        assert count > 0 and offset + count <= LIMIT
        completed += count
        if reserved < LIMIT:
            next_count = min(CHUNK, LIMIT - reserved)
            queue.append((reserved, next_count))
            reserved += next_count
        if completed < stop_at and completed < LIMIT:
            assert queue, "Mic queue drained before requested stop"
    assert completed <= LIMIT
    return completed

for stop in [1024, 4096, 16_000, 32_000, 60_000, 120_000, LIMIT]:
    done = simulate(stop)
    assert done >= stop and done <= min(LIMIT, stop + CHUNK)
print("PASS: contiguous microphone buffer queue simulation (7 stop cases)")

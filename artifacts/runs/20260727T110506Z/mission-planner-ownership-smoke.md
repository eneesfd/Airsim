# Mission Planner v1.1 Video Bridge Ownership Smoke

Date: 2026-07-27

Platform: Ubuntu 24.04.4, Mono 6.8, Mission Planner 1.3.83
Video input: 1280x720 at 30 FPS H.264 RTP/UDP test pattern

## Result

**PASS**

- Plugin subscription order was `HUD subscription scheduled` followed by
  `Ubuntu HUD copy bridge ready`; the owned-copy handler therefore ran after
  Mission Planner's borrowed-buffer handler.
- The stream ran for 3 minutes 8.48 seconds and the bridge logged frame 5,400.
- Three one-second-spaced HUD child-window captures had different checksums,
  confirming a live image rather than a frozen final frame.
- No `malloc`, native crash, `SIGABRT`, double-free, corrupted-heap,
  `ObjectDisposed`, or frame-copy-failed record was present.
- Shutdown reached `FormClosing`, GStreamer Stop, pipeline `NULL`,
  `Gstreamer Exit`, and `FormClosed` in that order.
- Mission Planner and the test-pattern pipeline both exited with code 0.
- ArduPlane/JSBSim stopped cleanly; ports 14550, 14551, 14552, 5600, and
  5800 and all involved processes were clear after the test.

## Host log identity

The full console log was retained as the host-local file
`/tmp/fixedwing-mp-v11-ownership-final-20260727.log`.

- Size: 309,611 bytes
- SHA-256:
  `4be6cd735805376ce87e96783f724a073d8054b77b8bc2871754d7c7ae2b05a4`

The test-pattern log was retained as
`/tmp/fixedwing-mp-v11-ownership-final-testpattern-20260727.log`.

- Size: 337 bytes
- SHA-256:
  `90ef4ef8d38806db73b442eb1d21ac3fa9ee82e8678aafe739dfa78a47038915`

This is an ownership/order and clean-shutdown stress test. It is not the
native UE image-quality, calibrated latency, or sustained-performance
acceptance; those gates remain separate.

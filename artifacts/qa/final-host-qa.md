# Final Host QA — 2026-07-27

Platform: Ubuntu 24.04.4 LTS
Integration branch: `fixed-wing-jsbsim-ubuntu`

## Static and dependency checks

| Check | Result |
| --- | --- |
| `python -m unittest discover -s tests/fixedwing` | PASS, 68/68 |
| `bash -n scripts/fixedwing/*.sh` | PASS |
| `git diff --check` | PASS |
| Fixed-wing dependency preflight | PASS, all required entries |
| Mission Planner generated config check | PASS |

The dependency preflight verified Git, CMake, Ninja, GCC, `setsid`, `pgrep`,
curl, unzip, SHA-256 tooling, GStreamer, Unreal Engine 5.5, the ArduPilot
Python environment, MAVProxy, ArduPlane SITL, JSBSim, H.264 encode/parse/decode
elements, Mono, and the user-local Mission Planner installation.

## Unreal Engine and encoder

| Check | Result |
| --- | --- |
| UE5.5 `BlocksEditor` incremental build | PASS |
| `FixedWingSim` UE Automation suite | PASS, 15/15; 0 warning/failure |
| Native 1280x720 BGRA frame into real GStreamer | PASS |
| Normal encoder EOS and UE shutdown | PASS, encoder/UE exit 0 |
| Stopped encoder child teardown | PASS, no deadlock; 4,172 ms |
| Blocked encoder pipe write | PASS, aborted at 501 ms |
| Child process and test-port cleanup | PASS |

The Linux frame pipe is non-blocking. Submission uses a stop-aware
0.5-second deadline. Shutdown is bounded as stdin EOS (2 seconds), TERM
(0.5 seconds), then KILL (0.5 seconds), preventing a stalled encoder from
holding Unreal teardown indefinitely.

Host-local detailed logs:

- `/tmp/fixedwing-deadlock-fix-final-normal-20260727.log`
- `/tmp/fixedwing-deadlock-fix-final-stalled-20260727.log`
- `/tmp/fixedwing-deadlock-fix-final-timeout-20260727.log`
- `/tmp/fixedwing-final-automation-report-20260727/index.json`

## Mission Planner

The current v1.1 owned-frame bridge completed a 3-minute 8.48-second,
5,400-frame order/ownership stress test with no heap, double-free,
`ObjectDisposed`, or frame-copy error. GStreamer reached `NULL` and Mission
Planner exited with code 0. See
[`mission-planner-ownership-smoke.md`](../runs/20260727T110506Z/mission-planner-ownership-smoke.md).

## Lifecycle rollback

`start_sitl.sh` was first run against an intentionally failing
`sim_vehicle.py`. It detected the early process exit, ran its internal EXIT
rollback, removed the managed PID state, and left TCP 5800 free. A normal
follow-up start did not report ready until SERIAL0 TCP 5800, JSBSim FDM UDP
5544, generated-control TCP 5545, and Rascal TCP 5505 were all present; the
normal stop then cleared the session.

With that normal session still running, a second `start_all.sh` invocation
was rejected by preflight and did not stop or replace the pre-existing
managed PID. This distinguishes cleanup of a newly spawned failed session
from ownership of an older session.

Targeted rollback was also checked in both directions. A failed new SITL
start preserved a pre-existing managed Unreal process; a failed new Unreal
start preserved a pre-existing managed SITL process. When `start_all.sh`
encountered an already-managed Unreal process, it stopped only the SITL
session created by that invocation. `stop.sh sitl`, `stop.sh unreal`, and
the default `stop.sh` all-mode are ownership-checked; an unknown target
fails closed with exit code 2.

`start_all.sh` was run with an intentionally missing Unreal executable.
ArduPlane/JSBSim first reached the normal ready state, Unreal startup then
failed as expected, and the launcher returned code 1. Its rollback path
stopped the exact managed SITL session cleanly. TCP 5800 and UDP
14550/14551/14552/5600 were free afterward and no managed process remained.

## Scope boundary

This QA closes the implemented Scenario A and integration infrastructure.
It does not turn the explicitly open Mission Planner GUI mission round-trip,
full-mission UE visual acceptance, camera-state metadata, calibrated
720p30 latency/performance, photo-trigger backend, or Scenario B/C gates
into PASS results.

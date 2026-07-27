#!/usr/bin/env bash

set -euo pipefail

FIXEDWING_SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"

if ! "${FIXEDWING_SCRIPT_DIR}/start_sitl.sh"; then
    # start_sitl owns rollback only after it has spawned a new managed
    # session. Do not call stop.sh here: a preflight rejection may refer to
    # an already-running session that predates this start_all invocation.
    echo "SITL startup failed; no Unreal session was started." >&2
    exit 1
fi
if ! "${FIXEDWING_SCRIPT_DIR}/start_editor.sh"; then
    echo "Unreal startup failed; stopping the SITL session started by this command." >&2
    "${FIXEDWING_SCRIPT_DIR}/stop.sh" sitl || true
    exit 1
fi

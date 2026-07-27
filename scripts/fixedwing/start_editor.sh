#!/usr/bin/env bash

set -euo pipefail

source "$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)/common.sh"
source "${FIXEDWING_SCRIPT_DIR}/gstreamer_env.sh"

unreal_editor="${UNREAL_ENGINE_ROOT}/Engine/Binaries/Linux/UnrealEditor"
uproject="${AIRSIM_ROOT}/Unreal/Environments/Blocks/Blocks.uproject"
settings="${FIXEDWING_CONFIG_DIR}/airsim-settings.json"

fixedwing_require_executable "${unreal_editor}"
fixedwing_require_executable "/usr/bin/setsid"
fixedwing_require_file "${uproject}"
fixedwing_require_file "${settings}"
editor_pid_file="${FIXEDWING_RUNTIME_DIR}/unreal.pid"
fixedwing_assert_no_managed_process \
    "${editor_pid_file}" \
    "Unreal Editor" \
    "UnrealEditor"
fixedwing_assert_port_free t "${AIRSIM_RPC_PORT}" "Fixed-wing AirSim RPC"

fixedwing_rollback_failed_start()
{
    local exit_code=$?
    trap - EXIT
    if [[ "${exit_code}" -ne 0 ]]; then
        echo "Unreal startup failed; rolling back its managed session." >&2
        "${FIXEDWING_SCRIPT_DIR}/stop.sh" unreal || true
    fi
    exit "${exit_code}"
}

run_dir="$(fixedwing_current_run_dir)"
if [[ -z "${run_dir}" ]]; then
    run_dir="$(fixedwing_create_run_dir)"
fi

# Put Unreal and its encoder child in a dedicated session. stop.sh can then
# terminate exactly this managed process group without affecting the caller's
# terminal or leaving a GStreamer child behind after an abnormal shutdown.
/usr/bin/setsid --fork bash -c '
    pid_file="$1"
    shift
    printf "%s\n" "$$" >"${pid_file}"
    exec "$@"
' fixedwing-unreal-supervisor \
    "${editor_pid_file}" \
    "${unreal_editor}" \
        "${uproject}" \
        "-settings=${settings}" \
        -FixedWingSim \
        "-FixedWingMavlinkPort=${UNREAL_MAVLINK_UDP_PORT}" \
        "-FixedWingVideoPort=${VIDEO_RTP_UDP_PORT}" \
        -log \
        -abslog="${run_dir}/unreal.log" \
    >"${run_dir}/unreal-console.log" 2>&1 </dev/null

# This invocation owns a possible Unreal PID/session only after setsid has
# spawned it; preflight failures must never stop an older managed editor.
trap fixedwing_rollback_failed_start EXIT

for _ in $(seq 1 20); do
    [[ -s "${editor_pid_file}" ]] && break
    sleep 0.1
done
if [[ ! -s "${editor_pid_file}" ]]; then
    echo "Unreal supervisor did not publish its PID." >&2
    tail -n 80 "${run_dir}/unreal-console.log" >&2
    exit 1
fi
editor_pid="$(<"${editor_pid_file}")"
if ! kill -0 "${editor_pid}" 2>/dev/null; then
    echo "Unreal Editor exited during startup." >&2
    tail -n 80 "${run_dir}/unreal-console.log" >&2
    exit 1
fi

trap - EXIT
printf 'Unreal Editor started (PID %s). Press Play to start FixedWingSim.\n' "${editor_pid}"
printf 'Run artifacts: %s\n' "${run_dir}"

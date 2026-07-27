#!/usr/bin/env bash

set -euo pipefail

source "$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)/common.sh"

fixedwing_require_executable "${ARDUPILOT_ROOT}/Tools/autotest/sim_vehicle.py"
fixedwing_require_executable "${ARDUPILOT_VENV}/bin/mavproxy.py"
fixedwing_require_executable "/usr/bin/setsid"
fixedwing_require_file "${FIXEDWING_CONFIG_DIR}/plane-jsbsim.parm"

jsbsim_bin_dir=""
for candidate in \
    "${JSBSIM_ROOT}/build/src" \
    "${JSBSIM_ROOT}/build/bin" \
    "${USER_HOME_DIR}/.local/bin"
do
    if [[ -x "${candidate}/JSBSim" ]]; then
        jsbsim_bin_dir="${candidate}"
        break
    fi
done
if [[ -z "${jsbsim_bin_dir}" ]]; then
    echo "JSBSim executable was not found. Run check_dependencies.sh." >&2
    exit 1
fi

sitl_pid_file="${FIXEDWING_RUNTIME_DIR}/sitl.pid"
fixedwing_assert_no_managed_process \
    "${sitl_pid_file}" \
    "ArduPlane/JSBSim" \
    "sim_vehicle.py"
fixedwing_assert_port_free t "${MAVLINK_MASTER_TCP_PORT}" "ArduPlane SERIAL0"
fixedwing_assert_port_free u "${JSBSIM_FDM_UDP_PORT}" "ArduPlane JSBSim FDM"
fixedwing_assert_port_free t "${JSBSIM_CONTROL_TCP_PORT}" "ArduPlane JSBSim control"
fixedwing_assert_port_free t "${JSBSIM_RASCAL_FIXED_TCP_PORT}" "Rascal fixed JSBSim input"
fixedwing_assert_port_free u "${MISSION_PLANNER_UDP_PORT}" "Mission Planner MAVLink"
fixedwing_assert_port_free u "${UNREAL_MAVLINK_UDP_PORT}" "Unreal MAVLink"
fixedwing_assert_port_free u "${REGRESSION_MAVLINK_UDP_PORT}" "Regression MAVLink"

fixedwing_rollback_failed_start()
{
    local exit_code=$?
    trap - EXIT
    if [[ "${exit_code}" -ne 0 ]]; then
        echo "ArduPlane/JSBSim startup failed; rolling back its managed session." >&2
        "${FIXEDWING_SCRIPT_DIR}/stop.sh" sitl || true
    fi
    exit "${exit_code}"
}

run_dir="$(fixedwing_create_run_dir)"
mission_path="${FIXEDWING_MISSION_DIR}/mission-planner/fixedwing_baseline.waypoints"
"${ARDUPILOT_VENV}/bin/python" \
    "${FIXEDWING_MISSION_DIR}/generate_mission.py" \
    "${FIXEDWING_MISSION_DIR}/specs/fixedwing_baseline.yaml" \
    "${mission_path}"
cp "${mission_path}" "${run_dir}/mission.waypoints"
cp "${FIXEDWING_CONFIG_DIR}/plane-jsbsim.parm" "${run_dir}/parameters-overlay.parm"

git -C "${AIRSIM_ROOT}" rev-parse HEAD >"${run_dir}/airsim.commit"
git -C "${ARDUPILOT_ROOT}" rev-parse HEAD >"${run_dir}/ardupilot.commit"
git -C "${JSBSIM_ROOT}" rev-parse HEAD >"${run_dir}/jsbsim.commit"

export PATH="${jsbsim_bin_dir}:${ARDUPILOT_VENV}/bin:${PATH}"
export PYTHONUNBUFFERED=1
# sim_vehicle normally opens a separate graphical terminal whenever DISPLAY is
# present. Running its generated launcher through bash keeps ArduPlane output in
# sitl.log and makes startup failures observable by this script.
export SITL_RITW_TERMINAL="${FIXEDWING_SITL_TERMINAL_LAUNCHER:-bash}"

# A dedicated session keeps SITL alive after this launcher exits. The child
# records its own PID before exec, so status/stop always target sim_vehicle
# rather than the short-lived setsid launcher.
/usr/bin/setsid --fork bash -c '
    pid_file="$1"
    work_dir="$2"
    shift 2
    printf "%s\n" "$$" >"${pid_file}"
    cd "${work_dir}"
    exec "$@"
' fixedwing-sitl-supervisor \
    "${sitl_pid_file}" \
    "${ARDUPILOT_ROOT}" \
    "${ARDUPILOT_ROOT}/Tools/autotest/sim_vehicle.py" \
    -v ArduPlane \
    -f "jsbsim:Rascal" \
    -I "${SITL_INSTANCE}" \
    --no-rebuild \
    --use-dir "${run_dir}/sitl" \
    --custom-location="-35.363261,149.165230,583,0" \
    --speedup 1 \
    --wipe-eeprom \
    --no-extra-ports \
    --add-param-file="${FIXEDWING_CONFIG_DIR}/plane-jsbsim.parm" \
    --mavproxy-args="--daemon --out=udp:127.0.0.1:${MISSION_PLANNER_UDP_PORT} --out=udp:127.0.0.1:${UNREAL_MAVLINK_UDP_PORT} --out=udp:127.0.0.1:${REGRESSION_MAVLINK_UDP_PORT}" \
    >"${run_dir}/sitl.log" 2>&1 </dev/null

# From this point onward, this invocation owns any published PID/session and
# must clean it if startup does not reach the full readiness gate.
trap fixedwing_rollback_failed_start EXIT

for _ in $(seq 1 20); do
    [[ -s "${sitl_pid_file}" ]] && break
    sleep 0.1
done
if [[ ! -s "${sitl_pid_file}" ]]; then
    echo "SITL supervisor did not publish its PID." >&2
    tail -n 80 "${run_dir}/sitl.log" >&2
    exit 1
fi
sitl_pid="$(<"${sitl_pid_file}")"

for _ in $(seq 1 45); do
    if ! kill -0 "${sitl_pid}" 2>/dev/null; then
        echo "ArduPlane/JSBSim exited during startup." >&2
        tail -n 80 "${run_dir}/sitl.log" >&2
        exit 1
    fi
    if fixedwing_port_in_use t "${MAVLINK_MASTER_TCP_PORT}" &&
       fixedwing_port_in_use u "${JSBSIM_FDM_UDP_PORT}" &&
       fixedwing_port_in_use t "${JSBSIM_CONTROL_TCP_PORT}" &&
       fixedwing_port_in_use t "${JSBSIM_RASCAL_FIXED_TCP_PORT}"; then
        printf 'ArduPlane + JSBSim started (PID %s).\n' "${sitl_pid}"
        printf 'Run artifacts: %s\n' "${run_dir}"
        printf 'SITL instance: %s (SERIAL0 TCP: %s, JSBSim FDM UDP: %s, control TCP: %s)\n' \
            "${SITL_INSTANCE}" \
            "${MAVLINK_MASTER_TCP_PORT}" \
            "${JSBSIM_FDM_UDP_PORT}" \
            "${JSBSIM_CONTROL_TCP_PORT}"
        printf 'Mission Planner UDP: 127.0.0.1:%s\n' "${MISSION_PLANNER_UDP_PORT}"
        printf 'Unreal MAVLink UDP: 127.0.0.1:%s\n' "${UNREAL_MAVLINK_UDP_PORT}"
        trap - EXIT
        exit 0
    fi
    sleep 1
done

echo "Timed out waiting for ArduPlane SERIAL0 TCP/${MAVLINK_MASTER_TCP_PORT}." >&2
tail -n 80 "${run_dir}/sitl.log" >&2
exit 1

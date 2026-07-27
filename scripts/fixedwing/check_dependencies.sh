#!/usr/bin/env bash

set -euo pipefail

source "$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)/common.sh"
source "${FIXEDWING_SCRIPT_DIR}/gstreamer_env.sh"

failures=0

check_command()
{
    local label="$1"
    local command_name="$2"
    if command -v "${command_name}" >/dev/null 2>&1; then
        printf 'PASS  %-20s %s\n' "${label}" "$(command -v "${command_name}")"
    else
        printf 'FAIL  %-20s missing\n' "${label}"
        failures=$((failures + 1))
    fi
}

check_executable()
{
    local label="$1"
    local path="$2"
    if [[ -x "${path}" ]]; then
        printf 'PASS  %-20s %s\n' "${label}" "${path}"
    else
        printf 'FAIL  %-20s %s\n' "${label}" "${path}"
        failures=$((failures + 1))
    fi
}

check_command "Git" git
check_command "CMake" cmake
check_command "Ninja" ninja
check_command "GCC" gcc
check_command "Session launcher" setsid
check_command "Process-group query" pgrep
check_command "Dependency download" curl
check_command "Archive extraction" unzip
check_command "Checksum" sha256sum
check_command "GStreamer" gst-launch-1.0
check_executable "Unreal Engine 5.5" "${UNREAL_ENGINE_ROOT}/Engine/Binaries/Linux/UnrealEditor"
check_executable "ArduPilot Python" "${ARDUPILOT_VENV}/bin/python"
check_executable "MAVProxy" "${ARDUPILOT_VENV}/bin/mavproxy.py"
check_executable "ArduPlane SITL" "${ARDUPILOT_ROOT}/build/sitl/bin/arduplane"

jsbsim_binary=""
for candidate in \
    "${JSBSIM_ROOT}/build/src/JSBSim" \
    "${JSBSIM_ROOT}/build/bin/JSBSim" \
    "${USER_HOME_DIR}/.local/bin/JSBSim"
do
    if [[ -x "${candidate}" ]]; then
        jsbsim_binary="${candidate}"
        break
    fi
done
if [[ -n "${jsbsim_binary}" ]]; then
    printf 'PASS  %-20s %s\n' "JSBSim" "${jsbsim_binary}"
else
    printf 'FAIL  %-20s missing\n' "JSBSim"
    failures=$((failures + 1))
fi

if gst-inspect-1.0 x264enc >/dev/null 2>&1; then
    printf 'PASS  %-20s x264enc\n' "H.264 encoder"
else
    printf 'FAIL  %-20s x264enc missing\n' "H.264 encoder"
    failures=$((failures + 1))
fi

if gst-inspect-1.0 h264parse >/dev/null 2>&1; then
    printf 'PASS  %-20s h264parse\n' "H.264 parser"
else
    printf 'FAIL  %-20s h264parse missing\n' "H.264 parser"
    failures=$((failures + 1))
fi

if gst-inspect-1.0 openh264dec >/dev/null 2>&1; then
    printf 'PASS  %-20s openh264dec\n' "H.264 decoder"
else
    printf 'FAIL  %-20s openh264dec missing\n' "H.264 decoder"
    failures=$((failures + 1))
fi

if [[ -x "${USER_HOME_DIR}/.local/opt/mono/root/usr/bin/mono-sgen" ]]; then
    printf 'PASS  %-20s user-local Mono\n' "Mission Planner runtime"
else
    printf 'WARN  %-20s not installed\n' "Mission Planner runtime"
fi

if [[ -f "${USER_HOME_DIR}/.local/opt/mission-planner/app/MissionPlanner.exe" ]]; then
    printf 'PASS  %-20s user-local ZIP install\n' "Mission Planner"
else
    printf 'WARN  %-20s not installed\n' "Mission Planner"
fi

exit "${failures}"

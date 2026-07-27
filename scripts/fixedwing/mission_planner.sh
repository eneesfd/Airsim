#!/usr/bin/env bash

set -euo pipefail

source "$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)/common.sh"
source "${FIXEDWING_SCRIPT_DIR}/gstreamer_env.sh"

mono_root="${USER_HOME_DIR}/.local/opt/mono/root"
mission_planner_root="${USER_HOME_DIR}/.local/opt/mission-planner/app"
mono_binary="${mono_root}/usr/bin/mono-sgen"
mission_planner_binary="${mission_planner_root}/MissionPlanner.exe"
mission_planner_config="${USER_HOME_DIR}/.local/share/Mission Planner/config.xml"

fixedwing_require_executable "${mono_binary}"
fixedwing_require_file "${mission_planner_binary}"
fixedwing_require_file "${mission_planner_config}"

python3 "${FIXEDWING_SCRIPT_DIR}/configure_mission_planner.py" \
    --config "${mission_planner_config}"

mission_planner_env_guard="$(
    bash "${FIXEDWING_SCRIPT_DIR}/build_mission_planner_env_guard.sh"
)"
fixedwing_require_file "${mission_planner_env_guard}"
mission_planner_skia="$(
    bash "${FIXEDWING_SCRIPT_DIR}/install_mission_planner_native.sh"
)"
fixedwing_require_file "${mission_planner_skia}"
mission_planner_native_root="$(dirname -- "${mission_planner_skia}")"

export LD_LIBRARY_PATH="${mission_planner_native_root}:${mono_root}/usr/lib:${mono_root}/usr/lib/x86_64-linux-gnu${LD_LIBRARY_PATH:+:${LD_LIBRARY_PATH}}"
export LD_PRELOAD="${mission_planner_env_guard}${LD_PRELOAD:+:${LD_PRELOAD}}"
export MONO_PATH="${mono_root}/usr/lib/mono/4.5"
export MONO_GAC_PREFIX="${mono_root}/usr"
export MONO_CFG_DIR="${mono_root}/etc"
export MONO_IOMAP="drive:case"
# Mono WinForms' XIM path can call Xlib from Mission Planner's background
# progress-dialog thread and abort on modern X11/XCB. Mission Planner does not
# need an input method for this simulation workflow.
export MONO_WINFORMS_XIM_STYLE="disabled"
export LANG="${LANG:-C.UTF-8}"
export LC_ALL="${LC_ALL:-C.UTF-8}"
export SSL_CERT_FILE="/etc/ssl/certs/ca-certificates.crt"
export PATH="${mono_root}/usr/bin:/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin"

# Mission Planner's AutoConnect initializes several GStreamer candidates and
# plugins in parallel. Mono briefly consumes more descriptors than Ubuntu's
# default soft limit while doing so, even though the steady-state count is low.
current_fd_limit="$(ulimit -Sn)"
if [[ "${current_fd_limit}" != "unlimited" ]] && (( current_fd_limit < 4096 )); then
    ulimit -Sn 4096
fi

cd "${mission_planner_root}"
exec "${mono_binary}" "${mission_planner_binary}" "$@"

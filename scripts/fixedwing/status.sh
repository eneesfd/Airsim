#!/usr/bin/env bash

set -euo pipefail

source "$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)/common.sh"

show_pid()
{
    local label="$1"
    local pid_file="$2"
    if [[ -f "${pid_file}" ]]; then
        local pid
        pid="$(<"${pid_file}")"
        if kill -0 "${pid}" 2>/dev/null || pgrep -g "${pid}" >/dev/null 2>&1; then
            printf 'RUNNING %-18s PID %s\n' "${label}" "${pid}"
            return
        fi
    fi
    printf 'STOPPED %-18s\n' "${label}"
}

show_pid "ArduPlane/JSBSim" "${FIXEDWING_RUNTIME_DIR}/sitl.pid"
show_pid "Unreal Editor" "${FIXEDWING_RUNTIME_DIR}/unreal.pid"

for entry in \
    "TCP:${MAVLINK_MASTER_TCP_PORT}:ArduPlane SERIAL0" \
    "UDP:${MISSION_PLANNER_UDP_PORT}:Mission Planner" \
    "UDP:${UNREAL_MAVLINK_UDP_PORT}:Unreal bridge" \
    "UDP:${REGRESSION_MAVLINK_UDP_PORT}:Regression" \
    "UDP:${VIDEO_RTP_UDP_PORT}:Video RTP"
do
    IFS=: read -r protocol port label <<<"${entry}"
    protocol_flag="${protocol,,}"
    protocol_flag="${protocol_flag:0:1}"
    if fixedwing_port_in_use "${protocol_flag}" "${port}"; then
        printf 'BOUND   %-18s %s/%s\n' "${label}" "${protocol}" "${port}"
    else
        printf 'FREE    %-18s %s/%s\n' "${label}" "${protocol}" "${port}"
    fi
done

run_dir="$(fixedwing_current_run_dir)"
if [[ -n "${run_dir}" ]]; then
    printf 'Current run: %s\n' "${run_dir}"
fi

#!/usr/bin/env bash

set -euo pipefail

FIXEDWING_SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
AIRSIM_ROOT="$(cd -- "${FIXEDWING_SCRIPT_DIR}/../.." && pwd)"
PROJECTS_ROOT="$(dirname -- "${AIRSIM_ROOT}")"
USER_HOME_DIR="$(getent passwd "$(id -u)" | cut -d: -f6)"

ARDUPILOT_ROOT="${ARDUPILOT_ROOT:-${PROJECTS_ROOT}/ardupilot}"
JSBSIM_ROOT="${JSBSIM_ROOT:-${PROJECTS_ROOT}/jsbsim}"
UNREAL_ENGINE_ROOT="${UNREAL_ENGINE_ROOT:-$(dirname -- "${PROJECTS_ROOT}")/UnrealEngine/UE_5.5}"
ARDUPILOT_VENV="${ARDUPILOT_VENV:-${USER_HOME_DIR}/venv-ardupilot}"

FIXEDWING_CONFIG_DIR="${AIRSIM_ROOT}/config/fixedwing"
FIXEDWING_MISSION_DIR="${AIRSIM_ROOT}/missions"
FIXEDWING_ARTIFACT_ROOT="${FIXEDWING_ARTIFACT_ROOT:-${AIRSIM_ROOT}/artifacts/runs}"
FIXEDWING_RUNTIME_DIR="${XDG_RUNTIME_DIR:-/tmp}/airsim-fixedwing-$(id -u)"

readonly SITL_INSTANCE="4"
# These values form one validated topology. Keep them derived from the SITL
# instance or fixed here rather than accepting partial per-port overrides that
# could make preflight checks disagree with sim_vehicle, AirSim, or Mission
# Planner's generated configuration.
readonly MAVLINK_MASTER_TCP_PORT="$((5760 + (10 * SITL_INSTANCE)))"
readonly JSBSIM_FDM_UDP_PORT="$((5504 + (10 * SITL_INSTANCE)))"
readonly JSBSIM_CONTROL_TCP_PORT="$((5505 + (10 * SITL_INSTANCE)))"
readonly JSBSIM_RASCAL_FIXED_TCP_PORT="5505"
readonly MISSION_PLANNER_UDP_PORT="14550"
readonly UNREAL_MAVLINK_UDP_PORT="14551"
readonly REGRESSION_MAVLINK_UDP_PORT="14552"
readonly VIDEO_RTP_UDP_PORT="5600"
readonly AIRSIM_RPC_PORT="41452"

mkdir -p "${FIXEDWING_RUNTIME_DIR}" "${FIXEDWING_ARTIFACT_ROOT}"

fixedwing_timestamp()
{
    date -u +"%Y%m%dT%H%M%SZ"
}

fixedwing_require_file()
{
    if [[ ! -f "$1" ]]; then
        echo "Required file is missing: $1" >&2
        return 1
    fi
}

fixedwing_require_executable()
{
    if [[ ! -x "$1" ]]; then
        echo "Required executable is missing: $1" >&2
        return 1
    fi
}

fixedwing_port_in_use()
{
    local protocol="$1"
    local port="$2"
    ss -H "-l${protocol}n" "sport = :${port}" 2>/dev/null | grep -q .
}

fixedwing_assert_port_free()
{
    local protocol="$1"
    local port="$2"
    local purpose="$3"
    if fixedwing_port_in_use "${protocol}" "${port}"; then
        echo "${purpose} port is already in use (${protocol^^}/${port})." >&2
        ss -H "-l${protocol}np" "sport = :${port}" >&2 || true
        return 1
    fi
}

fixedwing_assert_no_managed_process()
{
    local pid_file="$1"
    local label="$2"
    local expected_pattern="$3"
    if [[ ! -f "${pid_file}" ]]; then
        return
    fi

    local pid
    pid="$(<"${pid_file}")"
    if [[ ! "${pid}" =~ ^[1-9][0-9]*$ ]]; then
        echo "${label} PID file is invalid; refusing to overwrite ${pid_file}." >&2
        return 1
    fi

    if kill -0 "${pid}" 2>/dev/null; then
        local command_line
        command_line="$(tr '\0' ' ' <"/proc/${pid}/cmdline")"
        if [[ "${command_line}" == *"${expected_pattern}"* ]]; then
            echo "${label} is already managed as PID ${pid}; stop it before starting another instance." >&2
        else
            echo "${label} PID file points to live, unexpected PID ${pid}; refusing to overwrite it." >&2
        fi
        return 1
    fi

    if pgrep -g "${pid}" >/dev/null 2>&1; then
        echo "${label} session ${pid} still has child processes; run stop.sh before restarting." >&2
        return 1
    fi

    rm -f -- "${pid_file}"
}

fixedwing_current_run_dir()
{
    if [[ -L "${FIXEDWING_RUNTIME_DIR}/current-run" ]]; then
        readlink -f "${FIXEDWING_RUNTIME_DIR}/current-run"
    fi
}

fixedwing_create_run_dir()
{
    local run_id="${FIXEDWING_RUN_ID:-$(fixedwing_timestamp)}"
    local run_dir="${FIXEDWING_ARTIFACT_ROOT}/${run_id}"
    mkdir -p \
        "${run_dir}/sitl" \
        "${run_dir}/screenshots"
    ln -sfn "${run_dir}" "${FIXEDWING_RUNTIME_DIR}/current-run"
    printf '%s\n' "${run_dir}"
}

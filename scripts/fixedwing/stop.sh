#!/usr/bin/env bash

set -euo pipefail

source "$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)/common.sh"

stop_target="${1:-all}"
if [[ "$#" -gt 1 ]]; then
    echo "Usage: $0 [all|sitl|unreal]" >&2
    exit 2
fi
case "${stop_target}" in
    all|sitl|unreal)
        ;;
    *)
        echo "Unknown stop target '${stop_target}'. Expected all, sitl, or unreal." >&2
        exit 2
        ;;
esac

fixedwing_process_group_alive()
{
    pgrep -g "$1" >/dev/null 2>&1
}

stop_managed_process()
{
    local label="$1"
    local pid_file="$2"
    local expected_pattern="$3"

    if [[ ! -f "${pid_file}" ]]; then
        printf '%s is not managed by this run.\n' "${label}"
        return
    fi

    local pid
    pid="$(<"${pid_file}")"

    local process_group
    local session_id
    local leader_alive=false
    if kill -0 "${pid}" 2>/dev/null; then
        leader_alive=true
        local command_line
        command_line="$(tr '\0' ' ' <"/proc/${pid}/cmdline")"
        if [[ "${command_line}" != *"${expected_pattern}"* ]]; then
            echo "Refusing to stop PID ${pid}; it does not match ${expected_pattern}." >&2
            return 1
        fi

        process_group="$(ps -o pgid= -p "${pid}" | tr -d ' ')"
        session_id="$(ps -o sid= -p "${pid}" | tr -d ' ')"
        if [[ "${process_group}" != "${pid}" || "${session_id}" != "${pid}" ]]; then
            echo "Refusing to stop PID ${pid}; it is not the managed session leader." >&2
            return 1
        fi
    else
        process_group="${pid}"
        session_id="${pid}"
        if ! fixedwing_process_group_alive "${process_group}"; then
            rm -f "${pid_file}"
            printf '%s was already stopped.\n' "${label}"
            return
        fi

        # A session leader can exit before one of its children. A surviving
        # group is still safe to stop only when every member retains the
        # managed PGID and SID recorded by the launcher.
        local member
        while read -r member; do
            local member_group
            local member_session
            member_group="$(ps -o pgid= -p "${member}" | tr -d ' ')"
            member_session="$(ps -o sid= -p "${member}" | tr -d ' ')"
            if [[ "${member_group}" != "${process_group}" ||
                  "${member_session}" != "${session_id}" ]]; then
                echo "Refusing to stop orphan group ${process_group}; member ${member} has unexpected ownership." >&2
                return 1
            fi
        done < <(pgrep -g "${process_group}")
    fi

    if [[ "${leader_alive}" == true ]]; then
        # Let the managed parent perform its own teardown first. In particular,
        # Unreal closes the encoder stdin so GStreamer receives EOS and can
        # finalize splitmuxsink output before any group-wide escalation.
        kill -INT "${pid}" 2>/dev/null || true
    else
        # With no parent left there is no application-level teardown path.
        kill -TERM -- "-${process_group}" 2>/dev/null || true
    fi
    for _ in $(seq 1 10); do
        if ! fixedwing_process_group_alive "${process_group}"; then
            rm -f "${pid_file}"
            if [[ "${leader_alive}" == true ]]; then
                printf '%s stopped cleanly.\n' "${label}"
            else
                printf '%s orphan session stopped with SIGTERM.\n' "${label}"
            fi
            return
        fi
        sleep 1
    done

    kill -TERM -- "-${process_group}" 2>/dev/null || true
    for _ in $(seq 1 10); do
        if ! fixedwing_process_group_alive "${process_group}"; then
            rm -f "${pid_file}"
            printf '%s required SIGTERM after the graceful timeout.\n' "${label}"
            return
        fi
        sleep 1
    done

    kill -KILL -- "-${process_group}" 2>/dev/null || true
    for _ in $(seq 1 5); do
        if ! fixedwing_process_group_alive "${process_group}"; then
            rm -f "${pid_file}"
            printf '%s required SIGKILL after the termination timeout.\n' "${label}"
            return
        fi
        sleep 1
    done

    echo "${label} process group ${process_group} is still present; retaining ${pid_file}." >&2
    return 1
}

if [[ "${stop_target}" == "all" || "${stop_target}" == "unreal" ]]; then
    stop_managed_process "Unreal Editor" "${FIXEDWING_RUNTIME_DIR}/unreal.pid" "UnrealEditor"
fi
if [[ "${stop_target}" == "all" || "${stop_target}" == "sitl" ]]; then
    stop_managed_process "ArduPlane/JSBSim" "${FIXEDWING_RUNTIME_DIR}/sitl.pid" "sim_vehicle.py"
fi

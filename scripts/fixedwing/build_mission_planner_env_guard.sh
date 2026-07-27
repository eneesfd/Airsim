#!/usr/bin/env bash

set -euo pipefail

source "$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)/common.sh"

guard_source="${FIXEDWING_SCRIPT_DIR}/native/mission_planner_env_guard.c"
guard_root="${USER_HOME_DIR}/.local/lib/airsim-fixedwing"
guard_library="${guard_root}/libmission_planner_env_guard.so"

fixedwing_require_file "${guard_source}"
command -v gcc >/dev/null

if [[ ! -f "${guard_library}" || "${guard_source}" -nt "${guard_library}" ]]; then
    mkdir -p "${guard_root}"
    temporary_library="${guard_library}.tmp.$$"
    trap 'rm -f -- "${temporary_library}"' EXIT
    gcc \
        -std=gnu11 \
        -O2 \
        -fPIC \
        -shared \
        -Wall \
        -Wextra \
        -Werror \
        "${guard_source}" \
        -pthread \
        -ldl \
        -o "${temporary_library}"
    mv -f -- "${temporary_library}" "${guard_library}"
    trap - EXIT
fi

printf '%s\n' "${guard_library}"

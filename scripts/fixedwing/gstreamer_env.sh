#!/usr/bin/env bash

set -euo pipefail

USER_HOME_DIR="$(getent passwd "$(id -u)" | cut -d: -f6)"
FIXEDWING_GSTREAMER_ROOT="${FIXEDWING_GSTREAMER_ROOT:-${USER_HOME_DIR}/.local/opt/gstreamer-codecs/root}"
FIXEDWING_GSTREAMER_LIB="${FIXEDWING_GSTREAMER_ROOT}/usr/lib/x86_64-linux-gnu"

if [[ -d "${FIXEDWING_GSTREAMER_LIB}/gstreamer-1.0" ]]; then
    export GST_PLUGIN_PATH="${FIXEDWING_GSTREAMER_LIB}/gstreamer-1.0${GST_PLUGIN_PATH:+:${GST_PLUGIN_PATH}}"
    export LD_LIBRARY_PATH="${FIXEDWING_GSTREAMER_LIB}${LD_LIBRARY_PATH:+:${LD_LIBRARY_PATH}}"
    export GST_REGISTRY="${FIXEDWING_GSTREAMER_ROOT}/../registry.bin"
fi

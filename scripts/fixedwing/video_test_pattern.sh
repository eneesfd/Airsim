#!/usr/bin/env bash

set -euo pipefail

source "$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)/common.sh"
source "${FIXEDWING_SCRIPT_DIR}/gstreamer_env.sh"

run_dir="$(fixedwing_current_run_dir)"
if [[ -z "${run_dir}" ]]; then
    run_dir="$(fixedwing_create_run_dir)"
fi

exec gst-launch-1.0 -e \
    videotestsrc is-live=true pattern=ball \
    ! video/x-raw,width=1280,height=720,framerate=30/1 \
    ! videoconvert \
    ! video/x-raw,format=I420,width=1280,height=720,framerate=30/1 \
    ! queue max-size-buffers=2 leaky=downstream \
    ! x264enc tune=zerolatency speed-preset=ultrafast key-int-max=30 bitrate=4000 byte-stream=true \
    ! tee name=encoded \
    encoded. ! queue max-size-buffers=2 leaky=downstream \
    ! rtph264pay pt=96 config-interval=1 \
    ! udpsink host=127.0.0.1 port="${VIDEO_RTP_UDP_PORT}" sync=false async=false \
    encoded. ! queue max-size-buffers=2 leaky=downstream \
    ! h264parse \
    ! mp4mux \
    ! filesink location="${run_dir}/camera-test-pattern.mp4"

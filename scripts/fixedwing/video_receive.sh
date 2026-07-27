#!/usr/bin/env bash

set -euo pipefail

source "$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)/common.sh"
source "${FIXEDWING_SCRIPT_DIR}/gstreamer_env.sh"

exec gst-launch-1.0 \
    udpsrc port="${VIDEO_RTP_UDP_PORT}" buffer-size=2097152 \
        caps="application/x-rtp,media=video,encoding-name=H264,payload=96,clock-rate=90000" \
    ! rtpjitterbuffer latency=50 drop-on-latency=true \
    ! rtph264depay \
    ! h264parse \
    ! openh264dec \
    ! queue max-size-buffers=2 max-size-bytes=0 max-size-time=0 leaky=downstream \
    ! videoconvert \
    ! autovideosink sync=false

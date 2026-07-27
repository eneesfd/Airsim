#!/usr/bin/env bash

set -euo pipefail

source "$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)/common.sh"

skiasharp_version="2.88.8"
package_name="skiasharp.nativeassets.linux.nodependencies.${skiasharp_version}.nupkg"
package_url="https://api.nuget.org/v3-flatcontainer/skiasharp.nativeassets.linux.nodependencies/${skiasharp_version}/${package_name}"
package_sha256="d40d348340f50615d4ea5d620c795a0b7d22589a621a1f59e4946916d7e88546"
library_sha256="e987fdb330401c9e44e62a2a3000abb509481bfdbc2385d0466deecd90be1ec6"
packaged_musl_sha256="cbbe16e16fcd0467996b478902f57fcb813f12f0278997353aa057cbad828e28"
packaged_mcs_sha256="4f356adef591963d3b354810095def60f0c75e9a825e3f3e180189be6dd63fba"

cache_root="${USER_HOME_DIR}/.cache/airsim-fixedwing/dependencies"
package_path="${cache_root}/${package_name}"
extraction_root="${cache_root}/skiasharp-${skiasharp_version}"
source_library="${extraction_root}/runtimes/linux-x64/native/libSkiaSharp.so"
native_root="${USER_HOME_DIR}/.local/opt/mission-planner-native/lib"
installed_library="${native_root}/libSkiaSharp.so"
mission_planner_root="${USER_HOME_DIR}/.local/opt/mission-planner/app"
packaged_library="${mission_planner_root}/x64/libSkiaSharp.so"
packaged_library_backup="${packaged_library}.pre-fixedwing-musl"
video_bridge_source="${FIXEDWING_SCRIPT_DIR}/mission_planner_plugins/fixedwing-video-bridge.cs"
video_bridge_build_root="${cache_root}/mission-planner-plugins"
video_bridge_target="${mission_planner_root}/plugins/fixedwing-video-bridge.dll"
legacy_video_bridge_target="${mission_planner_root}/plugins/fixedwing-video-bridge.cs"
mono_compiler="${USER_HOME_DIR}/.local/opt/mono/root/usr/bin/mcs"
mono_root="${USER_HOME_DIR}/.local/opt/mono/root"
netstandard_facade="${mono_root}/usr/lib/mono/4.5/Facades/netstandard.dll"
mcs_wrapper_source="${FIXEDWING_SCRIPT_DIR}/native/mcs-user-local-wrapper.sh"
mcs_wrapper_backup="${mono_compiler}.pre-fixedwing-path"

command -v curl >/dev/null
command -v sha256sum >/dev/null
command -v unzip >/dev/null
fixedwing_require_executable "${mono_compiler}"
fixedwing_require_file "${netstandard_facade}"
fixedwing_require_file "${mcs_wrapper_source}"

file_sha256()
{
    sha256sum "$1" | awk '{print $1}'
}

mkdir -p "${cache_root}" "${native_root}"
if [[ ! -f "${package_path}" ]] \
    || [[ "$(file_sha256 "${package_path}")" != "${package_sha256}" ]]; then
    download_path="${package_path}.download.$$"
    curl --fail --location --retry 3 --output "${download_path}" "${package_url}"
    if [[ "$(file_sha256 "${download_path}")" != "${package_sha256}" ]]; then
        echo "Downloaded SkiaSharp package failed SHA-256 validation." >&2
        exit 1
    fi
    mv -f -- "${download_path}" "${package_path}"
fi

if [[ ! -f "${source_library}" ]] \
    || [[ "$(file_sha256 "${source_library}")" != "${library_sha256}" ]]; then
    mkdir -p "${extraction_root}"
    unzip -q -o "${package_path}" \
        "runtimes/linux-x64/native/libSkiaSharp.so" \
        -d "${extraction_root}"
fi

if [[ "$(file_sha256 "${source_library}")" != "${library_sha256}" ]]; then
    echo "Extracted libSkiaSharp failed SHA-256 validation." >&2
    exit 1
fi

if [[ ! -f "${installed_library}" ]] \
    || [[ "$(file_sha256 "${installed_library}")" != "${library_sha256}" ]]; then
    install -m 0755 "${source_library}" "${installed_library}"
fi

# Mission Planner 1.3.83 ships the linux-musl-x64 SkiaSharp asset in its x64
# folder. Its loader selects this absolute path before consulting
# LD_LIBRARY_PATH, so keep a one-time backup and replace only that known hash
# with the matching glibc linux-x64 asset.
fixedwing_require_file "${packaged_library}"
packaged_sha256="$(file_sha256 "${packaged_library}")"
if [[ "${packaged_sha256}" == "${packaged_musl_sha256}" ]]; then
    if [[ ! -f "${packaged_library_backup}" ]]; then
        install -m 0755 "${packaged_library}" "${packaged_library_backup}"
    fi
    install -m 0755 "${installed_library}" "${packaged_library}"
elif [[ "${packaged_sha256}" != "${library_sha256}" ]]; then
    echo "Mission Planner's libSkiaSharp has an unknown hash; refusing to replace it." >&2
    exit 1
fi

# Keep Mono's user-local compiler usable when Mission Planner's managed PATH
# contains semicolon-delimited GStreamer entries. Replace only the known
# Ubuntu 24.04 package wrapper, retain a one-time backup, and refuse unknown
# local modifications.
mcs_wrapper_sha256="$(file_sha256 "${mcs_wrapper_source}")"
installed_mcs_sha256="$(file_sha256 "${mono_compiler}")"
if [[ "${installed_mcs_sha256}" == "${packaged_mcs_sha256}" ]]; then
    if [[ ! -f "${mcs_wrapper_backup}" ]]; then
        install -m 0755 "${mono_compiler}" "${mcs_wrapper_backup}"
    fi
    install -m 0755 "${mcs_wrapper_source}" "${mono_compiler}"
elif [[ "${installed_mcs_sha256}" != "${mcs_wrapper_sha256}" ]]; then
    echo "Mono's mcs wrapper has an unknown hash; refusing to replace it." >&2
    exit 1
fi

fixedwing_require_file "${video_bridge_source}"
mkdir -p "${video_bridge_build_root}" "${mission_planner_root}/plugins"
video_bridge_build="${video_bridge_build_root}/fixedwing-video-bridge.dll"
LD_LIBRARY_PATH="${mono_root}/usr/lib:${mono_root}/usr/lib/x86_64-linux-gnu${LD_LIBRARY_PATH:+:${LD_LIBRARY_PATH}}" \
MONO_PATH="${mono_root}/usr/lib/mono/4.5" \
MONO_GAC_PREFIX="${mono_root}/usr" \
MONO_CFG_DIR="${mono_root}/etc" \
"${mono_compiler}" \
    -target:library \
    -nowarn:1701 \
    -out:"${video_bridge_build}" \
    -r:MPDrawing="${mission_planner_root}/MissionPlanner.Drawing.dll" \
    -r:System.Drawing \
    -r:System.Windows.Forms \
    -r:"${mission_planner_root}/SkiaSharp.dll" \
    -r:"${mission_planner_root}/OpenTK.GLControl.dll" \
    -r:"${netstandard_facade}" \
    -r:"${mission_planner_root}/MissionPlanner.exe" \
    -r:"${mission_planner_root}/Interfaces.dll" \
    -r:"${mission_planner_root}/MissionPlanner.Utilities.dll" \
    -r:"${mission_planner_root}/MissionPlanner.Controls.dll" \
    "${video_bridge_source}" \
    1>&2
install -m 0644 "${video_bridge_build}" "${video_bridge_target}"

# Older revisions installed the source directly. Mission Planner's dynamic
# source compiler deliberately excludes MissionPlanner.Drawing.dll, while the
# GStreamer event exposes that assembly's Bitmap type. Keep only the explicitly
# compiled plugin so the stale source cannot emit a startup compile error.
rm -f -- "${legacy_video_bridge_target}"

printf '%s\n' "${installed_library}"

#!/bin/sh

# Mono's packaged wrapper calls the external dirname utility. Mission
# Planner's Linux GStreamer discovery writes a Windows-style PATH into Mono's
# managed environment, so XmlSerializer child compiles cannot find dirname.
# Resolve the user-local Mono prefix with shell parameter expansion only.
script_dir=${0%/*}
case "${script_dir}" in
    /*) ;;
    *) script_dir="${PWD}/${script_dir}" ;;
esac
mono_root=${script_dir%/bin}

exec "${mono_root}/bin/mono" ${MONO_OPTIONS:-} \
    "${mono_root}/lib/mono/4.5/mcs.exe" "$@"

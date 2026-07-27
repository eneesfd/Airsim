#!/usr/bin/env python3
"""Configure Mission Planner AutoConnect for the fixed-wing simulation."""

from __future__ import annotations

import argparse
import json
import os
import re
import shutil
import tempfile
from pathlib import Path
from typing import Any


AUTOCONNECT_PATTERN = re.compile(
    r"(?P<open><AutoConnect>)(?P<body>.*?)(?P<close></AutoConnect>)",
    re.DOTALL,
)

MISSION_PLANNER_VIDEO_PIPELINE = (
    "udpsrc port=5600 buffer-size=2097152 "
    'caps="application/x-rtp,media=(string)video,'
    "encoding-name=(string)H264,payload=(int)96,"
    'clock-rate=(int)90000" '
    "! rtpjitterbuffer latency=50 drop-on-latency=true "
    "! rtph264depay "
    "! h264parse "
    "! openh264dec "
    "! queue max-size-buffers=2 max-size-bytes=0 "
    "max-size-time=0 leaky=downstream "
    "! videoconvert "
    "! video/x-raw,format=BGRA "
    "! appsink name=outsink sync=false drop=true max-buffers=1"
)


def _matching_entry(
    entries: list[dict[str, Any]],
    *,
    port: int,
    data_format: str,
) -> dict[str, Any]:
    matches = [
        entry
        for entry in entries
        if entry.get("Port") == port and entry.get("Format") == data_format
    ]
    if len(matches) != 1:
        raise ValueError(
            f"Expected exactly one {data_format} AutoConnect entry on port "
            f"{port}, found {len(matches)}"
        )
    return matches[0]


def configured_text(source: str) -> str:
    """Return config.xml text with deterministic fixed-wing endpoints."""
    match = AUTOCONNECT_PATTERN.search(source)
    if match is None:
        raise ValueError("Mission Planner config has no AutoConnect element")

    entries = json.loads(match.group("body"))
    if not isinstance(entries, list):
        raise ValueError("Mission Planner AutoConnect value is not a JSON array")

    mavlink_primary = _matching_entry(
        entries,
        port=14550,
        data_format="MAVLink",
    )
    mavlink_primary.update(
        Enabled=True,
        Protocol="Udp",
        Direction="Inbound",
        ConfigString="",
    )

    # UDP/14551 belongs exclusively to the Unreal bridge.
    mavlink_unreal = _matching_entry(
        entries,
        port=14551,
        data_format="MAVLink",
    )
    mavlink_unreal["Enabled"] = False

    for unused_video_port in (5000, 5100, 5601):
        _matching_entry(
            entries,
            port=unused_video_port,
            data_format="Video",
        )["Enabled"] = False

    video = _matching_entry(entries, port=5600, data_format="Video")
    video.update(
        Enabled=True,
        Protocol="Udp",
        Direction="Inbound",
        ConfigString=MISSION_PLANNER_VIDEO_PIPELINE,
    )

    replacement = (
        match.group("open")
        + json.dumps(entries, indent=2)
        + match.group("close")
    )
    return source[: match.start()] + replacement + source[match.end() :]


def configure_file(config_path: Path, *, backup: bool = True) -> bool:
    """Update config_path atomically. Return True when content changed."""
    source = config_path.read_text(encoding="utf-8-sig")
    configured = configured_text(source)
    if configured == source:
        return False

    if backup:
        backup_path = config_path.with_name(config_path.name + ".pre-fixedwing")
        if not backup_path.exists():
            shutil.copy2(config_path, backup_path)

    descriptor, temporary_name = tempfile.mkstemp(
        prefix=config_path.name + ".",
        suffix=".tmp",
        dir=config_path.parent,
    )
    temporary_path = Path(temporary_name)
    try:
        with os.fdopen(descriptor, "w", encoding="utf-8") as stream:
            stream.write(configured)
        temporary_path.chmod(config_path.stat().st_mode)
        os.replace(temporary_path, config_path)
    finally:
        temporary_path.unlink(missing_ok=True)
    return True


def parse_args() -> argparse.Namespace:
    default_config = (
        Path.home() / ".local" / "share" / "Mission Planner" / "config.xml"
    )
    parser = argparse.ArgumentParser(
        description=(
            "Reserve UDP/14551 for Unreal and install Mission Planner's "
            "Ubuntu-compatible H.264 pipeline."
        )
    )
    parser.add_argument("--config", type=Path, default=default_config)
    parser.add_argument(
        "--check",
        action="store_true",
        help="Validate that no update is needed without writing.",
    )
    return parser.parse_args()


def main() -> int:
    args = parse_args()
    if not args.config.is_file():
        raise SystemExit(f"Mission Planner config is missing: {args.config}")

    source = args.config.read_text(encoding="utf-8-sig")
    changed = configured_text(source) != source
    if args.check:
        if changed:
            print(f"Mission Planner config needs an update: {args.config}")
            return 1
        print(f"Mission Planner config is ready: {args.config}")
        return 0

    was_changed = configure_file(args.config)
    state = "updated" if was_changed else "already configured"
    print(f"Mission Planner config {state}: {args.config}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

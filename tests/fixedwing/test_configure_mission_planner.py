import importlib.util
import json
import re
import tempfile
import unittest
from pathlib import Path


REPOSITORY_ROOT = Path(__file__).resolve().parents[2]
MODULE_PATH = (
    REPOSITORY_ROOT
    / "scripts"
    / "fixedwing"
    / "configure_mission_planner.py"
)
SPEC = importlib.util.spec_from_file_location(
    "configure_mission_planner",
    MODULE_PATH,
)
MODULE = importlib.util.module_from_spec(SPEC)
assert SPEC.loader is not None
SPEC.loader.exec_module(MODULE)


def sample_config() -> str:
    entries = [
        {
            "Label": "Mavlink default port",
            "Enabled": False,
            "Port": 14550,
            "Protocol": "Udp",
            "Format": "MAVLink",
            "Direction": "Inbound",
            "ConfigString": "",
        },
        {
            "Label": "Mavlink alt port",
            "Enabled": True,
            "Port": 14551,
            "Protocol": "Udp",
            "Format": "MAVLink",
            "Direction": "Inbound",
            "ConfigString": "",
        },
    ]
    for port in (5000, 5100, 5600, 5601):
        entries.append(
            {
                "Label": f"Video udp {port}",
                "Enabled": True,
                "Port": port,
                "Protocol": "Udp",
                "Format": "Video",
                "Direction": "Inbound",
                "ConfigString": "stock",
            }
        )
    return (
        '<?xml version="1.0" encoding="utf-8"?>\n'
        "<Config>\n"
        f"  <AutoConnect>{json.dumps(entries, indent=2)}</AutoConnect>\n"
        "  <Unrelated>preserved</Unrelated>\n"
        "</Config>\n"
    )


def entries_from(config: str) -> list[dict]:
    body = re.search(
        r"<AutoConnect>(.*?)</AutoConnect>",
        config,
        re.DOTALL,
    )
    assert body is not None
    return json.loads(body.group(1))


class ConfigureMissionPlannerTests(unittest.TestCase):
    def test_configures_exclusive_ports_and_explicit_decoder(self) -> None:
        configured = MODULE.configured_text(sample_config())
        entries = entries_from(configured)
        by_port = {entry["Port"]: entry for entry in entries}

        self.assertTrue(by_port[14550]["Enabled"])
        self.assertFalse(by_port[14551]["Enabled"])
        self.assertFalse(by_port[5000]["Enabled"])
        self.assertFalse(by_port[5100]["Enabled"])
        self.assertTrue(by_port[5600]["Enabled"])
        self.assertFalse(by_port[5601]["Enabled"])
        self.assertIn("rtph264depay ! h264parse ! openh264dec", by_port[5600]["ConfigString"])
        self.assertIn("rtpjitterbuffer", by_port[5600]["ConfigString"])
        self.assertIn("<Unrelated>preserved</Unrelated>", configured)

    def test_configuration_is_idempotent(self) -> None:
        configured = MODULE.configured_text(sample_config())
        self.assertEqual(configured, MODULE.configured_text(configured))

    def test_atomic_write_creates_one_backup(self) -> None:
        with tempfile.TemporaryDirectory() as temporary_directory:
            config_path = Path(temporary_directory) / "config.xml"
            config_path.write_text(sample_config(), encoding="utf-8")

            self.assertTrue(MODULE.configure_file(config_path))
            backup = config_path.with_name("config.xml.pre-fixedwing")
            self.assertTrue(backup.is_file())
            self.assertFalse(MODULE.configure_file(config_path))
            self.assertEqual(
                sample_config(),
                backup.read_text(encoding="utf-8"),
            )


if __name__ == "__main__":
    unittest.main()

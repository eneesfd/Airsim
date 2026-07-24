# AirSim UE 5.8 with ArduPilot in WSL

This fork contains a Microsoft AirSim source port that compiles as an Unreal
Engine 5.8 project plugin on Windows. The validated development topology is
hybrid:

- Unreal Engine 5.8 and the AirSim plugin run on Windows.
- ArduPilot SITL and MAVProxy run in Ubuntu under WSL 2.
- AirSim and SITL exchange sensor and actuator data over UDP.

This does not mean that the complete UE 5.8 editor workflow has been validated
inside WSL. WSL is the supported location for ArduPilot in this setup. A native
Linux Unreal Engine build is a separate target and still needs its own build and
runtime validation.

## Clone and initialize

```bash
git clone git@github.com:eneesfd/Airsim.git
cd Airsim
git submodule update --init --recursive
```

The repository preserves Microsoft AirSim history. The UE 5.8 port is kept in
separate commits on top of the Microsoft `main` branch.

## Network configuration

Get the WSL address and the Windows host address as seen from WSL:

```bash
hostname -I
ip route show default
```

For the currently validated machine these values were:

- WSL address: `192.168.15.154`
- Windows host/default gateway: `192.168.0.1`

WSL addresses can change after `wsl --shutdown` or a reboot. Recheck them before
starting a simulation.

Create `%USERPROFILE%\Documents\AirSim\settings.json` on Windows:

```json
{
  "SettingsVersion": 1.2,
  "SimMode": "Multirotor",
  "ClockType": "SteppableClock",
  "ApiServerPort": 41451,
  "Vehicles": {
    "Copter": {
      "VehicleType": "ArduCopter",
      "UseSerial": false,
      "LocalHostIp": "192.168.0.1",
      "UdpIp": "192.168.15.154",
      "UdpPort": 9003,
      "ControlPort": 9002
    }
  }
}
```

Replace both addresses with the current values from the target machine.

## ArduPilot SITL

The validated ArduPilot checkout is separate from this repository:

```bash
cd ~/ardupilot-airsim-clean
source ~/venv-ardupilot/bin/activate

Tools/autotest/sim_vehicle.py \
  -v ArduCopter \
  -f airsim-copter \
  --sim-address=192.168.0.1 \
  -A "--sim-port-in=9003 --sim-port-out=9002" \
  --console \
  --no-rebuild
```

Use the current Windows host/default gateway for `--sim-address`.

The tested compatibility parameters are:

```text
SCHED_LOOP_RATE = 150
GPS1_DELAY_MS   = 200
ARMING_SKIPCHK  = 0
```

`ARMING_SKIPCHK=0` keeps all pre-arm safety checks enabled.

## Startup and shutdown order

1. Open the Unreal project, but do not press Play yet.
2. Start ArduPilot SITL and MAVProxy in Ubuntu.
3. Press Play in Unreal.
4. Wait for GPS and EKF health before arming.
5. Disarm before ending the test.
6. Stop Play in Unreal, then stop SITL with `Ctrl+C`.

The original ArduCopter AirSim connector waits for actuator UDP packets. Starting
Play without SITL can therefore make the editor appear frozen.

## Known limitations

- The UE 5.8 source port and project plugin were built successfully on Windows.
- Native Ubuntu + Unreal Engine 5.8 has not yet been validated for this fork.
- Microsoft AirSim's original Linux scripts predate UE 5.8 and may require more
  work for a native Linux build.
- Large, monolithic Landscape maps can consume substantial memory and may stall
  Play-In-Editor. Validate AirSim first in a small World Partition level.
- If MAVProxy repeatedly reports that time moved backwards, stop SITL, run
  `wsl --shutdown` from PowerShell, recheck the WSL address, and restart cleanly.

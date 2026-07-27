# Fixed-Wing Scenario A Regression Report

- Status: **PASS**
- Run count: 3
- Required minimum: 3

## Runs

| Run ID | Mission SHA-256 | Parameter overlay SHA-256 |
| --- | --- | --- |
| 20260727T085715Z | `3ebd5765f63ef419642c90099a393672902b7a068abfa30a5c6fc94b151406f3` | `db5cface3be8c0e8dd002b4b0d70ada81427fe81e39d5ed897cca694c711094f` |
| 20260727T090732Z | `3ebd5765f63ef419642c90099a393672902b7a068abfa30a5c6fc94b151406f3` | `db5cface3be8c0e8dd002b4b0d70ada81427fe81e39d5ed897cca694c711094f` |
| 20260727T091729Z | `3ebd5765f63ef419642c90099a393672902b7a068abfa30a5c6fc94b151406f3` | `db5cface3be8c0e8dd002b4b0d70ada81427fe81e39d5ed897cca694c711094f` |

## Metric variance

| Metric | Minimum | Maximum | Mean | Population stddev | Range |
| --- | ---: | ---: | ---: | ---: | ---: |
| `mission_duration_wall_s` | 483.973 | 484.956 | 484.623 | 0.460 | 0.983 |
| `observation_duration_s` | 60.000 | 60.000 | 60.000 | 0.000 | 0.000 |
| `maximum_relative_altitude_m` | 100.598 | 100.626 | 100.612 | 0.011 | 0.028 |
| `maximum_airspeed_mps` | 24.124 | 24.139 | 24.134 | 0.007 | 0.015 |
| `minimum_normal_airspeed_mps` | 19.276 | 19.394 | 19.319 | 0.053 | 0.118 |
| `maximum_bank_deg` | 34.926 | 34.986 | 34.954 | 0.025 | 0.060 |
| `touchdown_vertical_speed_down_mps` | -0.070 | 0.370 | 0.213 | 0.201 | 0.440 |
| `touchdown_along_runway_m` | 133.392 | 143.455 | 139.013 | 4.192 | 10.063 |
| `touchdown_cross_track_m` | 0.100 | 0.127 | 0.109 | 0.013 | 0.027 |
| `final_groundspeed_mps` | 0.015 | 0.034 | 0.028 | 0.009 | 0.019 |
| `final_along_runway_m` | 191.140 | 200.925 | 195.600 | 4.042 | 9.786 |
| `final_cross_track_m` | 14.169 | 16.595 | 15.444 | 0.995 | 2.427 |

## Input and version consistency

- mission.waypoints: **PASS**
- parameters-overlay.parm: **PASS**
- airsim commit: **PASS** — `583fcbcad2cfd658aa3473c0c065c629375f1d9d`
- ardupilot commit: **PASS** — `1511f27194f1dcc3728270883047bdf022b3fd53`
- jsbsim commit: **PASS** — `3b25f25e49b42d0489c04ac805674fc1450ca579`

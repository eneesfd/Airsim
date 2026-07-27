# UE5.5 + ArduPlane + JSBSim Sabit Kanatlı İHA Simülasyonu Teknik Planı

## Uygulama durum notu — 27 Temmuz 2026

Bu dosyanın uygulama durum tablosundan sonraki ayrıntılı tasarım bölümleri,
uygulama başlamadan önceki planı ve sonradan eklenen durum notlarını birlikte
taşır. Bir port, komut veya kabul sonucu için normatif/güncel kaynak bu
dosyadaki eski plan örnekleri değil; güncel doğrulama sonucu
[`FIXED_WING_VALIDATION.md`](FIXED_WING_VALIDATION.md), çalıştırma adımları
[`FIXED_WING_UBUNTU_GUIDE.md`](FIXED_WING_UBUNTU_GUIDE.md) ve operatör akışı
[`MISSION_PLANNER_GUIDE.md`](MISSION_PLANNER_GUIDE.md) içinde tutulur.
Aktif uygulama profili native Ubuntu 24.04'tür; Windows/WSL fallback'i bu
uygulamanın parçası değildir.

| Milestone | Güncel durum | Kanıt / açık sınır |
| --- | --- | --- |
| M1 — Baseline preservation | **Tamamlandı** | Başlangıç commit/tag, ayrı branch, settings/port snapshot ve rollback bilgileri korundu |
| M2 — Headless ArduPlane + JSBSim | **PASS** | ArduPlane 4.7.0 + JSBSim 1.3.1, Rascal |
| M3 — Mission Planner | **Kısmi PASS** | Ubuntu/Mono'da UDP `14550`, MAVLink2/FTP parameter download ve log kapanışı PASS; GUI `Write WPs`/`Read WPs`, arm/AUTO operatör kabulü açık |
| M4 — Fixed-wing UE visualization | **PASS** | `BlocksEditor` build PASS, UE Automation 15/15 PASS; physics-free fixed-wing external plugin Blocks profiline entegre edildi |
| M5 — Native UE camera | **PASS** | 1280x720 native camera, PIP/frame capture ve ilk 3.686.400-byte BGRA frame kanıtı |
| M6 — GStreamer live video | **İşlevsel PASS** | RTP/H.264 UDP `5600`, bounded/drop-old pipeline ve gerçek GStreamer shutdown exit `0`; latency/sürdürülebilir 30 FPS performans kapısı açık |
| M7 — Mission Planner video | **İşlevsel PASS** | Native UE görüntüsü/HUD kanıtına ek olarak final v1.1 ownership smoke 5.400 frame boyunca heap/frame-copy hatası olmadan çalıştı; temiz `NULL`/exit `0` |
| M8 — Stabilized camera | **Uygulandı ve automation PASS** | Sabit/stabilize mount ve stale-state hold/recovery var; tam görev görsel operatör kabulü açık |
| M9 — MAVLink gimbal/camera | **Gimbal PASS, camera trigger açık** | Otomatik MAVLink komutu → servo 9/10/11 → UE kamera → Mission Planner görüntüsü PASS; Mission Planner GUI kontrolü ve `CAM1_TYPE=0` photo backend açık |
| M10 — AirSim depth/segmentation | **Acceptance açık** | AirSim ComputerVision/external-camera profili korunuyor; depth/segmentation dataset kabul artifact'i yok |
| M11 — Full mission regression | **Scenario A PASS, 3/3** | Kalkış, 60 sim-second observation, explicit landing, fiziksel touchdown, rollout, stop ve disarm |

Final repository QA'sında Python suite 68/68 ve shell syntax kontrolü PASS
olmuştur; `shellcheck` kurulu olmadığı için shellcheck sonucu yoktur.
Mission Planner postfix smoke bridge DLL, UDP telemetry ve theme yüklemesini
eski `mcs dirname` hatası olmadan tamamlamış ve exit code `0` üretmiştir.
Final v1.1 ownership/order smoke testi 1280x720@30 test akışında 5.400
frame'e ulaşmış, heap/frame-copy hatası üretmemiş ve pipeline `NULL`,
Mission Planner exit `0` ile kapanmıştır.

## 1. Executive recommendation

Hedef sistem mevcut `UE5.5 + AirSim + ArduCopter` baseline’ını koruyan,
ayrı bir fixed-wing çalışma profili ve haricî UE plugin'i olarak
uygulanmıştır.

- **JSBSim gereklidir:** Sabit kanat uçuş dinamiğinin tek otoritesi olacaktır. ArduPilot’un mevcut JSBSim backend’i actuator çıktılarını JSBSim’e gönderip pozisyon, hız, ivme, attitude, airspeed ve RPM verilerini geri almaktadır. [ArduPilot JSBSim rehberi](https://ardupilot.org/dev/docs/sitl-with-jsbsim.html)
- **Mission Planner:** Ubuntu 24.04 üzerinde Mission Planner 1.3.83 +
  Mono 6.8 doğrulanmıştır. UDP telemetri, parameter download ve canlı UE
  videosu PASS'tir; GUI `Write WPs`/`Read WPs`, arm/AUTO ve payload
  kontrolleri açık kabul maddeleridir. Windows/WSL fallback'i aktif kapsamda
  değildir. [Kurulum rehberi](https://ardupilot.org/planner/docs/mission-planner-installation.html)
- **AirSim:** İlk uçuş zincirinde fizik veya fixed-wing pawn sahibi olmayacaktır. Phase 10’da depth, segmentation, IR, noise ve dataset üretimi için Computer Vision/external-camera adaptörü olarak tekrar devreye alınacaktır.
- **Kamera seçimi:** Hibrit yaklaşım seçilmiştir. Native UE `SceneCapture` operatör görüntüsü, PIP, kayıt ve GStreamer kaynağı olacaktır; AirSim görüntü API’leri yalnız dataset türleri için kullanılacaktır.
- **GStreamer:** Mission Planner canlı videosu için gereklidir. Uygulanan
  yaklaşım bounded async GPU readback yapan UE adaptörü ile stdin üzerinden
  beslenen crash-isolated haricî `gst-launch-1.0` sürecidir.
- **MAVLink yönlendirme:** İlk tek araç milestone’unda mevcut MAVProxy yeterlidir; `mavlink-router` kurulmayacaktır. Mission Planner, UE ve regression runner bağımsız UDP output alacaktır. Çoklu araç aşamasında mavlink-router yeniden değerlendirilecektir.
- **İlk model:** Conventional `Rascal` seçilmiş ve Scenario A pist
  kalkış/iniş/rollout kabulünü 3/3 geçmiştir; model fallback'i
  uygulanmamıştır.
- **UE yapısı:** Fixed-wing implementasyonu
  `Unreal/ExternalPlugins/FixedWingSim` altında tutulmuş ve mevcut `Blocks`
  projesine feature-gated biçimde bağlanmıştır. Multirotor settings ve
  kullanıcıya ait `DefaultInput.ini` korunmuştur.

## 2. Initial repository assessment — tarihsel snapshot

Bu bölüm uygulama öncesi inceleme anını kaydeder; `Missing`, “henüz build
edilmedi” ve boş-port bulguları güncel sistem durumu değildir.

### Uygulama öncesi doğrulanmış repository bulguları

| Konu | Bulgu |
|---|---|
| AirSim repository | `/home/enes/Projects/AirSim` |
| Branch / commit | `ue5.5-ardupilot-linux`, `583fcbcad2cfd658aa3473c0c065c629375f1d9d` |
| Remote | `git@github.com:eneesfd/Airsim.git`; ayrıca Microsoft upstream tanımlı değil |
| Çalışma ağacı | Yalnız `Unreal/Environments/Blocks/Config/DefaultInput.ini` değişmiş; kullanıcıya ait kabul edilip korunmalı |
| Unreal projesi | `Unreal/Environments/Blocks/Blocks.uproject`, proje adı `Blocks`, `EngineAssociation: 5.5` |
| AirSim plugin | Kaynak plugin `/home/enes/Projects/AirSim/Unreal/Plugins/AirSim`; descriptor sürümü `1.8.1`; built `.so` ve statik AirLib/MavLinkCom/rpclib çıktıları mevcut |
| Fork niteliği | Stock 1.8.1 değil; UE5.5/Linux için özelleştirilmiş AirSim fork'u. Daha eski engine-port geçmişi güncel kabul kanıtı olarak kullanılmaz |
| UE5.5 patch’leri | Bundled Clang/libc++, UE API conditionalları, PCH/Eigen, header-case, CameraDirector asset/class redirect ve build-script değişiklikleri |
| Build kanıtı | UBT loglarında önceki başarılı UE5.5 build ve güncel “target up to date” kayıtları var; inceleme sırasında build alınmadı |
| Mevcut map | `FlyingExampleMap`; Blocks ve temel küpler mevcut, fixed-wing mesh veya pist yok |
| AirSim kamera kaynağı | `AFlyingPawn` üzerinde birden fazla kamera ve bottom-center kamera; `PIPCamera`, `UnrealImageCapture`, scene/depth/segmentation kaynak kodu mevcut |
| Kamera runtime durumu | CameraDirector/PIP startup loglarda görülüyor; canlı `simGetImages` acceptance çağrısı inceleme sırasında yapılmadı |
| Bilinen baseline kusuru | PIE Stop sırasında `AirSimCameraDirector::EndPlay()` içinde `Super::EndPlay()` çağrılmadığına dair handled ensure mevcut |
| AirSim fixed-wing | Uygulama yok. `MAV_TYPE_FIXED_WING` enum/message kullanımları fixed-wing FDM sayılmaz |
| AirSim `MavLinkCom` | MAVLink header build tarihi `2020-08-07`; modern `MAV_CMD_DO_GIMBAL_MANAGER_PITCHYAW` tanımı eksik. Yeni bridge için kullanılması uygun değil |
| ArduPilot repository | `/home/enes/Projects/ardupilot`, clean detached HEAD `1511f27194f1dcc3728270883047bdf022b3fd53` |
| ArduPilot sürümü | ArduPlane 4.7.0; aynı commit üzerinde Plane/Copter 4.7.0 tag’leri |
| Mevcut binary | Yalnız `build/sitl/bin/arducopter`; `arduplane` henüz build edilmemiş |
| Mevcut vehicle/log | ArduCopter `QUAD/X`; mevcut `.BIN`, `mav.tlog`, `eeprom.bin` Copter’a ait |
| JSBSim desteği | `SIM_JSBSim.cpp/.h`, `plane-jsbsim.parm` ve `Tools/autotest/aircraft/Rascal` repository’de mevcut |
| JSBSim runtime | `JSBSim` executable eksik |
| Fixed-wing test | Mevcut değil; standart Plane autotest’i internal Plane modelini kullanıyor, JSBSim pist kabul testi değil |
| AGENTS | AirSim’de yok; ArduPilot repository talimatları incelendi |
| Aktif süreçler | İnceleme anında UE, ArduPilot, JSBSim, MAVProxy, Mission Planner veya streamer çalışmıyordu |
| Port snapshot | `41451`, `9002`, `9003`, `5504`, `5505`, `5760`, `14550–14552`, `5600`, `8554` inceleme anında boştu |

### Mevcut runtime ayarı

`/home/enes/Documents/AirSim/settings.json` şu baseline’ı tanımlıyor:

- `SimMode: Multirotor`
- `ClockType: SteppableClock`
- `ApiServerPort: 41451`
- Origin: `-35.363261, 149.165230, 583 m`
- Vehicle: `ArduCopter`
- AirSim sensör state’i → ArduCopter: UDP `9003`
- ArduCopter actuator/PWM → AirSim: UDP `9002`

`9002/9003` MAVLink değildir: biri newline JSON sensör paketi, diğeri raw PWM paketidir.

Mevcut başlatıcılar:

- `/home/enes/.local/bin/airsim-ue55`
- `/home/enes/.local/bin/airsim-ardupilot-sitl`

İkisi de `/home/enes/...` absolute path’leri içeriyor. İkinci helper:

```text
ArduCopter + airsim-copter
SCHED_LOOP_RATE=150
GPS1_DELAY_MS=200
sim-port-in=9003
sim-port-out=9002
MAVProxy console/map
```

Mevcut fizik otoritesi AirSim `FastPhysicsEngine/MultiRotorPhysicsBody`’dir; AirSim hesapladığı multirotor state’ini UE actor transform’una yazar. Fixed-wing tasarımında bu yol kullanılmayacaktır.

### Kanıt ile varsayım ayrımı

- Önceki kullanıcı testi Copter’ın arm, 5 m takeoff, land ve disarm yaptığını göstermiştir; inceleme sırasında yeniden çalıştırılmadı.
- AirSim Image API kaynak ve binary olarak mevcut, fakat canlı Scene/Depth/Segmentation çağrıları henüz acceptance testinden geçmedi.
- Portların boş olması yalnız inceleme anının snapshot’ıdır. Her start öncesinde yeniden kontrol edilecektir.
- Repository içinde tam bir start/stop orchestration çifti yoktur; mevcut iki helper manuel iki-terminal akışıdır.
- Mevcut `DefaultInput.ini` değişikliğinin UE tarafından otomatik yazıldığı düşünülmektedir, fakat kullanıcı onayı olmadan resetlenmeyecek veya feature commit’ine alınmayacaktır.

## 3. Dependency matrix — uygulanmış Ubuntu profili

| Bağımlılık | Status | Detected version | Gerekli faz | Risk | Validation command |
|---|---|---:|---|---|---|
| Ubuntu | Installed and verified | 24.04.4 LTS, kernel 7.0.0-28 | Tümü | Düşük | `cat /etc/os-release; uname -r` |
| Windows | Not required / out of scope | — | Yok | Düşük | Uygulanmaz |
| WSL2 | Not required / out of scope | Native Ubuntu | Yok | Düşük | Uygulanmaz |
| Unreal Engine | Installed and verified | 5.5.4, CL 40574608 | M4+ | Düşük | `Engine/Binaries/Linux/UnrealEditor -version` ve `Build.version` |
| AirSim source/plugin | Present in repository | Fork commit `583fcbca`, descriptor 1.8.1 | Baseline, M10 | Orta | `git rev-parse HEAD; git status --short` |
| Visual Studio | Not required / out of scope | — | Yok | Düşük | Uygulanmaz |
| MSVC | Not required / out of scope | — | Yok | Düşük | Uygulanmaz |
| Windows SDK | Not required / out of scope | — | Yok | Düşük | Uygulanmaz |
| GCC/G++ | Installed and verified | 13.3.0 | JSBSim/streamer | Düşük | `g++ --version` |
| Clang / UE SDK | Installed and verified | System 18.1.3, UE SDK 18.1.0rc | UE plugin | Düşük | `clang++ --version` |
| Python | Installed and verified | 3.12.3 | M2+ | Düşük | `/home/enes/venv-ardupilot/bin/python --version` |
| pip | Installed and verified | venv 26.1.2 | M2+ | Düşük | `python -m pip --version` |
| Git | Installed and verified | 2.43.0 | Tümü | Düşük | `git --version` |
| CMake | Installed and verified | 3.28.3 | JSBSim/streamer | Düşük | `cmake --version` |
| Ninja | Installed and verified | 1.11.1 | JSBSim/streamer | Düşük | `ninja --version` |
| ArduPilot source | Present in repository | `1511f271`, Plane 4.7.0 | M2+ | Orta | `git rev-parse HEAD; sed -n ... ArduPlane/version.h` |
| ArduPlane SITL binary | Installed and verified | ArduPlane 4.7.0, `1511f271` | M2 | Düşük | `test -x /home/enes/Projects/ardupilot/build/sitl/bin/arduplane` |
| JSBSim runtime | Installed and verified | v1.3.1, `3b25f25` | M2 | Düşük | `/home/enes/Projects/jsbsim/build/src/JSBSim --version` |
| MAVProxy | Installed and verified | 1.8.74, ArduPilot venv içinde | M2+ | Düşük | `venv-ardupilot/bin/mavproxy.py --version` |
| pymavlink | Installed and verified | 2.4.49 | M2+ | Düşük | `python -c "import pymavlink"` |
| MAVLink definitions | Present in repository | ArduPilot submodule `288b907c...` | M4, M9 | Düşük | `git submodule status modules/mavlink` |
| mavlink-router | Missing / Optional | — | Not required for first milestone | Düşük | `mavlink-routerd --version` |
| Mission Planner | Installed and verified | 1.3.83, build `1.3.9384.38258` | M3, M7, M9 | Orta | `./scripts/fixedwing/mission_planner.sh -port UDP -baud 14550` |
| Mono | Installed and verified | 6.8.0.105, user-local | M3+ | Orta | `/home/enes/.local/opt/mono/root/usr/bin/mono-sgen --version` |
| GStreamer runtime | Installed and verified | 1.24.2; core/base/good | M6+ | Orta | `gst-launch-1.0 --version` |
| GStreamer appsrc/RTP | Installed and verified | `appsrc`, `rtph264pay`, `udpsink` mevcut | M6 | Düşük | `gst-inspect-1.0 appsrc rtph264pay udpsink` |
| GStreamer dev headers | Not required for implemented profile | `pkg-config` girdileri yok; `gst-launch-1.0` child process kullanılıyor | Yalnız future native plugin | Düşük | `pkg-config --modversion gstreamer-app-1.0` |
| H.264 encoder plugin | Installed and verified | User-local `x264enc`; 1280x720 RTP/MP4 PASS | M6 | Düşük | `source scripts/fixedwing/gstreamer_env.sh; gst-inspect-1.0 x264enc` |
| GStreamer decoder | Installed and verified | User-local `openh264dec`; UE/MP decode PASS | M7 | Düşük | `source scripts/fixedwing/gstreamer_env.sh; gst-inspect-1.0 openh264dec` |
| FFmpeg CLI | Missing / Optional | — | Video fallback | Orta | `ffmpeg -version; ffprobe -version` |
| OpenCV | Installed and verified | 5.0.0.93 / runtime 5.0.0 | Optional tooling | Düşük | `python -c "import cv2; print(cv2.__version__)"` |
| OpenCV GStreamer | Missing | OpenCV build: `GStreamer: NO` | Python appsrc seçilirse | Yüksek | `cv2.getBuildInformation()` |
| NVIDIA GPU | Installed and verified | RTX 4090, driver 580.173.02 | GPU encoder adayı | Orta | `nvidia-smi` |

Kurulumda pinlenecek temel sürümler:

- UE `5.5.4`
- AirSim `583fcbcad2...`
- ArduPilot `1511f27194...`
- MAVLink definitions `288b907c38...`
- JSBSim [v1.3.1](https://github.com/JSBSim-Team/jsbsim/releases/tag/v1.3.1)
- Mission Planner `1.3.83`
- MAVProxy `1.8.74`
- pymavlink `2.4.49`
- GStreamer `1.24.x` Ubuntu paket seti

## 4. Existing baseline preservation

Uygulama öncesindeki ilk mutation aşağıdaki baseline paketini oluşturmak olacaktır:

1. AirSim commit’i `baseline/ue55-airsim-copter-20260727` annotated tag’iyle işaretlenir.
2. Yeni geliştirme `feature/ue55-fixedwing-jsbsim` branch’inde yapılır.
3. Dirty `DefaultInput.ini` için:
   - `git diff --binary`
   - dosya SHA-256
   - modification time
   - “user-owned/uncommitted” işareti kaydedilir.
   Dosya resetlenmez ve otomatik commit edilmez.
4. Aşağıdakiler baseline manifestine alınır:
   - AirSim/ArduPilot commit ve status
   - `/home/enes/Documents/AirSim/settings.json`
   - iki `.local/bin` helper
   - port haritası
   - mevcut AirSim/ArduPilot binary SHA-256 değerleri
   - son `Blocks.log`, UBT success logları, `mav.tlog`, `.BIN`, `mav.parm`, `eeprom.bin`
   - UE, Python ve toolchain sürümleri
5. Mevcut `settings.json` üzerine yazılmaz. Fixed-wing ve ComputerVision ayrı dosyalarla, `UnrealEditor ... -settings="<path>"` biçiminde açılır.
6. Mevcut 41451/9002/9003 sözleşmesi fixed-wing tarafından kullanılmaz.
7. Baseline smoke testi mevcut helper’larla:
   - Blocks PIE açılışı
   - AirSim RPC `ping`
   - ArduCopter heartbeat
   - arm
   - 5 m takeoff
   - land
   - disarm
   - log flush
   olarak kaydedilir.
8. CameraDirector teardown ensure’ı baseline-known-warning olarak raporlanır; fixed-wing regresyonu olarak sayılmaz.

Rollback:

- Fixed-wing süreçlerinin yalnız PID manifestinde kayıtlı süreçleri durdurulur.
- `Blocks` mevcut helper ile yeniden açılır.
- Baseline `settings.json` kopyası geri konur.
- AirSim branch/tag `583fcb...`, ArduPilot `1511f...` kullanılır.
- Dirty `DefaultInput.ini` kaydedilmiş patch ile doğrulanır.
- Aynı Copter smoke testi tekrar edilir.
- Build dizinleri veya kullanıcı logları destructive komutla silinmez.

## 5. Proposed architecture

```text
                          OPERATOR / GCS
                  ┌─────────────────────────┐
                  │ Mission Planner 1.3.83  │
                  │ Mission / HUD / Log     │
                  │ Video / Gimbal Control  │
                  └────────────┬────────────┘
                               │ MAVLink2 UDP 14550
                               │
                     ┌─────────▼───────────┐
                     │ MAVProxy Router/GCS │
                     │ master TCP 5800     │
                     └────┬────────┬───────┘
                          │        │
             UDP 14551 ◄──┘        └──► UDP 14552
                 │                       regression runner
        ┌────────▼────────┐
        │ UE5.5 FixedWing │
        │ MAVLink Bridge  │
        │ render-only     │
        └────────┬────────┘
                 │ typed state snapshots
        ┌────────▼─────────────┐
        │ AFixedWingVisualPawn │
        │ Physics disabled     │
        │ Controls are visual  │
        └──────┬───────────────┘
               │
     ┌─────────▼──────────┐
     │ Native UE Camera   │
     │ RenderTarget + UMG │
     └──────┬─────────────┘
            │ async GPU readback / bounded stdin queue
     ┌──────▼─────────────┐        H.264 RTP/UDP 5600
     │ gst-launch-1.0     ├──────────────────────────► Mission Planner
     │ external process  │
     └────────────────────┘

        ┌─────────────────────── CONTROL/FDM ──────────────────────┐
        │                                                          │
┌───────▼──────────┐ TCP 5545 control       ┌─────────────────────▼─┐
│ ArduPlane SITL   ├───────────────────────►│ JSBSim v1.3.1         │
│ control/nav/TECS │◄───────────────────────┤ sole flight dynamics  │
└──────────────────┘ UDP 5544 FDM state     └───────────────────────┘
                                           Rascal ayrıca TCP 5505 bind eder

Phase 10 only:
UE fixed-wing pose ─► AirSim CV/external camera ─► Depth/Segmentation/IR
AirSim multirotor physics remains disabled.
```

### State ownership

| State | Tek sahibi |
|---|---|
| Aerodinamik, propulsion, stall, wind, gear, ground contact | JSBSim |
| Servo talepleri, navigation, TECS, AUTO, landing, failsafe | ArduPlane |
| Mission ve operatör komutları | Mission Planner |
| MAVLink fan-out | MAVProxy |
| Render transform, mesh ve görsel animasyon | UE FixedWingBridge |
| Operatör RGB görüntüsü | Native UE camera |
| Depth/segmentation/dataset görüntüsü | AirSim CV, Phase 10 |
| Video encode/transport | Haricî streamer |
| Acceptance sonucu | Regression runner |

### Planlanan public veri sözleşmeleri

- `FFixedWingVehicleId`: `SystemId`, `AutopilotComponentId`, opsiyonel `VehicleName`.
- `FGeodeticPosition`: WGS84 latitude/longitude, MSL ve relative altitude.
- `FFixedWingStateSample`:
  - boot/simulation timestamp
  - local receive timestamp
  - WGS84 ve NED position
  - NED velocity
  - FRD→NED quaternion
  - angular rates
  - airspeed/groundspeed
  - mission sequence, flight mode, armed state
  - source validity ve stale flag
- `FCameraFrameMetadata`: frame number, simulation/capture/encode timestamps, aircraft state, gimbal state ve mission state.
- `FSimulationHealth`: heartbeat age, telemetry age, stream state, queue depth, dropped frames ve process health.
- `IMavlinkTransport`: UDP receive/send ile typed message dispatch; Blueprint katmanına raw MAVLink pointer taşımayacak.
- `IFrameSink`: bounded, non-blocking frame submission; full queue durumunda oldest-frame drop.
- Modern MAVLink C header snapshot’i ArduPilot’in `288b907c...` definitions sürümünden üretilecek/pinlenecek. AirSim’in 2020 tarihli MavLinkCom header’ı kullanılmayacak.

UE actor’ünde simulation/Chaos physics kapalı olacak. Collision yalnız `Query` ve görsel doğrulama için kullanılacak; çarpışma impulse’u actor transform’unu değiştirmeyecek.

## 6. MAVLink and network topology

### Korunacak mevcut baseline portları

| Process | Protocol | Bind address | Port | Sender | Receiver | Direction |
|---|---|---:|---:|---|---|---|
| AirSim API | TCP RPC | 127.0.0.1 | 41451 | API client | AirSim | Bidirectional |
| Copter FDM state | UDP JSON | 127.0.0.1 | 9003 | AirSim | ArduCopter | AirSim → SITL |
| Copter actuator | UDP PWM | 127.0.0.1 | 9002 | ArduCopter | AirSim | SITL → AirSim |

### Fixed-wing port sözleşmesi

Doğrulanmış profil SITL instance `4` kullanır. Bu tablo güncel
`scripts/fixedwing/common.sh` sözleşmesiyle aynıdır; her start öncesinde
launcher portları fail-closed olarak yeniden doğrular.

| Process | Protocol | Bind address | Port | Sender | Receiver | Direction |
|---|---|---:|---:|---|---|---|
| JSBSim generated control | TCP | 127.0.0.1 | 5545 | ArduPlane | JSBSim | Command/lockstep |
| Rascal model additional input | TCP | 127.0.0.1 | 5505 | ArduPlane/model tooling | JSBSim | Model-defined input; instance'tan bağımsız |
| JSBSim FDM output | UDP | 127.0.0.1 | 5544 | JSBSim | ArduPlane | FDM state |
| SITL SERIAL0 | TCP | Source default 0.0.0.0; erişim localhost ile sınırlandırılacak | 5800 | ArduPlane | MAVProxy master | Bidirectional |
| Mission Planner telemetry | UDP | MP: 127.0.0.1 | 14550 | MAVProxy/MP | Mission Planner/MAVProxy | Bidirectional |
| UE bridge | UDP | UE: 127.0.0.1 | 14551 | MAVProxy/UE | UE/MAVProxy | Bidirectional; M9 öncesi UE read-only |
| Regression runner | UDP | 127.0.0.1 | 14552 | MAVProxy | pymavlink | Telemetry + test commands |
| Operator video | RTP/UDP | MP: 127.0.0.1 | 5600 | Streamer | Mission Planner | UE → MP |
| AirSim CV API | TCP RPC | 127.0.0.1 | 41452 | Dataset client | AirSim CV | Phase 10 only |
| RTSP fallback | TCP/UDP | 127.0.0.1 | 8554 | Streamer | Mission Planner | Yalnız RTP pipeline başarısızsa |

Başlatıcı, `sim_vehicle.py -I 4 --no-extra-ports` kullanıp
14550/14551/14552 output’larını açıkça tanımlar. Böylece instance portları
`5800/5544/5545` olur ve sim_vehicle’ın gizli varsayılan output’larıyla
duplicate oluşmaz. Rascal'ın sabit `5505` bind'i nedeniyle aynı hostta ikinci
bir Rascal instance'ı paralel başlatılmaz. MAVProxy’nin birden fazla GCS’ye
UDP fan-out desteği resmî olarak belgelenmiştir.
[MAVProxy forwarding](https://ardupilot.org/mavproxy/docs/getting_started/forwarding.html)

### MAVLink kimlikleri

- Vehicle/autopilot: `sysid=1`, `compid=1`
- Mission Planner: `sysid=255`
- Regression runner: `sysid=254`
- UE virtual gimbal: aynı vehicle `sysid=1`, `MAV_COMP_ID_GIMBAL=154`
- UE virtual camera: aynı vehicle `sysid=1`, `MAV_COMP_ID_CAMERA=100`
- MAVLink2 zorunlu; gimbal ve component mesajları target sysid/compid ile yönlendirilecek.
- UE bridge arm/mode/mission değiştirme yetkisine sahip olmayacak; yalnız gimbal/camera component mesajları gönderecek.

### Ubuntu loopback ve firewall

- Sistem native Ubuntu 24.04'tür; WSL2, Windows portproxy, Windows gateway
  veya Windows Firewall işlemi yapılmaz.
- Mission Planner/Mono aynı hostta çalışır; MAVLink ve video endpoint'leri
  loopback'te kaldığı için host firewall değişikliği gerekmez.
- Port doluysa otomatik rastgele port seçilmez. Endpoint'ler repository
  config/scriptlerinde birlikte değiştirilir ve her process aynı sözleşmeyi
  kullanır.

## 7. Mission Planner workflow

### Kurulum ve bağlantı

1. Mission Planner `1.3.83` build `1.3.9384.38258` user-local kurulumdan,
   hash-pinlenmiş native uyumluluk asset'leriyle başlatılır.
2. Ubuntu 24.04 üzerinde user-local Mono 6.8 kullanılır:
   `./scripts/fixedwing/mission_planner.sh -port UDP -baud 14550`.
3. UDP `14550`, ArduPlane 4.7.0 heartbeat, MAVLink2/FTP parameter download,
   tlog ve GStreamer UDP `5600` video doğrulanmıştır.
4. GUI mission write/read, arm/AUTO ve payload/gimbal UI açık operatör kabul
   maddeleridir; bunlar tamamlanmadan PASS raporlanmaz.
5. Açılışta UDP listen-port diyaloğu görünürse `14550` korunup Enter'a
   basılır.

### Operatör senaryosu

1. Fixed-wing stack zero-wind Scenario A ile başlatılır.
2. Mission Planner bağlanır, parametreler tamamen indirilir.
3. `Flight Plan` ekranında:
   - HOME runway threshold’a ayarlanır.
   - Altitude mode `Relative` seçilir.
   - Canonical `.waypoints` yüklenir.
4. TAKEOFF, WAYPOINT, LOITER_TIME, DO_LAND_START ve LAND satırları görsel olarak kontrol edilir.
5. `Save WP File` ile operatör kopyası kaydedilir.
6. `Write WPs` çalıştırılır.
7. `Read WPs` ile autopilot’tan ayrı `mission-readback.waypoints` alınır.
8. Semantic comparison yapılır:
   - item count/order/command/frame exact
   - params toleransı `1e-4`
   - lat/lon toleransı `1e-7°`
   - altitude toleransı `0.01 m`
9. Geofence ve rally point okunup doğrulanır.
10. Preflight health paneli tamamen yeşil olmadan arm edilmez.
11. MANUAL/FBWA benzeri güvenli ground mode’da arm edilir; ardından AUTO seçilir.
12. TAKEOFF sonrası mission sequence, HUD, map, airspeed ve altitude takip edilir.
13. Landing yaklaşımında touchdown/rollout fiziksel telemetriyle izlenir.
14. Disarm sonrası MP tlog ve ArduPilot DataFlash log alınır.

### Otomatik regression senaryosu

- Mission Planner açık olmak zorunda değildir.
- Aynı generated `.waypoints` dosyası pymavlink ile yüklenir.
- Mission tekrar okunup aynı semantic comparator’dan geçer.
- Runner arm/AUTO ve acceptance state machine’ini yönetir.
- Mission Planner operational source of truth; repository’de canonical source `fixedwing_*.yaml`, execution truth ise autopilot readback’idir.
- Mission Planner’da yapılan kalıcı bir değişiklik önce YAML spec’e aktarılıp mission yeniden generate edilmeden commit edilmez.

### `docs/MISSION_PLANNER_GUIDE.md` bölüm taslağı

1. Desteklenen host ve Mission Planner 1.3.83 kurulumu
2. Mono sınırlamaları ve Ubuntu native uyumluluk katmanı
3. Fixed-wing stack start sırası
4. UDP 14550 SITL bağlantısı
5. Flight Plan ekranı ve Relative altitude
6. HOME/runway threshold ayarı
7. TAKEOFF ekleme
8. WAYPOINT ekleme
9. LOITER_TIME ve 60 saniye observation
10. DO_LAND_START
11. Final intercept ve LAND
12. Geofence ve rally point
13. Mission kaydetme/yükleme
14. `Write WPs`
15. `Read WPs` ve semantic diff
16. Preflight, arm ve AUTO
17. Mission/HUD/map takibi
18. Go-around komutu
19. Tlog/DataFlash log indirme
20. GStreamer Source ve canlı video
21. Payload Control/gimbal
22. Kamera trigger ve continuous-video ayrımı
23. Port/firewall/Mono/video troubleshooting

## 8. Realistic mission profile

### Geometri varsayımı

Scenario A için yeni UE map’i şu deterministik geometriyle kurulacaktır:

- HOME: mevcut AirSim origin `-35.363261, 149.165230, 583 m MSL`
- Runway heading: `H=0° true`, yani North ve UE `+X`
- Runway: başlangıçta `1200 m × 30 m`
- Threshold/local origin: `N=0, E=0`
- Runway: `N=0…1200 m`
- Touchdown aim: threshold’dan `150 m` ileride
- Altitude frame: `MAV_FRAME_GLOBAL_RELATIVE_ALT_INT`
- Flat terrain, zero wind

Genel dönüşüm:

```text
Forward(H) = (cos H, sin H)
Right(H)   = (-sin H, cos H)

Point = Home + along_runway × Forward + cross_runway × Right
```

Local N/E noktalar WGS84 geodesic direct dönüşümüyle mission lat/lon’una çevrilecek; rastgele koordinat girilmeyecektir.

### Başlangıç mission tablosu

| Seq | Mission Planner command | MAVLink command | Amaç | Parametreler | İrtifa AGL | Hesaplama | Başarı kriteri |
|---:|---|---|---|---|---:|---|---|
| 0 | HOME | Home record | Threshold/origin | WGS84 origin, heading 0° | 0 | `P0=(0,0)` | Readback home spec ile eşleşir |
| 1 | TAKEOFF | `MAV_CMD_NAV_TAKEOFF` | Ground roll, rotation, initial climb | Pitch seed 12°, yaw 0° | 60 m | Threshold ve runway heading | Airborne ≤90 s, runway corridor içinde |
| 2 | WAYPOINT | `MAV_CMD_NAV_WAYPOINT` | Climb-out | Hold 0, radius profile | 80 m | `N=700,E=0` | ≥75 m, stable positive climb |
| 3 | WAYPOINT | `MAV_CMD_NAV_WAYPOINT` | Transit başlangıcı | Standard nav | 100 m | `N=1200,E=200` | Route/cross-track normal |
| 4 | WAYPOINT | `MAV_CMD_NAV_WAYPOINT` | Observation ingress | Standard nav | 120 m | `N=1800,E=700` | Observation bölgesine giriş |
| 5 | LOITER_TIME | `MAV_CMD_NAV_LOITER_TIME` | 60 s observation | Time=60 s, radius=+100 m, clockwise | 120 m | Center `N=2000,E=900` | Gerçek sim time ile ≥60 s |
| 6 | WAYPOINT | `MAV_CMD_NAV_WAYPOINT` | Observation exit | Standard nav | 120 m | `N=1600,E=600` | Loiter sonrası doğru item |
| 7 | WAYPOINT | `MAV_CMD_NAV_WAYPOINT` | Return/pattern entry | Standard nav | 100 m | `N=1000,E=500` | Landing sequence’e kararlı giriş |
| 8 | DO_LAND_START | `MAV_CMD_DO_LAND_START` | Landing marker | Param yok | — | Sequence marker | Mission readback’inde exact |
| 9 | WAYPOINT | `MAV_CMD_NAV_WAYPOINT` | Downwind | Standard nav | 80 m | `N=-700,E=300` | Runway’e paralel, stable speed |
| 10 | WAYPOINT | `MAV_CMD_NAV_WAYPOINT` | Base | Standard nav | 60 m | `N=-1000,E=300` | Bank transient ≤40° |
| 11 | WAYPOINT | `MAV_CMD_NAV_WAYPOINT` | Final intercept | Standard nav | 60 m | `N=-995,E=0` | Runway centerline capture |
| 12 | LAND | `MAV_CMD_NAV_LAND` | 3° final, flare, touchdown | Standard glide-slope landing | 0 m | Aim `N=150,E=0`; 1145 m/60 m ≈3° | Runway polygonu içinde touchdown ve stop |

Mission Planner’ın Plane için desteklediği mission komutları ve mount/camera koşulları resmî komut listesinde gösterilmektedir. [Plane mission commands](https://ardupilot.org/plane/docs/common-mavlink-mission-command-messages-mav_cmd.html)

### Modelden türetilmiş başlangıç uçuş zarfı

Rascal XML’de:

- Total başlangıç ağırlığı yaklaşık `14.5 lb`
- Wing area `10.57 ft²`
- Lift tablosunda yaklaşık `CLmax=1.4`
- Home elevation yaklaşık `583 m`

Analitik seed:

```text
Vs = sqrt(2W / (rho × S × CLmax)) ≈ 9 m/s
Rturn = V² / (g × tan(bank))
```

| Değer | Seed | Nasıl doğrulanacak |
|---|---:|---|
| Stall speed | ≈9 m/s | Farklı throttle/altitude’da power-off deceleration sweep; loss of lift/altitude ve departure ölçümü |
| `AIRSPEED_STALL` | 9.5 m/s | Ölçülen Vs’nin biraz üzerinde |
| `AIRSPEED_MIN` | 11 m/s | Ölçülen Vs ×1.2 |
| Rotation speed | 11–11.5 m/s | `1.2–1.25 × Vs`; beş ground-roll denemesi |
| Takeoff pitch | 12° seed | Tailstrike/early-liftoff/ground-track ölçümü |
| Best climb bandı | 16–18 m/s | Sabit throttle ile climb-rate sweep |
| Cruise | İlk test 22, hedef 20–22 m/s | Upstream tune korunarak level-flight sweep |
| Maximum commanded bank | 35° | Step-turn/loiter testi |
| Approach speed | 12 m/s | `1.3 × Vs ≈11.7`; 12 m/s seed |
| Landing speed | Ölçülen touchdown airspeed | Approach/flare logundan |
| Loiter radius | 100 m | 22 m/s ve 35° için min radius ≈70.5 m |
| Climb rate | Henüz bilinmiyor | Headless climb testinden |
| Sink rate | Başlangıç `TECS_LAND_SINK=0.25` | Final/flare logundan |
| Glide ratio | Henüz bilinmiyor | Power-off stabilized descent |
| Takeoff distance | Henüz bilinmiyor | Main gear/WOW ve local position |
| Landing/rollout distance | Henüz bilinmiyor | Touchdown–stop local position |
| Runway requirement | Başlangıç 1200 m | Ölçülen p95 distance ×1.5 ve güvenlik rezervi |

İlk parametre katmanı:

- Upstream `plane-jsbsim.parm` PID/TECS ayarları temel alınır.
- `ROLL_LIMIT_DEG=35`
- `WP_LOITER_RAD=100`
- `AIRSPEED_STALL=9.5`
- `AIRSPEED_MIN=11`
- `TKOFF_ROTATE_SPD=11.5`
- `TKOFF_TDRAG_SPD1≈8.5`
- `TECS_LAND_ARSPD=12`
- `RTL_AUTOLAND=3`; DO_LAND_START arming check’i geçer fakat normal RTL ilk landing yöntemi olmaz.
- `LAND_ABORT_THR=1`
- `LAND_FLARE_SEC`, `LAND_PITCH_DEG`, `TECS_LAND_SINK` ilk testte upstream değerleriyle başlar ve ölçümle ayarlanır.

### Go-around

ArduPlane 4.7.0 `MAV_CMD_DO_GO_AROUND` destekliyor. İlk abort davranışı:

1. Finalde abort komutu `param1=80 m` climb target ile gönderilir.
2. Plane runway heading boyunca tırmanır.
3. Mission’daki en yakın `DO_LAND_START` marker’ına döner.
4. Downwind/base/final yeniden uçulur.
5. Bir retry sonrası tekrar başarısızlıkta AUTO devam ettirilmez; rally loiter’a geçilir, run FAIL işaretlenir ve operatör müdahalesi beklenir.

Kaynak davranışı: [ArduPlane go-around source](https://github.com/ArduPilot/ardupilot/blob/1511f27194f1dcc3728270883047bdf022b3fd53/ArduPlane/Plane.cpp)

### Safety defaults

- Geofence radius: `3000 m`
- Maximum altitude: `250 m AGL`
- Global minimum-alt fence kullanılmaz; takeoff/landing ile çakışır.
- Enroute acceptance minimumu: `60 m AGL`, landing sequence hariç.
- Rally point: runway midpoint’in `500 m` sağında, `100 m AGL`
- Mission timeout: `15 min`
- Takeoff timeout: `90 s`
- Landing sequence timeout: `180 s`
- Heartbeat lost: `3 s`
- Telemetry stale: `500 ms`
- Camera stream timeout: `1 s`
- Gimbal command timeout: `1 s`
- Arm/mode change ACK timeout: `5 s`
- Mode veya arming başarısızsa throttle verilmez.
- Autopilot/SITL restart olursa mevcut run devam ettirilmez; yeni run ID gerekir.

### Scenario sırası

- **Scenario A:** Zero wind/turbulence, long runway, visibility clear, speedup 1, single aircraft, fixed camera. Üç tekrar geçmeden ilerlenmez.
- **Scenario B:** Deterministik `3 m/s` headwind + `1.5 m/s` crosswind, stabilize kamera, video kayıt. Runway uzunluğu Scenario A p95 takeoff/landing ölçümünden `1.5×` emniyet katsayısıyla türetilir.
- **Scenario C:** MAVLink loss, camera loss, mission timeout, landing abort, arming failure ve stale telemetry ayrı testlerdir. Kamera kaybı uçuşu etkilemez; GCS link kaybı UE’de açık `STALE/LOST` durumu üretir.

### Mission artifact politikası

```text
missions/
  specs/
    fixedwing_baseline.yaml
    fixedwing_observation.yaml
  mission-planner/
    fixedwing_baseline.waypoints
    fixedwing_observation.waypoints
  generated/
  README.md
```

Her YAML: home, runway, altitude frame, uçak modeli, hız seed’leri, observation, approach, geofence, rally, camera, timeout ve beklenen `6–9 dk` mission duration içerir.

## 9. Aircraft model selection

| Model | Repository desteği | Gear/ground | ArduPlane tune | Lisans/dağıtım | Risk |
|---|---|---|---|---|---|
| Rascal | Mevcut ArduPilot repository’de | Taildragger, 3 contact, brake group yok; yüksek rolling friction | `plane-jsbsim.parm` mevcut | ArduPilot/GPL sınırında tutulur | Düşük entegrasyon, orta-yüksek landing |
| JSBSim v1.3.1 `c172x` | Upstream JSBSim’de, yerelde yok | Tricycle, steerable nose, left/right brakes | ArduPlane tune yok | Model GPL ve “not to be sold” notu; AirSim MIT ağacına doğrudan kopyalanmamalı | Yüksek tuning/lisans |
| `jsbsim-elevon:Rascal` | Backend destekli | Rascal aerodinamiği değişmez | Mixing var | Gerçek flying-wing değildir | Teknik olarak yanıltıcı, reddedildi |
| Yeni custom UAV model | Yok | İstenen biçimde modellenebilir | Tam tuning gerekir | Lisans kontrolü bize ait | En yüksek geliştirme maliyeti |

Karar:

- İlk model `Rascal`.
- Önce headless protocol/envelope, sonra üç tekrar pist görevi.
- Rascal Scenario A’da 3/3 fiziksel landing/stop kriterini geçerse v1 modeli olarak kalır.
- Geçmezse kabul kriteri yumuşatılmaz; pinlenmiş `c172x` türevi ayrı GPL-compatible model alanında port edilir ve ArduPlane tune yeniden yapılır.
- Flying-wing/elevon ikinci airframe’dedir; ayrı JSBSim model, ayrı param file ve ayrı mission profile kullanılacaktır.

## 10. Camera architecture decision

### Karşılaştırma — performans ve entegrasyon

| Seçenek | UE5.5 uyumu | Baseline etkisi | Gecikme/FPS | CPU/GPU | MP uyumu | Build riski |
|---|---|---|---|---|---|---|
| A — Native UE camera | Yüksek | Düşük, ayrı plugin | En iyi; render ile aynı process | CPU düşük, GPU orta | Streamer gerekir | Orta |
| B — AirSim external camera | Forkta kaynak mevcut | Orta | Polling/copy nedeniyle orta-yüksek | CPU ve kopya maliyeti yüksek | Haricî appsrc gerekir | Yüksek |
| C — AirSim ComputerVision | Kaynak mevcut | SimMode/game-mode etkisi yüksek | Dataset için uygun, operatör videosu için zayıf | Scene türüne göre yüksek | Doğrudan değil | Yüksek |
| D — Hibrit | Yüksek | Aşamalı/düşük | Native RGB düşük gecikme; AirSim async dataset | Dengeli | Native RGB kolay | Orta |

### Karşılaştırma — yetenek ve bakım

| Seçenek | Görüntü kalitesi | Depth | Segmentation | Gimbal | Test edilebilirlik | Bakım | Uzun vadeli |
|---|---|---|---|---|---|---|---|
| Native UE | Yüksek | Custom render gerekir | Custom stencil mümkün | Çok iyi | Yüksek | Orta | Yüksek |
| AirSim external | Yüksek | Hazır | Hazır | Pose adapter gerekir | Orta | Yüksek | Orta |
| AirSim CV | Yüksek | Hazır | Hazır | Ayrı lifecycle | Orta | Yüksek | Orta |
| Hibrit | Yüksek | Phase 10 | Phase 10 | Native + MAVLink | Yüksek | Orta | En yüksek |

**Seçilen seçenek D — Hibrit.**

Phase 1 native kamera:

- Gövde altına sabit mount
- Forward-oblique, optik eksen yaklaşık `35°` aşağı
- Default FOV `70°`
- Default `1280×720 @30 FPS`
- `UTextureRenderTarget2D`
- Raw görüntü doğrudan UMG
- Async recording/streaming branch
- FOV, resolution ve mount pose config üzerinden ayarlanabilir

UI:

- live view
- armed/mode/mission item
- altitude, airspeed, groundspeed, heading
- waypoint distance
- camera pitch/yaw
- stream/MAVLink/recording state
- FPS, dropped frame, estimated latency

Raw render target’a HUD kalıcı olarak yakılmaz. UMG overlay ve Mission Planner HUD görüntüsü ayrı katmanlardır.

## 11. Video streaming plan

### Yöntem karşılaştırması

| Yöntem | Karar | Gerekçe |
|---|---|---|
| Unreal native GStreamer plugin | V1 için seçilmedi | Düşük gecikme potansiyeli yüksek; fakat UE crash domain’i ve paketleme riski fazla |
| UE Media Framework adapter | Seçilmedi | Decode/playback odaklı; raw appsrc encode için doğal arayüz değil |
| Haricî `gst-launch-1.0` encoder process | **Uygulandı** | Crash isolation, bounded queue, stdin transport, loglama ve temiz child shutdown |
| Python/OpenCV/GStreamer | Diagnostic fallback | Mevcut OpenCV `GStreamer:NO`; production 720p30 için uygun değil |
| FFmpeg process | İkinci fallback | CLI eksik, raw pipe backpressure yönetimi zor |
| GPU encoder pipeline | Future optional | V1 doğrulaması CPU `x264enc` ile yapıldı |
| AirSim Image API → appsrc | Dataset/diagnostic only | Polling, PNG/CPU copy ve fixed-wing camera lifecycle maliyeti |

### Seçilen data path

```text
USceneCaptureComponent2D
  → UTextureRenderTarget2D
  → UMG direct texture
  → FRHIGPUTextureReadback (async)
  → en fazla 2 pending GPU readback
  → bounded/drop-old UE worker queue
  → raw BGRA stdin
  → external gst-launch-1.0 / fdsrc / rawvideoparse
  → H.264 low-latency
  → RTP/UDP 5600
  → Mission Planner appsink name=outsink
```

Kurallar:

- `ReadPixels`, `FlushRenderingCommands` veya game-thread PNG compression kullanılmaz.
- GPU queue doluysa yeni frame eski frame’in yerine geçer; üretici bloklanmaz.
- GStreamer queue `max-size-buffers=2`, `leaky=downstream`.
- UE worker FIFO bounded/drop-old çalışır ve child stdin'ine yalnız tam
  3.686.400-byte 1280x720 BGRA frame yazar.
- GStreamer child çökse UE PIP ve uçuş fiziği aynı process zincirine
  bağlanmaz; hata stream status'unda raporlanır.
- Autopilot/UE process’i otomatik restart edilmez.
- H.264 keyframe aralığı başlangıçta 1 saniye.
- Başlangıç bitrate hedefi 4–6 Mbps; ölçümle ayarlanır.
- Recording branch ayrı bounded queue ve `splitmuxsink` kullanır.

User-local `x264enc` ile aşağıdaki üretim yolu uygulanmış ve gerçek UE
frame'iyle doğrulanmıştır. Gösterim, okunabilirlik için child-process
argümanlarının eşdeğer GStreamer biçimidir:

```text
fdsrc fd=0 blocksize=3686400
! rawvideoparse format=bgra width=1280 height=720 framerate=30/1
! queue max-size-buffers=2 leaky=downstream
! videoconvert
! video/x-raw,format=I420
! x264enc tune=zerolatency speed-preset=ultrafast bitrate=5000 key-int-max=30 bframes=0
! h264parse
! rtph264pay pt=96 config-interval=1
! udpsink host=127.0.0.1 port=5600 sync=false async=false
```

Mission Planner alıcı adayı:

```text
udpsrc port=5600 caps="application/x-rtp,media=(string)video,clock-rate=(int)90000,encoding-name=(string)H264,payload=(int)96"
! rtpjitterbuffer latency=50 drop-on-latency=true
! rtph264depay
! h264parse
! avdec_h264
! queue max-size-buffers=1 leaky=downstream
! videoconvert
! video/x-raw,format=BGRA
! appsink name=outsink sync=false drop=true max-buffers=1
```

Mission Planner’ın `appsink name=outsink` bekleyen GStreamer kaynağı resmî canlı video dokümanında gösteriliyor. [Mission Planner Live Video](https://ardupilot.org/planner/docs/live-video.html)

Doğrulama sırası:

1. `videotestsrc → x264enc → RTP → gst receiver`
2. Aynı RTP → Mission Planner
3. UE sabit test frame’i
4. UE hareketli camera
5. Recording + streaming
6. Streamer kill/restart
7. 30 dakikalık backlog/memory testi

Fallback sırası:

1. `1280×720@30`, NVENC mevcut ve doğrulanmışsa GPU encode
2. `1280×720@30`, x264 ultrafast
3. `640×360@30`
4. `640×360@20`
5. RTP/UDP Mission Planner’da sorunluysa RTSP `8554`

Performans ölçülmeden “720p30 başarıyla çalışıyor” denmeyecektir.

## 12. Gimbal integration plan

### Fazlar

| Faz | Davranış | Default limit |
|---|---|---|
| Fixed camera | Aircraft body’ye bağlı forward-oblique camera | FOV 70°, 35° down |
| Stabilized camera | Roll cancel, pitch earth-reference; yaw body-follow | Roll ±45°, pitch target -45°, 90°/s |
| 2-axis gimbal | MAVLink-controlled pitch/yaw, roll stabilized | Pitch `-90…+20°`, yaw `-135…+135°`, rate 90°/s |
| Tracking | ROI ve target tracking | Gimbal acceptance sonrası |

Gimbal smoothing:

- Max angular acceleration seed: `180°/s²`
- Command timeout `1 s`: son güvenli hedef tutulur
- `2 s` daha komut gelmezse neutral pose
- Mechanical clamp sonucu status mesajında gerçek angle raporlanır
- Stabilization quaternion ile yapılır; Euler sign hack kullanılmaz

### MAVLink yol haritası

1. Headless aşamada `sim_vehicle.py --mavlink-gimbal` yalnız protokol testi için kullanılabilir.
2. UE gimbal hazır olunca internal simulated gimbal kapatılır.
3. ArduPlane:
   - `MNT1_TYPE=6` MAVLink gimbal
   - UE `sysid=1/compid=154`
4. Mission Planner manager komutu ArduPlane’e gider.
5. ArduPlane UE gimbal device’a `GIMBAL_DEVICE_SET_ATTITUDE` yollar.
6. UE `GIMBAL_DEVICE_INFORMATION` ve `GIMBAL_DEVICE_ATTITUDE_STATUS` yayınlar.
7. Mission Planner Payload Control ve click-to-point test edilir.

### Komut desteği

| Komut | ArduPlane 4.7 source durumu | Uygulama kararı | Gerçek doğrulama |
|---|---|---|---|
| `MAV_CMD_DO_MOUNT_CONTROL` | Destekli, mount backend gerekli | Legacy compatibility | Camera actual angle + status |
| `MAV_CMD_DO_GIMBAL_MANAGER_PITCHYAW` | Destekli | Tercih edilen low-rate command | ACK + gimbal status + image orientation |
| `MAV_CMD_DO_SET_ROI` | Destekli, legacy | Yeni mission’da tercih edilmez | Actual optical-axis/ROI error |
| `MAV_CMD_DO_SET_ROI_LOCATION/NONE` | Destekli | Tercih edilen ROI | Target line-of-sight testi |
| `MAV_CMD_DO_SET_CAM_TRIGG_DIST` | Destekli fakat backend yokken no-op olabilir | Camera backend sonrası | Dosya + metadata + CAMERA_FEEDBACK |
| `MAV_CMD_IMAGE_START_CAPTURE` | Camera backend ile destekli | Still capture sequence | Her image için artifact |
| `MAV_CMD_IMAGE_STOP_CAPTURE` | Camera backend ile destekli | Still sequence stop | Capture count artık artmamalı |

ArduPilot’un Gimbal v2 kontrol ve manager davranışı resmî dokümanda açıklanmaktadır. [Gimbal control](https://ardupilot.org/dev/docs/mavlink-gimbal-mount.html)

Camera trigger için `CAM1_TYPE=6` MAVLink Camera v2 ancak UE virtual camera handshake’i tamamlandıktan sonra etkinleştirilir. ACK tek başına başarı sayılmaz; `CAMERA_IMAGE_CAPTURED`, UE event log’u ve gerçek image artifact’i eşleşmelidir.

Sürekli video mission boyunca ayrı akıştır; `IMAGE_START_CAPTURE`, `STOP_CAPTURE` ve distance trigger fotoğraf olaylarıdır.

## 13. Coordinate and time synchronization

### Coordinate frames

| Frame | Tanım |
|---|---|
| WGS84 | Mission/Home ve artifact geodetic koordinatları |
| Local NED | `X North`, `Y East`, `Z Down`, metre |
| Aircraft FRD | `X Forward`, `Y Right`, `Z Down` |
| UE world | `+X North`, `+Y East`, `+Z Up`, centimetre |
| Mesh local | Import edilen mesh’in ayrı alignment offset’i |
| Camera local | UE camera forward basis’i |
| Gimbal local | Yaw parent, pitch child; mount offset’inden sonra |

Pozisyon:

```text
UE_X_cm = NED_North_m × 100
UE_Y_cm = NED_East_m  × 100
UE_Z_cm = -NED_Down_m × 100
```

Rotasyon:

1. FRD→NED quaternion normalize edilir.
2. Body forward, right ve down basis vektörleri NED’e dönüştürülür.
3. Her basis ayrı ayrı UE’ye `N,E,-D` ile taşınır.
4. Actor forward/right/up basis’i oluşturulup orthonormalize edilir.
5. UE quaternion bu basis’ten üretilir ve normalize edilir.
6. Mesh alignment quaternion/translation en son uygulanır.
7. Camera ve gimbal dönüşümleri actor navigation quaternion’ından ayrı compose edilir.

Unit testler:

- North → UE `+X`
- East → UE `+Y`
- Up → UE `+Z`
- Heading 0 → North
- Heading 90 → East
- Positive roll
- Nose-up pitch
- Quaternion normalization
- 359°→0° slerp
- Camera forward vector
- Nadir camera orientation
- Gimbal earth-frame stabilization
- Mesh alignment offset
- Round-trip WGS84↔NED
- Large-world precision yakınında çift hassasiyet

### Saatler

| Saat | Kaynak | Kullanım |
|---|---|---|
| JSBSim physics time | FDM `cur_time` | Truth ve determinism |
| ArduPilot boot/sim time | MAVLink `time_boot_ms/time_usec` | State sample key |
| UE monotonic time | `FPlatformTime` | Arrival/render scheduling |
| UE render time | Game/render frame | Interpolation |
| Camera capture time | UE monotonic + sim association | Frame metadata |
| Encoder PTS | Capture timestamp | RTP/recording |
| Mission Planner receive | Receiver/probe timestamp | Latency ölçümü |
| Wall UTC | System clock | Run/artifact correlation |

State stratejisi:

- Render state: `ATTITUDE_QUATERNION`, `LOCAL_POSITION_NED`, `GLOBAL_POSITION_INT`, `VFR_HUD`.
- Truth audit: SITL `SIMSTATE` ve DataFlash logs.
- Servo visualization: `SERVO_OUTPUT_RAW`.
- Mission: `MISSION_CURRENT`, `MISSION_ITEM_REACHED`.
- Health: `HEARTBEAT`, `SYS_STATUS`, `STATUSTEXT`.
- İstenen rate seed’leri:
  - attitude/local position 50 Hz
  - global position 10 Hz
  - servo output 20 Hz
  - mission 2 Hz
  - heartbeat 1 Hz
- ArduPilot gerçek rate’i ölçülüp artifact’e yazılır.

Buffer:

- State buffer: bounded `2 s`
- Render interpolation delay: `100 ms`
- Quaternion: slerp
- Position: linear, gerekirse velocity-aided interpolation
- Maximum extrapolation: `100 ms`
- Reorder window: `100 ms`
- Telemetry stale: `500 ms`
- Heartbeat lost: `3 s`
- Boot time geriler veya sysid/compid değişirse buffer reset
- Full-stack acceptance her zaman speedup `1`
- Sim time `500 ms` ilerlemezse `Paused`; actor ve metadata pause state’inde kalır
- Telemetry stale olduğunda eski veri canlı gibi gösterilmez; UI kırmızı `STALE` ve state age gösterir

Her camera frame için:

- frame number
- simulation timestamp
- capture/encode timestamps
- latitude/longitude/altitude
- NED position/velocity
- roll/pitch/yaw veya quaternion
- airspeed/groundspeed
- camera pitch/yaw
- mission sequence
- flight mode/armed
- validity/stale
- dropped-before/dropped-after counters

## 14. Implementation milestones

Aşağıdaki komutlar planlanmıştır; inceleme sırasında çalıştırılmamıştır.

### M1 — Baseline preservation

- **Amaç:** Mevcut Copter sistemi değişiklik öncesi yeniden üretilebilir hale getirmek.
- **Dosyalar:** baseline manifest, checksums, port map, smoke-test dokümanı.
- **Bağımlılıklar:** Mevcut UE/AirSim/ArduCopter.
- **Komutlar:** Git hash/status/diff, `sha256sum`, mevcut iki helper, salt-okunur port/process snapshot.
- **Test:** Copter arm–5 m takeoff–land–disarm.
- **Çıkış:** Tag, manifest ve başarılı smoke artifact’i.
- **Rollback:** Mevcut settings/helper/tag ile Blocks’a dönmek.

### M2 — Headless ArduPlane + JSBSim

- **Amaç:** UE olmadan tek physics authority ile tam pist mission.
- **Dosyalar:** `dependencies.lock.json`, `rascal-baseline.parm`, headless launcher, mission generator/runner.
- **Bağımlılıklar:** JSBSim v1.3.1, ArduPlane SITL.
- **Komutlar:** JSBSim’i v1.3.1 tag’inden CMake/Ninja ile build/test; ArduPilot’ta `./waf configure --board sitl && ./waf arduplane`.
- **Launch:** `sim_vehicle.py -v ArduPlane -f jsbsim:Rascal -I 4 --no-rebuild --speedup 1 --custom-location=-35.363261,149.165230,583,0 --use-dir=<run> --no-extra-ports --add-param-file=<rascal-baseline.parm>` ve MAVProxy argümanında açık `14550/14551/14552` UDP output'ları.
- **Test:** Heartbeat, envelope sweep, mission readback, AUTO, observation, landing, rollout, üç tekrar.
- **Çıkış:** Scenario A headless 3/3 veya açık Rascal model-gate failure.
- **Rollback:** Copter eeprom/log dizinlerine dokunmadan ayrı `--use-dir` sürecini kapatmak.

### M3 — Mission Planner

- **Amaç:** Operatör mission round-trip ve log.
- **Dosyalar:** `scripts/fixedwing/mission_planner.sh`,
  `configure_mission_planner.py`, native compatibility installer/guard ve
  `docs/MISSION_PLANNER_GUIDE.md`.
- **Bağımlılıklar:** MP 1.3.83 build `1.3.9384.38258`, Mono 6.8,
  user-local glibc SkiaSharp.
- **Komutlar:** `./scripts/fixedwing/mission_planner.sh -port UDP -baud 14550`.
- **Test:** Parameter fetch, tlog ve video PASS; Write WPs, Read WPs/diff,
  arm/AUTO GUI kabulü açık.
- **Çıkış:** UDP telemetry/video işlevsel; mission GUI round-trip
  tamamlanmadan M3 tam kapalı sayılmaz.
- **Rollback:** MP’yi kapatmak; headless regression bağımsız çalışır.

### M4 — Fixed-wing UE visualization

- **Amaç:** JSBSim kaynaklı state’i physics kapalı UE pawn üzerinde göstermek.
- **Dosyalar:** `Unreal/ExternalPlugins/FixedWingSim` ve feature-gated
  `Blocks.uproject` entegrasyonu.
- **Bağımlılıklar:** UE5.5.4, pinned modern MAVLink headers.
- **Komutlar:** UE project-file generation ve `BlocksEditor Linux Development` build.
- **Test:** Coordinate unit testleri, telemetry loss, interpolation, control-surface animation.
- **Çıkış:** Pawn runway ile hizalı, stale davranışı doğru, double physics yok.
- **Rollback:** External plugin/profile kapatılır; multirotor settings ve
  kullanıcı `DefaultInput.ini` dosyası değişmeden kalır.

### M5 — Native UE camera

- **Amaç:** Gövde-altı fixed camera, PIP ve recording.
- **Dosyalar:** Camera component, render subsystem, widget ve camera config.
- **Bağımlılıklar:** M4.
- **Komutlar:** UE automation/headless render testleri.
- **Test:** FOV/pose, raw-vs-overlay, frame metadata, game-thread profiler.
- **Çıkış:** Bounded capture, canlı PIP, kayıt ve metadata.
- **Rollback:** Camera feature flag kapatılır; visualization kalır.

### M6 — GStreamer live video

- **Amaç:** UE render target’ını H.264 RTP’ye çevirmek.
- **Dosyalar:** UE async readback/worker component ve
  `FixedWingGStreamerPipeline`; haricî executable `gst-launch-1.0`.
- **Bağımlılıklar:** GStreamer runtime ve user-local `x264enc`; dev header
  gerekmez.
- **Komutlar:** `gst-inspect`, test pattern ve gerçek UE GStreamer shutdown.
- **Test:** 1280x720, bounded queue, ilk 3.686.400-byte frame, child exit.
- **Çıkış:** İşlevsel H.264 ve temiz shutdown PASS; ölçülmüş
  FPS/drop/latency performans kapısı açık.
- **Rollback:** Video feature flag kapatılır; UE PIP ve uçuş etkilenmez.

### M7 — Mission Planner video

- **Amaç:** Mission Planner HUD’da canlı UE görüntüsü.
- **Dosyalar:** AutoConnect pipeline, hash-pinlenmiş Ubuntu native
  installer ve compiled `fixedwing-video-bridge.dll`.
- **Bağımlılıklar:** M3, M6.
- **Komutlar:** HUD → Video → Set GStreamer Source.
- **Test:** Native UE RTP receive/HUD/gimbal yön değişimi; ayrıca güncel
  v1.1 bridge ile 1280x720@30 ownership-order smoke `1`→`5400`, manual
  GStreamer Stop ve clean close.
- **Çıkış:** MP'de işlevsel görüntü PASS; latency/FPS performans kabulü açık.
- **Rollback:** Video source kapatılır; telemetry/mission çalışmaya devam eder.

### M8 — Stabilized camera

- **Amaç:** Roll/pitch earth stabilization.
- **Dosyalar:** Gimbal controller/stabilization logic.
- **Bağımlılıklar:** M5.
- **Test:** Bank/pitch scripted state testleri, limit/rate/smoothing.
- **Çıkış:** Aircraft bank yaparken görüntü kullanılabilir ve limitler aşılmaz.
- **Rollback:** Camera `BodyFixed` mode’a döner.

### M9 — MAVLink gimbal/camera

- **Amaç:** Mission Planner ve mission komutlarından gerçek camera/gimbal kontrolü.
- **Dosyalar:** MAVLink gimbal component, virtual camera component, command tests.
- **Bağımlılıklar:** Modern MAVLink2 definitions, M3, M8.
- **Test:** DO_MOUNT_CONTROL, manager pitch/yaw, ROI, trigger distance, image start/stop.
- **Çıkış:** ACK, actual angle, status ve image artifact aynı event’i doğrular.
- **Rollback:** `MNT1_TYPE/CAM1_TYPE=None`; stabilized local camera korunur.

### M10 — AirSim depth/segmentation

- **Amaç:** AirSim’i physics-free dataset sensorü olarak geri eklemek.
- **Dosyalar:** Separate CV settings, AirSim camera pose adapter, dataset tests.
- **Bağımlılıklar:** Mevcut AirSim fork, M4/M5.
- **Komutlar:** UE `-settings=<fixedwing-cv.json>` ve API smoke client.
- **Test:** Scene/Depth/Segmentation timestamp/pose match, no multirotor pawn/FDM.
- **Çıkış:** AirSim görüntüleri aynı aircraft state örneğine bağlı.
- **Rollback:** CV feature flag kapatılır; native camera etkilenmez.

### M11 — Full mission regression

- **Amaç:** MP + ArduPlane + JSBSim + UE + video + landing birleşik kabulü.
- **Dosyalar:** Acceptance runner/report/schema, start/stop orchestration.
- **Bağımlılıklar:** M1–M10.
- **Komutlar:** Preflight port check, controlled start order, Scenario A/B/C runners.
- **Test:** A üç kez, sonra B üç kez, C failure injection seti.
- **Çıkış:** Definition of Done ve eksiksiz run artifacts.
- **Rollback:** Son passing milestone tag’i; baseline Copter smoke testi.
- **Git:** Başarılı milestone commit’leri `git@github.com:eneesfd/Airsim.git` üzerindeki feature branch’e push edilir; büyük run/video artifact’leri Git’e eklenmez.

## 15. Proposed repository tree

Mevcut dosyalar değiştirilmeden önce önerilen yeni yapı:

```text
AirSim/
  config/
    dependencies.lock.json
    network.yaml
    aircraft/
      rascal-baseline.parm
      rascal-operational.parm
    camera/
      fixed-camera.yaml
      stabilized-camera.yaml
      gimbal.yaml

  docs/
    FIXED_WING_ARCHITECTURE.md
    MISSION_PLANNER_GUIDE.md
    OPERATIONS.md
    TROUBLESHOOTING.md

  missions/
    specs/
      fixedwing_baseline.yaml
      fixedwing_observation.yaml
    mission-planner/
      fixedwing_baseline.waypoints
      fixedwing_observation.waypoints
    generated/
    README.md

  Unreal/
    Environments/
      FixedWing/
        FixedWing.uproject
        Config/
        Content/
          Maps/FixedWingBaselineMap
          UI/
        Source/FixedWing/
    Plugins/
      FixedWingBridge/
        FixedWingBridge.uplugin
        Source/
          FixedWingBridge/
            Public/
              FixedWingTypes.h
              FixedWingVisualPawn.h
              AircraftStateComponent.h
              CoordinateFrameConverter.h
              FixedWingCameraComponent.h
            Private/
              MavlinkTelemetryReceiver.cpp
              FlightStateInterpolator.cpp
              GimbalControllerComponent.cpp
              VideoStreamingComponent.cpp
              SimulationHealthSubsystem.cpp
          ThirdParty/
            mavlink/

  streamer/
    CMakeLists.txt
    src/
    include/
    tests/

  scripts/
    fixedwing/
      check_environment.sh
      check_ports.py
      start_headless.sh
      start_stack.sh
      stop_stack.sh
      launch_mission_planner.sh
      launch_fixedwing_ue.sh

  tools/
    fixedwing/
      mission_generator.py
      mission_compare.py
      acceptance_runner.py
      artifact_collector.py

  tests/
    fixedwing/
      unit/
      integration/
      ue/
      end_to_end/

  artifacts/
    runs/
      <run-id>/
        environment.json
        mission.waypoints
        mission-readback.waypoints
        parameters.param
        telemetry.tlog
        telemetry.csv
        sitl.log
        jsbsim.log
        unreal.log
        video-stream.log
        camera-metadata.csv
        camera-recording.mp4
        acceptance-report.md
        summary.json
        screenshots/
```

Tracked scriptler `/home/enes` path’ini hardcode etmeyecek. Untracked `.env.local` şu kökleri sağlayacaktır:

- `UE_ROOT`
- `AIRSIM_ROOT`
- `ARDUPILOT_ROOT`
- `JSBSIM_ROOT`
- `MISSION_PLANNER_ROOT`

`summary.json` en az şu alanları taşıyacaktır:

```text
run_id
git_commit
airsim_commit
ardupilot_version
jsbsim_version
mission_planner_version
ue_version
aircraft_model
home
runway_heading_deg
mission_duration_s
takeoff_time
observation_start
observation_end
observation_duration_s
landing_time
maximum_altitude_m
maximum_airspeed_mps
minimum_airspeed_mps
maximum_bank_deg
touchdown_vertical_speed_mps
touchdown_cross_track_m
touchdown_along_track_m
final_groundspeed_mps
camera_average_fps
camera_dropped_frames
video_stream_state
pass
failure_reasons
```

## 16. Test matrix

| Seviye | Testler | Ana kriter |
|---|---|---|
| Unit | WGS84/NED/UE, quaternion, interpolation, mission geometry, WPL read/write, gimbal clamp, queue | Deterministik ve platformdan bağımsız |
| Static/config | Tek physics owner, port manifest, parameter names, schema | Çakışma veya eksik config yok |
| Headless integration | ArduPlane↔JSBSim lockstep, servo/state, mission, landing | UE olmadan tam görev |
| MAVLink integration | MAVProxy fan-out, MP/pymavlink readback, component routing | Duplicate/lost routing yok |
| UE automation | Pawn pose, mesh offset, surface animation, stale state | UE physics kapalı |
| Camera | PIP, mount, render target, metadata, recording | Game thread blocking yok |
| GStreamer | Test pattern, UE frame, H.264, restart | Queue sınırlı |
| Mission Planner | UDP, Write/Read WPs, arm/AUTO, log, video, gimbal | Operatör akışı tamam |
| End-to-end A | Zero wind, full mission | 3/3 PASS |
| End-to-end B | Hafif wind, stabilized camera/video | 3/3 PASS |
| Negative C | Link/video/mission/landing/arm/stale failures | Beklenen açık ve güvenli davranış |

### Fiziksel acceptance eşikleri

- Launch sonrası heartbeat ≤10 s
- NaN/infinity: `0`
- Takeoff ≤90 s
- Safe altitude: en az 60 m AGL
- Observation: sim time ile en az 60 s
- Normal görev bank: command ≤35°, transient acceptance ≤40°
- Normal uçuş airspeed: ölçülen stall envelope dışında divergence yok
- Final approach: hedef `1.25–1.4 × measured Vs`
- Touchdown runway polygonu içinde
- Touchdown cross-track başlangıç hedefi ≤10 m
- Touchdown vertical speed başlangıç hedefi ≤2.0 m/s
- Wing/prop/tail structure strike yok
- Rollout sonunda groundspeed `<1 m/s`, en az 5 s
- Stop runway end’inden önce
- Auto-disarm ≤10 s
- Mission item tamamlandı mesajı tek başına landing PASS sayılmaz

### Kamera/video acceptance

- UE camera hedefi ≥30 FPS
- Stream hedefi 720p30; ölçülmeden PASS sayılmaz
- Game-thread capture enqueue p95 hedefi `<1 ms`
- Pending GPU readback ≤2
- Shared-memory queue ≤3
- Sürekli backlog yok
- Local encode/transport/decode p95 latency hedefi ≤250 ms
- Stream loss ≤1 s içinde health error
- Telemetry stale görüntüsü canlı state gibi işaretlenmez
- Recording ile telemetry/camera metadata timestamp’leri ilişkilendirilebilir
- Performance yetmezse açıkça 640×360 fallback sonucu raporlanır

Her Scenario A/B üç kez aynı mission, dependency lock ve random seed ile çalıştırılır. Takeoff, observation, landing, FPS, latency ve touchdown varyansları acceptance raporunda gösterilir.

## 17. Risks and mitigations

| Risk | Etki | Mitigation |
|---|---|---|
| AirSim UE5.5 fork kırılganlığı | Build/runtime regression | Blocks baseline tag’i; ayrı FixedWing environment; AirSim M10’a kadar uçuş yolunda değil |
| CameraDirector teardown ensure | Yanlış yeni-regression teşhisi | Baseline-known-warning olarak fingerprint |
| Double physics | Kararsız/yanlış uçuş | UE physics kapalı; AirSim AFlyingPawn kullanılmaz; runtime owner assertion |
| AirSim MavLinkCom eski | Modern gimbal mesajları eksik | ArduPilot MAVLink definitions `288b907c...` pinlenir |
| MAVLink port conflict | Bağlantı kaybı/loop | Tek network manifest, fail-closed port preflight, no random fallback |
| Mission Planner Ubuntu/Mono uyumluluğu | Opsiyonel özellik/native dependency uyarıları | Hash-pinlenmiş SkiaSharp, exact env guard, `mcs` wrapper; telemetry/video PASS, GDAL/opsiyonel plugin kapsamı açık |
| JSBSim version drift | Tekrar üretilemez sonuç | v1.3.1 tag ve resolved SHA lock |
| Rascal erken model | Uçuş/landing gerçekçiliği | Envelope sweep, 3/3 gate, başarısızsa pinned tricycle fallback |
| Rascal frensiz taildragger | Rollout/ground loop | Uzun pist, taildragger params, physical stop ölçümü; kabul gevşetilmez |
| JSBSim/ArduPlane tuning | Oscillation/stall | Upstream tune temel, tek-parametre sweep, envelope gate |
| Landing instability | Crash/runway excursion | 3° final, zero-wind first, DO_LAND_START, go-around, long runway |
| Coordinate handedness | Ters roll/yaw/position | Basis-vector quaternion dönüşümü ve zorunlu unit testler |
| Timestamp/jitter | Görsel sıçrama/senkron kaybı | Bounded timestamp buffer, reorder window, slerp, stale timeout |
| GPU readback | Frame hitch | Async RHI readback, pending limit, drop-old-frame |
| GStreamer codec drift | Video milestone regression | User-local `x264enc`/`openh264dec`, environment helper, test pattern ve gerçek UE shutdown testi |
| Native GStreamer UE crash | Uçuş process kaybı | Encode haricî process’te |
| Gimbal protocol karmaşıklığı | Komutlar çalışıyor sanılması | Fixed→stabilized→device phases; ACK + actual-state acceptance |
| Camera ACK no-op | Sahte başarı | CAMERA_IMAGE_CAPTURED + file + metadata üçlü doğrulama |
| Process restart | State/clock karışması | Autopilot restart yeni run gerektirir; yalnız streamer hot-restart |
| Absolute paths | Başka makinede çalışmama | `.env.local` ve repo-root discovery |
| Version drift | Regression | `dependencies.lock.json`, environment artifact, exact SHA |
| AirSim/model lisansları | AirSim MIT ile üçüncü taraf model/asset şartlarının karışması | ArduPilot/JSBSim process/repository sınırında; original veya lisansı açık visual mesh; provenance dosyası |
| Mission Planner plugin lisansı | Mission Planner GPL-3.0 API'sine bağlı plugin binary'sinin dağıtım yükümlülükleri | Plugin kaynağı repository'de tutulur; Mission Planner `COPYING.txt` ve üçüncü taraf notice'ları binary dağıtımından önce gözden geçirilir; kapalı kaynak binary varsayılmaz |
| Multi-vehicle geleceği | Port/sysid hardcode | `FFixedWingVehicleId` ve config tabanlı endpoints; ilk v1 tek araç |

## 18. Definition of done

Proje ancak aşağıdakilerin tamamı sağlandığında v1 tamamlanmış sayılacaktır:

1. Mevcut UE5.5 + AirSim + ArduCopter baseline tag’den geri döndürülebiliyor ve smoke test geçiyor.
2. AirSim, ArduPilot, JSBSim, MAVLink, Mission Planner ve GStreamer sürümleri lock manifestinde bulunuyor.
3. JSBSim tek fixed-wing physics authority; UE ve AirSim fizik uygulamıyor.
4. ArduPlane SITL + JSBSim headless Scenario A görevini 3/3 tamamlıyor.
5. Mission Planner mission kaydediyor, yazıyor, geri okuyor ve canonical mission ile eşleştiriyor.
6. Uçak arm oluyor, AUTO’ya geçiyor, pistten kalkıyor ve güvenli irtifaya ulaşıyor.
7. Observation alanında en az 60 sim-second sürdürülebilir loiter yapıyor.
8. Explicit DO_LAND_START/downwind/base/final/LAND sequence kullanılıyor.
9. Touchdown ve rollout fiziksel telemetri kriterlerini geçiyor; pist üzerinde durup disarm oluyor.
10. UE pawn JSBSim/ArduPilot state’ini doğru koordinat ve attitude ile gösteriyor.
11. Control-surface animation physics’ten ayrılmış ve yalnız görsel.
12. Native UE camera gövde altında doğru pose’da, PIP ve recording çalışıyor.
13. Mission Planner canlı H.264 video gösterebiliyor.
14. Stream queue bounded; game thread bloke olmuyor; ölçülen FPS/drop/latency raporlanıyor.
15. Stabilized camera ve MAVLink gimbal command testleri geçiyor.
16. Still-camera trigger eventleri gerçek dosya/status ile doğrulanıyor.
17. AirSim depth/segmentation camera aynı fixed-wing state/timestamp ile çalışıyor ve fizik üretmiyor.
18. Scenario A tamamlandıktan sonra Scenario B ve Scenario C beklenen sonuçları üretiyor.
19. Her run için istenen log, telemetry, video, metadata, environment ve summary artifact’leri eksiksiz.
20. Kritik/high açık risk yok; bilinen baseline warning’leri ayrıştırılmış.
21. Kod/config/test/doküman commit’leri `eneesfd/Airsim` feature branch’ine push edilmiş; büyük video/run artifact’leri Git dışında tutulmuş.

## 19. Blocking questions

Uygulamanın doğrulanmış Ubuntu profilini çalıştırmayı durduran soru yoktur.
Aşağıdaki kararlar uygulanmıştır:

- Host native Ubuntu 24.04; Windows ve WSL kapsam dışıdır.
- İlk araç `Rascal`, runway heading `0°`, HOME mevcut AirSim origin'idir.
- Scenario A zero-wind/speedup 1 ile 3/3 PASS olmuştur.
- Fixed-wing kodu `Blocks` projesine external, feature-gated plugin olarak
  eklenmiştir.
- Baseline `settings.json`, `41451/9002/9003` portları ve kullanıcıya ait
  dirty `DefaultInput.ini` korunur.
- Flying-wing, multi-vehicle, real hardware, object detection ve AirSim
  depth/segmentation dataset kabulü sonraki fazdır.

V1 tanımını tamamen kapatmak için repository incelemesiyle çözülemeyen iki
operatör kabulü kalmıştır:

1. Mission Planner GUI ile canonical mission `Write WPs` / `Read WPs`
   round-trip, GUI arm/AUTO ve tam mission takibi.
2. Mission Planner payload/gimbal GUI'sinden UE kameraya operatör komutu.

`CAM1_TYPE=0` nedeniyle gerçek photo-trigger backend seçimi de yeni ürün
kararı/uygulama gerektirir; mevcut canlı video bunu örtük olarak sağlamaz.

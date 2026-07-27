# Ubuntu 24.04 Sabit Kanat Simülasyonu Çalıştırma Rehberi

Bu rehber, repository'deki `scripts/fixedwing` araçlarıyla ArduPlane,
JSBSim, Unreal Engine 5.5, Mission Planner ve video testlerini native
Ubuntu 24.04 üzerinde çalıştırmak içindir. Windows ve WSL bu çalışma
profilinin parçası değildir.

## Doğrulanmış kapsam

27 Temmuz 2026 itibarıyla aşağıdaki sonuçlar doğrulanmıştır:

- Ubuntu 24.04.4 üzerinde Unreal Engine 5.5.4 kuruludur.
- ArduPlane 4.7.0 ve JSBSim v1.3.1 build edilmiştir.
- JSBSim v1.3.1, ArduPilot commit
  `1511f27194f1dcc3728270883047bdf022b3fd53` ile headless çalışmıştır.
- Fixed-wing heartbeat, sonlu attitude/VFR değerleri, MANUAL mode,
  normal arm ve normal disarm doğrulanmıştır. Arming checks kapatılmamıştır.
- Scenario A; AUTO kalkış, 60 sim-second gözlem, açık landing sequence,
  fiziksel touchdown, rollout, stop ve disarm ölçütleriyle üç ardışık
  çalıştırmada PASS olmuştur: `20260727T085715Z`, `20260727T090732Z` ve
  `20260727T091729Z`.
- Servo mount üzerinde `MAV_CMD_DO_MOUNT_CONTROL` ve
  `MAV_CMD_DO_GIMBAL_MANAGER_PITCHYAW` ACK ile `SERVO_OUTPUT_RAW`
  hareketi, disarmed run `20260727T093752Z` içinde doğrulanmıştır.
- GStreamer `x264enc` ile 1280x720/30 FPS test pattern encode ve MP4
  kayıt doğrulanmıştır.
- GStreamer `openh264dec` alıcısı test pattern ve native UE göndericisiyle
  1280x720/30 FPS hedefinde doğrulanmıştır.
- Mission Planner `1.3.9384.38258`, user-local Mono `6.8.0.105` ile
  native Ubuntu 24.04 üzerinde çalışmıştır.
- Mission Planner, UDP `14550` üzerinden ArduPlane 4.7.0 telemetrisi almış,
  MAVLink2/FTP capabilities ve tam parameter paketini indirmiştir.
- Native UE 1280x720 kamera görüntüsü RTP/H.264 UDP `5600` üzerinden
  Mission Planner HUD'ında gösterilmiştir. Ubuntu HUD bridge logu frame
  `1`'den `8400`'e ilerlemiş, pipeline `NULL` state'ine temiz kapanmış ve
  Mission Planner exit code `0` ile sonlanmıştır.
- Otomatik MAVLink gimbal komutu ArduPilot servo 9/10/11 output'una, oradan
  UE kamera yönüne ve Mission Planner canlı görüntüsüne uçtan uca
  yansımıştır.
- Final UE5.5 `BlocksEditor` build'i PASS, UE Automation 15/15 PASS
  olmuştur. Gerçek GStreamer ile UE shutdown exit code `0` üretmiş,
  process/UDP `14551`/`5600` kalıntısı bırakmamıştır.
- Final Python suite 68/68, shell script syntax kontrolü PASS olmuştur.
  `shellcheck` kurulu olmadığından shellcheck sonucu yoktur.

Aşağıdakiler henüz tamamlanmış kabul testi değildir:

- Mission Planner `Write WPs` / `Read WPs` round-trip
- Unreal fixed-wing görselleştirmesinin tam görev boyunca doğrulanması
- Mission Planner'ın kendi payload/gimbal GUI'sinden UE gimbal
  görselleştirmesine uçtan uca operatör kontrolü
- Mission Planner videosu için kalibre edilmiş latency ve sürdürülebilir
  30 FPS performans kabulü
- `CAM1_TYPE=0` yerine gerçek bir ArduPilot camera trigger backend'i

Bir script'in başlaması veya bir portun açılması tek başına bu maddeler için
PASS sayılmaz.

Run bazlı ölçümler, kapsam sınırları ve açık kalan manuel kontroller
[`FIXED_WING_VALIDATION.md`](FIXED_WING_VALIDATION.md) içinde kayıtlıdır.

## Sistem sahipliği

| Sistem | Sorumluluk |
| --- | --- |
| JSBSim | Tek uçuş dinamiği otoritesi; aerodinamik, propulsion ve yer teması |
| ArduPlane | Kontrol, navigation, mission, TECS, servo output ve failsafe |
| MAVProxy | MAVLink telemetrisini Mission Planner, UE ve regression istemcisine çoğaltma |
| Unreal Engine | Physics uygulamadan render transform, PIP ve görsel kamera |
| AirSim | Fixed-wing profilde `ComputerVision`; fizik otoritesi değildir |
| Mission Planner | Operatör, mission, HUD ve log arayüzü |

## Varsayılan dizinler

Scriptler repository konumundan kökleri türetir:

| Değer | Varsayılan |
| --- | --- |
| AirSim repository | `/home/enes/Projects/AirSim` |
| ArduPilot | `/home/enes/Projects/ardupilot` |
| JSBSim | `/home/enes/Projects/jsbsim` |
| Unreal Engine | `/home/enes/UnrealEngine/UE_5.5` |
| ArduPilot Python venv | `/home/enes/venv-ardupilot` |
| Run artifact'leri | `artifacts/runs/<run-id>` |
| Runtime PID/current-run bilgisi | `${XDG_RUNTIME_DIR:-/tmp}/airsim-fixedwing-<uid>` |

Farklı bir kurulumda aşağıdaki environment değişkenleri kullanılabilir:

```bash
export ARDUPILOT_ROOT=/path/to/ardupilot
export JSBSIM_ROOT=/path/to/jsbsim
export UNREAL_ENGINE_ROOT=/path/to/UE_5.5
export ARDUPILOT_VENV=/path/to/venv
export FIXEDWING_ARTIFACT_ROOT=/path/to/artifacts/runs
```

## Port sözleşmesi

Varsayılan SITL instance `4`'tür. Portlar rastgele seçilmez.

| Process / işlev | Protocol | Bind / hedef | Port |
| --- | --- | --- | ---: |
| ArduPlane `SERIAL0` | TCP | localhost | 5800 |
| ArduPilot JSBSim FDM input | UDP | localhost | 5544 |
| Generated JSBSim control | TCP | localhost | 5545 |
| Rascal modelinin ek sabit input'u | TCP | localhost | 5505 |
| Mission Planner MAVLink | UDP | `127.0.0.1` | 14550 |
| Unreal MAVLink bridge | UDP | `127.0.0.1` | 14551 |
| Regression runner | UDP | `127.0.0.1` | 14552 |
| H.264 RTP video hedefi | UDP | `127.0.0.1` | 5600 |
| Fixed-wing AirSim CV RPC | TCP | localhost | 41452 |

Mevcut AirSim/ArduCopter baseline'ının `41451`, `9002` ve `9003`
portlarına dokunulmaz.

Rascal modelinin TCP `5505` portu instance numarasından bağımsızdır. Bu
nedenle aynı hostta iki Rascal JSBSim instance'ı paralel çalıştırılmamalıdır.
`start_sitl.sh`, hem instance portlarını hem de `5505` portunu başlamadan
önce kontrol eder.

## Bağımlılık kontrolü

Repository kökünde:

```bash
cd /home/enes/Projects/AirSim
./scripts/fixedwing/check_dependencies.sh
```

Bu komut kurulum veya build yapmaz. Git, CMake, Ninja, GStreamer,
UnrealEditor, ArduPilot venv, MAVProxy, ArduPlane, JSBSim ve `x264enc`
durumunu raporlar. Mission Planner ve Mono eksikliği headless test için
uyarıdır; ArduPlane/JSBSim veya H.264 encoder eksikliği hatadır.

## Başlatma

### Yalnız headless ArduPlane + JSBSim

```bash
./scripts/fixedwing/start_sitl.sh
./scripts/fixedwing/status.sh
```

`start_sitl.sh`:

1. Port çakışmalarını kontrol eder.
2. `missions/specs/fixedwing_baseline.yaml` dosyasından canonical
   `.waypoints` dosyasını yeniden üretir.
3. Ayrı bir UTC run dizini oluşturur.
4. Mission, parameter overlay ve Git commit kimliklerini run dizinine kopyalar.
5. ArduPlane'ı `jsbsim:Rascal`, instance 4, speedup 1 ve ayrı
   `--use-dir` ile başlatır.
6. MAVProxy output'larını UDP `14550`, `14551` ve `14552` olarak açar.
7. TCP `5800` hazır olduğunda başarılı başlangıç mesajı verir.

Bu başlangıç kontrolü yalnız process ve `SERIAL0` hazır olma kontrolüdür;
heartbeat, mission veya uçuş kabulü değildir.

### Unreal Editor ile tam stack

```bash
./scripts/fixedwing/start_all.sh
./scripts/fixedwing/status.sh
```

`start_all.sh` önce SITL'yi, sonra editor'ı açar. Ayrı adımlar gerektiğinde:

```bash
./scripts/fixedwing/start_sitl.sh
./scripts/fixedwing/start_editor.sh
```

Editor şu profille açılır:

- Proje: `Unreal/Environments/Blocks/Blocks.uproject`
- AirSim settings: `config/fixedwing/airsim-settings.json`
- AirSim mode: `ComputerVision`
- Fixed-wing bootstrap: `-FixedWingSim`
- Run logu: `<run-dir>/unreal.log`

Editor açıldıktan sonra PIE için **Play** düğmesine basılmalıdır. UE tarafında
MAVLink alıcısının UDP `14551` dinlediği, fixed-wing heartbeat seçtiği ve
telemetriyi stale göstermediği log/overlay üzerinden doğrulanmalıdır.

### UE servo-gimbal bridge

Phase 3 başlangıç köprüsü, ArduPilot `SERVO_OUTPUT_RAW` çıkışlarını native
UE camera mount hedefine bağlar:

| Eksen | MAVLink channel | PWM | UE body-relative açı |
| --- | ---: | ---: | ---: |
| Yaw/pan | 9 | 1100 / 1500 / 1900 | -90° / 0° / +90° |
| Pitch/tilt | 10 | 1100 / 1500 / 1900 | -90° / -30° / +30° |

Bu değerler **Project Settings → Plugins → Fixed-Wing Simulation →
Camera → MAVLink Servo Gimbal** altında görünür. Servo-gimbal açıkken
optik taban identity'dir; ArduPilot body-relative pitch/yaw açıları bu
nedenle ikinci bir nadir offset almadan uygulanır. İsteğe bağlı UE roll
stabilization korunur, ArduPilot servo pitch compensation'ını iki kez
uygulamamak için ek UE pitch stabilization kapalı tutulur.

UE yalnız hem channel 9 hem channel 10 bulunan, sıfır olmayan ve taze bir
servo örneğinde target değiştirir. Genel telemetry veya servo-özel state
stale olduğunda ya da bir kanal eksik olduğunda reset yapılmaz; son güvenli
target korunur. Bu köprü servo output görselleştirmesidir, henüz bağımsız
bir MAVLink Gimbal Device v2 endpoint'i değildir.

### Mission Planner

SITL başladıktan sonra ayrı terminalde:

```bash
./scripts/fixedwing/mission_planner.sh -port UDP -baud 14550
```

Bağlantı ve görev işletimi için
[`MISSION_PLANNER_GUIDE.md`](MISSION_PLANNER_GUIDE.md) kullanılmalıdır.
Başlatıcı UDP `14550` telemetri ve UDP `5600` video AutoConnect girdilerini
hazırlar. Bazı açılışlarda **Listen Port** iletişim kutusu yine gösterilir;
kutudaki `14550` değerini değiştirmeden **Enter** tuşuna basın.

Başlatıcı ayrıca Ubuntu uyumluluğu için:

- Mission Planner'ın bilinen hatalı `PATH` / `GST_PLUGIN_PATH` atamalarını
  yalnız exact değerlerde engelleyen environment guard'ı build eder;
- hash-pinlenmiş glibc SkiaSharp 2.88.8 native asset'ini user-local alana
  kurar ve yalnız bilinen musl dosya hash'ini değiştirir;
- user-local Mono `mcs` wrapper'ını, dış `dirname` komutuna ihtiyaç duymayan
  hash-korumalı wrapper ile günceller;
- `fixedwing-video-bridge.cs` kaynağını DLL olarak derleyip Mission Planner
  plugin dizinine kurar.

Bu adımlar yalnız `~/.local/opt` ve proje cache alanına yazılır; sistem
paketlerine veya `/usr` altına yazmaz. Bilinmeyen hash görülürse launcher
dosyayı değiştirmek yerine hata vererek durur.

## Durum kontrolü

```bash
./scripts/fixedwing/status.sh
```

Script:

- ArduPlane/JSBSim supervisor PID'sini
- UnrealEditor PID'sini
- TCP `5800`
- UDP `14550`, `14551`, `14552` ve `5600`
- current run dizinini

raporlar. JSBSim'in `5505`, `5544` ve `5545` portlarını ayrıca görmek için:

```bash
ss -lntup | grep -E ':(5505|5544|5545|5800)\b'
```

UDP output'ta bir receiver yokken UDP satırının `FREE` görünmesi her zaman
MAVProxy'nin çalışmadığı anlamına gelmez. Heartbeat kabulü ilgili istemci
üzerinden ayrıca yapılmalıdır.

## Otomatik mission round-trip ve uçuş runner'ı

Mission Planner'dan bağımsız regression endpoint'i UDP `14552`'dir.
Yalnız mission upload/readback için:

```bash
/home/enes/venv-ardupilot/bin/python \
    scripts/fixedwing/run_mission.py \
    --connect udpin:127.0.0.1:14552 \
    --upload-only
```

Bu yol canonical mission'ı yükler, tekrar okur ve semantic olarak
karşılaştırır. Tam Scenario A runner'ı `--upload-only` olmadan arm/AUTO ve
uçuş kabulünü dener:

```bash
/home/enes/venv-ardupilot/bin/python \
    scripts/fixedwing/run_mission.py \
    --connect udpin:127.0.0.1:14552
```

Pinned Scenario A girdileriyle üç doğrulanmış run 3/3 PASS olmuştur:
`20260727T085715Z`, `20260727T090732Z` ve `20260727T091729Z`.
Birbirine eş girdiler ve ölçüm varyansı
`artifacts/regression/scenario-a-3x-final` altında raporlanır. Bu sonuç yeni
bir çalıştırmayı otomatik olarak PASS yapmaz; her run'ın `summary.json`,
failure reason'ları ve fiziksel telemetry ölçütleri ayrıca incelenmelidir.

## GStreamer test pattern

User-local codec ortamı script tarafından otomatik eklenir. Gönderici
ve alıcı ayrı terminallerde foreground çalışır:

```bash
./scripts/fixedwing/video_receive.sh
```

```bash
./scripts/fixedwing/video_test_pattern.sh
```

Pipeline:

- 1280x720, 30 FPS test pattern
- `x264enc`, zero-latency, 4 Mbps
- bounded/leaky queue
- RTP/H.264 → UDP `127.0.0.1:5600`
- aynı encoded akış → `<run-dir>/camera-test-pattern.mp4`

Kaydı düzgün finalize etmek için `Ctrl+C` ile durdurun. x264 encode ve MP4
kayıt doğrulanmıştır. Yerel `openh264dec` alıcısı test pattern ve native UE
göndericisiyle 1280x720/30 FPS hedefinde doğrulanmıştır. Alıcı, 2 MiB UDP
socket buffer ve 50 ms `rtpjitterbuffer` kullanır; drop-old-frame kuyruğu
RTP paketlerini parçalamaması için decode sonrasında ve iki frame ile
sınırlıdır.

Mission Planner GUI içindeki `appsink` gösterimi run `20260727T094339Z`
içinde işlevsel olarak doğrulanmıştır. Kanıtlar:

- `artifacts/runs/20260727T094339Z/mission-planner-video-bridge-console.log`
- `artifacts/runs/20260727T094339Z/screenshots/mission-planner-native-video-pass.png`
- `artifacts/runs/20260727T094339Z/screenshots/mission-planner-gimbal-command-pass.png`

Bridge logu 1280x720 frame `1`'den `8400`'e ilerler. Bu işlevsel video
PASS sonucudur; kalibre edilmiş latency, dropped-frame sayısı veya
sürdürülebilir 30 FPS performans sonucu değildir.

## Artifact'ler

Run ID UTC `YYYYMMDDTHHMMSSZ` biçimindedir. Current run:

```bash
readlink -f "${XDG_RUNTIME_DIR:-/tmp}/airsim-fixedwing-$(id -u)/current-run"
```

Launcher'ın doğrudan ürettiği dosyalar:

```text
artifacts/runs/<run-id>/
  airsim.commit
  ardupilot.commit
  jsbsim.commit
  mission.waypoints
  parameters-overlay.parm
  sitl.log
  sitl/
  screenshots/
  unreal.log                 # editor başlatıldıysa
  camera-test-pattern.mp4    # video test çalıştırıldıysa
```

Acceptance akışının ayrıca üretmesi veya toplaması gereken dosyalar:

```text
mission-readback.waypoints
parameters.param
telemetry.tlog
telemetry.csv
video-stream.log
camera-metadata.csv
camera-recording.mp4
mission-planner-video-bridge-console.log
mission-planner-postfix-smoke.log
gimbal-live-integration.json
screenshots/
  mission-planner-native-video-pass.png
  mission-planner-gimbal-command-pass.png
environment.json
acceptance-report.md
summary.json
```

Eksik artifact'lerle tam görev PASS sayılmaz. JSBSim v1.3.1 headless smoke
kanıtı:

```text
artifacts/dependency-validation/
  jsbsim-v1.3.1-ardupilot-1511f271/
    validation-report.md
    smoke-summary-final.json
```

## Acceptance sırası

1. `check_dependencies.sh` hatasız tamamlanır.
2. `start_sitl.sh` ve heartbeat/finite-state kontrolü yapılır.
3. Mission upload/readback semantic karşılaştırması geçer.
4. Mission Planner UDP bağlantısı ve tam parameter download doğrulanır.
5. Unreal PIE'de UDP `14551`, pose, stale-state ve physics-free pawn doğrulanır.
6. Test-pattern RTP decode ve Mission Planner video doğrulanır; HUD bridge
   frame sayacının ilerlediği ve canlı görüntünün ekranda değiştiği görülür.
7. Scenario A AUTO görevi çalıştırılır.
8. Kalkış, en az 60 m AGL, 60 sim-second observation, explicit landing
   sequence, touchdown, rollout ve disarm fiziksel telemetry ile doğrulanır.
9. Aynı scenario en az üç kez çalıştırılır ve varyans raporlanır.

Mission item tamamlandı mesajı tek başına güvenli iniş kanıtı değildir.

## Kapatma

```bash
./scripts/fixedwing/stop.sh
./scripts/fixedwing/status.sh
```

`stop.sh`, yalnız kendi PID dosyalarında kayıtlı UnrealEditor ve
`sim_vehicle.py` süreçlerini durdurur. Önce `SIGINT`, on saniye sonra
gerekirse `SIGTERM` kullanır ve PID command line kimliğini kontrol eder.
Varsayılan hedef `all`'dır. Yalnız bir managed session kapatılacaksa
`./scripts/fixedwing/stop.sh sitl` veya
`./scripts/fixedwing/stop.sh unreal` kullanılabilir. Başlatma rollback'leri
bu hedefleri kullanarak daha önce açılmış bağımsız session'a dokunmaz.

Mission Planner kapanmadan önce **Flight Data** HUD'a sağ tıklayıp
**Video → GStreamer Stop** seçilmelidir. Sonra pencere normal GUI kapatma
yoluyla kapatılır. Doğrulanmış run'da bu sıra GStreamer pipeline'ını
`NULL` state'ine geçirmiş, tlog/rlog dosyalarını sıralamış ve Mission
Planner'ı exit code `0` ile sonlandırmıştır.

Foreground `video_test_pattern.sh` ve `video_receive.sh` süreçleri
`Ctrl+C` ile durdurulmalıdır; `stop.sh` bunları yönetmez.

## Bilinen sınırlamalar ve sorun giderme

### JSBSim başlamıyor

```bash
./scripts/fixedwing/check_dependencies.sh
tail -n 100 "$(readlink -f "${XDG_RUNTIME_DIR:-/tmp}/airsim-fixedwing-$(id -u)/current-run")/sitl.log"
```

Script, `JSBSim` executable'ını öncelikle
`/home/enes/Projects/jsbsim/build/src/JSBSim` altında arar.

### Port kullanımda

```bash
./scripts/fixedwing/status.sh
ss -lntup | grep -E ':(5505|5545|5800)\b'
ss -lunp  | grep -E ':(5544|14550|14551|14552|5600)\b'
```

Başka bir process otomatik öldürülmez. Özellikle sabit Rascal TCP `5505`
portu ikinci bir JSBSim instance'ına izin vermez.

### Arm reddediliyor

Headless smoke sırasında estimator başlangıcında `Gyros inconsistent`
görülmüş, daha sonra EKF/GPS yerleşince normal arm başarılı olmuştur.
Arming checks bypass edilmemelidir. Mission veya parameter kaynaklı başka
bir pre-arm hata varsa mesaj kaydedilmeli ve hata düzeltilmeden AUTO'ya
geçilmemelidir.

### Mission Planner açılıyor ama bazı özellikler hata veriyor

Mission Planner'ın resmî dağıtımı Windows odaklıdır. Ubuntu/Mono startup
logunda GDAL native wrapper ve bazı örnek/opsiyonel plugin'ler için uyarılar
gözlenmiştir. Bu uyarılar UDP telemetri, parameter download ve canlı
GStreamer video kabulünü engellememiştir; GDAL ve uyarı veren opsiyonel
plugin özellikleri yine de doğrulanmış sayılmaz.

Eski logda şu hata görülürse launcher'daki `mcs` wrapper kurulumu eksiktir:

```text
dirname: not found
exec: //bin/mono: not found
```

Normal başlatıcıyı yeniden çalıştırın; hash uyuşmazlığı halinde script'in
verdiği hatayı inceleyin. `mission-planner-postfix-smoke.log` doğrulanmış
wrapper ile bu iki hatayı üretmemiştir.

### Video görüntülenmiyor

```bash
source scripts/fixedwing/gstreamer_env.sh
gst-inspect-1.0 x264enc
gst-inspect-1.0 avdec_h264
gst-inspect-1.0 openh264dec
```

`x264enc`, MP4 mux, yerel `openh264dec` alıcısı ve Mission Planner
`appsink` görüntüsü doğrulanmıştır. Mission Planner görüntüsünde sorun
varsa HUD bridge frame sayacını ayrıca kontrol edin:

```bash
rg 'FixedWingVideoBridge' \
  artifacts/runs/20260727T094339Z/mission-planner-video-bridge-console.log
```

`udpsrc` ile `rtph264depay` arasına küçük bir leaky queue eklemeyin; RTP
paketlerini eksilterek karelerin decode edilmesini engelleyebilir.

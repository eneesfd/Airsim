# Mission Planner Sabit Kanat Operatör Rehberi

Bu rehber, native Ubuntu 24.04 üzerinde çalışan ArduPlane/JSBSim stack'ine
Mission Planner ile bağlanmak, canonical görevi yazıp geri okumak, görevi
işletmek ve log/video kanıtlarını toplamak için hazırlanmıştır.

## Mevcut doğrulama durumu

- Mission Planner sürümü: `1.3.9384.38258`
- Runtime: user-local Mono `6.8.0.105`
- Başlatıcı: `scripts/fixedwing/mission_planner.sh`
- Doğrulanan: `MainV2`, UDP `14550` fixed-wing telemetri, MAVLink2/FTP
  parameter download ve RTP/H.264 UDP `5600` native UE canlı video
- Doğrulanan: otomatik MAVLink gimbal komutunun ArduPilot servo output,
  UE kamera ve Mission Planner görüntüsüne yansıması
- Henüz doğrulanmayan: GUI mission `Write WPs` / `Read WPs` round-trip,
  Mission Planner GUI payload/gimbal kontrolü ve GUI üzerinden arm/AUTO uçuş

Video işlevsel PASS'tir; kalibre edilmiş latency ve sürdürülebilir 30 FPS
performans kabulü değildir. Aşağıdaki mission adımları aynı zamanda açık
kalan operatör kabul prosedürüdür.

## Mission Planner'ı başlatma

Önce ArduPlane/JSBSim:

```bash
cd /home/enes/Projects/AirSim
./scripts/fixedwing/check_dependencies.sh
./scripts/fixedwing/start_sitl.sh
./scripts/fixedwing/status.sh
```

Ardından ayrı terminalde:

```bash
./scripts/fixedwing/mission_planner.sh -port UDP -baud 14550
```

Tam UE görselleştirmesi de kullanılacaksa stack şu şekilde başlatılabilir:

```bash
./scripts/fixedwing/start_all.sh
```

Unreal Editor açıldıktan sonra PIE için **Play** düğmesine basılmalıdır.

`mission_planner.sh`, Mission Planner ZIP kurulumunu
`~/.local/opt/mission-planner/app` altında, Mono'yu
`~/.local/opt/mono/root` altında bekler ve gerekli `MONO_*`,
`LD_LIBRARY_PATH` ve certificate environment değerlerini hazırlar.
Her başlatmada:

1. `config.xml` içinde UDP `14550` MAVLink ve UDP `5600` video AutoConnect
   girdilerini doğrular; `14551` portunu yalnız UE bridge için ayırır.
2. Mission Planner'ın Linux GStreamer keşfinin bilinen hatalı
   `PATH=/usr/lib/bin;/usr/lib/lib;...` ve
   `GST_PLUGIN_PATH=/usr/lib/lib` atamalarını exact-value environment
   guard ile engeller.
3. Hash-pinlenmiş glibc SkiaSharp 2.88.8 native asset'ini doğrular.
4. User-local Mono `mcs` wrapper'ını dış `dirname` komutu gerektirmeyen
   hash-korumalı sürümle doğrular.
5. `scripts/fixedwing/mission_planner_plugins/fixedwing-video-bridge.cs`
   kaynağını DLL olarak derleyip Mission Planner plugin dizinine kurar.

Değişiklikler user-local `~/.local/opt` ve proje dependency cache alanıyla
sınırlıdır. Installer yalnız bilinen SHA-256 değerlerini değiştirir;
bilinmeyen yerel dosyada durur.

## MAVLink bağlantısı

MAVProxy, Mission Planner için MAVLink'i şu endpoint'e gönderir:

```text
UDP 127.0.0.1:14550
```

Mission Planner'da:

1. Sağ üst bağlantı listesinden `UDP` seçin.
2. **CONNECT** düğmesine basın.
3. Sorulduğunda local port olarak `14550` girin.
4. Parameter download tamamlanana kadar mission, mode veya arm komutu vermeyin.
5. **Flight Data** ekranında aşağıdakileri doğrulayın:
   - Vehicle type fixed-wing
   - Firmware ArduPlane 4.7.0
   - System ID `1`
   - Heartbeat ve HUD verileri güncel
   - GPS, EKF ve home state hazır

Mission Planner bazı sürümlerde UDP `14550` trafiğini otomatik algılayabilir.
Aynı portu iki Mission Planner instance'ı veya başka bir receiver bind
etmemelidir.

Başlatıcı `-port UDP -baud 14550` ile çağrılsa bile Mono sürümü açılışta
**Listen Port** iletişim kutusunu gösterebilir. Kutuda `14550` yazıyorsa
değeri değiştirmeden **Enter** tuşuna basın. Doğrulanmış logda
`Open port with UDP14550 14550`, fixed-wing system `1/1`,
`Done open 1 1`, `ArduPlane V4.7.0 (1511f271)` ve `getParamList 1 1`
sırası görülmüştür.

Bağlantı sorunu için:

```bash
./scripts/fixedwing/status.sh
ss -lunp | grep -E ':14550\b'
tail -n 100 "$(readlink -f "${XDG_RUNTIME_DIR:-/tmp}/airsim-fixedwing-$(id -u)/current-run")/sitl.log"
```

## Canonical mission ve source of truth

Mission tanımının source of truth dosyası:

```text
missions/specs/fixedwing_baseline.yaml
```

Mission Planner'ın açtığı generated dosya:

```text
missions/mission-planner/fixedwing_baseline.waypoints
```

İnsan tarafından okunabilir generated metadata:

```text
missions/mission-planner/fixedwing_baseline.metadata.json
```

`start_sitl.sh`, her run başında YAML spec'ten `.waypoints` dosyasını
yeniden üretir ve run dizinine `mission.waypoints` adıyla kopyalar.
Mission Planner'da yapılan kalıcı bir değişiklik doğrudan generated
`.waypoints` dosyasında bırakılmamalıdır; değişiklik YAML spec'e taşınmalı,
mission yeniden üretilmeli ve test edilmelidir.

Manuel üretim ve unit test:

```bash
/home/enes/venv-ardupilot/bin/python \
    missions/generate_mission.py \
    missions/specs/fixedwing_baseline.yaml \
    missions/mission-planner/fixedwing_baseline.waypoints

/home/enes/venv-ardupilot/bin/python -m unittest \
    tests/fixedwing/test_generate_mission.py
```

## Baseline mission yapısı

| Seq | Mission Planner command | Amaç | Relative altitude |
| ---: | --- | --- | ---: |
| 0 | HOME | Runway threshold / geodetic origin | 583 m MSL |
| 1 | TAKEOFF | Runway takeoff, 10° pitch seed | 60 m |
| 2 | WAYPOINT | Climb-out | 80 m |
| 3 | WAYPOINT | Transit başlangıcı | 100 m |
| 4 | WAYPOINT | Observation alanı girişi | 100 m |
| 5 | LOITER_TIME | 60 saniye gözlem, 100 m radius | 100 m |
| 6 | WAYPOINT | Observation alanı çıkışı | 100 m |
| 7 | WAYPOINT | Return | 80 m |
| 8 | DO_LAND_START | Explicit landing sequence başlangıcı | 60 m |
| 9 | WAYPOINT | Downwind | 60 m |
| 10 | WAYPOINT | Base | 60 m |
| 11 | WAYPOINT | Final intercept | 60 m |
| 12 | LAND | Runway touchdown hedefi | 0 m |

Temel geometri:

- HOME: `-35.363261, 149.165230, 583 m MSL`
- Runway heading: `0° true`, kuzey
- Altitude reference: relative home
- Zero wind ve simulation speedup 1
- Aircraft model: JSBSim Rascal

Rastgele waypoint koordinatı kullanılmamalıdır. Bearing/runway-frame
geometrisi YAML spec ve generator tarafından hesaplanır.

## Mission yükleme ve kaydetme

1. **FLIGHT PLAN** ekranına geçin.
2. Haritaya sağ tıklayın.
3. **File Load/Save → Load WP File** seçin.
4. `missions/mission-planner/fixedwing_baseline.waypoints` dosyasını açın.
5. Altitude mode'un `Relative` olduğunu doğrulayın.
6. Seq `0–12`, command sırası, HOME, loiter süresi/radius ve landing
   sequence'i metadata dosyasıyla karşılaştırın.
7. Operatör kopyası gerekiyorsa **File Load/Save → Save WP File** ile
   current run dizinine kaydedin.

Mission sıfırdan GUI ile hazırlanacaksa:

- HOME runway threshold'a ayarlanır.
- TAKEOFF, WAYPOINT, LOITER_TIME, DO_LAND_START ve LAND komutları yukarıdaki
  sırada eklenir.
- `LOITER_TIME` süresi `60 s`, radius `100 m` olmalıdır.
- `DO_LAND_START`, downwind/base/final/LAND dizisi korunmalıdır.
- Mission kaydedildikten sonra aynı değerler YAML spec'e aktarılmadan
  canonical değişiklik olarak commit edilmemelidir.

İlk baseline mission artifact'ında geofence ve rally point henüz generated
değildir. Bunlar varmış veya doğrulanmış gibi raporlanmamalıdır.

## Write WPs ve Read WPs

Mission Planner'daki operatör round-trip:

1. Bağlantı ve tam parameter download tamamlanmış olmalıdır.
2. Yüklenen mission listesi son kez görsel olarak kontrol edilir.
3. **Write WPs** seçilir.
4. Mission upload başarı bildirimi beklenir.
5. **Read WPs** seçilerek mission autopilot'tan tekrar alınır.
6. Readback mission, current run dizinine
   `mission-readback.waypoints` adıyla kaydedilir.
7. Expected ve readback, aşağıdaki otomatik comparator ile aynı kurallarla
   karşılaştırılır:
   - Item count, sequence, command, frame ve autocontinue exact
   - `param1..param4` toleransı `1e-3`
   - Latitude/longitude toleransı `5e-6°`
   - Altitude toleransı `0.05 m`
   - Sequence `0` canlı EKF HOME yüksekliği için tolerans `1.0 m`
   - `LOITER_TIME` ve `LAND` alanları, ArduPilot mission storage
     normalizasyonundan sonra karşılaştırılır

Yalnız Mission Planner listesinin ekranda görünmesi autopilot'a yazıldığını
kanıtlamaz. `Read WPs` ve semantic comparison olmadan round-trip PASS verilmez.

Mission Planner'dan bağımsız otomatik karşılaştırma:

```bash
/home/enes/venv-ardupilot/bin/python \
    scripts/fixedwing/run_mission.py \
    --connect udpin:127.0.0.1:14552 \
    --upload-only
```

Bu regression yolu Mission Planner operatör testinin yerine geçmez; aynı
canonical mission'ın otomatik test karşılığıdır.

## Preflight, Arm ve AUTO

Scenario A otomatik runner ile 3/3 PASS olmuştur; aynı görevin Mission
Planner GUI üzerinden arm/AUTO operatör akışı henüz kabul edilmemiştir.
Operatör aşağıdaki kontrolleri tamamlamadan AUTO başlatmamalıdır:

- Scenario A: zero wind, speedup 1
- Runway ve HOME geometri kontrolü
- Mission write/read semantic match
- GPS, EKF, home ve airspeed state hazır
- Throttle sıfır ve uçak stationary
- Mode MANUAL veya güvenli ground mode
- Pre-arm hata mesajı yok
- Telemetry/HUD stale değil
- Run artifact dizini ve loglar yazılabilir

Önerilen operatör sırası:

1. MANUAL mode'u seçin ve mode değişikliğini heartbeat/HUD ile doğrulayın.
2. **Arm/Disarm** ile arm komutu verin.
3. Armed state doğrulanmadan AUTO'ya geçmeyin.
4. AUTO mode'u seçin ve mode değişikliğini doğrulayın.
5. Mission item `1` TAKEOFF ile ilerlemeyi izleyin.

Estimator başlangıcındaki erken bir denemede `Gyros inconsistent` görülmüş,
EKF/GPS yerleşince normal arm başarılı olmuştur. Arming checks bypass
edilmemelidir. Başka bir pre-arm hata görülürse mesaj loglanmalı, parametre
ve mission nedeni düzeltilmeden uçuşa devam edilmemelidir.

Görev boyunca izlenecek asgari değerler:

- Armed state ve flight mode
- Current mission sequence
- Relative altitude
- Airspeed ve groundspeed
- Heading ve waypoint mesafesi
- Roll/bank
- Landing sırasında sink rate
- Touchdown konumu ve rollout groundspeed

Mission complete mesajı tek başına landing PASS değildir. Touchdown runway
içinde olmalı, kabul edilebilir vertical speed görülmeli, araç rollout
sonunda düşük groundspeed ile durmalı ve disarm olmalıdır.

## Görev takibi ve abort

TAKEOFF, climb, transit, observation ve landing sequence harita/HUD üzerinden
izlenmelidir. Beklenmeyen mode, stale telemetry, kontrolsüz bank, airspeed
envelope ihlali veya landing instability durumunda görev PASS olarak
işaretlenmez.

İlk mission'da otomatik go-around kabulü henüz doğrulanmamıştır. Operatör,
doğrulanmamış bir landing abort davranışına güvenmemeli; simülasyonu güvenli
mode'a alıp run'ı FAIL olarak kapatmalı ve logları korumalıdır.

## Telemetry ve DataFlash logları

Mission Planner bağlantı kurulduğunda telemetry `.tlog` üretir. Log
konumu **CONFIG/Tuning → Planner** ayarından kontrol edilmelidir.

Mission Planner'da:

- **Flight Data → Telemetry Logs** ile tlog playback yapılabilir.
- **Flight Data → DataFlash Logs** ile ArduPilot logları incelenebilir.

SITL DataFlash dosyaları current run altında:

```text
<run-dir>/sitl/logs/
```

Run sonunda en az şu dosyalar toplanmalıdır:

```text
mission.waypoints
mission-readback.waypoints
parameters.param
telemetry.tlog
sitl.log
sitl/logs/*.BIN
unreal.log
summary.json
acceptance-report.md
```

Current run:

```bash
readlink -f "${XDG_RUNTIME_DIR:-/tmp}/airsim-fixedwing-$(id -u)/current-run"
```

## Mission Planner canlı video

### Doğrulanmış göndericiler

Test pattern için ayrı terminalde:

```bash
cd /home/enes/Projects/AirSim
./scripts/fixedwing/video_test_pattern.sh
```

Bu script 1280x720/30 FPS test pattern'i `x264enc` ile encode eder,
RTP/H.264 olarak UDP `5600`'e yollar ve aynı encoded akışı current run'a
`camera-test-pattern.mp4` olarak kaydeder. Encode ve MP4 kayıt doğrulanmıştır.
Script foreground çalışır; `Ctrl+C`, GStreamer EOS göndererek MP4 dosyasını
düzgün finalize eder.

Native UE fixed-wing kamera göndericisi de 1280x720 BGRA frame'leri H.264
olarak RTP/UDP `127.0.0.1:5600` hedefine iletir. Run
`20260727T094339Z` içinde Mission Planner bu gerçek UE akışını almıştır.

### Mission Planner GStreamer kaynağı

`mission_planner.sh`, aşağıdaki doğrulanmış pipeline'ı `config.xml`
AutoConnect girdisine yazar ve UDP `5600` videosunu açar:

```text
udpsrc port=5600 buffer-size=2097152 caps="application/x-rtp,media=(string)video,encoding-name=(string)H264,payload=(int)96,clock-rate=(int)90000"
! rtpjitterbuffer latency=50 drop-on-latency=true
! rtph264depay
! h264parse
! openh264dec
! queue max-size-buffers=2 max-size-bytes=0 max-size-time=0 leaky=downstream
! videoconvert
! video/x-raw,format=BGRA
! appsink name=outsink sync=false drop=true max-buffers=1
```

Manuel yeniden başlatma gerekirse **Flight Data** HUD'a sağ tıklayıp
**Video → Set GStreamer Source** ile aynı pipeline girilebilir.
`appsink name=outsink` Mission Planner entegrasyonu için gereklidir.

`udpsrc` ile `rtph264depay` arasına küçük ve leaky bir `queue` koymayın.
Bu noktadaki buffer'lar video karesi değil RTP paketidir; iki buffer'lık
kuyruk tek bir 720p kareyi oluşturan paketlerin çoğunu düşürebilir. Paket
jitter'ı depayloader'dan önce `rtpjitterbuffer` ile yönetilir, eski kare
düşürme ise decoder'dan sonraki frame-level kuyrukta yapılır.

Yerel GStreamer `openh264dec` alıcısı hem test pattern hem native UE
göndericisiyle 1280x720/30 FPS hedefinde doğrulanmıştır. Mission Planner
`appsink` pipeline'ı da run `20260727T094339Z` içinde işlevsel olarak
doğrulanmıştır:

- [`mission-planner-video-bridge-console.log`](../artifacts/runs/20260727T094339Z/mission-planner-video-bridge-console.log)
  `copied frame 1` kaydından `copied frame 8400` kaydına ilerler.
- [`mission-planner-native-video-pass.png`](../artifacts/runs/20260727T094339Z/screenshots/mission-planner-native-video-pass.png)
  native UE görüntüsünü Mission Planner telemetri/HUD overlay'iyle gösterir.
- [`mission-planner-gimbal-command-pass.png`](../artifacts/runs/20260727T094339Z/screenshots/mission-planner-gimbal-command-pass.png)
  MAVLink gimbal komutundan sonraki değişmiş kamera yönünü gösterir.

Mission Planner'ın callback bitmap'i GStreamer buffer unmap edildikten
sonra geçerli kalmadığı için `fixedwing-video-bridge.dll` her BGRA frame'i
sahipli bitmap'e kopyalar. Önceki HUD bitmap'i dispose edilir; GStreamer
frame queue iki, `appsink` bir frame ile bounded/drop-old yapıdadır.
Bu sonuç görüntünün işlevsel ve kuyruğun sınırlı olduğunu doğrular.
Kalibre edilmiş latency, CPU/GPU yükü, dropped-frame ölçümü veya
sürdürülebilir 30 FPS performans kabulü değildir.

Kontrol:

```bash
source scripts/fixedwing/gstreamer_env.sh
gst-inspect-1.0 x264enc
gst-inspect-1.0 openh264dec
rg 'FixedWingVideoBridge' \
  artifacts/runs/20260727T094339Z/mission-planner-video-bridge-console.log
```

Video stream kaybı mission veya autopilot'u durdurmamalıdır. Video kaybı
ayrı bir payload/stream failure olarak loglanır.

## Gimbal komut yolu

ArduPilot servo-mount backend'i şu kanalları kullanır:

| Eksen | Servo function | Kanal | PWM aralığı |
| --- | ---: | ---: | ---: |
| Yaw | `Mount1Yaw` (`6`) | 9 | 1100–1900 |
| Pitch | `Mount1Pitch` (`7`) | 10 | 1100–1900 |
| Roll | `Mount1Roll` (`8`) | 11 | 1100–1900 |

Canlı acceptance komutu automation endpoint'i UDP `14552` üzerinden
gönderilmiştir. Aynı test current run'a şu komutla yazılabilir:

```bash
run_dir="$(
  readlink -f \
    "${XDG_RUNTIME_DIR:-/tmp}/airsim-fixedwing-$(id -u)/current-run"
)"
/home/enes/venv-ardupilot/bin/python \
  scripts/fixedwing/verify_gimbal.py \
  --connect udpin:127.0.0.1:14552 \
  --output "${run_dir}/gimbal-live-integration.json"
```

Kalıcı kanıt
[`gimbal-live-integration.json`](../artifacts/runs/20260727T094339Z/gimbal-live-integration.json)
içindedir: `DO_MOUNT_CONTROL` için gözlenen PWM `1610/1481/1553`,
`DO_GIMBAL_MANAGER_PITCHYAW` için `1344/1223/1608` olmuştur. UE logu
bu değerleri sırasıyla yaklaşık `yaw=24.75°, pitch=-32.85°` ve
`yaw=-35.10°, pitch=-71.55°` olarak uygulamıştır.

Bu test otomatik MAVLink komutu → ArduPilot servo output → UE kamera →
Mission Planner canlı görüntü zincirini doğrular. Komut Mission Planner
payload/gimbal GUI'sinden gönderilmemiştir; Mission Planner GUI kontrolü
ayrı operatör kabulüdür.

`CAM1_TYPE=0` olduğundan ArduPilot photo-trigger backend'i yoktur.
Canlı video ve başarılı gimbal hareketi,
`MAV_CMD_IMAGE_START_CAPTURE`, `DO_SET_CAM_TRIGG_DIST` veya başka fotoğraf
trigger komutlarının desteklendiği anlamına gelmez.

## Ubuntu/Mono bilinen sınırlamaları

Mission Planner'ın resmî dağıtımı Windows odaklıdır; bu proje user-local
Mono ile native Ubuntu üzerinde çalıştırmaktadır. Startup sırasında:

- GDAL native wrapper yükleme uyarıları
- Bazı örnek veya opsiyonel plugin'lerde compile/native dependency uyarıları
- Bazı online isteklerde Mono TLS certificate doğrulama uyarıları

gözlenmiştir. Bu uyarılara rağmen UDP telemetri, MAVLink2/FTP parameter
download ve GStreamer canlı video doğrulanmıştır. GDAL, uyarı veren
opsiyonel plugin'ler ve bütün online map özellikleri ayrıca acceptance
testinden geçmeden doğrulanmış sayılmaz.

Mission Planner'ın managed GStreamer kodu Mono child process `PATH`
değerini Windows biçiminde bozabildiğinden launcher user-local `mcs`
wrapper'ını dış `dirname` komutu kullanmayacak şekilde hash-korumalı
günceller. Düzeltme sonrası
[`mission-planner-postfix-smoke.log`](../artifacts/runs/20260727T094339Z/mission-planner-postfix-smoke.log)
temayı eski `dirname: not found` / `//bin/mono: not found` hatası olmadan
yüklemiş, bridge DLL'i yüklemiş, UDP telemetriye bağlanmış ve exit code
`0` ile tamamlanmıştır.

Mission Planner logu:

```text
~/.local/opt/mission-planner/app/Mission Planner/MissionPlanner.log
```

## Kapatma

Önce **Flight Data** HUD'a sağ tıklayıp
**Video → GStreamer Stop** seçin. Ardından Mission Planner penceresini
normal GUI kapatma yoluyla kapatın. Doğrulanmış run'da bu sıra pipeline'ı
`PLAYING → PAUSED → READY → NULL` geçişiyle kapatmış,
`Gstreamer Exit`, `MainV2_FormClosed` kayıtlarını üretmiş, tlog/rlog
dosyalarını sıralamış ve process'i exit code `0` ile sonlandırmıştır.

Ardından:

```bash
cd /home/enes/Projects/AirSim
./scripts/fixedwing/stop.sh
./scripts/fixedwing/status.sh
```

`stop.sh`, Mission Planner veya foreground GStreamer süreçlerini yönetmez.
Video scriptleri `Ctrl+C` ile ayrıca kapatılmalıdır.
Yalnız SITL ya da Unreal kapatılacaksa sırasıyla `stop.sh sitl` ve
`stop.sh unreal` hedefleri kullanılabilir; argümansız çağrı ikisini de
ownership kontrolüyle kapatır.

## Resmî kaynaklar

- [Mission Planner installation](https://ardupilot.org/planner/docs/mission-planner-installation.html)
- [Connect Mission Planner to an autopilot](https://ardupilot.org/plane/docs/common-connect-mission-planner-autopilot.html)
- [Planning a mission with waypoints and events](https://ardupilot.org/plane/docs/common-planning-a-mission-with-waypoints-and-events.html)
- [Mission Planner live video](https://ardupilot.org/planner/docs/live-video.html)
- [Mission Planner telemetry logs](https://ardupilot.org/planner/docs/mission-planner-telemetry-logs.html)

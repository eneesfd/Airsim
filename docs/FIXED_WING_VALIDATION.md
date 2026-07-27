# Sabit Kanat Doğrulama Kaydı

Bu belge, 27 Temmuz 2026 tarihinde üretilen repository run artifact'leri
ve final host QA loglarına dayanır. `/tmp` altındaki kanıtlar aşağıda
geçici olarak açıkça işaretlenir. Bir hedefi planlandığı için değil,
kanıt onu karşıladığı ölçüde PASS olarak işaretler.

## Sonuç özeti

| Kapsam | Durum | Kanıt |
| --- | --- | --- |
| ArduPlane + JSBSim Scenario A | **PASS, 3/3** | Run `20260727T085715Z`, `20260727T090732Z`, `20260727T091729Z` |
| Üç-run girdi tutarlılığı ve varyans | **PASS** | [`scenario-a-3x-final`](../artifacts/regression/scenario-a-3x-final/acceptance-report.md) |
| ArduPilot servo-mount MAVLink komutları | **PASS** | [`20260727T093752Z/gimbal-integration.json`](../artifacts/runs/20260727T093752Z/gimbal-integration.json) |
| Scenario A run-3 native UE RTP/H.264 → yerel decoder | **Tarihsel işlevsel decode; 30 FPS performans kabulü yok** | [`video-stream.log`](../artifacts/runs/20260727T091729Z/video-stream.log) |
| Mission Planner UDP telemetri ve parameter download | **PASS** | [`mission-planner-video-bridge-console.log`](../artifacts/runs/20260727T094339Z/mission-planner-video-bridge-console.log) |
| Mission Planner RTP/H.264 canlı UE videosu | **İşlevsel PASS; latency ve sürdürülebilir 30 FPS ölçümü açık** | [`mission-planner-native-video-pass.png`](../artifacts/runs/20260727T094339Z/screenshots/mission-planner-native-video-pass.png), [`mission-planner-video-bridge-console.log`](../artifacts/runs/20260727T094339Z/mission-planner-video-bridge-console.log) |
| Mission Planner v1.1 HUD frame ownership/order stresi | **PASS; 5.400 frame, clean `NULL`/exit 0** | [`mission-planner-ownership-smoke.md`](../artifacts/runs/20260727T110506Z/mission-planner-ownership-smoke.md) |
| MAVLink gimbal komutu → ArduPilot servo → UE kamera → Mission Planner görüntüsü | **PASS, otomatik komut yolu** | [`gimbal-live-integration.json`](../artifacts/runs/20260727T094339Z/gimbal-live-integration.json), [`mission-planner-gimbal-command-pass.png`](../artifacts/runs/20260727T094339Z/screenshots/mission-planner-gimbal-command-pass.png) |
| UE5.5 BlocksEditor build ve automation | **PASS; build + 15/15** | `/tmp/fixedwing-final-automation-report-20260727/index.json` |
| UE + gerçek GStreamer temiz shutdown | **PASS; exit 0, port/process residue yok** | `/tmp/fixedwing-final-shutdown-with-gst-20260727.log` |
| Python regression/unit suite | **PASS; 68/68** | Final repository QA çalıştırması |
| Final host build/dependency/lifecycle QA | **PASS, açık kapsam sınırlarıyla** | [`final-host-qa.md`](../artifacts/qa/final-host-qa.md) |
| Mission Planner GUI mission `Write WPs` / `Read WPs` round-trip | **Manuel kabul bekliyor** | Bu belgede GUI round-trip artifact'i yok |

Scenario A PASS sonucu ArduPlane + JSBSim mission ve fiziksel iniş kabulüne
aittir. Mission Planner telemetri/video ve canlı gimbal doğrulamaları ayrı
run içinde yapılmıştır; bunlar Scenario A'nın üç uçuşuna geriye dönük olarak
dahil edilmez.

## Doğrulanan sürümler ve model

| Bileşen | Doğrulanan değer | Kanıt |
| --- | --- | --- |
| İşletim sistemi | Ubuntu 24.04.4 LTS | Yerel `/etc/os-release` |
| Uçak/autopilot | Rascal, ArduPlane 4.7.0 | Üç Scenario A `summary.json` dosyası |
| ArduPilot | `1511f27194f1dcc3728270883047bdf022b3fd53` | Run metadata ve `ardupilot.commit` |
| JSBSim | 1.3.1, `3b25f25e49b42d0489c04ac805674fc1450ca579` | Run metadata ve `jsbsim.commit` |
| AirSim repository tabanı | `583fcbcad2cfd658aa3473c0c065c629375f1d9d` | Run metadata ve `airsim.commit` |
| Unreal Engine | 5.5.4, changelist 40574608 | Run-3 [`unreal.log`](../artifacts/runs/20260727T091729Z/unreal.log) |
| Mission Planner | 1.3.83, build `1.3.9384.38258` | Canlı video ekran görüntüleri ve console log |
| Mono | 6.8.0.105 | Mission Planner console log |
| GStreamer | 1.24.2 | Yerel bağımlılık doğrulaması ve Mission Planner console log |

Üç regression run'ı aynı commit değerlerini kaydetmiştir. AirSim çalışma
ağacında commit dışı değişiklikler bulunduğundan, commit alanı tek başına
tam kaynak snapshot'ı değildir. Bu nedenle mission ve parameter overlay
hash'leri ile run artifact'leri de korunmalıdır.

## Scenario A uçuş kabulü

Her üç run aşağıdaki ortak kontrolleri geçmiştir:

- 13 mission item yüklenmiş ve semantic readback yapılmıştır.
- Araç arm olmuş, AUTO mission ile kalkmış ve normal görevde beklenmeyen
  flight mode görülmemiştir.
- `LOITER_TIME` tamamlanmış ve gözlem süresi tam 60 sim-second olmuştur.
- Açık landing sequence başlamış, JSBSim ana iniş takımı temasları
  `sitl.log` içinden bulunmuş ve en yakın telemetri örneğiyle
  ilişkilendirilmiştir.
- İnişten sonra disarm ve en az 5 saniyelik sürekli düşük hız hold'u
  görülmüştür.
- Gerekli telemetri türlerinde invalid veya stale örnek raporlanmamıştır.
- `failure_reasons` boş, `termination_reason` değeri
  `completed_disarmed_stopped` olmuştur.

| Run ID | Wall süre (s) | Gözlem (s) | Maks. rel. irtifa (m) | Maks. bank (deg) | Touchdown down speed (m/s) | Touchdown along/cross (m) | Final groundspeed (m/s) |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| [`20260727T085715Z`](../artifacts/runs/20260727T085715Z/summary.json) | 484.956 | 60.000 | 100.598 | 34.949 | -0.070 | 140.193 / 0.100 | 0.033 |
| [`20260727T090732Z`](../artifacts/runs/20260727T090732Z/summary.json) | 484.942 | 60.000 | 100.613 | 34.926 | 0.370 | 143.455 / 0.100 | 0.034 |
| [`20260727T091729Z`](../artifacts/runs/20260727T091729Z/summary.json) | 483.973 | 60.000 | 100.626 | 34.986 | 0.340 | 133.392 / 0.127 | 0.015 |

`touchdown_vertical_speed_down_mps` alanı tabloda artifact'teki işaretiyle
aynen gösterilir; negatif ilk değer sonradan pozitifmiş gibi
yorumlanmamıştır. Güncel acceptance aralığı down-positive eksende
`[-0.5, 3.0] m/s` olarak iki yönlüdür: küçük negatif temas-korelasyon
gürültüsü tolere edilir, büyük negatif/yukarı yönlü örnek ise PASS olamaz.

### Regression tutarlılığı

[`summary.json`](../artifacts/regression/scenario-a-3x-final/summary.json)
üç run için şu girdilerin bire bir aynı olduğunu doğrular:

- `mission.waypoints` SHA-256:
  `3ebd5765f63ef419642c90099a393672902b7a068abfa30a5c6fc94b151406f3`
- `parameters-overlay.parm` SHA-256:
  `db5cface3be8c0e8dd002b4b0d70ada81427fe81e39d5ed897cca694c711094f`

Seçilmiş varyans sonuçları:

| Ölçüm | Minimum | Maksimum | Range |
| --- | ---: | ---: | ---: |
| Mission wall süresi (s) | 483.973 | 484.956 | 0.983 |
| Gözlem süresi (s) | 60.000 | 60.000 | 0.000 |
| Maksimum rel. irtifa (m) | 100.598 | 100.626 | 0.028 |
| Maksimum airspeed (m/s) | 24.124 | 24.139 | 0.015 |
| Minimum normal airspeed (m/s) | 19.276 | 19.394 | 0.118 |
| Maksimum bank (deg) | 34.926 | 34.986 | 0.060 |
| Touchdown cross-track (m) | 0.100 | 0.127 | 0.027 |
| Final groundspeed (m/s) | 0.015 | 0.034 | 0.019 |

## ArduPilot gimbal doğrulaması

Run `20260727T093752Z`, araç disarmed iken ve uçuş mission runner'ından
ayrı çalıştırılmıştır. Parameter readback şu ayrımı doğrulamıştır:

- `MNT1_TYPE=1`: servo mount backend aktiftir.
- `SERVO9_FUNCTION=6`: Mount1Yaw.
- `SERVO10_FUNCTION=7`: Mount1Pitch.
- `SERVO11_FUNCTION=8`: Mount1Roll.
- Uçuş kontrol kanalları 1–4 mount için yeniden atanmamıştır.
- `CAM1_TYPE=0`: ArduPilot camera trigger backend'i yoktur.

Run'ın [`mav.parm`](../artifacts/runs/20260727T093752Z/sitl/mav.parm)
readback'i SERVO1/2/3/4 function değerlerini sırasıyla 4/19/70/21,
SERVO9/10/11 değerlerini ise 6/7/8 olarak kaydeder. Böylece mount
çıkışlarının JSBSim uçuş kontrol kanallarından ayrıldığı runtime
parametreleriyle de görülür.

| Komut | ACK | Baseline PWM 9/10/11 | Beklenen PWM 9/10/11 | Gözlenen PWM 9/10/11 |
| --- | --- | --- | --- | --- |
| `MAV_CMD_DO_MOUNT_CONTROL` (205) | `MAV_RESULT_ACCEPTED` | 1500 / 1500 / 1500 | 1611 / 1482 / 1550 | 1610 / 1482 / 1549 |
| `MAV_CMD_DO_GIMBAL_MANAGER_PITCHYAW` (1000) | `MAV_RESULT_ACCEPTED` | Önceki komutun çıktısı | 1344 / 1222 / 1605 | 1344 / 1222 / 1605 |

Beklenen PWM hesabı servo mount'un roll/pitch earth-frame
stabilizasyonunu ve komut yaw'ına göre AHRS dönüşünü içerir. Rascal yerde
yaklaşık 14 derece nose-up olduğu için stabilize servo açıları doğrudan
MAVLink hedef açılarına eşit değildir.

Bu PASS, ArduPilot mount komutunun servo output üretmesini doğrular. UE
gimbal mesh animasyonu veya Mission Planner'dan UE'ye uçtan uca operatör
kontrolünü doğrulamaz.

### Camera mission command sınırı

`CAM1_TYPE=0` iken gerçek bir `AP_Camera` backend'i oluşmaz:

- `MAV_CMD_IMAGE_START_CAPTURE` başarılı capture üretemez ve ArduPilot
  kaynak davranışında `MAV_RESULT_FAILED` döner.
- Broadcast `MAV_CMD_IMAGE_STOP_CAPTURE` ve
  `MAV_CMD_DO_SET_CAM_TRIGG_DIST` ACK verebilir, fakat backend olmadığı
  için kamera eylemi üretmez.
- UE canlı video transport'u bu trigger komutlarından ayrıdır.

Gimbal entegrasyon testi camera komutu göndermemiştir; unsupported bir
işlev PASS gibi raporlanmamıştır.

## Mission Planner telemetri ve canlı video doğrulaması

Run `20260727T094339Z`, native Ubuntu 24.04 üzerinde Mission Planner
1.3.83/build `1.3.9384.38258`, Mono 6.8.0.105 ve GStreamer 1.24.2 ile
çalıştırılmıştır. MAVProxy'nin Mission Planner'a ayrılmış çıkışı
`UDP 127.0.0.1:14550`, native UE kameranın RTP/H.264 hedefi ise
`UDP 127.0.0.1:5600` olmuştur.

Console kanıtında aşağıdaki sıra görülür:

- Mission Planner `UDP14550` portunu açar, system/component `1/1` fixed-wing
  heartbeat'ini seçer ve ArduPlane 4.7.0 (`1511f271`) algılar.
- MAVLink2/FTP capabilities okunur; `getParamList` ve
  `@PARAM/param.pck?withdefaults=1` transferi tamamlanır. Transfer sonundaki
  `kErrEOF`, dosyanın sonunu bildiren Mission Planner log kaydıdır; bağlantı
  `Done open 1 1` ile tamamlanmıştır.
- Video kaynağı `1280x720` BGRA frame üretir. Bu ilk native UE kabulündeki
  Ubuntu HUD copy bridge
  `copied frame 1` kaydından başlayıp 300-frame aralıklarla en az
  `copied frame 8400` kaydına kadar ilerler.
- [`mission-planner-native-video-pass.png`](../artifacts/runs/20260727T094339Z/screenshots/mission-planner-native-video-pass.png)
  Mission Planner HUD overlay'i altında native UE kamera görüntüsünü,
  güncel fixed-wing telemetrisiyle birlikte gösterir.

Mission Planner'ın GStreamer callback'i yalnız callback süresince geçerli
olan frame buffer'ını verdiği için
[`fixedwing-video-bridge.cs`](../scripts/fixedwing/mission_planner_plugins/fixedwing-video-bridge.cs)
BGRA satırlarını sahipli bir `System.Drawing.Bitmap` içine kopyalar.
Mission Planner'ın stock callback'i önce çalışıp bir önceki sahipli frame'i
dispose eder; plugin'in gecikmeli aboneliği ardından çalışıp geçici
GstBuffer wrapper'ını yeni sahipli kopyayla değiştirir. Null-frame ve plugin
çıkış yolları yalnız hâlâ plugin'e ait olan görüntüyü temizler. Decoder
sonrasındaki GStreamer kuyruğu iki frame, `appsink` ise bir frame ile
sınırlıdır. Bu kanıt,
sınırsız backlog kullanılmadığını ve görüntünün işlevsel olduğunu gösterir.
Kalibre edilmiş end-to-end latency, CPU/GPU yükü ve sürdürülebilir 30 FPS
performans ölçümü değildir.

Final kaynakta kullanılan v1.1 köprü ayrıca ayrı bir ownership/order smoke
testinde 1280x720@30 test pattern ile 3 dakika 8.48 saniye çalışmış ve loglanan
son sayaç 5.400 frame olmuştur. `HUD subscription scheduled` kaydının
`Ubuntu HUD copy bridge ready` kaydından önce gelmesi, plugin callback'inin
Mission Planner stock callback'inden sonra kaydedildiğini doğrular. Fatal
heap/double-free, `ObjectDisposed` veya frame-copy hatası görülmemiş; canlı
HUD yakalamaları değişmiş; pipeline `NULL` ve iki process de exit `0` ile
kapanmıştır. Kalıcı özet ve host log SHA-256 değeri
[`mission-planner-ownership-smoke.md`](../artifacts/runs/20260727T110506Z/mission-planner-ownership-smoke.md)
içindedir. Bu test native UE görüntü kalitesi ya da kalibre edilmiş latency
kabulü değildir.

Kapatma testi, HUD sağ-tık menüsündeki **Video → GStreamer Stop** ardından
normal pencere kapatma ile yapılmıştır. Console log pipeline'ın
`PLAYING → PAUSED → READY → NULL` geçişini, `Gstreamer Exit`,
`MainV2_FormClosing done` ve `MainV2_FormClosed` kayıtlarını içerir; launcher
process'i exit code `0` ile tamamlanmıştır. Mission Planner tlog/rlog
dosyalarını kendi
`~/.local/share/Mission Planner/logs/SITL/FIXED_WING/1/` dizinine taşımıştır.

### Ubuntu uyumluluk katmanı

Mission Planner paketindeki Linux GStreamer keşfi, doğrulanmış
`GST_PLUGIN_PATH` ve `PATH` değerlerini Windows biçimli değerlerle
değiştirebildiği için launcher yalnız bu iki bilinen atamayı engelleyen
küçük bir environment guard yükler. Paket içindeki musl `libSkiaSharp.so`,
yalnız bilinen SHA-256 eşleştiğinde NuGet'ten hash-pinlenmiş glibc
SkiaSharp 2.88.8 asset'iyle değiştirilir.

Mission Planner'ın managed GStreamer yolu child compiler `PATH` değerini de
bozabildiği için user-local Mono `mcs` wrapper'ı dış `dirname` komutuna
gereksinim duymayan hash-korumalı wrapper ile değiştirilmiştir.
[`mission-planner-postfix-smoke.log`](../artifacts/runs/20260727T094339Z/mission-planner-postfix-smoke.log)
eski `dirname: not found` / `//bin/mono: not found` hatalarını üretmeden
temanın yüklenmesini, UDP bağlantısını ve parameter indirmesini gösterir.

GDAL native wrapper ve bazı örnek/opsiyonel plugin derlemeleri için uyarılar
devam etmektedir. Mission Planner'ın resmî dağıtımı Windows odaklıdır; bu
uyarılar doğrulanan telemetri ve video yolunu engellememiştir, fakat GDAL
ve söz konusu opsiyonel plugin özellikleri Ubuntu üzerinde PASS değildir.

## Canlı gimbal komut zinciri

Run `20260727T094339Z` içinde automation istemcisi
`udpin:127.0.0.1:14552` üzerinden iki MAVLink komutu göndermiştir.
[`gimbal-live-integration.json`](../artifacts/runs/20260727T094339Z/gimbal-live-integration.json)
hem ACK'leri hem servo readback'i kaydeder:

| Komut | ACK | Beklenen PWM 9/10/11 | Gözlenen PWM 9/10/11 |
| --- | --- | --- | --- |
| `MAV_CMD_DO_MOUNT_CONTROL` | `MAV_RESULT_ACCEPTED` | 1611 / 1481 / 1554 | 1610 / 1481 / 1553 |
| `MAV_CMD_DO_GIMBAL_MANAGER_PITCHYAW` | `MAV_RESULT_ACCEPTED` | 1344 / 1223 / 1608 | 1344 / 1223 / 1608 |

UE runtime logu `/tmp/fixedwing-servo-gimbal-live.log` içinde:

- Satır 1510–1513, eksik/stale servo telemetry durumunda son güvenli
  `pitch=-30`, `yaw=0` hedefinin korunduğunu ve taze veri geldiğinde
  recovery yapıldığını;
- Satır 1514, ilk komutun `ch9=1610 → yaw=24.75°`,
  `ch10=1481 → pitch=-32.85°` olarak uygulandığını;
- Satır 1515, manager komutunun `ch9=1344 → yaw=-35.10°`,
  `ch10=1223 → pitch=-71.55°` olarak uygulandığını

gösterir. [`mission-planner-gimbal-command-pass.png`](../artifacts/runs/20260727T094339Z/screenshots/mission-planner-gimbal-command-pass.png),
ikinci komuttan sonra Mission Planner'daki canlı kamera yönünün değiştiğini
gösterir. Böylece otomatik MAVLink komutu → ArduPilot servo output → UE
servo-gimbal bridge → RTP/H.264 → Mission Planner HUD zinciri doğrulanmıştır.
Komut Mission Planner'ın kendi gimbal GUI'sinden gönderilmediği için GUI
payload-control kabulü ayrıca açık tutulur.

`CAM1_TYPE=0` değişmemiştir. Bu video/gimbal PASS sonucu fotoğraf trigger
backend'i sağlamaz ve `IMAGE_START_CAPTURE` desteği varmış gibi
yorumlanmamalıdır.

## Önceki UE ve yerel decoder kanıtının sınırı

Scenario A'nın üçüncü run'ında [`unreal.log`](../artifacts/runs/20260727T091729Z/unreal.log):

- `FixedWingVisualPawn_Auto` spawn edildiğini,
- UDP `14551` üzerinde fixed-wing MAVLink pose'un aktif olduğunu,
- 1280x720 native bottom camera'nın başladığını,
- GStreamer'ın ilk BGRA frame'i aldığını

kaydeder.

Aynı run'ın [`video-stream.log`](../artifacts/runs/20260727T091729Z/video-stream.log)
dosyası RTP/H.264 `1280x720`, `30/1` caps'in `openh264dec` tarafından raw
I420 frame'e çözüldüğünü gösterir. Bu, decoder yolunun işlevsel kanıtıdır.
Ancak log 610.8 saniyede yalnız 65 rendered frame raporladığından, bu
artifact sürdürülebilir 30 FPS veya düşük gecikme kabulü değildir.

Bu eski run sonunda AirSim external camera `EndPlay` hatası kaydedilmiştir.
Daha sonraki canlı gimbal run'ının `/tmp/fixedwing-servo-gimbal-live.log`
dosyası `PreExit Game`, `CleanupWorld`, `Game engine shut down` ve
`Object subsystem successfully closed` ile temiz kapanışı kaydeder. Eski
run'ın sınırlı frame-rate ölçümü yeni Mission Planner işlevsel video PASS
sonucuyla geçersiz kılınmaz; performans kapısı hâlâ ayrıdır.

## Final build, automation ve shutdown QA

Final kaynak durumunda:

- UE5.5 `BlocksEditor` build'i PASS olmuştur.
- UE Automation raporu 15/15 test, sıfır warning ve sıfır failure
  kaydetmiştir. Rapor:
  `/tmp/fixedwing-final-automation-report-20260727/index.json`.
- Gerçek GStreamer sender ile final shutdown testi exit code `0` olmuştur.
  `/tmp/fixedwing-final-shutdown-with-gst-20260727.log`, ilk
  3.686.400-byte BGRA frame'in kabulünü, `Game engine shut down`,
  `Object subsystem successfully closed` ve process exit kayıtlarını içerir.
- Kapanıştan sonra Unreal/GStreamer process'i ile UDP `14551` veya `5600`
  port kalıntısı görülmemiştir.
- Durdurulmuş encoder child ile patolojik teardown testi deadlock olmadan
  4.172 saniyede tamamlanmış; bloke pipe yazımı 501 ms deadline'da kesilmiş
  ve encoder sırasıyla EOS, TERM, KILL sınırları içinde sonlandırılmıştır.
- Eksik Unreal executable ile `start_all.sh` negatif testi beklenen exit
  code `1` üretmiş; komutun başlattığı ArduPlane/JSBSim session'ı rollback
  ile temiz kapanmış ve TCP `5800`/ilgili UDP portlarında kalıntı bırakmamıştır.
- Erken çıkan sahte `sim_vehicle.py` ile `start_sitl.sh` iç rollback'i PID
  state/port kalıntısı bırakmadan PASS olmuştur. Normal start ise hazır
  sayılmadan önce `5800`, `5544`, `5545` ve Rascal'ın sabit `5505`
  portlarının tamamını doğrulamış ve sonrasında temiz kapanmıştır.
- Python test suite'i 68/68 PASS olmuştur.
- Shell script syntax kontrolü PASS olmuştur. `shellcheck` kurulu olmadığı
  için shellcheck sonucu üretilmemiş ve PASS gibi raporlanmamıştır.

`/tmp` altındaki final UE QA raporları geçici host artifact'idir; repository
içindeki run artifact'lerinin yerine geçmez. Teslim arşivi hazırlanırken
kalıcı artifact dizinine kopyalanmaları gerekir.

## Açık doğrulamalar

- Mission Planner'da mission oluşturma/kaydetme, `Write WPs`, `Read WPs`
  ve beklenen mission ile manuel karşılaştırma.
- Mission Planner HUD/harita ile tam mission takibi ve log indirme.
- UE fixed-wing pose, coordinate dönüşümü, control-surface animasyonu ve
  camera overlay için tam görev boyunca görsel kabul.
- Mission Planner GUI payload/gimbal kontrolünden UE görselleştirmesine
  uçtan uca operatör testi.
- Sustained 720p30, drop/backlog ve end-to-end latency ölçümü.
- `CAM1_TYPE=0` yerine seçilecek camera backend ile photo trigger kabulü.
- Her camera frame'i en yakın aircraft-state örneğiyle eşleyen
  `camera-metadata.csv` üretimi ve kayıt/telemetri zaman korelasyonu.
- UE pist/runway asset'i, control-surface animasyonları ve fiziksel inişin
  tam görev boyunca UE içinde görsel kabulü.
- `fixedwing_observation.yaml` için placeholder `extends` yerine generator
  tarafından doğrudan çözümlenebilen bağımsız/deklaratif mission spec.
- Geofence, rally, failsafe ve bağlantı/stream kaybı negatif kabul artifact'leri.
- Scenario B ve Scenario C.

## Yeniden doğrulama

Yeni bir flight run ancak kendi `summary.json` dosyası PASS ise kabul
edilir. Üç-run regression raporu şu araçla yeniden üretilebilir:

```bash
/home/enes/venv-ardupilot/bin/python \
  scripts/fixedwing/summarize_regression.py \
  artifacts/runs/20260727T085715Z \
  artifacts/runs/20260727T090732Z \
  artifacts/runs/20260727T091729Z \
  --minimum-runs 3 \
  --output-dir artifacts/regression/scenario-a-3x-final
```

Final teslim QA'sında Python suite 68/68 PASS olmuştur. Sonraki kaynak
değişikliklerinde sayı yeniden çalıştırılan suite'in gerçek sonucuyla
güncellenmelidir:

```bash
PYTHONDONTWRITEBYTECODE=1 /home/enes/venv-ardupilot/bin/python \
  -m unittest discover -s tests/fixedwing -p 'test_*.py' -v
```

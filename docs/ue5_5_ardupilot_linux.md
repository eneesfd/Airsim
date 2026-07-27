# Unreal Engine 5.5 + AirSim + ArduPilot (Ubuntu)

Bu kurulum yerel Ubuntu ortamında Unreal Engine 5.5.4, AirSim ve ArduCopter
SITL'i aynı makinede çalıştırır. WSL kullanılmadığı için iki taraf da
`127.0.0.1` üzerinden haberleşir.

## Kurulu bileşenler

- Unreal Engine: `/home/enes/UnrealEngine/UE_5.5`
- AirSim: `/home/enes/Projects/AirSim`
- ArduPilot: `/home/enes/Projects/ardupilot`
- ArduPilot Python ortamı: `/home/enes/venv-ardupilot`
- AirSim ayarı: `/home/enes/Documents/AirSim/settings.json`

AirSim rotor komutlarını UDP `9002` üzerinden alır. ArduCopter sensör
verisini UDP `9003` üzerinden alır.

## Çalıştırma sırası

1. Bir terminalde Unreal Editor ve Blocks projesini açın:

   ```bash
   airsim-ue55
   ```

2. İkinci terminalde SITL ve MAVProxy'yi başlatın:

   ```bash
   airsim-ardupilot-sitl
   ```

3. Unreal Editor tamamen açılınca `Play` düğmesine basın. MAVProxy'de
   `STABILIZE>` istemi ve GPS/EKF hazır durumu görüldükten sonra uçuş
   komutlarını verin:

   ```text
   mode GUIDED
   arm throttle
   takeoff 5
   ```

4. İniş için:

   ```text
   mode LAND
   ```

Kapatırken önce Unreal Editor'da `Stop` düğmesine basın. Drone indikten ve
motorlar disarm olduktan sonra SITL terminalinde `Ctrl+C` kullanın.

İlk açılışta shader derlemesi birkaç dakika sürebilir. SITL yardımcısı,
UE 5.5 ile doğrulanan `SCHED_LOOP_RATE=150` ve `GPS1_DELAY_MS=200`
parametrelerini başlangıç varsayılanlarına ekler.

## Yeniden derleme

AirSim kitaplıklarını UE 5.5 araç zinciriyle yeniden derlemek için:

```bash
cd /home/enes/Projects/AirSim
UE_ROOT=/home/enes/UnrealEngine/UE_5.5 ./build.sh
```

Blocks Editor hedefini yeniden derlemek için:

```bash
/home/enes/UnrealEngine/UE_5.5/Engine/Build/BatchFiles/Linux/Build.sh \
  BlocksEditor Linux Development \
  -Project=/home/enes/Projects/AirSim/Unreal/Environments/Blocks/Blocks.uproject \
  -WaitMutex -NoEngineChanges -NoHotReloadFromIDE
```

ArduCopter SITL'i yeniden derlemek için:

```bash
cd /home/enes/Projects/ardupilot
PATH=/home/enes/venv-ardupilot/bin:$PATH ./waf configure --board sitl
PATH=/home/enes/venv-ardupilot/bin:$PATH ./waf copter
```

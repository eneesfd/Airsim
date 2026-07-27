#include "MavlinkTelemetryReceiverComponent.h"

#include "FixedWingCoordinateConverter.h"
#include "FixedWingSimLog.h"
#include "FixedWingSimSettings.h"
#include "HAL/PlatformTime.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/ScopeLock.h"

#include "MavLinkConnection.hpp"
#include "MavLinkMessages.hpp"

#include <atomic>
#include <exception>

using namespace mavlinkcom;

namespace
{
struct FFixedWingPoseSample
{
    FVector RelativeLocationCentimeters = FVector::ZeroVector;
    FQuat Rotation = FQuat::Identity;
    double SourceTimeSeconds = 0.0;
    double ReceiveTimeSeconds = 0.0;
};

bool IsNewerOrEqualTimestamp(const uint32 Candidate, const uint32 Previous)
{
    // Signed subtraction also handles the uint32 boot-time wraparound.
    return static_cast<int32>(Candidate - Previous) >= 0;
}

bool IsFiniteVector(const FVector& Value)
{
    return FMath::IsFinite(Value.X) && FMath::IsFinite(Value.Y) && FMath::IsFinite(Value.Z);
}

bool IsFiniteQuaternion(const FQuat& Value)
{
    return !Value.ContainsNaN() && FMath::IsFinite(Value.SizeSquared()) && Value.SizeSquared() > UE_SMALL_NUMBER;
}
} // namespace

struct FFixedWingMavlinkReceiverState
{
    explicit FFixedWingMavlinkReceiverState(const UFixedWingSimSettings& Settings)
        : ConfiguredTargetSystemId(static_cast<uint8>(FMath::Clamp(Settings.TargetSystemId, 0, 255)))
        , TargetComponentId(static_cast<uint8>(FMath::Clamp(Settings.TargetComponentId, 0, 255)))
        , bRequireFixedWingHeartbeat(Settings.bRequireFixedWingHeartbeat)
        , StaleTimeoutSeconds(FMath::Max(0.1, static_cast<double>(Settings.StaleTimeoutSeconds)))
        , InterpolationDelaySeconds(FMath::Max(0.0, static_cast<double>(Settings.InterpolationDelaySeconds)))
        , MaximumPoseSamples(FMath::Clamp(Settings.MaximumPoseSamples, 8, 1024))
    {
        TrackedSystemId = ConfiguredTargetSystemId;
    }

    void HandleMessage(const MavLinkMessage& Message)
    {
        if (!bAccepting.load(std::memory_order_acquire)) {
            return;
        }

        const double NowSeconds = FPlatformTime::Seconds();
        FScopeLock Lock(&Mutex);

        if (!bAccepting.load(std::memory_order_relaxed)) {
            return;
        }

        if (TargetComponentId != 0 && Message.compid != TargetComponentId) {
            return;
        }

        if (TrackedSystemId != 0 && Message.sysid != TrackedSystemId) {
            return;
        }

        // With automatic system selection, an autopilot heartbeat establishes
        // ownership before any other message type is accepted.
        if (TrackedSystemId == 0 && Message.msgid != MavLinkHeartbeat::kMessageId) {
            return;
        }

        switch (Message.msgid) {
        case MavLinkHeartbeat::kMessageId:
            HandleHeartbeatLocked(Message, NowSeconds);
            break;

        case MavLinkLocalPositionNed::kMessageId:
            if (IsSelectedSystemLocked(Message)) {
                HandleLocalPositionLocked(Message, NowSeconds);
            }
            break;

        case MavLinkAttitudeQuaternion::kMessageId:
            if (IsSelectedSystemLocked(Message)) {
                HandleAttitudeQuaternionLocked(Message, NowSeconds);
            }
            break;

        case MavLinkAttitude::kMessageId:
            if (IsSelectedSystemLocked(Message)) {
                HandleAttitudeLocked(Message, NowSeconds);
            }
            break;

        case MavLinkGlobalPositionInt::kMessageId:
            if (IsSelectedSystemLocked(Message)) {
                HandleGlobalPositionLocked(Message, NowSeconds);
            }
            break;

        case MavLinkVfrHud::kMessageId:
            if (IsSelectedSystemLocked(Message)) {
                HandleVfrHudLocked(Message, NowSeconds);
            }
            break;

        case MavLinkMissionCurrent::kMessageId:
            if (IsSelectedSystemLocked(Message)) {
                HandleMissionCurrentLocked(Message, NowSeconds);
            }
            break;

        case MavLinkServoOutputRaw::kMessageId:
            if (IsSelectedSystemLocked(Message)) {
                HandleServoOutputLocked(Message, NowSeconds);
            }
            break;

        default:
            break;
        }
    }

    bool CopySnapshot(FFixedWingTelemetrySnapshot& OutSnapshot, const double NowSeconds) const
    {
        FScopeLock Lock(&Mutex);
        OutSnapshot = Snapshot;
        OutSnapshot.bTelemetryStale =
            Snapshot.LastPacketReceiveSeconds <= 0.0 ||
            NowSeconds - Snapshot.LastPacketReceiveSeconds > StaleTimeoutSeconds;
        OutSnapshot.bPoseStale =
            Snapshot.LastPoseReceiveSeconds <= 0.0 ||
            NowSeconds - Snapshot.LastPoseReceiveSeconds > StaleTimeoutSeconds;
        OutSnapshot.bServoOutputStale =
            Snapshot.LastServoOutputReceiveSeconds <= 0.0 ||
            NowSeconds - Snapshot.LastServoOutputReceiveSeconds > StaleTimeoutSeconds;
        return Snapshot.ReceivedMessageCount > 0;
    }

    bool InterpolatePose(const double NowSeconds, FFixedWingInterpolatedPose& OutPose) const
    {
        FScopeLock Lock(&Mutex);
        OutPose = FFixedWingInterpolatedPose();

        if (PoseHistory.IsEmpty()) {
            return false;
        }

        const double TargetReceiveTime = NowSeconds - InterpolationDelaySeconds;
        const FFixedWingPoseSample* First = &PoseHistory[0];
        const FFixedWingPoseSample* Second = First;

        if (TargetReceiveTime >= PoseHistory.Last().ReceiveTimeSeconds) {
            First = &PoseHistory.Last();
            Second = First;
        }
        else if (TargetReceiveTime > PoseHistory[0].ReceiveTimeSeconds) {
            for (int32 Index = 1; Index < PoseHistory.Num(); ++Index) {
                if (PoseHistory[Index].ReceiveTimeSeconds >= TargetReceiveTime) {
                    First = &PoseHistory[Index - 1];
                    Second = &PoseHistory[Index];
                    break;
                }
            }
        }

        double Alpha = 0.0;
        const double Interval = Second->ReceiveTimeSeconds - First->ReceiveTimeSeconds;
        if (Interval > UE_DOUBLE_SMALL_NUMBER) {
            Alpha = FMath::Clamp((TargetReceiveTime - First->ReceiveTimeSeconds) / Interval, 0.0, 1.0);
        }

        OutPose.RelativeLocationCentimeters =
            FMath::Lerp(First->RelativeLocationCentimeters, Second->RelativeLocationCentimeters, Alpha);
        OutPose.Rotation = FFixedWingCoordinateConverter::InterpolateQuaternionShortestPath(
            First->Rotation, Second->Rotation, Alpha);
        OutPose.SourceTimeSeconds = FMath::Lerp(First->SourceTimeSeconds, Second->SourceTimeSeconds, Alpha);
        OutPose.ReceiveTimeSeconds = FMath::Lerp(First->ReceiveTimeSeconds, Second->ReceiveTimeSeconds, Alpha);
        OutPose.bValid = true;
        OutPose.bStale =
            Snapshot.LastPoseReceiveSeconds <= 0.0 ||
            NowSeconds - Snapshot.LastPoseReceiveSeconds > StaleTimeoutSeconds;
        return true;
    }

    std::atomic<bool> bAccepting{ true };

private:
    bool IsSelectedSystemLocked(const MavLinkMessage& Message) const
    {
        return TrackedSystemId != 0 && Message.sysid == TrackedSystemId;
    }

    void MarkPacketLocked(const MavLinkMessage& Message, const double NowSeconds)
    {
        Snapshot.SystemId = Message.sysid;
        Snapshot.ComponentId = Message.compid;
        Snapshot.LastPacketReceiveSeconds = NowSeconds;
        ++Snapshot.ReceivedMessageCount;
    }

    void HandleHeartbeatLocked(const MavLinkMessage& Message, const double NowSeconds)
    {
        MavLinkHeartbeat Heartbeat;
        Heartbeat.decode(Message);

        if (TrackedSystemId == 0) {
            const bool bIsAutopilot =
                Heartbeat.autopilot != static_cast<uint8>(MAV_AUTOPILOT::MAV_AUTOPILOT_INVALID);
            const bool bIsExpectedVehicle =
                !bRequireFixedWingHeartbeat ||
                Heartbeat.type == static_cast<uint8>(MAV_TYPE::MAV_TYPE_FIXED_WING);
            if (!bIsAutopilot || !bIsExpectedVehicle) {
                return;
            }
            TrackedSystemId = Message.sysid;
        }

        if (Message.sysid != TrackedSystemId) {
            return;
        }

        MarkPacketLocked(Message, NowSeconds);
        Snapshot.bHasHeartbeat = true;
        Snapshot.VehicleType = Heartbeat.type;
        Snapshot.bArmed =
            (Heartbeat.base_mode & static_cast<uint8>(MAV_MODE_FLAG::MAV_MODE_FLAG_SAFETY_ARMED)) != 0;
        Snapshot.CustomMode = Heartbeat.custom_mode;
        Snapshot.SystemStatus = Heartbeat.system_status;
    }

    bool PreparePoseTimestampLocked(
        const uint32 TimeBootMs,
        uint32& LastTimeBootMs,
        bool& bHasTimestamp,
        const double NowSeconds)
    {
        if (!bHasTimestamp || IsNewerOrEqualTimestamp(TimeBootMs, LastTimeBootMs)) {
            LastTimeBootMs = TimeBootMs;
            bHasTimestamp = true;
            return true;
        }

        // A lower boot time after a pose outage denotes a restarted/reset SITL,
        // not an indefinitely out-of-order packet.
        if (Snapshot.LastPoseReceiveSeconds > 0.0 &&
            NowSeconds - Snapshot.LastPoseReceiveSeconds > StaleTimeoutSeconds) {
            PoseHistory.Reset();
            bHasPositionTimestamp = false;
            bHasAttitudeTimestamp = false;
            bLastAttitudeWasQuaternion = false;
            LastPositionSourceSeconds = 0.0;
            LastAttitudeSourceSeconds = 0.0;
            Snapshot.bHasLocalPosition = false;
            Snapshot.bHasAttitude = false;
            Snapshot.LastPoseReceiveSeconds = 0.0;
            LastTimeBootMs = TimeBootMs;
            bHasTimestamp = true;
            return true;
        }

        return false;
    }

    void HandleLocalPositionLocked(const MavLinkMessage& Message, const double NowSeconds)
    {
        MavLinkLocalPositionNed Position;
        Position.decode(Message);

        const FVector NedPosition(Position.x, Position.y, Position.z);
        const FVector NedVelocity(Position.vx, Position.vy, Position.vz);
        if (!IsFiniteVector(NedPosition) || !IsFiniteVector(NedVelocity) ||
            !PreparePoseTimestampLocked(
                Position.time_boot_ms, LastPositionTimeBootMs, bHasPositionTimestamp, NowSeconds)) {
            return;
        }

        MarkPacketLocked(Message, NowSeconds);
        Snapshot.bHasLocalPosition = true;
        Snapshot.LocalPositionNedMeters = NedPosition;
        Snapshot.LocalVelocityNedMetersPerSecond = NedVelocity;
        LastPositionSourceSeconds = static_cast<double>(Position.time_boot_ms) * 0.001;
        AddPoseSampleLocked(NowSeconds);
    }

    void HandleAttitudeLocked(const MavLinkMessage& Message, const double NowSeconds)
    {
        MavLinkAttitude Attitude;
        Attitude.decode(Message);

        if (bHasAttitudeTimestamp &&
            Attitude.time_boot_ms == LastAttitudeTimeBootMs &&
            bLastAttitudeWasQuaternion) {
            return;
        }

        if (!PreparePoseTimestampLocked(
                Attitude.time_boot_ms, LastAttitudeTimeBootMs, bHasAttitudeTimestamp, NowSeconds)) {
            return;
        }

        const FQuat BodyToNed = FFixedWingCoordinateConverter::BodyFrdToNedFromEulerRadians(
            Attitude.roll, Attitude.pitch, Attitude.yaw);
        const FVector AngularRates(Attitude.rollspeed, Attitude.pitchspeed, Attitude.yawspeed);
        if (!IsFiniteQuaternion(BodyToNed) || !IsFiniteVector(AngularRates)) {
            return;
        }

        MarkPacketLocked(Message, NowSeconds);
        Snapshot.bHasAttitude = true;
        Snapshot.BodyFrdToNedQuaternion = BodyToNed;
        Snapshot.BodyAngularRatesRadiansPerSecond = AngularRates;
        LastAttitudeSourceSeconds = static_cast<double>(Attitude.time_boot_ms) * 0.001;
        bLastAttitudeWasQuaternion = false;
        AddPoseSampleLocked(NowSeconds);
    }

    void HandleAttitudeQuaternionLocked(const MavLinkMessage& Message, const double NowSeconds)
    {
        MavLinkAttitudeQuaternion Attitude;
        Attitude.decode(Message);

        if (!PreparePoseTimestampLocked(
                Attitude.time_boot_ms, LastAttitudeTimeBootMs, bHasAttitudeTimestamp, NowSeconds)) {
            return;
        }

        FQuat BodyToNed(Attitude.q2, Attitude.q3, Attitude.q4, Attitude.q1);
        const FVector AngularRates(Attitude.rollspeed, Attitude.pitchspeed, Attitude.yawspeed);
        if (!IsFiniteQuaternion(BodyToNed) || !IsFiniteVector(AngularRates)) {
            return;
        }
        BodyToNed.Normalize();

        MarkPacketLocked(Message, NowSeconds);
        Snapshot.bHasAttitude = true;
        Snapshot.BodyFrdToNedQuaternion = BodyToNed;
        Snapshot.BodyAngularRatesRadiansPerSecond = AngularRates;
        LastAttitudeSourceSeconds = static_cast<double>(Attitude.time_boot_ms) * 0.001;
        bLastAttitudeWasQuaternion = true;
        AddPoseSampleLocked(NowSeconds);
    }

    void HandleGlobalPositionLocked(const MavLinkMessage& Message, const double NowSeconds)
    {
        MavLinkGlobalPositionInt Position;
        Position.decode(Message);

        MarkPacketLocked(Message, NowSeconds);
        Snapshot.bHasGlobalPosition = true;
        Snapshot.LatitudeDegrees = static_cast<double>(Position.lat) * 1.0e-7;
        Snapshot.LongitudeDegrees = static_cast<double>(Position.lon) * 1.0e-7;
        Snapshot.AltitudeMslMeters = static_cast<double>(Position.alt) * 0.001;
        Snapshot.RelativeAltitudeMeters = static_cast<double>(Position.relative_alt) * 0.001;
        if (Position.hdg != MAX_uint16) {
            Snapshot.HeadingDegrees = static_cast<float>(Position.hdg) * 0.01f;
        }
    }

    void HandleVfrHudLocked(const MavLinkMessage& Message, const double NowSeconds)
    {
        MavLinkVfrHud Hud;
        Hud.decode(Message);

        if (!FMath::IsFinite(Hud.airspeed) || !FMath::IsFinite(Hud.groundspeed) ||
            !FMath::IsFinite(Hud.alt) || !FMath::IsFinite(Hud.climb)) {
            return;
        }

        MarkPacketLocked(Message, NowSeconds);
        Snapshot.bHasVfrHud = true;
        Snapshot.AirspeedMetersPerSecond = Hud.airspeed;
        Snapshot.GroundspeedMetersPerSecond = Hud.groundspeed;
        Snapshot.HeadingDegrees = static_cast<float>(Hud.heading);
        Snapshot.ThrottlePercent = static_cast<float>(Hud.throttle);
        Snapshot.AltitudeMslMeters = Hud.alt;
        Snapshot.ClimbRateMetersPerSecond = Hud.climb;
    }

    void HandleMissionCurrentLocked(const MavLinkMessage& Message, const double NowSeconds)
    {
        MavLinkMissionCurrent Mission;
        Mission.decode(Message);

        MarkPacketLocked(Message, NowSeconds);
        Snapshot.bHasMissionCurrent = true;
        Snapshot.MissionSequence = Mission.seq;
    }

    void HandleServoOutputLocked(const MavLinkMessage& Message, const double NowSeconds)
    {
        MavLinkServoOutputRaw Servo;
        Servo.decode(Message);

        MarkPacketLocked(Message, NowSeconds);
        Snapshot.bHasServoOutput = true;
        Snapshot.ServoOutputs.SetNumUninitialized(16);
        Snapshot.ServoOutputs[0] = Servo.servo1_raw;
        Snapshot.ServoOutputs[1] = Servo.servo2_raw;
        Snapshot.ServoOutputs[2] = Servo.servo3_raw;
        Snapshot.ServoOutputs[3] = Servo.servo4_raw;
        Snapshot.ServoOutputs[4] = Servo.servo5_raw;
        Snapshot.ServoOutputs[5] = Servo.servo6_raw;
        Snapshot.ServoOutputs[6] = Servo.servo7_raw;
        Snapshot.ServoOutputs[7] = Servo.servo8_raw;
        Snapshot.ServoOutputs[8] = Servo.servo9_raw;
        Snapshot.ServoOutputs[9] = Servo.servo10_raw;
        Snapshot.ServoOutputs[10] = Servo.servo11_raw;
        Snapshot.ServoOutputs[11] = Servo.servo12_raw;
        Snapshot.ServoOutputs[12] = Servo.servo13_raw;
        Snapshot.ServoOutputs[13] = Servo.servo14_raw;
        Snapshot.ServoOutputs[14] = Servo.servo15_raw;
        Snapshot.ServoOutputs[15] = Servo.servo16_raw;
        Snapshot.LastServoOutputReceiveSeconds = NowSeconds;
    }

    void AddPoseSampleLocked(const double NowSeconds)
    {
        if (!Snapshot.bHasLocalPosition || !Snapshot.bHasAttitude) {
            return;
        }

        FFixedWingPoseSample& Sample = PoseHistory.AddDefaulted_GetRef();
        Sample.RelativeLocationCentimeters =
            FFixedWingCoordinateConverter::NedPositionMetersToUnrealCentimeters(
                Snapshot.LocalPositionNedMeters);
        Sample.Rotation =
            FFixedWingCoordinateConverter::BodyFrdToUnrealQuaternion(
                Snapshot.BodyFrdToNedQuaternion);
        Sample.SourceTimeSeconds = FMath::Max(LastPositionSourceSeconds, LastAttitudeSourceSeconds);
        Sample.ReceiveTimeSeconds = NowSeconds;

        if (PoseHistory.Num() > MaximumPoseSamples) {
            PoseHistory.RemoveAt(0, PoseHistory.Num() - MaximumPoseSamples, EAllowShrinking::No);
        }

        Snapshot.LastPoseReceiveSeconds = NowSeconds;
        if (!bLoggedFirstValidPose) {
            bLoggedFirstValidPose = true;
            UE_LOG(
                LogFixedWingSim,
                Log,
                TEXT("Fixed-wing MAVLink pose active: sysid=%u compid=%u NED=(%.2f, %.2f, %.2f) m"),
                Snapshot.SystemId,
                Snapshot.ComponentId,
                Snapshot.LocalPositionNedMeters.X,
                Snapshot.LocalPositionNedMeters.Y,
                Snapshot.LocalPositionNedMeters.Z);
        }
    }

    mutable FCriticalSection Mutex;
    FFixedWingTelemetrySnapshot Snapshot;
    TArray<FFixedWingPoseSample> PoseHistory;

    uint8 ConfiguredTargetSystemId = 0;
    uint8 TargetComponentId = 0;
    uint8 TrackedSystemId = 0;
    bool bRequireFixedWingHeartbeat = true;
    double StaleTimeoutSeconds = 1.0;
    double InterpolationDelaySeconds = 0.1;
    int32 MaximumPoseSamples = 256;

    uint32 LastPositionTimeBootMs = 0;
    uint32 LastAttitudeTimeBootMs = 0;
    bool bHasPositionTimestamp = false;
    bool bHasAttitudeTimestamp = false;
    bool bLastAttitudeWasQuaternion = false;
    bool bLoggedFirstValidPose = false;
    double LastPositionSourceSeconds = 0.0;
    double LastAttitudeSourceSeconds = 0.0;
};

UMavlinkTelemetryReceiverComponent::UMavlinkTelemetryReceiverComponent()
{
    PrimaryComponentTick.bCanEverTick = false;
}

void UMavlinkTelemetryReceiverComponent::BeginPlay()
{
    Super::BeginPlay();

    if (bAutoStartReceiver) {
        StartReceiver();
    }
}

void UMavlinkTelemetryReceiverComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    StopReceiver();
    Super::EndPlay(EndPlayReason);
}

bool UMavlinkTelemetryReceiverComponent::StartReceiver()
{
    if (Connection && Connection->isOpen()) {
        return true;
    }

    StopReceiver();

    const UFixedWingSimSettings* Settings = GetDefault<UFixedWingSimSettings>();
    if (!Settings) {
        UE_LOG(LogFixedWingSim, Error, TEXT("Cannot start MAVLink receiver: settings object unavailable"));
        return false;
    }

    ActiveBindAddress = Settings->BindAddress;
    ActiveListenPort = FMath::Clamp(Settings->ListenPort, 1, 65535);

    FString BindOverride;
    if (FParse::Value(
            FCommandLine::Get(),
            TEXT("FixedWingMavlinkBind="),
            BindOverride) &&
        !BindOverride.IsEmpty()) {
        ActiveBindAddress = MoveTemp(BindOverride);
    }

    int32 PortOverride = 0;
    if (FParse::Value(
            FCommandLine::Get(),
            TEXT("FixedWingMavlinkPort="),
            PortOverride)) {
        if (PortOverride < 1 || PortOverride > 65535) {
            UE_LOG(
                LogFixedWingSim,
                Error,
                TEXT("Invalid -FixedWingMavlinkPort=%d; expected 1..65535"),
                PortOverride);
            return false;
        }
        ActiveListenPort = PortOverride;
    }

    SharedState = std::make_shared<FFixedWingMavlinkReceiverState>(*Settings);

    try {
        Connection = MavLinkConnection::connectLocalUdp(
            "FixedWingSim",
            TCHAR_TO_UTF8(*ActiveBindAddress),
            ActiveListenPort);

        std::weak_ptr<FFixedWingMavlinkReceiverState> WeakState = SharedState;
        SubscriptionId = Connection->subscribe(
            [WeakState](std::shared_ptr<MavLinkConnection>, const MavLinkMessage& Message) {
                if (const std::shared_ptr<FFixedWingMavlinkReceiverState> State = WeakState.lock()) {
                    State->HandleMessage(Message);
                }
            });

        UE_LOG(
            LogFixedWingSim,
            Log,
            TEXT("Listening for fixed-wing MAVLink telemetry on udp://%s:%d"),
            *ActiveBindAddress,
            ActiveListenPort);
        return true;
    }
    catch (const std::exception& Exception) {
        UE_LOG(
            LogFixedWingSim,
            Error,
            TEXT("Failed to bind MAVLink receiver to udp://%s:%d: %s"),
            *ActiveBindAddress,
            ActiveListenPort,
            UTF8_TO_TCHAR(Exception.what()));
    }
    catch (...) {
        UE_LOG(
            LogFixedWingSim,
            Error,
            TEXT("Failed to bind MAVLink receiver to udp://%s:%d: unknown exception"),
            *ActiveBindAddress,
            ActiveListenPort);
    }

    StopReceiver();
    return false;
}

void UMavlinkTelemetryReceiverComponent::StopReceiver()
{
    if (SharedState) {
        SharedState->bAccepting.store(false, std::memory_order_release);
    }

    if (Connection) {
        try {
            if (SubscriptionId != INDEX_NONE) {
                Connection->unsubscribe(SubscriptionId);
            }
            Connection->close();
        }
        catch (const std::exception& Exception) {
            UE_LOG(
                LogFixedWingSim,
                Warning,
                TEXT("Exception while closing MAVLink receiver: %s"),
                UTF8_TO_TCHAR(Exception.what()));
        }
        catch (...) {
            UE_LOG(LogFixedWingSim, Warning, TEXT("Unknown exception while closing MAVLink receiver"));
        }
    }

    SubscriptionId = INDEX_NONE;
    Connection.reset();
    SharedState.reset();
}

bool UMavlinkTelemetryReceiverComponent::IsReceiverOpen() const
{
    return Connection && Connection->isOpen();
}

FString UMavlinkTelemetryReceiverComponent::GetListenEndpoint() const
{
    if (ActiveBindAddress.IsEmpty() || ActiveListenPort <= 0) {
        const UFixedWingSimSettings* Settings = GetDefault<UFixedWingSimSettings>();
        return Settings
                   ? FString::Printf(TEXT("udp://%s:%d"), *Settings->BindAddress, Settings->ListenPort)
                   : TEXT("udp://unavailable");
    }
    return FString::Printf(TEXT("udp://%s:%d"), *ActiveBindAddress, ActiveListenPort);
}

bool UMavlinkTelemetryReceiverComponent::GetLatestSnapshot(
    FFixedWingTelemetrySnapshot& OutSnapshot) const
{
    if (!SharedState) {
        OutSnapshot = FFixedWingTelemetrySnapshot();
        return false;
    }
    return SharedState->CopySnapshot(OutSnapshot, FPlatformTime::Seconds());
}

bool UMavlinkTelemetryReceiverComponent::GetInterpolatedPose(
    const double NowSeconds,
    FFixedWingInterpolatedPose& OutPose) const
{
    if (!SharedState) {
        OutPose = FFixedWingInterpolatedPose();
        return false;
    }
    return SharedState->InterpolatePose(NowSeconds, OutPose);
}

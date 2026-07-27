#include "FixedWingCameraMountComponent.h"

#include "FixedWingCoordinateConverter.h"
#include "FixedWingSimSettings.h"

#include "Math/RotationMatrix.h"

namespace
{
FQuat SafeNormalized(const FQuat& Rotation)
{
    if (Rotation.ContainsNaN() ||
        !FMath::IsFinite(Rotation.SizeSquared()) ||
        Rotation.SizeSquared() <= UE_SMALL_NUMBER) {
        return FQuat::Identity;
    }

    FQuat Result = Rotation;
    Result.Normalize();
    return Result;
}

FQuat MakeHeadingFrame(const FQuat& AircraftRotation)
{
    const FVector AircraftForward = AircraftRotation.GetForwardVector();
    FVector HeadingForward(AircraftForward.X, AircraftForward.Y, 0.0);

    if (!HeadingForward.Normalize()) {
        const FVector AircraftRight = AircraftRotation.GetRightVector();
        FVector HeadingRight(AircraftRight.X, AircraftRight.Y, 0.0);
        if (HeadingRight.Normalize()) {
            HeadingForward =
                FVector::CrossProduct(HeadingRight, FVector::UpVector)
                    .GetSafeNormal();
        }
    }

    if (HeadingForward.IsNearlyZero()) {
        HeadingForward = FVector::ForwardVector;
    }

    const FVector HeadingRight =
        FVector::CrossProduct(FVector::UpVector, HeadingForward)
            .GetSafeNormal();
    FQuat Result =
        FRotationMatrix::MakeFromXY(HeadingForward, HeadingRight).ToQuat();
    Result.Normalize();
    return Result;
}

FQuat MakeZeroRollFrame(const FQuat& AircraftRotation)
{
    const FVector Forward = AircraftRotation.GetForwardVector().GetSafeNormal();
    FVector Right =
        FVector::CrossProduct(FVector::UpVector, Forward).GetSafeNormal();

    // Roll is undefined at a vertical attitude. Preserve a valid right axis so
    // the result remains finite and deterministic through this singular case.
    if (Right.IsNearlyZero()) {
        Right = AircraftRotation.GetRightVector().GetSafeNormal();
    }

    FQuat Result = FRotationMatrix::MakeFromXY(Forward, Right).ToQuat();
    Result.Normalize();
    return Result;
}

float ExtractRollRadians(
    const FQuat& AircraftRotation,
    const FQuat& ZeroRollFrame)
{
    const FVector ActualRight = AircraftRotation.GetRightVector();
    const FVector ZeroRollRight = ZeroRollFrame.GetRightVector();
    const FVector ZeroRollUp = ZeroRollFrame.GetUpVector();

    return FMath::Atan2(
        FVector::DotProduct(ActualRight, ZeroRollUp),
        FVector::DotProduct(ActualRight, ZeroRollRight));
}
} // namespace

FQuat FFixedWingCameraMountMath::StabilizeAircraftRotation(
    const FQuat& AircraftWorldRotation,
    const bool bStabilizeRoll,
    const bool bStabilizePitch)
{
    const FQuat Aircraft = SafeNormalized(AircraftWorldRotation);
    if (!bStabilizeRoll && !bStabilizePitch) {
        return Aircraft;
    }

    const FQuat HeadingFrame = MakeHeadingFrame(Aircraft);
    if (bStabilizeRoll && bStabilizePitch) {
        return HeadingFrame;
    }

    const FQuat ZeroRollFrame = MakeZeroRollFrame(Aircraft);
    if (bStabilizeRoll) {
        return ZeroRollFrame;
    }

    const float RollRadians = ExtractRollRadians(Aircraft, ZeroRollFrame);
    FQuat Result =
        HeadingFrame * FQuat(FVector::ForwardVector, RollRadians);
    Result.Normalize();
    return Result;
}

FQuat FFixedWingCameraMountMath::ComposeCameraWorldRotation(
    const FQuat& AircraftWorldRotation,
    const FQuat& BaseMountRotation,
    const float PitchDegrees,
    const float YawDegrees,
    const bool bStabilizeRoll,
    const bool bStabilizePitch)
{
    const FQuat CarrierRotation = StabilizeAircraftRotation(
        AircraftWorldRotation,
        bStabilizeRoll,
        bStabilizePitch);
    const FQuat YawRotation(
        FVector::UpVector,
        FMath::DegreesToRadians(YawDegrees));
    // UE's +Y right axis is opposite the aerospace positive-pitch convention.
    const FQuat PitchRotation(
        FVector::RightVector,
        -FMath::DegreesToRadians(PitchDegrees));

    FQuat Result =
        CarrierRotation *
        YawRotation *
        PitchRotation *
        SafeNormalized(BaseMountRotation);
    Result.Normalize();
    return Result;
}

float FFixedWingCameraMountMath::ClampToMechanicalLimits(
    const float ValueDegrees,
    const float MinimumDegrees,
    const float MaximumDegrees)
{
    if (!FMath::IsFinite(ValueDegrees)) {
        return 0.0f;
    }

    const float Lower =
        FMath::Min(MinimumDegrees, MaximumDegrees);
    const float Upper =
        FMath::Max(MinimumDegrees, MaximumDegrees);
    return FMath::Clamp(ValueDegrees, Lower, Upper);
}

bool FFixedWingCameraMountMath::TryMapPwmToAngleDegrees(
    const int32 Pwm,
    const int32 MinimumPwm,
    const int32 MaximumPwm,
    const float MinimumAngleDegrees,
    const float MaximumAngleDegrees,
    float& OutAngleDegrees)
{
    // MAVLink extension fields that are absent on the wire decode as zero.
    if (Pwm == 0 ||
        MaximumPwm <= MinimumPwm ||
        !FMath::IsFinite(MinimumAngleDegrees) ||
        !FMath::IsFinite(MaximumAngleDegrees)) {
        return false;
    }

    const int32 ClampedPwm =
        FMath::Clamp(Pwm, MinimumPwm, MaximumPwm);
    const float Alpha =
        static_cast<float>(ClampedPwm - MinimumPwm) /
        static_cast<float>(MaximumPwm - MinimumPwm);
    const float MappedAngle =
        FMath::Lerp(MinimumAngleDegrees, MaximumAngleDegrees, Alpha);
    if (!FMath::IsFinite(MappedAngle)) {
        return false;
    }

    OutAngleDegrees = MappedAngle;
    return true;
}

bool FFixedWingCameraMountMath::TryMapServoOutputsToTargetAngles(
    const TArray<int32>& ServoOutputs,
    const bool bHasServoOutput,
    const bool bTelemetryStale,
    const bool bServoOutputStale,
    const FFixedWingServoGimbalMapping& Mapping,
    float& OutPitchDegrees,
    float& OutYawDegrees)
{
    if (!bHasServoOutput || bTelemetryStale || bServoOutputStale) {
        return false;
    }

    const int32 YawIndex = Mapping.YawServoChannel - 1;
    const int32 PitchIndex = Mapping.PitchServoChannel - 1;
    if (!ServoOutputs.IsValidIndex(YawIndex) ||
        !ServoOutputs.IsValidIndex(PitchIndex)) {
        return false;
    }

    float MappedYawDegrees = 0.0f;
    float MappedPitchDegrees = 0.0f;
    if (!TryMapPwmToAngleDegrees(
            ServoOutputs[YawIndex],
            Mapping.MinimumPwm,
            Mapping.MaximumPwm,
            Mapping.MinimumYawDegrees,
            Mapping.MaximumYawDegrees,
            MappedYawDegrees) ||
        !TryMapPwmToAngleDegrees(
            ServoOutputs[PitchIndex],
            Mapping.MinimumPwm,
            Mapping.MaximumPwm,
            Mapping.MinimumPitchDegrees,
            Mapping.MaximumPitchDegrees,
            MappedPitchDegrees)) {
        return false;
    }

    OutPitchDegrees = MappedPitchDegrees;
    OutYawDegrees = MappedYawDegrees;
    return true;
}

float FFixedWingCameraMountMath::MoveTowardAtRate(
    const float CurrentDegrees,
    const float TargetDegrees,
    const float RateDegreesPerSecond,
    const float DeltaSeconds)
{
    if (!FMath::IsFinite(CurrentDegrees) ||
        !FMath::IsFinite(TargetDegrees)) {
        return 0.0f;
    }
    if (RateDegreesPerSecond <= 0.0f) {
        return TargetDegrees;
    }
    if (DeltaSeconds <= 0.0f || !FMath::IsFinite(DeltaSeconds)) {
        return CurrentDegrees;
    }

    const float MaximumStep = RateDegreesPerSecond * DeltaSeconds;
    return CurrentDegrees +
           FMath::Clamp(
               TargetDegrees - CurrentDegrees,
               -MaximumStep,
               MaximumStep);
}

UFixedWingCameraMountComponent::UFixedWingCameraMountComponent()
{
    PrimaryComponentTick.bCanEverTick = false;
    BaseMountRotation =
        FFixedWingCoordinateConverter::MakeNadirCameraMountQuaternion()
            .Rotator();
    SetRelativeRotation(BaseMountRotation);
}

void UFixedWingCameraMountComponent::ConfigureFromSettings(
    const UFixedWingSimSettings& Settings)
{
    bStabilizeRoll = Settings.bStabilizeCameraRoll;
    // ArduPilot's servo mount output already carries pitch compensation.
    // Roll-only UE stabilization remains available without double-applying it.
    bStabilizePitch =
        Settings.bStabilizeCameraPitch &&
        !Settings.bEnableMavlinkServoGimbalControl;

    const bool bServoGimbal =
        Settings.bEnableMavlinkServoGimbalControl;
    BaseMountRotation =
        bServoGimbal
            ? FRotator::ZeroRotator
            : FFixedWingCoordinateConverter::MakeNadirCameraMountQuaternion()
                  .Rotator();

    const float ConfiguredMinimumPitch =
        bServoGimbal
            ? Settings.MavlinkGimbalMinimumPitchDegrees
            : Settings.CameraMinimumPitchDegrees;
    const float ConfiguredMaximumPitch =
        bServoGimbal
            ? Settings.MavlinkGimbalMaximumPitchDegrees
            : Settings.CameraMaximumPitchDegrees;
    const float ConfiguredMinimumYaw =
        bServoGimbal
            ? Settings.MavlinkGimbalMinimumYawDegrees
            : Settings.CameraMinimumYawDegrees;
    const float ConfiguredMaximumYaw =
        bServoGimbal
            ? Settings.MavlinkGimbalMaximumYawDegrees
            : Settings.CameraMaximumYawDegrees;

    MinimumPitchDegrees =
        FMath::Min(ConfiguredMinimumPitch, ConfiguredMaximumPitch);
    MaximumPitchDegrees =
        FMath::Max(ConfiguredMinimumPitch, ConfiguredMaximumPitch);
    MinimumYawDegrees =
        FMath::Min(ConfiguredMinimumYaw, ConfiguredMaximumYaw);
    MaximumYawDegrees =
        FMath::Max(ConfiguredMinimumYaw, ConfiguredMaximumYaw);
    PitchRateDegreesPerSecond =
        FMath::Max(0.0f, Settings.CameraPitchRateDegreesPerSecond);
    YawRateDegreesPerSecond =
        FMath::Max(0.0f, Settings.CameraYawRateDegreesPerSecond);

    float ConfiguredInitialPitch = Settings.CameraInitialPitchDegrees;
    float ConfiguredInitialYaw = Settings.CameraInitialYawDegrees;
    if (bServoGimbal) {
        FFixedWingCameraMountMath::TryMapPwmToAngleDegrees(
            Settings.MavlinkGimbalNeutralPwm,
            Settings.MavlinkGimbalMinimumPwm,
            Settings.MavlinkGimbalMaximumPwm,
            Settings.MavlinkGimbalMinimumPitchDegrees,
            Settings.MavlinkGimbalMaximumPitchDegrees,
            ConfiguredInitialPitch);
        FFixedWingCameraMountMath::TryMapPwmToAngleDegrees(
            Settings.MavlinkGimbalNeutralPwm,
            Settings.MavlinkGimbalMinimumPwm,
            Settings.MavlinkGimbalMaximumPwm,
            Settings.MavlinkGimbalMinimumYawDegrees,
            Settings.MavlinkGimbalMaximumYawDegrees,
            ConfiguredInitialYaw);
    }

    ResetPitchDegrees = FFixedWingCameraMountMath::ClampToMechanicalLimits(
        ConfiguredInitialPitch,
        MinimumPitchDegrees,
        MaximumPitchDegrees);
    ResetYawDegrees = FFixedWingCameraMountMath::ClampToMechanicalLimits(
        ConfiguredInitialYaw,
        MinimumYawDegrees,
        MaximumYawDegrees);
    CurrentPitchDegrees = ResetPitchDegrees;
    CurrentYawDegrees = ResetYawDegrees;
    TargetPitchDegrees = ResetPitchDegrees;
    TargetYawDegrees = ResetYawDegrees;
}

void UFixedWingCameraMountComponent::UpdateMount(
    const float DeltaSeconds,
    const FQuat& AircraftWorldRotation)
{
    CurrentPitchDegrees = FFixedWingCameraMountMath::MoveTowardAtRate(
        CurrentPitchDegrees,
        TargetPitchDegrees,
        PitchRateDegreesPerSecond,
        DeltaSeconds);
    CurrentYawDegrees = FFixedWingCameraMountMath::MoveTowardAtRate(
        CurrentYawDegrees,
        TargetYawDegrees,
        YawRateDegreesPerSecond,
        DeltaSeconds);

    const FQuat CameraWorldRotation =
        FFixedWingCameraMountMath::ComposeCameraWorldRotation(
            AircraftWorldRotation,
            BaseMountRotation.Quaternion(),
            CurrentPitchDegrees,
            CurrentYawDegrees,
            bStabilizeRoll,
            bStabilizePitch);
    SetWorldRotation(
        CameraWorldRotation,
        false,
        nullptr,
        ETeleportType::TeleportPhysics);
}

void UFixedWingCameraMountComponent::SetTargetAnglesDegrees(
    const float PitchDegrees,
    const float YawDegrees)
{
    TargetPitchDegrees =
        FFixedWingCameraMountMath::ClampToMechanicalLimits(
            PitchDegrees,
            MinimumPitchDegrees,
            MaximumPitchDegrees);
    TargetYawDegrees =
        FFixedWingCameraMountMath::ClampToMechanicalLimits(
            YawDegrees,
            MinimumYawDegrees,
            MaximumYawDegrees);
}

void UFixedWingCameraMountComponent::ResetTargetAngles()
{
    SetTargetAnglesDegrees(ResetPitchDegrees, ResetYawDegrees);
}

FFixedWingCameraMountState
UFixedWingCameraMountComponent::GetMountState() const
{
    FFixedWingCameraMountState State;
    State.CurrentPitchDegrees = CurrentPitchDegrees;
    State.CurrentYawDegrees = CurrentYawDegrees;
    State.TargetPitchDegrees = TargetPitchDegrees;
    State.TargetYawDegrees = TargetYawDegrees;
    State.bRollStabilized = bStabilizeRoll;
    State.bPitchStabilized = bStabilizePitch;
    return State;
}

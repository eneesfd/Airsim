#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"

#include "FixedWingCameraMountComponent.generated.h"

class UFixedWingSimSettings;

/** Pure, one-based SERVO_OUTPUT_RAW to body-relative gimbal mapping. */
struct FIXEDWINGSIM_API FFixedWingServoGimbalMapping
{
    int32 YawServoChannel = 9;
    int32 PitchServoChannel = 10;
    int32 MinimumPwm = 1100;
    int32 NeutralPwm = 1500;
    int32 MaximumPwm = 1900;
    float MinimumYawDegrees = -90.0f;
    float MaximumYawDegrees = 90.0f;
    float MinimumPitchDegrees = -90.0f;
    float MaximumPitchDegrees = 30.0f;
};

/**
 * Pure camera-mount math kept separate from scene components so stabilization,
 * mechanical limits and rate limiting can be tested without a UWorld.
 */
struct FIXEDWINGSIM_API FFixedWingCameraMountMath
{
    /**
     * Removes the requested aircraft motion while preserving heading.
     *
     * Roll stabilization preserves the aircraft forward vector and removes
     * rotation about it. Pitch stabilization preserves heading and any
     * unstabilized roll. Enabling both returns a level heading frame.
     */
    static FQuat StabilizeAircraftRotation(
        const FQuat& AircraftWorldRotation,
        bool bStabilizeRoll,
        bool bStabilizePitch);

    /**
     * Produces the camera world orientation.
     *
     * Positive pitch raises the optical axis and positive yaw turns it right.
     * The base mount is applied after the two mechanical gimbal axes.
     */
    static FQuat ComposeCameraWorldRotation(
        const FQuat& AircraftWorldRotation,
        const FQuat& BaseMountRotation,
        float PitchDegrees,
        float YawDegrees,
        bool bStabilizeRoll,
        bool bStabilizePitch);

    static float ClampToMechanicalLimits(
        float ValueDegrees,
        float MinimumDegrees,
        float MaximumDegrees);

    /**
     * Linearly maps one nonzero PWM sample and clamps it to the configured
     * endpoint range. Failure leaves OutAngleDegrees unchanged.
     */
    static bool TryMapPwmToAngleDegrees(
        int32 Pwm,
        int32 MinimumPwm,
        int32 MaximumPwm,
        float MinimumAngleDegrees,
        float MaximumAngleDegrees,
        float& OutAngleDegrees);

    /**
     * Produces one coherent pitch/yaw target only from fresh, complete servo
     * state. Failure leaves both output angles unchanged so callers hold the
     * last safe mount target.
     */
    static bool TryMapServoOutputsToTargetAngles(
        const TArray<int32>& ServoOutputs,
        bool bHasServoOutput,
        bool bTelemetryStale,
        bool bServoOutputStale,
        const FFixedWingServoGimbalMapping& Mapping,
        float& OutPitchDegrees,
        float& OutYawDegrees);

    /** Constant-rate movement. A non-positive rate disables smoothing. */
    static float MoveTowardAtRate(
        float CurrentDegrees,
        float TargetDegrees,
        float RateDegreesPerSecond,
        float DeltaSeconds);
};

USTRUCT(BlueprintType)
struct FIXEDWINGSIM_API FFixedWingCameraMountState
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly, Category = "FixedWingSim|Camera")
    float CurrentPitchDegrees = 0.0f;

    UPROPERTY(BlueprintReadOnly, Category = "FixedWingSim|Camera")
    float CurrentYawDegrees = 0.0f;

    UPROPERTY(BlueprintReadOnly, Category = "FixedWingSim|Camera")
    float TargetPitchDegrees = 0.0f;

    UPROPERTY(BlueprintReadOnly, Category = "FixedWingSim|Camera")
    float TargetYawDegrees = 0.0f;

    UPROPERTY(BlueprintReadOnly, Category = "FixedWingSim|Camera")
    bool bRollStabilized = false;

    UPROPERTY(BlueprintReadOnly, Category = "FixedWingSim|Camera")
    bool bPitchStabilized = false;
};

/**
 * Physics-free two-axis camera mount.
 *
 * The component owns camera orientation only. It never changes the aircraft
 * pose and is intentionally ready for a future MAVLink gimbal component to
 * drive SetTargetAnglesDegrees().
 */
UCLASS(
    ClassGroup = (FixedWingSim),
    BlueprintType,
    meta = (BlueprintSpawnableComponent))
class FIXEDWINGSIM_API UFixedWingCameraMountComponent final
    : public USceneComponent
{
    GENERATED_BODY()

public:
    UFixedWingCameraMountComponent();

    void ConfigureFromSettings(const UFixedWingSimSettings& Settings);

    /** Called after the visual aircraft pose has been applied for this frame. */
    void UpdateMount(float DeltaSeconds, const FQuat& AircraftWorldRotation);

    UFUNCTION(BlueprintCallable, Category = "FixedWingSim|Camera")
    void SetTargetAnglesDegrees(float PitchDegrees, float YawDegrees);

    UFUNCTION(BlueprintCallable, Category = "FixedWingSim|Camera")
    void ResetTargetAngles();

    UFUNCTION(BlueprintPure, Category = "FixedWingSim|Camera")
    FFixedWingCameraMountState GetMountState() const;

    /** Fixed optical-axis alignment, independent of aircraft navigation axes. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FixedWingSim|Camera")
    FRotator BaseMountRotation;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FixedWingSim|Camera|Stabilization")
    bool bStabilizeRoll = false;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FixedWingSim|Camera|Stabilization")
    bool bStabilizePitch = false;

    UPROPERTY(
        EditAnywhere,
        BlueprintReadWrite,
        Category = "FixedWingSim|Camera|Mechanical Limits",
        meta = (Units = "deg"))
    float MinimumPitchDegrees = -90.0f;

    UPROPERTY(
        EditAnywhere,
        BlueprintReadWrite,
        Category = "FixedWingSim|Camera|Mechanical Limits",
        meta = (Units = "deg"))
    float MaximumPitchDegrees = 90.0f;

    UPROPERTY(
        EditAnywhere,
        BlueprintReadWrite,
        Category = "FixedWingSim|Camera|Mechanical Limits",
        meta = (Units = "deg"))
    float MinimumYawDegrees = -180.0f;

    UPROPERTY(
        EditAnywhere,
        BlueprintReadWrite,
        Category = "FixedWingSim|Camera|Mechanical Limits",
        meta = (Units = "deg"))
    float MaximumYawDegrees = 180.0f;

    UPROPERTY(
        EditAnywhere,
        BlueprintReadWrite,
        Category = "FixedWingSim|Camera|Rate Limits",
        meta = (ClampMin = "0.0"))
    float PitchRateDegreesPerSecond = 90.0f;

    UPROPERTY(
        EditAnywhere,
        BlueprintReadWrite,
        Category = "FixedWingSim|Camera|Rate Limits",
        meta = (ClampMin = "0.0"))
    float YawRateDegreesPerSecond = 120.0f;

private:
    float CurrentPitchDegrees = 0.0f;
    float CurrentYawDegrees = 0.0f;
    float TargetPitchDegrees = 0.0f;
    float TargetYawDegrees = 0.0f;
    float ResetPitchDegrees = 0.0f;
    float ResetYawDegrees = 0.0f;
};

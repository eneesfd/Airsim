#pragma once

#include "CoreMinimal.h"

#include "FixedWingTelemetryTypes.generated.h"

/** Thread-safe receiver data copied to the game thread as one coherent value. */
USTRUCT(BlueprintType)
struct FIXEDWINGSIM_API FFixedWingTelemetrySnapshot
{
    GENERATED_BODY()

    FFixedWingTelemetrySnapshot()
    {
        ServoOutputs.SetNumZeroed(16);
    }

    UPROPERTY(BlueprintReadOnly, Category = "Link")
    bool bHasHeartbeat = false;

    UPROPERTY(BlueprintReadOnly, Category = "Link")
    bool bTelemetryStale = true;

    UPROPERTY(BlueprintReadOnly, Category = "Link")
    bool bPoseStale = true;

    UPROPERTY(BlueprintReadOnly, Category = "Link")
    int32 SystemId = 0;

    UPROPERTY(BlueprintReadOnly, Category = "Link")
    int32 ComponentId = 0;

    UPROPERTY(BlueprintReadOnly, Category = "Link")
    int32 VehicleType = 0;

    UPROPERTY(BlueprintReadOnly, Category = "Flight")
    bool bArmed = false;

    UPROPERTY(BlueprintReadOnly, Category = "Flight")
    int64 CustomMode = 0;

    UPROPERTY(BlueprintReadOnly, Category = "Flight")
    int32 SystemStatus = 0;

    UPROPERTY(BlueprintReadOnly, Category = "Pose")
    bool bHasLocalPosition = false;

    UPROPERTY(BlueprintReadOnly, Category = "Pose")
    bool bHasAttitude = false;

    /** Raw MAVLink LOCAL_POSITION_NED, metres, North-East-Down. */
    UPROPERTY(BlueprintReadOnly, Category = "Pose")
    FVector LocalPositionNedMeters = FVector::ZeroVector;

    /** Raw MAVLink LOCAL_POSITION_NED velocity, metres/second, North-East-Down. */
    UPROPERTY(BlueprintReadOnly, Category = "Pose")
    FVector LocalVelocityNedMetersPerSecond = FVector::ZeroVector;

    /** Body FRD to local NED attitude before Unreal basis conversion. */
    UPROPERTY(BlueprintReadOnly, Category = "Pose")
    FQuat BodyFrdToNedQuaternion = FQuat::Identity;

    /** Body angular rates around FRD X/Y/Z axes, radians/second. */
    UPROPERTY(BlueprintReadOnly, Category = "Pose")
    FVector BodyAngularRatesRadiansPerSecond = FVector::ZeroVector;

    UPROPERTY(BlueprintReadOnly, Category = "Global Position")
    bool bHasGlobalPosition = false;

    UPROPERTY(BlueprintReadOnly, Category = "Global Position")
    double LatitudeDegrees = 0.0;

    UPROPERTY(BlueprintReadOnly, Category = "Global Position")
    double LongitudeDegrees = 0.0;

    UPROPERTY(BlueprintReadOnly, Category = "Global Position")
    double AltitudeMslMeters = 0.0;

    UPROPERTY(BlueprintReadOnly, Category = "Global Position")
    double RelativeAltitudeMeters = 0.0;

    UPROPERTY(BlueprintReadOnly, Category = "Flight")
    bool bHasVfrHud = false;

    UPROPERTY(BlueprintReadOnly, Category = "Flight")
    float AirspeedMetersPerSecond = 0.0f;

    UPROPERTY(BlueprintReadOnly, Category = "Flight")
    float GroundspeedMetersPerSecond = 0.0f;

    UPROPERTY(BlueprintReadOnly, Category = "Flight")
    float HeadingDegrees = 0.0f;

    UPROPERTY(BlueprintReadOnly, Category = "Flight")
    float ThrottlePercent = 0.0f;

    UPROPERTY(BlueprintReadOnly, Category = "Flight")
    float ClimbRateMetersPerSecond = 0.0f;

    UPROPERTY(BlueprintReadOnly, Category = "Mission")
    bool bHasMissionCurrent = false;

    UPROPERTY(BlueprintReadOnly, Category = "Mission")
    int32 MissionSequence = INDEX_NONE;

    UPROPERTY(BlueprintReadOnly, Category = "Actuators")
    bool bHasServoOutput = false;

    /** SERVO_OUTPUT_RAW freshness is independent of heartbeat/pose traffic. */
    UPROPERTY(BlueprintReadOnly, Category = "Actuators")
    bool bServoOutputStale = true;

    /** SERVO_OUTPUT_RAW channels 1..16 in microseconds. */
    UPROPERTY(BlueprintReadOnly, Category = "Actuators")
    TArray<int32> ServoOutputs;

    /** Local monotonic receipt times, not MAVLink boot/UTC time. */
    double LastPacketReceiveSeconds = 0.0;
    double LastPoseReceiveSeconds = 0.0;
    double LastServoOutputReceiveSeconds = 0.0;
    int64 ReceivedMessageCount = 0;
};

/** Interpolated, Unreal-basis pose relative to the pawn's captured NED origin. */
struct FIXEDWINGSIM_API FFixedWingInterpolatedPose
{
    FVector RelativeLocationCentimeters = FVector::ZeroVector;
    FQuat Rotation = FQuat::Identity;
    double SourceTimeSeconds = 0.0;
    double ReceiveTimeSeconds = 0.0;
    bool bValid = false;
    bool bStale = true;
};

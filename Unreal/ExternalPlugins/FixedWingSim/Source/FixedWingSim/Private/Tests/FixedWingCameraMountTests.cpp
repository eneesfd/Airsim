#include "FixedWingCameraMountComponent.h"

#include "FixedWingCoordinateConverter.h"
#include "FixedWingSimSettings.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
constexpr double DirectionTolerance = 1.0e-4;

bool SameRotation(const FQuat& A, const FQuat& B)
{
    const FQuat NormalizedA = A.GetNormalized();
    const FQuat NormalizedB = B.GetNormalized();
    return FMath::Abs(NormalizedA | NormalizedB) >
           1.0 - 1.0e-6;
}
} // namespace

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
    FFixedWingFixedCameraCompatibilityTest,
    "FixedWingSim.CameraMount.FixedCameraCompatibility",
    EAutomationTestFlags::EditorContext |
        EAutomationTestFlags::EngineFilter)

bool FFixedWingFixedCameraCompatibilityTest::RunTest(
    const FString& Parameters)
{
    const FQuat AircraftRotation =
        FRotator(18.0, 73.0, -27.0).Quaternion();
    const FQuat BaseMount =
        FFixedWingCoordinateConverter::MakeNadirCameraMountQuaternion();
    TestTrue(
        TEXT("Nadir base mount survives editable FRotator storage"),
        SameRotation(
            BaseMount,
            BaseMount.Rotator().Quaternion()));
    const FQuat Expected = AircraftRotation * BaseMount;
    const FQuat Actual =
        FFixedWingCameraMountMath::ComposeCameraWorldRotation(
            AircraftRotation,
            BaseMount,
            0.0f,
            0.0f,
            false,
            false);

    TestTrue(
        TEXT("Disabled stabilization exactly preserves fixed-camera attachment"),
        SameRotation(Actual, Expected));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
    FFixedWingRollPitchStabilizationTest,
    "FixedWingSim.CameraMount.RollPitchStabilization",
    EAutomationTestFlags::EditorContext |
        EAutomationTestFlags::EngineFilter)

bool FFixedWingRollPitchStabilizationTest::RunTest(
    const FString& Parameters)
{
    const FQuat AircraftRotation =
        FRotator(22.0, 47.0, 31.0).Quaternion();
    const FVector AircraftForward =
        AircraftRotation.GetForwardVector();
    const FVector ExpectedHeading(
        AircraftForward.X,
        AircraftForward.Y,
        0.0);
    const FVector NormalizedHeading =
        ExpectedHeading.GetSafeNormal();

    const FQuat StabilizedCarrier =
        FFixedWingCameraMountMath::StabilizeAircraftRotation(
            AircraftRotation,
            true,
            true);
    TestTrue(
        TEXT("Combined stabilization retains aircraft heading"),
        StabilizedCarrier.GetForwardVector().Equals(
            NormalizedHeading,
            DirectionTolerance));
    TestTrue(
        TEXT("Combined stabilization removes carrier roll and pitch"),
        StabilizedCarrier.GetUpVector().Equals(
            FVector::UpVector,
            DirectionTolerance));

    const FQuat StabilizedNadirCamera =
        FFixedWingCameraMountMath::ComposeCameraWorldRotation(
            AircraftRotation,
            FFixedWingCoordinateConverter::
                MakeNadirCameraMountQuaternion(),
            0.0f,
            0.0f,
            true,
            true);
    TestTrue(
        TEXT("Stabilized nadir camera keeps its optical axis earth-down"),
        StabilizedNadirCamera.GetForwardVector().Equals(
            -FVector::UpVector,
            DirectionTolerance));
    TestTrue(
        TEXT("Stabilized nadir image-up retains aircraft heading"),
        StabilizedNadirCamera.GetUpVector().Equals(
            NormalizedHeading,
            DirectionTolerance));

    const FQuat RollOnlyStabilized =
        FFixedWingCameraMountMath::StabilizeAircraftRotation(
            AircraftRotation,
            true,
            false);
    TestTrue(
        TEXT("Roll-only stabilization preserves pitch and heading"),
        RollOnlyStabilized.GetForwardVector().Equals(
            AircraftForward,
            DirectionTolerance));
    TestTrue(
        TEXT("Roll-only stabilization levels the carrier right axis"),
        FMath::Abs(
            RollOnlyStabilized.GetRightVector().Z) <
            DirectionTolerance);

    const FQuat PitchOnlyStabilized =
        FFixedWingCameraMountMath::StabilizeAircraftRotation(
            AircraftRotation,
            false,
            true);
    TestTrue(
        TEXT("Pitch-only stabilization levels the carrier forward axis"),
        FMath::Abs(
            PitchOnlyStabilized.GetForwardVector().Z) <
            DirectionTolerance);
    TestTrue(
        TEXT("Pitch-only stabilization preserves aircraft heading"),
        PitchOnlyStabilized.GetForwardVector().Equals(
            NormalizedHeading,
            DirectionTolerance));
    TestTrue(
        TEXT("Pitch-only stabilization preserves the aircraft roll angle"),
        FMath::IsNearlyEqual(
            FMath::UnwindDegrees(
                PitchOnlyStabilized.Rotator().Roll),
            31.0,
            DirectionTolerance));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
    FFixedWingGimbalCommandAxesTest,
    "FixedWingSim.CameraMount.GimbalCommandAxes",
    EAutomationTestFlags::EditorContext |
        EAutomationTestFlags::EngineFilter)

bool FFixedWingGimbalCommandAxesTest::RunTest(
    const FString& Parameters)
{
    const FQuat PitchUp =
        FFixedWingCameraMountMath::ComposeCameraWorldRotation(
            FQuat::Identity,
            FQuat::Identity,
            30.0f,
            0.0f,
            false,
            false);
    TestTrue(
        TEXT("Positive pitch raises the optical axis"),
        PitchUp.GetForwardVector().Z > 0.49);

    const FQuat YawRight =
        FFixedWingCameraMountMath::ComposeCameraWorldRotation(
            FQuat::Identity,
            FQuat::Identity,
            0.0f,
            30.0f,
            false,
            false);
    TestTrue(
        TEXT("Positive yaw turns the optical axis toward UE +Y"),
        YawRight.GetForwardVector().Y > 0.49);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
    FFixedWingCameraLimitsAndRateTest,
    "FixedWingSim.CameraMount.MechanicalLimitsAndRate",
    EAutomationTestFlags::EditorContext |
        EAutomationTestFlags::EngineFilter)

bool FFixedWingCameraLimitsAndRateTest::RunTest(
    const FString& Parameters)
{
    TestEqual(
        TEXT("Pitch command clamps to upper mechanical stop"),
        FFixedWingCameraMountMath::ClampToMechanicalLimits(
            75.0f,
            -45.0f,
            20.0f),
        20.0f);
    TestEqual(
        TEXT("Reversed limits are normalized before clamping"),
        FFixedWingCameraMountMath::ClampToMechanicalLimits(
            -80.0f,
            30.0f,
            -30.0f),
        -30.0f);
    TestEqual(
        TEXT("Rate limit bounds a half-second motion"),
        FFixedWingCameraMountMath::MoveTowardAtRate(
            0.0f,
            90.0f,
            30.0f,
            0.5f),
        15.0f);
    TestEqual(
        TEXT("Rate-limited motion stops exactly at target"),
        FFixedWingCameraMountMath::MoveTowardAtRate(
            15.0f,
            20.0f,
            30.0f,
            1.0f),
        20.0f);
    TestEqual(
        TEXT("Zero rate disables smoothing and applies target immediately"),
        FFixedWingCameraMountMath::MoveTowardAtRate(
            0.0f,
            -25.0f,
            0.0f,
            0.1f),
        -25.0f);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
    FFixedWingServoPwmMappingTest,
    "FixedWingSim.CameraMount.ServoPwmMapping",
    EAutomationTestFlags::EditorContext |
        EAutomationTestFlags::EngineFilter)

bool FFixedWingServoPwmMappingTest::RunTest(
    const FString& Parameters)
{
    const UFixedWingSimSettings* Settings =
        GetDefault<UFixedWingSimSettings>();
    TestNotNull(TEXT("Servo gimbal settings are visible"), Settings);
    if (Settings) {
        TestTrue(
            TEXT("Servo gimbal bridge is enabled by default"),
            Settings->bEnableMavlinkServoGimbalControl);
        TestEqual(
            TEXT("Yaw uses channel 9"),
            Settings->MavlinkGimbalYawServoChannel,
            9);
        TestEqual(
            TEXT("Pitch uses channel 10"),
            Settings->MavlinkGimbalPitchServoChannel,
            10);
        TestEqual(
            TEXT("PWM minimum is 1100"),
            Settings->MavlinkGimbalMinimumPwm,
            1100);
        TestEqual(
            TEXT("PWM neutral is 1500"),
            Settings->MavlinkGimbalNeutralPwm,
            1500);
        TestEqual(
            TEXT("PWM maximum is 1900"),
            Settings->MavlinkGimbalMaximumPwm,
            1900);
        TestEqual(
            TEXT("Yaw minimum is -90 degrees"),
            Settings->MavlinkGimbalMinimumYawDegrees,
            -90.0f);
        TestEqual(
            TEXT("Yaw maximum is 90 degrees"),
            Settings->MavlinkGimbalMaximumYawDegrees,
            90.0f);
        TestEqual(
            TEXT("Pitch minimum is -90 degrees"),
            Settings->MavlinkGimbalMinimumPitchDegrees,
            -90.0f);
        TestEqual(
            TEXT("Pitch maximum is 30 degrees"),
            Settings->MavlinkGimbalMaximumPitchDegrees,
            30.0f);
    }

    float AngleDegrees = 123.0f;
    TestTrue(
        TEXT("Yaw minimum PWM maps"),
        FFixedWingCameraMountMath::TryMapPwmToAngleDegrees(
            1100,
            1100,
            1900,
            -90.0f,
            90.0f,
            AngleDegrees));
    TestEqual(TEXT("Yaw 1100 is -90 degrees"), AngleDegrees, -90.0f);

    TestTrue(
        TEXT("Yaw neutral PWM maps"),
        FFixedWingCameraMountMath::TryMapPwmToAngleDegrees(
            1500,
            1100,
            1900,
            -90.0f,
            90.0f,
            AngleDegrees));
    TestEqual(TEXT("Yaw 1500 is zero degrees"), AngleDegrees, 0.0f);

    TestTrue(
        TEXT("Pitch neutral PWM maps"),
        FFixedWingCameraMountMath::TryMapPwmToAngleDegrees(
            1500,
            1100,
            1900,
            -90.0f,
            30.0f,
            AngleDegrees));
    TestEqual(TEXT("Pitch 1500 is -30 degrees"), AngleDegrees, -30.0f);

    TestTrue(
        TEXT("PWM below range clamps"),
        FFixedWingCameraMountMath::TryMapPwmToAngleDegrees(
            900,
            1100,
            1900,
            -90.0f,
            90.0f,
            AngleDegrees));
    TestEqual(TEXT("Low PWM clamps to yaw minimum"), AngleDegrees, -90.0f);

    TestTrue(
        TEXT("PWM above range clamps"),
        FFixedWingCameraMountMath::TryMapPwmToAngleDegrees(
            2100,
            1100,
            1900,
            -90.0f,
            30.0f,
            AngleDegrees));
    TestEqual(TEXT("High PWM clamps to pitch maximum"), AngleDegrees, 30.0f);

    AngleDegrees = 42.0f;
    TestFalse(
        TEXT("Missing MAVLink extension PWM is rejected"),
        FFixedWingCameraMountMath::TryMapPwmToAngleDegrees(
            0,
            1100,
            1900,
            -90.0f,
            90.0f,
            AngleDegrees));
    TestEqual(
        TEXT("Rejected PWM leaves the previous safe angle unchanged"),
        AngleDegrees,
        42.0f);

    const FQuat NeutralServoCamera =
        FFixedWingCameraMountMath::ComposeCameraWorldRotation(
            FQuat::Identity,
            FQuat::Identity,
            -30.0f,
            0.0f,
            false,
            false);
    TestTrue(
        TEXT("Identity servo base with -30 pitch looks forward-down"),
        NeutralServoCamera.GetForwardVector().Z < -0.49f);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
    FFixedWingServoFreshnessHoldTest,
    "FixedWingSim.CameraMount.ServoFreshnessHold",
    EAutomationTestFlags::EditorContext |
        EAutomationTestFlags::EngineFilter)

bool FFixedWingServoFreshnessHoldTest::RunTest(
    const FString& Parameters)
{
    FFixedWingServoGimbalMapping Mapping;
    TArray<int32> ServoOutputs;
    ServoOutputs.SetNumZeroed(16);
    ServoOutputs[Mapping.YawServoChannel - 1] = 1500;
    ServoOutputs[Mapping.PitchServoChannel - 1] = 1500;

    float PitchDegrees = 12.0f;
    float YawDegrees = 34.0f;
    TestTrue(
        TEXT("Fresh complete servo state produces one coherent target"),
        FFixedWingCameraMountMath::TryMapServoOutputsToTargetAngles(
            ServoOutputs,
            true,
            false,
            false,
            Mapping,
            PitchDegrees,
            YawDegrees));
    TestEqual(TEXT("Neutral pitch target"), PitchDegrees, -30.0f);
    TestEqual(TEXT("Neutral yaw target"), YawDegrees, 0.0f);

    const float LastSafePitch = PitchDegrees;
    const float LastSafeYaw = YawDegrees;
    ServoOutputs[Mapping.YawServoChannel - 1] = 1900;
    ServoOutputs[Mapping.PitchServoChannel - 1] = 1100;

    TestFalse(
        TEXT("Telemetry-stale state is never a valid command"),
        FFixedWingCameraMountMath::TryMapServoOutputsToTargetAngles(
            ServoOutputs,
            true,
            true,
            false,
            Mapping,
            PitchDegrees,
            YawDegrees));
    TestEqual(TEXT("Telemetry stale holds pitch"), PitchDegrees, LastSafePitch);
    TestEqual(TEXT("Telemetry stale holds yaw"), YawDegrees, LastSafeYaw);

    TestFalse(
        TEXT("Servo-specific stale state is rejected"),
        FFixedWingCameraMountMath::TryMapServoOutputsToTargetAngles(
            ServoOutputs,
            true,
            false,
            true,
            Mapping,
            PitchDegrees,
            YawDegrees));
    TestEqual(TEXT("Servo stale holds pitch"), PitchDegrees, LastSafePitch);
    TestEqual(TEXT("Servo stale holds yaw"), YawDegrees, LastSafeYaw);

    ServoOutputs[Mapping.PitchServoChannel - 1] = 0;
    TestFalse(
        TEXT("One missing required channel rejects the whole command"),
        FFixedWingCameraMountMath::TryMapServoOutputsToTargetAngles(
            ServoOutputs,
            true,
            false,
            false,
            Mapping,
            PitchDegrees,
            YawDegrees));
    TestEqual(TEXT("Incomplete command holds pitch"), PitchDegrees, LastSafePitch);
    TestEqual(TEXT("Incomplete command holds yaw"), YawDegrees, LastSafeYaw);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
    FFixedWingCameraVerticalAttitudeTest,
    "FixedWingSim.CameraMount.VerticalAttitudeFailsSafe",
    EAutomationTestFlags::EditorContext |
        EAutomationTestFlags::EngineFilter)

bool FFixedWingCameraVerticalAttitudeTest::RunTest(
    const FString& Parameters)
{
    const FQuat VerticalAircraft =
        FRotator(90.0, 123.0, 38.0).Quaternion();
    const FQuat Stabilized =
        FFixedWingCameraMountMath::StabilizeAircraftRotation(
            VerticalAircraft,
            true,
            true);

    TestFalse(
        TEXT("Vertical-attitude fallback never produces NaN"),
        Stabilized.ContainsNaN());
    TestTrue(
        TEXT("Vertical-attitude fallback remains normalized"),
        FMath::IsNearlyEqual(
            Stabilized.SizeSquared(),
            1.0,
            1.0e-6));
    return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS

#include "FixedWingCoordinateConverter.h"

#include "Misc/AutomationTest.h"

#include <limits>

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
constexpr double VectorTolerance = 1.0e-4;

bool NearlyEqualVector(const FVector& A, const FVector& B)
{
    return A.Equals(B, VectorTolerance);
}
} // namespace

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
    FFixedWingNedPositionTest,
    "FixedWingSim.Coordinates.NedPositionToUnreal",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FFixedWingNedPositionTest::RunTest(const FString& Parameters)
{
    TestTrue(
        TEXT("North maps to UE +X centimetres"),
        NearlyEqualVector(
            FFixedWingCoordinateConverter::NedPositionMetersToUnrealCentimeters(
                FVector(1.0, 0.0, 0.0)),
            FVector(100.0, 0.0, 0.0)));
    TestTrue(
        TEXT("East maps to UE +Y centimetres"),
        NearlyEqualVector(
            FFixedWingCoordinateConverter::NedPositionMetersToUnrealCentimeters(
                FVector(0.0, 1.0, 0.0)),
            FVector(0.0, 100.0, 0.0)));
    TestTrue(
        TEXT("One metre up (NED down=-1) maps to UE +Z centimetres"),
        NearlyEqualVector(
            FFixedWingCoordinateConverter::NedPositionMetersToUnrealCentimeters(
                FVector(0.0, 0.0, -1.0)),
            FVector(0.0, 0.0, 100.0)));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
    FFixedWingHeadingTest,
    "FixedWingSim.Coordinates.Heading",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FFixedWingHeadingTest::RunTest(const FString& Parameters)
{
    const FQuat North = FFixedWingCoordinateConverter::BodyFrdToUnrealQuaternion(
        FFixedWingCoordinateConverter::BodyFrdToNedFromEulerRadians(0.0, 0.0, 0.0));
    TestTrue(
        TEXT("Heading zero points actor +X toward North"),
        NearlyEqualVector(North.GetForwardVector(), FVector::ForwardVector));

    const FQuat East = FFixedWingCoordinateConverter::BodyFrdToUnrealQuaternion(
        FFixedWingCoordinateConverter::BodyFrdToNedFromEulerRadians(
            0.0, 0.0, FMath::DegreesToRadians(90.0)));
    TestTrue(
        TEXT("Heading 90 points actor +X toward East"),
        NearlyEqualVector(East.GetForwardVector(), FVector::RightVector));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
    FFixedWingRollPitchTest,
    "FixedWingSim.Coordinates.RollPitchSigns",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FFixedWingRollPitchTest::RunTest(const FString& Parameters)
{
    const FQuat PositiveRoll = FFixedWingCoordinateConverter::BodyFrdToUnrealQuaternion(
        FFixedWingCoordinateConverter::BodyFrdToNedFromEulerRadians(
            FMath::DegreesToRadians(30.0), 0.0, 0.0));
    const FVector RightWingDirection = PositiveRoll.RotateVector(FVector::RightVector);
    TestTrue(
        TEXT("Positive aerospace roll moves the right wing downward"),
        RightWingDirection.Z < -0.49 && RightWingDirection.Y > 0.85);

    const FQuat NoseUp = FFixedWingCoordinateConverter::BodyFrdToUnrealQuaternion(
        FFixedWingCoordinateConverter::BodyFrdToNedFromEulerRadians(
            0.0, FMath::DegreesToRadians(20.0), 0.0));
    const FVector ForwardDirection = NoseUp.GetForwardVector();
    TestTrue(
        TEXT("Positive aerospace pitch raises the nose"),
        ForwardDirection.Z > 0.34 && ForwardDirection.X > 0.93);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
    FFixedWingQuaternionTest,
    "FixedWingSim.Coordinates.QuaternionNormalizationAndWrap",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FFixedWingQuaternionTest::RunTest(const FString& Parameters)
{
    const FQuat Heading359 = FFixedWingCoordinateConverter::BodyFrdToUnrealQuaternion(
        FFixedWingCoordinateConverter::BodyFrdToNedFromEulerRadians(
            0.0, 0.0, FMath::DegreesToRadians(359.0)));
    const FQuat Heading1 = FFixedWingCoordinateConverter::BodyFrdToUnrealQuaternion(
        FFixedWingCoordinateConverter::BodyFrdToNedFromEulerRadians(
            0.0, 0.0, FMath::DegreesToRadians(1.0)));
    const FQuat Midpoint =
        FFixedWingCoordinateConverter::InterpolateQuaternionShortestPath(
            Heading359, Heading1, 0.5);

    TestTrue(
        TEXT("Converted quaternion is normalized"),
        FMath::IsNearlyEqual(Midpoint.SizeSquared(), 1.0, 1.0e-6));
    TestTrue(
        TEXT("359-to-1 degree interpolation follows the short path through North"),
        FVector::DotProduct(Midpoint.GetForwardVector(), FVector::ForwardVector) > 0.9999);

    const FQuat Invalid(
        std::numeric_limits<double>::quiet_NaN(),
        0.0,
        0.0,
        0.0);
    TestTrue(
        TEXT("Invalid source attitude fails closed to identity"),
        FFixedWingCoordinateConverter::BodyFrdToUnrealQuaternion(Invalid)
            .Equals(FQuat::Identity));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
    FFixedWingNadirCameraTest,
    "FixedWingSim.Coordinates.NadirCameraMount",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FFixedWingNadirCameraTest::RunTest(const FString& Parameters)
{
    const FQuat Mount = FFixedWingCoordinateConverter::MakeNadirCameraMountQuaternion();
    TestTrue(
        TEXT("Camera forward vector points body-down"),
        NearlyEqualVector(Mount.GetForwardVector(), -FVector::UpVector));
    TestTrue(
        TEXT("Camera image-up axis points toward aircraft nose"),
        NearlyEqualVector(Mount.GetUpVector(), FVector::ForwardVector));
    return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS

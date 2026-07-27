#include "FixedWingCoordinateConverter.h"

#include "Math/RotationMatrix.h"

FVector FFixedWingCoordinateConverter::NedPositionMetersToUnrealCentimeters(const FVector& NedMeters)
{
    return FVector(NedMeters.X * 100.0, NedMeters.Y * 100.0, -NedMeters.Z * 100.0);
}

FVector FFixedWingCoordinateConverter::NedDirectionToUnreal(const FVector& NedDirection)
{
    return FVector(NedDirection.X, NedDirection.Y, -NedDirection.Z);
}

FQuat FFixedWingCoordinateConverter::BodyFrdToNedFromEulerRadians(
    const double Roll,
    const double Pitch,
    const double Yaw)
{
    const double HalfRoll = Roll * 0.5;
    const double HalfPitch = Pitch * 0.5;
    const double HalfYaw = Yaw * 0.5;

    const double Cr = FMath::Cos(HalfRoll);
    const double Sr = FMath::Sin(HalfRoll);
    const double Cp = FMath::Cos(HalfPitch);
    const double Sp = FMath::Sin(HalfPitch);
    const double Cy = FMath::Cos(HalfYaw);
    const double Sy = FMath::Sin(HalfYaw);

    // Hamilton quaternion for active body-to-NED Rz(yaw)*Ry(pitch)*Rx(roll).
    FQuat Result(
        Sr * Cp * Cy - Cr * Sp * Sy,
        Cr * Sp * Cy + Sr * Cp * Sy,
        Cr * Cp * Sy - Sr * Sp * Cy,
        Cr * Cp * Cy + Sr * Sp * Sy);
    Result.Normalize();
    return Result;
}

FQuat FFixedWingCoordinateConverter::BodyFrdToUnrealQuaternion(const FQuat& BodyFrdToNed)
{
    if (BodyFrdToNed.ContainsNaN() ||
        !FMath::IsFinite(BodyFrdToNed.SizeSquared()) ||
        BodyFrdToNed.SizeSquared() <= UE_SMALL_NUMBER) {
        return FQuat::Identity;
    }

    FQuat NormalizedSource = BodyFrdToNed;
    NormalizedSource.Normalize();

    const FVector ForwardNed = NormalizedSource.RotateVector(FVector::ForwardVector);
    const FVector RightNed = NormalizedSource.RotateVector(FVector::RightVector);

    const FVector ForwardUnreal = NedDirectionToUnreal(ForwardNed).GetSafeNormal();
    const FVector RightUnreal = NedDirectionToUnreal(RightNed).GetSafeNormal();

    FQuat Result = FRotationMatrix::MakeFromXY(ForwardUnreal, RightUnreal).ToQuat();
    Result.Normalize();
    return Result;
}

FQuat FFixedWingCoordinateConverter::InterpolateQuaternionShortestPath(
    const FQuat& A,
    const FQuat& B,
    const double Alpha)
{
    FQuat Result = FQuat::Slerp(A, B, FMath::Clamp(Alpha, 0.0, 1.0));
    Result.Normalize();
    return Result;
}

FQuat FFixedWingCoordinateConverter::MakeNadirCameraMountQuaternion()
{
    FQuat Result = FRotationMatrix::MakeFromXZ(-FVector::UpVector, FVector::ForwardVector).ToQuat();
    Result.Normalize();
    return Result;
}

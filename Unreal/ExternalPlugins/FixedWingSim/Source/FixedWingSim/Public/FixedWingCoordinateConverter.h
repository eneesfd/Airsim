#pragma once

#include "CoreMinimal.h"

/**
 * Explicit frame conversions used by the visual bridge.
 *
 * Source world: local NED (+X North, +Y East, +Z Down), metres.
 * Source body: FRD (+X Forward, +Y Right, +Z Down).
 * UE world:    +X North, +Y East, +Z Up, centimetres.
 * UE actor:    +X Forward, +Y Right, +Z Up.
 */
struct FIXEDWINGSIM_API FFixedWingCoordinateConverter
{
    static FVector NedPositionMetersToUnrealCentimeters(const FVector& NedMeters);
    static FVector NedDirectionToUnreal(const FVector& NedDirection);

    /** Standard right-handed aerospace Z-Y-X rotation, returned body-FRD to NED. */
    static FQuat BodyFrdToNedFromEulerRadians(double Roll, double Pitch, double Yaw);

    /**
     * Change both world and body bases with basis vectors, then construct a
     * normalized UE quaternion. No hand-authored Euler sign mapping is used.
     */
    static FQuat BodyFrdToUnrealQuaternion(const FQuat& BodyFrdToNed);

    static FQuat InterpolateQuaternionShortestPath(const FQuat& A, const FQuat& B, double Alpha);

    /** Nadir mount: capture +X points body-down and image up points body-forward. */
    static FQuat MakeNadirCameraMountQuaternion();
};

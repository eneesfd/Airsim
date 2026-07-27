#include "FixedWingAirSimCameraAdapterComponent.h"

#include "Components/SceneComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Misc/AutomationTest.h"

THIRD_PARTY_INCLUDES_START
#include "PIPCamera.h"
THIRD_PARTY_INCLUDES_END

#if WITH_DEV_AUTOMATION_TESTS

struct FFixedWingAirSimCameraAdapterTestAccess
{
    static void ProvideResolvedCamera(
        UFixedWingAirSimCameraAdapterComponent& Adapter,
        APIPCamera* Camera)
    {
        Adapter.DatasetCamera = Camera;
    }

    static double GetLastSuccessfulSyncSeconds(
        const UFixedWingAirSimCameraAdapterComponent& Adapter)
    {
        return Adapter.LastSuccessfulSyncSeconds;
    }
};

namespace
{
UWorld* FindAutomationWorld()
{
    if (!GEngine) {
        return nullptr;
    }

    for (const FWorldContext& Context : GEngine->GetWorldContexts()) {
        UWorld* World = Context.World();
        if (IsValid(World) &&
            (World->WorldType == EWorldType::Editor ||
             World->WorldType == EWorldType::PIE ||
             World->WorldType == EWorldType::Game)) {
            return World;
        }
    }
    return nullptr;
}

AActor* SpawnTransientActor(UWorld& World, UClass& ActorClass)
{
    FActorSpawnParameters Parameters;
    Parameters.ObjectFlags |= RF_Transient;
    Parameters.SpawnCollisionHandlingOverride =
        ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    return World.SpawnActor<AActor>(
        &ActorClass,
        FTransform::Identity,
        Parameters);
}
} // namespace

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
    FFixedWingAirSimCameraAdapterLifecycleTest,
    "FixedWingSim.AirSimCameraAdapter.FreshStaleRecoveryLifecycle",
    EAutomationTestFlags::EditorContext |
        EAutomationTestFlags::EngineFilter)

bool FFixedWingAirSimCameraAdapterLifecycleTest::RunTest(
    const FString& Parameters)
{
    AddExpectedError(
        TEXT("AirSim dataset camera sync became stale:"),
        EAutomationExpectedErrorFlags::Contains,
        2);

    UWorld* World = FindAutomationWorld();
    if (!TestNotNull(TEXT("Automation world is available"), World)) {
        return false;
    }

    AActor* Owner = SpawnTransientActor(*World, *AActor::StaticClass());
    if (!TestNotNull(TEXT("Transient adapter owner spawned"), Owner)) {
        return false;
    }

    USceneComponent* SourceCamera =
        NewObject<USceneComponent>(Owner, TEXT("DatasetSourceCamera"));
    Owner->AddInstanceComponent(SourceCamera);
    Owner->SetRootComponent(SourceCamera);
    SourceCamera->RegisterComponent();
    SourceCamera->SetWorldLocationAndRotation(
        FVector(123.0, -456.0, 789.0),
        FRotator(-35.0, 72.0, 8.0));

    UFixedWingAirSimCameraAdapterComponent* Adapter =
        NewObject<UFixedWingAirSimCameraAdapterComponent>(
            Owner,
            TEXT("DatasetAdapter"));
    Owner->AddInstanceComponent(Adapter);
    Adapter->RegisterComponent();
    Adapter->Configure(
        true,
        TEXT("FixedWingDatasetCamera"),
        1.0f,
        5.0f);

    AActor* CameraActor =
        SpawnTransientActor(*World, *APIPCamera::StaticClass());
    APIPCamera* DatasetCamera = Cast<APIPCamera>(CameraActor);
    if (!TestNotNull(TEXT("Transient AirSim camera spawned"), DatasetCamera)) {
        World->DestroyActor(Owner);
        return false;
    }

    FFixedWingAirSimCameraAdapterTestAccess::ProvideResolvedCamera(
        *Adapter,
        DatasetCamera);
    Adapter->SynchronizeToSource(SourceCamera, true);

    FFixedWingAirSimCameraSyncStatus Status = Adapter->GetSyncStatus();
    TestEqual(
        TEXT("Fresh source pose synchronizes the resolved camera"),
        Status.State,
        EFixedWingAirSimCameraSyncState::Synchronized);
    TestTrue(
        TEXT("AirSim camera receives the native source location"),
        DatasetCamera->GetActorLocation().Equals(
            SourceCamera->GetComponentLocation(),
            UE_KINDA_SMALL_NUMBER));
    TestTrue(
        TEXT("AirSim camera receives the native source rotation"),
        DatasetCamera->GetActorQuat().Equals(
            SourceCamera->GetComponentQuat(),
            UE_KINDA_SMALL_NUMBER));

    const double FirstSyncSeconds =
        FFixedWingAirSimCameraAdapterTestAccess::
            GetLastSuccessfulSyncSeconds(*Adapter);
    Adapter->SynchronizeToSource(SourceCamera, false);
    Status = Adapter->GetSyncStatus();
    TestEqual(
        TEXT("Stale telemetry makes prior synchronization sticky-stale"),
        Status.State,
        EFixedWingAirSimCameraSyncState::Stale);
    TestEqual(
        TEXT("Stale telemetry does not advance the successful-sync timestamp"),
        FFixedWingAirSimCameraAdapterTestAccess::
            GetLastSuccessfulSyncSeconds(*Adapter),
        FirstSyncSeconds);

    Adapter->SynchronizeToSource(SourceCamera, true);
    Status = Adapter->GetSyncStatus();
    TestEqual(
        TEXT("Fresh telemetry recovers synchronization"),
        Status.State,
        EFixedWingAirSimCameraSyncState::Synchronized);
    const double RecoveredSyncSeconds =
        FFixedWingAirSimCameraAdapterTestAccess::
            GetLastSuccessfulSyncSeconds(*Adapter);
    TestTrue(
        TEXT("Recovery refreshes the successful-sync timestamp"),
        RecoveredSyncSeconds >= FirstSyncSeconds);

    World->DestroyActor(DatasetCamera);
    Adapter->SynchronizeToSource(SourceCamera, true);
    Status = Adapter->GetSyncStatus();
    TestEqual(
        TEXT("Destroyed AirSim camera reports stale"),
        Status.State,
        EFixedWingAirSimCameraSyncState::Stale);
    TestEqual(
        TEXT("Destroyed camera does not advance the successful-sync timestamp"),
        FFixedWingAirSimCameraAdapterTestAccess::
            GetLastSuccessfulSyncSeconds(*Adapter),
        RecoveredSyncSeconds);

    CameraActor =
        SpawnTransientActor(*World, *APIPCamera::StaticClass());
    APIPCamera* ReplacementCamera = Cast<APIPCamera>(CameraActor);
    if (TestNotNull(
            TEXT("Replacement AirSim camera spawned"),
            ReplacementCamera)) {
        FFixedWingAirSimCameraAdapterTestAccess::ProvideResolvedCamera(
            *Adapter,
            ReplacementCamera);
        Adapter->SynchronizeToSource(SourceCamera, true);
        Status = Adapter->GetSyncStatus();
        TestEqual(
            TEXT("Reacquired AirSim camera returns to synchronized"),
            Status.State,
            EFixedWingAirSimCameraSyncState::Synchronized);
        TestTrue(
            TEXT("Replacement camera receives the current source transform"),
            ReplacementCamera->GetActorTransform().Equals(
                SourceCamera->GetComponentTransform(),
                UE_KINDA_SMALL_NUMBER));
        World->DestroyActor(ReplacementCamera);
    }

    Adapter->DestroyComponent();
    World->DestroyActor(Owner);
    return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS

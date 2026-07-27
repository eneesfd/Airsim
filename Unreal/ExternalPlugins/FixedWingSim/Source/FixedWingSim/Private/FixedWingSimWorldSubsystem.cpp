#include "FixedWingSimWorldSubsystem.h"

#include "FixedWingSimLog.h"
#include "FixedWingVisualPawn.h"

#include "Engine/World.h"
#include "EngineUtils.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

void UFixedWingSimWorldSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
    Super::OnWorldBeginPlay(InWorld);

    if (!FParse::Param(FCommandLine::Get(), TEXT("FixedWingSim")) ||
        !InWorld.IsGameWorld() ||
        IsRunningDedicatedServer()) {
        return;
    }

    for (TActorIterator<AFixedWingVisualPawn> It(&InWorld); It; ++It) {
        UE_LOG(
            LogFixedWingSim,
            Log,
            TEXT("-FixedWingSim bootstrap found existing pawn %s; no duplicate spawned"),
            *It->GetName());
        return;
    }

    FActorSpawnParameters SpawnParameters;
    SpawnParameters.Name = TEXT("FixedWingVisualPawn_Auto");
    SpawnParameters.SpawnCollisionHandlingOverride =
        ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

    AFixedWingVisualPawn* SpawnedPawn = InWorld.SpawnActor<AFixedWingVisualPawn>(
        AFixedWingVisualPawn::StaticClass(),
        FTransform::Identity,
        SpawnParameters);

    if (SpawnedPawn) {
        UE_LOG(
            LogFixedWingSim,
            Log,
            TEXT("-FixedWingSim bootstrap spawned %s"),
            *SpawnedPawn->GetName());
    }
    else {
        UE_LOG(LogFixedWingSim, Error, TEXT("-FixedWingSim bootstrap failed to spawn pawn"));
    }
}

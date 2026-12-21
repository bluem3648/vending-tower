#include "VTCartoonFilter.h"

#include "Components/PrimitiveComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Materials/MaterialInterface.h"

namespace
{
	const TCHAR* AnimeCartoonMaterialPath = TEXT("/Game/VendingTower/FX/MI_VT_Cartoon_Anime.MI_VT_Cartoon_Anime");

	// Art/Source/Arena/gen_arena.py 의 Vending_Plaza_0~5 좌표 (cm)
	const FVector2D PlazaVendingLocations[] = {
		FVector2D( 600.0,  120.0),
		FVector2D( 600.0, -120.0),
		FVector2D(-600.0,  120.0),
		FVector2D(-600.0, -120.0),
		FVector2D( 120.0,  600.0),
		FVector2D(-120.0, -600.0),
	};

	bool IsCenterPlazaVending(const AActor* Actor)
	{
		if (!IsValid(Actor) || !Actor->IsA<AStaticMeshActor>())
		{
			return false;
		}
#if WITH_EDITOR
		const FString Label = Actor->GetActorLabel();
		if (Label.StartsWith(TEXT("Vending_Plaza_")))
		{
			return true;
		}
#endif
		// 패키징 빌드에서는 액터 라벨이 없으므로 정확한 XY 좌표 + 자판기 높이 범위로 매칭
		const FVector Loc = Actor->GetActorLocation();
		if (Loc.Z < -10.0 || Loc.Z > 220.0)
		{
			return false;
		}
		for (const FVector2D& Target : PlazaVendingLocations)
		{
			if (FVector2D::DistSquared(FVector2D(Loc.X, Loc.Y), Target) <= 30.0 * 30.0)
			{
				const FBox Bounds = Actor->GetComponentsBoundingBox(true);
				const FVector Size = Bounds.GetSize();
				if (Size.X <= 160.0 && Size.Y <= 160.0 && Size.Z <= 260.0)
				{
					return true;
				}
			}
		}
		return false;
	}
}

bool UVTCartoonSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	if (!Super::ShouldCreateSubsystem(Outer))
	{
		return false;
	}
	const UWorld* World = Cast<UWorld>(Outer);
	if (!World || IsRunningDedicatedServer() || World->GetNetMode() == NM_DedicatedServer)
	{
		return false;
	}
	return World->WorldType == EWorldType::Game || World->WorldType == EWorldType::PIE;
}

void UVTCartoonSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	ApplyCartoonFilter(InWorld);
	RemoveCenterPlazaVendingMachines(InWorld);
}

void UVTCartoonSubsystem::Deinitialize()
{
	if (IsValid(CartoonVolume))
	{
		CartoonVolume->Destroy();
		CartoonVolume = nullptr;
	}
	Super::Deinitialize();
}

void UVTCartoonSubsystem::ApplyCartoonFilter(UWorld& InWorld)
{
	if (IsValid(CartoonVolume))
	{
		return;
	}
	UMaterialInterface* CartoonMat = LoadObject<UMaterialInterface>(nullptr, AnimeCartoonMaterialPath);
	if (!CartoonMat)
	{
		return;
	}

	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	APostProcessVolume* Volume = InWorld.SpawnActor<APostProcessVolume>(FVector::ZeroVector, FRotator::ZeroRotator, Params);
	if (!Volume)
	{
		return;
	}
	Volume->bUnbound = true;
	Volume->bEnabled = true;
	Volume->Priority = 100.f;
	Volume->BlendWeight = 1.f;
	Volume->Settings.WeightedBlendables.Array.Reset();
	Volume->Settings.WeightedBlendables.Array.Emplace(1.f, CartoonMat);
	CartoonVolume = Volume;
}

void UVTCartoonSubsystem::RemoveCenterPlazaVendingMachines(UWorld& InWorld)
{
	if (!InWorld.GetMapName().Contains(TEXT("L_Arena")))
	{
		return;
	}
	for (TActorIterator<AStaticMeshActor> It(&InWorld); It; ++It)
	{
		AStaticMeshActor* Actor = *It;
		if (!IsCenterPlazaVending(Actor))
		{
			continue;
		}
		Actor->SetActorHiddenInGame(true);
		Actor->SetActorEnableCollision(false);
		if (UStaticMeshComponent* MeshComp = Actor->GetStaticMeshComponent())
		{
			MeshComp->SetVisibility(false, true);
			MeshComp->SetHiddenInGame(true, true);
			MeshComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			MeshComp->SetCastShadow(false);
		}
	}
}

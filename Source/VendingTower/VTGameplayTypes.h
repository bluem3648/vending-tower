#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "VTGameplayTypes.generated.h"

class UStaticMesh;

UENUM(BlueprintType)
enum class EVTPhase : uint8 { WaitingForPlayers, Explore, Stack, Fight, Result };

UENUM(BlueprintType)
enum class EVTLandingGrade : uint8 { Perfect, Good, Risky, Miss };

UENUM(BlueprintType)
enum class EVTItemKind : uint8 { Can, Snack, PetBottle, GlassBottle };

USTRUCT(BlueprintType)
struct VENDINGTOWER_API FVTItemType : public FTableRowBase
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadOnly)
    EVTItemKind Kind = EVTItemKind::Can;

    UPROPERTY(EditAnywhere, BlueprintReadOnly)
    TObjectPtr<UStaticMesh> Mesh = nullptr;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="1"))
    float Width = 40.f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="1"))
    float Height = 50.f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="1"))
    float BaseHP = 30.f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0"))
    float SpawnWeight = 4.f;
};

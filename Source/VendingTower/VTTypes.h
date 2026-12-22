#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "VTTypes.generated.h"

class UStaticMesh;
class UMaterialInterface;

/** 게임 단계. 블루프린트에서는 E_VT_MatchPhase 로 보인다. */
UENUM(BlueprintType, meta = (DisplayName = "E_VT_MatchPhase"))
enum class EVTMatchPhase : uint8
{
	WaitingForPlayers UMETA(DisplayName = "WaitingForPlayers"),
	Explore           UMETA(DisplayName = "Explore"),
	Stack             UMETA(DisplayName = "Stack"),
	Fight             UMETA(DisplayName = "Fight"),
	Result            UMETA(DisplayName = "Result"),
};

/** AI 난이도. 블루프린트에서는 E_VT_BotLevel 로 보인다. */
UENUM(BlueprintType, meta = (DisplayName = "E_VT_BotLevel"))
enum class EVTBotLevel : uint8
{
	Easy   UMETA(DisplayName = "Easy"),
	Normal UMETA(DisplayName = "Normal"),
	Hard   UMETA(DisplayName = "Hard"),
};

/** 착지 판정. 블루프린트에서는 E_VT_LandingGrade 로 보인다. */
UENUM(BlueprintType, meta = (DisplayName = "E_VT_LandingGrade"))
enum class EVTLandingGrade : uint8
{
	Perfect UMETA(DisplayName = "Perfect"),
	Good    UMETA(DisplayName = "Good"),
	Risky   UMETA(DisplayName = "Risky"),
	Miss    UMETA(DisplayName = "Miss"),
};

/** 아이템 종류. 블루프린트에서는 E_VT_ItemKind 로 보인다. */
UENUM(BlueprintType, meta = (DisplayName = "E_VT_ItemKind"))
enum class EVTItemKind : uint8
{
	Can         UMETA(DisplayName = "Can"),
	Snack       UMETA(DisplayName = "Snack"),
	PetBottle   UMETA(DisplayName = "PetBottle"),
	GlassBottle UMETA(DisplayName = "GlassBottle"),
};

/** DT_VT_ItemTypes 의 행. 블루프린트에서는 F_VT_ItemType 으로 보인다. */
USTRUCT(BlueprintType, meta = (DisplayName = "F_VT_ItemType"))
struct FVTItemType : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Item")
	EVTItemKind Kind = EVTItemKind::Can;

	/** 영웅이가 만든 메시 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Item")
	TSoftObjectPtr<UStaticMesh> Mesh;

	/** 흔들리는 축 방향 폭(cm). 안정도 계산에 쓴다 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Item")
	float Width = 30.f;

	/** 높이(cm). 탑 높이 계산에 쓴다 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Item")
	float Height = 30.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Item")
	float BaseHP = 30.f;

	/** 무작위로 뽑힐 가중치 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Item")
	float SpawnWeight = 1.f;

	/** 디자인(머티리얼 인스턴스). 아이템이 생길 때 하나를 무작위로 고른다. 비어 있으면 메시 기본 머티리얼 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Item")
	TArray<TSoftObjectPtr<UMaterialInterface>> Designs;
};

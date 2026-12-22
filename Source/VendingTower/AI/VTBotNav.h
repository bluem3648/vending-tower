#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Subsystems/WorldSubsystem.h"
#include "VTBotNav.generated.h"

/** 다음 지점까지 가는 방법 */
enum class EVTBotMove : uint8
{
	Walk,
	Jump,   // 올라가거나 틈을 건넌다. 높으면 2단 점프
	Drop,   // 걸어 나가서 떨어진다
	Hook,   // 갈고리를 걸고 끌려간 뒤 공중에서 한 번 더 점프
	Count
};

struct FVTBotStep
{
	FVector Feet = FVector::ZeroVector;
	FVector Hook = FVector::ZeroVector;
	EVTBotMove Move = EVTBotMove::Walk;
	int32 Node = INDEX_NONE;
	int32 From = INDEX_NONE;
};

/** AI 들이 최근 판에 탑을 쌓은 자리. 방을 새로 만들어도 게임을 끌 때까지 남는다 */
UCLASS()
class VENDINGTOWER_API UVTBotMemory : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	void Remember(const FString& Map, const FVector& Anchor);
	TArray<FVector> GetRecent(const FString& Map) const { return Recent.FindRef(Map); }

private:
	TMap<FString, TArray<FVector>> Recent;
};

/**
 * AI 가 다니는 길 지도. 맵의 충돌을 직접 훑어 만들어서 맵 파일을 고칠 필요가 없고 새 맵에서도 그대로 쓴다.
 * 걷기뿐 아니라 캐릭터의 점프, 뛰어내리기, 갈고리로 갈 수 있는 곳(지붕 등)까지 이어진다. 서버에서 AI 가 있을 때만 만든다.
 */
UCLASS()
class VENDINGTOWER_API UVTBotNav : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	/** 프레임마다 조금씩 만들기 시작한다 (이미 만들었으면 아무것도 안 한다) */
	void StartBuild();
	/** 한 번에 끝까지 만든다 (테스트용) */
	void BuildNow();
	bool IsReady() const { return Stage == EStage::Ready; }

	/** 이 발 위치에서 가장 가까운 지점 */
	int32 FindNode(const FVector& Feet, float MaxDistance = 260.f) const;
	bool FindPath(const FVector& FromFeet, int32 ToNode, TArray<FVTBotStep>& OutPath) const;
	/** 여기서 모든 지점까지 걸리는 시간(초). 못 가는 곳은 아주 큰 값 */
	void GetTravelTimes(const FVector& FromFeet, TArray<float>& OutSeconds) const;

	/** 갔다가 돌아올 수도 있는 지점들 */
	const TArray<int32>& GetUsableNodes() const { return Usable; }
	const FVector& GetNodeFeet(int32 Node) const { return Nodes[Node].Feet; }

	/** 실제로 움직여 본 결과. 자꾸 실패하는 길은 점점 피한다 */
	void ReportStep(const FVTBotStep& Step, bool bSuccess);
	void LogStats() const;
	int32 Dashes = 0;
	int32 Throws = 0;

	virtual void Tick(float DeltaTime) override;
	virtual bool IsTickable() const override { return Stage != EStage::Idle && Stage != EStage::Ready; }
	virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UVTBotNav, STATGROUP_Tickables); }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	enum class EStage : uint8 { Idle, Floors, Edges, Hooks, Ready };

	struct FEdge
	{
		int32 To = INDEX_NONE;
		float Cost = 0.f;
		EVTBotMove Move = EVTBotMove::Walk;
		FVector Hook = FVector::ZeroVector;
	};
	struct FNode
	{
		FVector Feet;
		FIntPoint Cell;
		TArray<FEdge, TInlineAllocator<8>> Edges;
		uint8 WalkDirs = 0;   // 8방향 중 걸어서 이어진 방향
	};

	void Advance(double BudgetSeconds);
	void SampleColumn(FIntPoint Cell);
	void LinkNode(int32 Index);
	void LinkHook(int32 Index);
	void AddEdge(int32 From, int32 To, EVTBotMove Move, const FVector& Hook = FVector::ZeroVector);
	void UpdateReach();
	bool BodyFits(const FVector& From, const FVector& To) const;
	bool Search(int32 Start, int32 Goal, TArray<float>& Seconds, TArray<int32>* CameFrom, TArray<int32>* CameBy) const;
	bool CanWalkStraight(const FVector& From, const FVector& To) const;
	int32 NodeInCell(FIntPoint Cell, float Z, float Tolerance) const;
	FVector2D CellCentre(FIntPoint Cell) const;
	const TArray<int32, TInlineAllocator<3>>* Column(FIntPoint Cell) const;
	FCollisionQueryParams Query() const;

	EStage Stage = EStage::Idle;
	int32 Cursor = 0;
	int32 HookRound = 0;
	double WorkSeconds = 0.0;
	FBox Bounds = FBox(ForceInit);
	FIntPoint Size = FIntPoint::ZeroValue;
	TArray<FNode> Nodes;
	TArray<TArray<int32, TInlineAllocator<3>>> Columns;
	TArray<bool> Reached;
	TArray<int32> Seeds;
	TArray<int32> Usable;
	TArray<TWeakObjectPtr<AActor>> Ignored;   // 움직이는 것: 캐릭터, 탑

	TMap<uint64, float> Penalties;
	int32 Tried[static_cast<int32>(EVTBotMove::Count)] = {};
	int32 Failed[static_cast<int32>(EVTBotMove::Count)] = {};
};

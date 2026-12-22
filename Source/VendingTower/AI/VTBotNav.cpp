#include "VTBotNav.h"

#include "../Combat/VTVendingCharacter.h"
#include "../Items/VTStackItem.h"
#include "../Items/VTTower.h"
#include "../VendingTower.h"
#include "Algo/Reverse.h"
#include "Engine/TriggerBox.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerStart.h"

namespace
{
	constexpr float CellSize = 80.f;
	constexpr double FrameBudget = 0.003;

	// AVTVendingCharacter 의 몸과 움직임: 캡슐 50 x 90, 걷기 680, 2단 점프 약 2.9m
	constexpr float BodyRadius = 48.f;
	constexpr float BodyHalfHeight = 88.f;
	constexpr float WalkSpeed = 680.f;
	constexpr float StepUp = 45.f;
	constexpr float MaxJumpUp = 260.f;
	constexpr int32 MaxJumpCells = 4;
	constexpr float MaxDrop = 1200.f;
	constexpr float FloorNormalZ = 0.71f;

	const FIntPoint Directions[] = { {1, 0}, {1, 1}, {0, 1}, {-1, 1}, {-1, 0}, {-1, -1}, {0, -1}, {1, -1} };

	uint64 EdgeKey(int32 From, int32 To) { return (static_cast<uint64>(static_cast<uint32>(From)) << 32) | static_cast<uint32>(To); }
	FVector Centre(const FVector& Feet) { return Feet + FVector(0.0, 0.0, BodyHalfHeight + 4.0); }
}

bool UVTBotNav::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

// ---------------------------------------------------------------- 만들기

void UVTBotNav::StartBuild()
{
	if (Stage != EStage::Idle) return;

	Bounds = FBox(FVector(-2500.0, -2500.0, -100.0), FVector(2500.0, 2500.0, 1200.0));
	for (TActorIterator<ATriggerBox> It(GetWorld()); It; ++It)
	{
		if (It->ActorHasTag(TEXT("VTExploreBounds")))
		{
			Bounds = It->GetComponentsBoundingBox(true);
			break;
		}
	}
	Size = FIntPoint(FMath::CeilToInt(Bounds.GetSize().X / CellSize), FMath::CeilToInt(Bounds.GetSize().Y / CellSize));
	Columns.SetNum(Size.X * Size.Y);
	Stage = EStage::Floors;
	Cursor = 0;
}

void UVTBotNav::BuildNow()
{
	StartBuild();
	while (!IsReady()) Advance(1.0);
}

void UVTBotNav::Tick(float DeltaTime)
{
	Advance(FMath::Clamp(DeltaTime * 0.25, FrameBudget, 0.03));   // 화면이 느린 컴퓨터에서도 2초쯤이면 끝나게
}

void UVTBotNav::Advance(double BudgetSeconds)
{
	Ignored.Reset();
	for (TActorIterator<AVTVendingCharacter> It(GetWorld()); It; ++It) Ignored.Add(*It);
	for (TActorIterator<AVTTower> It(GetWorld()); It; ++It) Ignored.Add(*It);
	for (TActorIterator<AVTStackItem> It(GetWorld()); It; ++It) Ignored.Add(*It);

	const double Start = FPlatformTime::Seconds();
	while (!IsReady() && FPlatformTime::Seconds() - Start < BudgetSeconds)
	{
		switch (Stage)
		{
		case EStage::Floors:
			if (Cursor < Columns.Num())
			{
				SampleColumn(FIntPoint(Cursor % Size.X, Cursor / Size.X));
				++Cursor;
			}
			else
			{
				Stage = EStage::Edges;
				Cursor = 0;
			}
			break;
		case EStage::Edges:
			if (Cursor < Nodes.Num())
			{
				LinkNode(Cursor++);
			}
			else
			{
				for (TActorIterator<APlayerStart> It(GetWorld()); It; ++It)
				{
					const int32 Node = FindNode(It->GetActorLocation() - FVector(0.0, 0.0, 90.0), 600.f);
					if (Node != INDEX_NONE) Seeds.AddUnique(Node);
				}
				if (Seeds.IsEmpty())
				{
					const int32 Node = FindNode(FVector(Bounds.GetCenter().X, Bounds.GetCenter().Y, 0.0), 1500.f);
					if (Node != INDEX_NONE) Seeds.Add(Node);
				}
				UpdateReach();
				Stage = EStage::Hooks;
				Cursor = 0;
				HookRound = 0;
			}
			break;
		case EStage::Hooks:
			if (Cursor < Nodes.Num())
			{
				LinkHook(Cursor++);
			}
			else
			{
				UpdateReach();
				Cursor = 0;
				if (++HookRound >= 2)   // 두 번째는 지붕에서 지붕으로
				{
					Stage = EStage::Ready;
				}
			}
			break;
		default:
			return;
		}
	}
	WorkSeconds += FPlatformTime::Seconds() - Start;

	if (IsReady())
	{
		int32 Counts[static_cast<int32>(EVTBotMove::Count)] = {};
		for (const FNode& Node : Nodes)
		{
			for (const FEdge& Edge : Node.Edges) ++Counts[static_cast<int32>(Edge.Move)];
		}
		int32 High = 0;
		for (const int32 Node : Usable) High += Nodes[Node].Feet.Z > 300.0;
		UE_LOG(LogVendingTower, Log, TEXT("[Bot] 길 지도: 지점 %d (쓸 수 있는 곳 %d, 높은 곳 %d), 걷기 %d 점프 %d 내려가기 %d 갈고리 %d, 계산 %.2f초"),
			Nodes.Num(), Usable.Num(), High, Counts[0], Counts[1], Counts[2], Counts[3], WorkSeconds);
	}
}

FCollisionQueryParams UVTBotNav::Query() const
{
	FCollisionQueryParams Params(SCENE_QUERY_STAT(VTBotNav), false);
	for (const TWeakObjectPtr<AActor>& Actor : Ignored)
	{
		if (Actor.IsValid()) Params.AddIgnoredActor(Actor.Get());
	}
	return Params;
}

FVector2D UVTBotNav::CellCentre(FIntPoint Cell) const
{
	return FVector2D(Bounds.Min.X + (Cell.X + 0.5) * CellSize, Bounds.Min.Y + (Cell.Y + 0.5) * CellSize);
}

const TArray<int32, TInlineAllocator<3>>* UVTBotNav::Column(FIntPoint Cell) const
{
	return Cell.X >= 0 && Cell.Y >= 0 && Cell.X < Size.X && Cell.Y < Size.Y ? &Columns[Cell.Y * Size.X + Cell.X] : nullptr;
}

int32 UVTBotNav::NodeInCell(FIntPoint Cell, float Z, float Tolerance) const
{
	int32 Best = INDEX_NONE;
	if (const auto* Layers = Column(Cell))
	{
		for (const int32 Node : *Layers)
		{
			const float Gap = FMath::Abs(Nodes[Node].Feet.Z - Z);
			if (Gap <= Tolerance)
			{
				Tolerance = Gap;
				Best = Node;
			}
		}
	}
	return Best;
}

void UVTBotNav::SampleColumn(FIntPoint Cell)
{
	const FVector2D XY = CellCentre(Cell);
	const UWorld* World = GetWorld();
	const FCollisionQueryParams Params = Query();
	const FCollisionShape Body = FCollisionShape::MakeCapsule(BodyRadius, BodyHalfHeight);
	double Z = Bounds.Max.Z;
	for (int32 Try = 0; Try < 60 && Z > Bounds.Min.Z; ++Try)
	{
		FHitResult Floor;
		if (!World->LineTraceSingleByChannel(Floor, FVector(XY, Z), FVector(XY, Bounds.Min.Z - 50.0), ECC_Pawn, Params)) return;
		if (Floor.bStartPenetrating)
		{
			Z -= 30.0;   // 속이 찬 물체 안
			continue;
		}
		Z = Floor.ImpactPoint.Z - 15.0;
		if (Floor.ImpactNormal.Z < FloorNormalZ) continue;

		// 몸이 설 수 있는지: 살짝 위에서 내려놓아 본다 (턱이나 울퉁불퉁한 곳은 그만큼 높게 선다)
		for (const float Lift : { StepUp, 6.f })
		{
			FHitResult Stand;
			const FVector Base = Floor.ImpactPoint + FVector(0.0, 0.0, BodyHalfHeight);
			if (World->SweepSingleByChannel(Stand, Base + FVector(0.0, 0.0, Lift), Base - FVector(0.0, 0.0, 10.0),
				FQuat::Identity, ECC_Pawn, Body, Params) && !Stand.bStartPenetrating && Stand.ImpactNormal.Z >= FloorNormalZ)
			{
				FNode& Node = Nodes.AddDefaulted_GetRef();
				Node.Feet = Stand.Location - FVector(0.0, 0.0, BodyHalfHeight);
				Node.Cell = Cell;
				Columns[Cell.Y * Size.X + Cell.X].Add(Nodes.Num() - 1);
				break;
			}
		}
	}
}

bool UVTBotNav::BodyFits(const FVector& From, const FVector& To) const
{
	return !GetWorld()->SweepTestByChannel(From, To, FQuat::Identity, ECC_Pawn,
		FCollisionShape::MakeCapsule(BodyRadius, BodyHalfHeight), Query());
}

void UVTBotNav::AddEdge(int32 From, int32 To, EVTBotMove Move, const FVector& Hook)
{
	const FVector Delta = Nodes[To].Feet - Nodes[From].Feet;
	float Cost = Delta.Size2D() / WalkSpeed;
	switch (Move)
	{
	case EVTBotMove::Jump: Cost += 0.7f + FMath::Max(0.0, Delta.Z) / 300.0; break;
	case EVTBotMove::Drop: Cost += 0.2f + FMath::Sqrt(FMath::Max(0.0, -Delta.Z) / 490.0); break;
	case EVTBotMove::Hook: Cost += 2.5f; break;
	default: break;
	}
	Nodes[From].Edges.Add({ To, Cost, Move, Hook });
}

void UVTBotNav::LinkNode(int32 Index)
{
	const FVector Feet = Nodes[Index].Feet;
	const FIntPoint Cell = Nodes[Index].Cell;
	for (int32 Dir = 0; Dir < 8; ++Dir)
	{
		// 옆 칸으로 걷기
		const int32 Next = NodeInCell(Cell + Directions[Dir], Feet.Z, StepUp);
		if (Next != INDEX_NONE)
		{
			const FVector To = Nodes[Next].Feet;
			const double Z = FMath::Max(Feet.Z, To.Z) + BodyHalfHeight + 6.0;
			if (BodyFits(FVector(Feet.X, Feet.Y, Z), FVector(To.X, To.Y, Z)))
			{
				AddEdge(Index, Next, EVTBotMove::Walk);
				Nodes[Index].WalkDirs |= 1 << Dir;
				continue;
			}
		}

		// 걸어서는 끊긴 방향: 점프로 오르기, 틈 건너기, 뛰어내리기. 방향마다 가장 가까운 것 하나씩
		bool bUp = false, bDown = false;
		for (int32 Reach = 1; Reach <= MaxJumpCells && !(bUp && bDown); ++Reach)
		{
			const auto* Layers = Column(Cell + Directions[Dir] * Reach);
			if (!Layers) break;
			for (const int32 Target : *Layers)
			{
				const FVector To = Nodes[Target].Feet;
				const double Rise = To.Z - Feet.Z;
				const bool bDrop = Rise < -StepUp;
				if (Rise > MaxJumpUp || Rise < -MaxDrop || (bDrop ? bDown : bUp)) continue;
				if (!bDrop && FVector::Dist2D(Feet, To) > (Rise > 120.0 ? 250.0 : 420.0)) continue;
				const double Over = (bDrop ? Feet.Z + 6.0 : FMath::Max(Feet.Z, To.Z) + 20.0) + BodyHalfHeight;
				const FVector A(Feet.X, Feet.Y, Over), B(To.X, To.Y, Over);
				if ((bDrop || BodyFits(Centre(Feet), A)) && BodyFits(A, B) && BodyFits(B, Centre(To)))
				{
					AddEdge(Index, Target, bDrop ? EVTBotMove::Drop : EVTBotMove::Jump);
					(bDrop ? bDown : bUp) = true;
				}
			}
		}
	}
}

void UVTBotNav::LinkHook(int32 Index)
{
	// 아직 못 가는 높은 곳의 가장자리로 갈고리 길을 낸다
	if (Reached[Index] || Nodes[Index].WalkDirs == 0xFF) return;
	const UWorld* World = GetWorld();
	const FCollisionQueryParams Params = Query();
	const FVector Feet = Nodes[Index].Feet;
	const FIntPoint Cell = Nodes[Index].Cell;
	for (int32 Dir = 0; Dir < 8; ++Dir)
	{
		if (Nodes[Index].WalkDirs & (1 << Dir)) continue;
		const FVector Out = FVector(Directions[Dir].X, Directions[Dir].Y, 0.0).GetSafeNormal();

		// 지붕이 끝나는 곳
		double Lip = -1.0;
		for (double Step = 10.0; Step <= 160.0; Step += 10.0)
		{
			FHitResult Under;
			const FVector Probe = Feet + Out * Step;
			if (!World->LineTraceSingleByChannel(Under, Probe + FVector(0.0, 0.0, 40.0), Probe - FVector(0.0, 0.0, 70.0), ECC_Pawn, Params))
			{
				Lip = Step - 10.0;
				break;
			}
		}
		if (Lip < 0.0) continue;
		const FVector Edge = Feet + Out * Lip;

		for (int32 Reach = 3; Reach <= 12; ++Reach)
		{
			const auto* Layers = Column(Cell + Directions[Dir] * Reach);
			if (!Layers) break;
			for (const int32 From : *Layers)
			{
				const FVector Stand = Nodes[From].Feet;
				const double Rise = Feet.Z - Stand.Z;
				if (!Reached[From] || Rise < 150.0 || Rise > 900.0) continue;

				// 손에서 쏜 갈고리가 지붕 끝에 걸리고, 거기까지 몸이 끌려갈 수 있고, 마지막에 올라설 수 있어야 한다
				const FVector Hand = Stand + FVector(0.0, 0.0, 115.0) - Out * 40.0;
				for (const double Below : { 6.0, 18.0, 35.0 })
				{
					const FVector Aim = Edge - FVector(0.0, 0.0, Below) - Out * 4.0;
					const FVector Dir3 = (Aim - Hand).GetSafeNormal();
					FHitResult Bite;
					if (!World->SweepSingleByChannel(Bite, Hand, Aim + Dir3 * 40.0, FQuat::Identity, ECC_WorldDynamic,
						FCollisionShape::MakeSphere(14.f), Params) || Bite.bStartPenetrating
						|| FVector::Dist(Bite.ImpactPoint, Aim) > 45.0) continue;
					const FVector Body = Centre(Stand);
					const FVector Pull = Bite.ImpactPoint - Body;
					const FVector End = Bite.ImpactPoint - Pull.GetSafeNormal() * 115.0;
					const FVector Above(End.X, End.Y, Feet.Z + BodyHalfHeight + 25.0);
					if (!BodyFits(Body, End) || !BodyFits(End, Above)
						|| !BodyFits(Above, FVector(Feet.X, Feet.Y, Above.Z))) continue;
					AddEdge(From, Index, EVTBotMove::Hook, Bite.ImpactPoint);
					return;
				}
			}
		}
	}
}

void UVTBotNav::UpdateReach()
{
	// 시작점에서 갈 수 있는 곳, 그리고 시작점으로 돌아올 수 있는 곳
	Reached.Init(false, Nodes.Num());
	TArray<int32> Queue = Seeds;
	for (const int32 Seed : Seeds) Reached[Seed] = true;
	for (int32 Head = 0; Head < Queue.Num(); ++Head)
	{
		for (const FEdge& Edge : Nodes[Queue[Head]].Edges)
		{
			if (!Reached[Edge.To])
			{
				Reached[Edge.To] = true;
				Queue.Add(Edge.To);
			}
		}
	}

	TArray<TArray<int32>> Incoming;
	Incoming.SetNum(Nodes.Num());
	for (int32 Node = 0; Node < Nodes.Num(); ++Node)
	{
		for (const FEdge& Edge : Nodes[Node].Edges) Incoming[Edge.To].Add(Node);
	}
	TArray<bool> Returns;
	Returns.Init(false, Nodes.Num());
	Queue = Seeds;
	for (const int32 Seed : Seeds) Returns[Seed] = true;
	Usable.Reset();
	for (int32 Head = 0; Head < Queue.Num(); ++Head)
	{
		if (Reached[Queue[Head]]) Usable.Add(Queue[Head]);
		for (const int32 From : Incoming[Queue[Head]])
		{
			if (!Returns[From])
			{
				Returns[From] = true;
				Queue.Add(From);
			}
		}
	}
}

// ---------------------------------------------------------------- 쓰기

int32 UVTBotNav::FindNode(const FVector& Feet, float MaxDistance) const
{
	const FIntPoint Cell(FMath::FloorToInt((Feet.X - Bounds.Min.X) / CellSize), FMath::FloorToInt((Feet.Y - Bounds.Min.Y) / CellSize));
	int32 Best = INDEX_NONE;
	double BestDistance = MaxDistance;
	const int32 Range = FMath::CeilToInt(MaxDistance / CellSize);
	for (int32 X = -Range; X <= Range; ++X)
	{
		for (int32 Y = -Range; Y <= Range; ++Y)
		{
			if (const auto* Layers = Column(Cell + FIntPoint(X, Y)))
			{
				for (const int32 Node : *Layers)
				{
					// 높이 차이는 더 멀게 친다: 벽 너머 지붕보다 같은 층이 먼저
					const FVector Delta = Nodes[Node].Feet - Feet;
					const double Distance = Delta.Size2D() + FMath::Abs(Delta.Z) * 2.0;
					if (Distance < BestDistance)
					{
						BestDistance = Distance;
						Best = Node;
					}
				}
			}
		}
	}
	return Best;
}

bool UVTBotNav::Search(int32 Start, int32 Goal, TArray<float>& Seconds, TArray<int32>* CameFrom, TArray<int32>* CameBy) const
{
	struct FOpen
	{
		float Score;
		int32 Node;
		bool operator<(const FOpen& Other) const { return Score < Other.Score; }
	};
	Seconds.Init(TNumericLimits<float>::Max(), Nodes.Num());
	if (CameFrom) CameFrom->Init(INDEX_NONE, Nodes.Num());
	if (CameBy) CameBy->Init(INDEX_NONE, Nodes.Num());
	const auto Left = [&](int32 Node)
	{
		return Goal == INDEX_NONE ? 0.f : static_cast<float>(FVector::Dist2D(Nodes[Node].Feet, Nodes[Goal].Feet) / WalkSpeed);
	};
	TArray<FOpen> Open;
	Seconds[Start] = 0.f;
	Open.HeapPush({ Left(Start), Start });
	while (Open.Num() > 0)
	{
		FOpen Current;
		Open.HeapPop(Current, EAllowShrinking::No);
		if (Current.Node == Goal) return true;
		if (Current.Score > Seconds[Current.Node] + Left(Current.Node) + 0.001f) continue;
		const FNode& Node = Nodes[Current.Node];
		for (int32 Index = 0; Index < Node.Edges.Num(); ++Index)
		{
			const FEdge& Edge = Node.Edges[Index];
			const float* Penalty = Penalties.IsEmpty() ? nullptr : Penalties.Find(EdgeKey(Current.Node, Edge.To));
			const float Total = Seconds[Current.Node] + Edge.Cost + (Penalty ? *Penalty : 0.f);
			if (Total < Seconds[Edge.To])
			{
				Seconds[Edge.To] = Total;
				if (CameFrom) (*CameFrom)[Edge.To] = Current.Node;
				if (CameBy) (*CameBy)[Edge.To] = Index;
				Open.HeapPush({ Total + Left(Edge.To), Edge.To });
			}
		}
	}
	return Goal == INDEX_NONE;
}

void UVTBotNav::GetTravelTimes(const FVector& FromFeet, TArray<float>& OutSeconds) const
{
	const int32 Start = FindNode(FromFeet);
	if (Start == INDEX_NONE)
	{
		OutSeconds.Init(TNumericLimits<float>::Max(), Nodes.Num());
		return;
	}
	Search(Start, INDEX_NONE, OutSeconds, nullptr, nullptr);
}

bool UVTBotNav::CanWalkStraight(const FVector& From, const FVector& To) const
{
	// 가는 길 내내 바닥이 이어지고 몸이 지나갈 수 있는지
	const int32 Steps = FMath::CeilToInt(FVector::Dist2D(From, To) / (CellSize * 0.5));
	double Highest = FMath::Max(From.Z, To.Z);
	double LastZ = From.Z;
	for (int32 Step = 1; Step < Steps; ++Step)
	{
		const FVector Point = FMath::Lerp(From, To, static_cast<double>(Step) / Steps);
		const FIntPoint Cell(FMath::FloorToInt((Point.X - Bounds.Min.X) / CellSize), FMath::FloorToInt((Point.Y - Bounds.Min.Y) / CellSize));
		const int32 Node = NodeInCell(Cell, LastZ, StepUp);
		if (Node == INDEX_NONE) return false;
		LastZ = Nodes[Node].Feet.Z;
		Highest = FMath::Max(Highest, LastZ);
	}
	if (Highest - FMath::Min(From.Z, To.Z) > StepUp * 1.5) return false;
	const double Z = Highest + BodyHalfHeight + 6.0;
	return BodyFits(FVector(From.X, From.Y, Z), FVector(To.X, To.Y, Z));
}

bool UVTBotNav::FindPath(const FVector& FromFeet, int32 ToNode, TArray<FVTBotStep>& OutPath) const
{
	OutPath.Reset();
	const int32 Start = FindNode(FromFeet);
	if (!IsReady() || Start == INDEX_NONE || !Nodes.IsValidIndex(ToNode)) return false;
	TArray<float> Seconds;
	TArray<int32> CameFrom, CameBy;
	if (!Search(Start, ToNode, Seconds, &CameFrom, &CameBy)) return false;

	TArray<FVTBotStep> Raw;
	for (int32 Node = ToNode; Node != Start; Node = CameFrom[Node])
	{
		const FEdge& Edge = Nodes[CameFrom[Node]].Edges[CameBy[Node]];
		Raw.Add({ Nodes[Node].Feet, Edge.Hook, Edge.Move, Node, CameFrom[Node] });
	}
	Raw.Add({ Nodes[Start].Feet, FVector::ZeroVector, EVTBotMove::Walk, Start, Start });
	Algo::Reverse(Raw);

	// 걷는 구간은 격자를 따라 꺾지 않고 갈 수 있는 데까지 똑바로
	OutPath.Add(Raw[0]);
	for (int32 Index = 0; Index + 1 < Raw.Num();)
	{
		int32 Next = Index + 1;
		if (Raw[Next].Move == EVTBotMove::Walk)
		{
			for (int32 Far = Next + 1; Far < Raw.Num() && Far <= Index + 24 && Raw[Far].Move == EVTBotMove::Walk; ++Far)
			{
				if (!CanWalkStraight(Raw[Index].Feet, Raw[Far].Feet)) break;
				Next = Far;
			}
		}
		OutPath.Add(Raw[Next]);
		Index = Next;
	}
	return true;
}

void UVTBotNav::ReportStep(const FVTBotStep& Step, bool bSuccess)
{
	++Tried[static_cast<int32>(Step.Move)];
	if (!bSuccess)
	{
		++Failed[static_cast<int32>(Step.Move)];
		Penalties.FindOrAdd(EdgeKey(Step.From, Step.Node)) += Step.Move == EVTBotMove::Hook ? 60.f : 6.f;   // 갈고리는 안 걸리는 자리면 늘 안 걸린다
	}
}

void UVTBotNav::LogStats() const
{
	UE_LOG(LogVendingTower, Log, TEXT("[Bot] 이동 결과(성공/시도): 걷기 %d/%d 점프 %d/%d 내려가기 %d/%d 갈고리 %d/%d, 돌진 %d번 던지기 %d번"),
		Tried[0] - Failed[0], Tried[0], Tried[1] - Failed[1], Tried[1], Tried[2] - Failed[2], Tried[2], Tried[3] - Failed[3], Tried[3], Dashes, Throws);
}

void UVTBotMemory::Remember(const FString& Map, const FVector& Anchor)
{
	TArray<FVector>& Spots = Recent.FindOrAdd(Map);
	Spots.Add(Anchor);
	if (Spots.Num() > 6) Spots.RemoveAt(0);   // AI 1명이면 여섯 판, 2명이면 세 판
}

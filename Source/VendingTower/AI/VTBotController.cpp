#include "VTBotController.h"

#include "../Combat/VTVendingCharacter.h"
#include "../Pawns/VTCranePawn.h"
#include "../Pawns/VTGhostPawn.h"
#include "../VTGameMode.h"
#include "../VTGameState.h"
#include "../VTPlayerController.h"
#include "../VTSubwayTrain.h"
#include "../VendingTower.h"
#include "Components/CapsuleComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"

namespace
{
	constexpr float ArriveRadius = 40.f;
	constexpr double StuckSeconds = 0.9;
	constexpr int32 MaxRepaths = 4;
	constexpr double HighSpotZ = 150.0;       // 이보다 높으면 지붕이나 구조물 위
	constexpr double CrowdDistance = 900.0;   // 다른 AI 탑과 띄우는 거리
	constexpr double PastDistance = 1200.0;   // 지난 판 자리와 띄우는 거리
}

AVTBotController::AVTBotController()
{
	PrimaryActorTick.bCanEverTick = true;
	bWantsPlayerState = true;
	bSetControlRotationFromPawnOrientation = false;   // 돌진 방향을 직접 정한다
}

void AVTBotController::SetLevel(EVTBotLevel Level)
{
	const AVTBotController* Normal = GetClass()->GetDefaultObject<AVTBotController>();   // 보통 = 기본값
	const auto Pick = [Level](float Easy, float Mid, float Hard)
	{
		return Level == EVTBotLevel::Easy ? Easy : (Level == EVTBotLevel::Hard ? Hard : Mid);
	};
	DropError = Pick(35.f, Normal->DropError, 10.f);
	DropThinkTime = Pick(0.9f, Normal->DropThinkTime, 0.15f);
	ThrowError = Pick(150.f, Normal->ThrowError, 25.f);
	PunchPause = Pick(1.f, Normal->PunchPause, 0.05f);
	SkillPause = Pick(4.f, Normal->SkillPause, 0.6f);
	GuardChance = Pick(0.1f, Normal->GuardChance, 0.6f);
	LookInterval = Pick(0.6f, Normal->LookInterval, 0.18f);
	TowerSight = Pick(1500.f, Normal->TowerSight, 3500.f);
	SpotChoice = Pick(1.f, Normal->SpotChoice, 0.12f);
	SpotSlack = Pick(10.f, Normal->SpotSlack, 0.45f);
}

void AVTBotController::HandlePhaseChanged(EVTMatchPhase NewPhase)
{
	GameplayPhase = NewPhase;
	PhaseStarted = GetWorld()->GetTimeSeconds();
	DropAfter = -1.0;
	StopMoving();
	Spots.Reset();
	Candidates.Reset();
	bChoseSpots = bPlaced = false;
	ResetFight();
	if (UVTBotNav* Nav = GetWorld()->GetSubsystem<UVTBotNav>())
	{
		Nav->StartBuild();
	}
	if (NewPhase == EVTMatchPhase::Result)
	{
		if (AVTVendingCharacter* Fighter = Cast<AVTVendingCharacter>(GetPawn()))
		{
			Fighter->StopForResult();
		}
	}
}

void AVTBotController::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	switch (GameplayPhase)
	{
	case EVTMatchPhase::Explore:
		if (AVTGhostPawn* Ghost = Cast<AVTGhostPawn>(GetPawn())) TickExplore(Ghost);
		break;
	case EVTMatchPhase::Stack:
		if (AVTCranePawn* Crane = Cast<AVTCranePawn>(GetPawn())) TickStack(Crane);
		break;
	case EVTMatchPhase::Fight:
		// 탑이 무너져 탈락한 AI는 보이지 않는 고스트로 가만히 관전만 한다
		if (AVTVendingCharacter* Fighter = Cast<AVTVendingCharacter>(GetPawn()); Fighter && !Fighter->IsExplorer()) TickFight(Fighter);
		break;
	default:
		break;
	}
}

// ---------------------------------------------------------------- 이동

FVector AVTBotController::FeetOf(const ACharacter* Body)
{
	return Body->GetActorLocation() - FVector(0.0, 0.0, Body->GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
}

void AVTBotController::StopMoving()
{
	Path.Reset();
	StepIndex = 0;
	GoalNode = INDEX_NONE;
	Repaths = 0;
}

bool AVTBotController::MoveToNode(int32 Node)
{
	StopMoving();
	const AVTVendingCharacter* Body = Cast<AVTVendingCharacter>(GetPawn());
	GoalNode = Node;
	return Body && Repath(Body);
}

bool AVTBotController::Repath(const AVTVendingCharacter* Body)
{
	const UVTBotNav* Nav = GetWorld()->GetSubsystem<UVTBotNav>();
	StepIndex = 0;
	bTookOff = bSecondJump = bHookFired = bHookPulled = false;
	LandedAt = -1.0;
	StepStarted = LastProgressAt = GetWorld()->GetTimeSeconds();
	BestDistance = TNumericLimits<double>::Max();
	if (!Nav || !Nav->FindPath(FeetOf(Body), GoalNode, Path))
	{
		Path.Reset();
		return false;
	}
	return true;
}

void AVTBotController::FinishStep(bool bSuccess)
{
	if (UVTBotNav* Nav = GetWorld()->GetSubsystem<UVTBotNav>(); Nav && StepIndex > 0)
	{
		Nav->ReportStep(Path[StepIndex], bSuccess);
		if (!bSuccess && GetPawn())
		{
			UE_LOG(LogVendingTower, Verbose, TEXT("[Bot] 이동 실패: 방법 %d, %s -> %s, 지금 %s"), static_cast<int32>(Path[StepIndex].Move),
				*Path[StepIndex - 1].Feet.ToCompactString(), *Path[StepIndex].Feet.ToCompactString(), *GetPawn()->GetActorLocation().ToCompactString());
		}
	}
	if (bSuccess)
	{
		++StepIndex;
		StepStarted = LastProgressAt = GetWorld()->GetTimeSeconds();
		BestDistance = TNumericLimits<double>::Max();
		bTookOff = bSecondJump = bHookFired = bHookPulled = false;
		LandedAt = -1.0;
	}
}

void AVTBotController::WalkToward(AVTVendingCharacter* Body, const FVector& Target, float Scale)
{
	const FVector Dir = (Target - Body->GetActorLocation()).GetSafeNormal2D();
	if (Dir.IsNearlyZero()) return;
	SetControlRotation(FRotator(0.f, Dir.Rotation().Yaw, 0.f));
	if (Body->GetFightController() && !Body->IsHitStunned() && !Body->IsAttackLocked() && !Body->bDashing && !Body->bHookPulling)
	{
		Body->AddMovementInput(Dir, Scale);   // 사람의 WASD 와 같은 제한
	}
}

void AVTBotController::TryDash(AVTVendingCharacter* Body)
{
	// 앞이 한참 똑바로 비어 있을 때만: 돌진은 약 14m 를 멈추지 못하고 간다
	const FVector To = Path[StepIndex].Feet - FeetOf(Body);
	if (To.Size2D() < 1450.0 || FMath::Abs(To.Z) > 40.0 || !Body->CanUseSkill()
		|| Body->GetSkillCooldownLeft(SkillDash) > 0.f) return;
	const FVector Dir = To.GetSafeNormal2D();
	if (FVector::DotProduct(Body->GetVelocity().GetSafeNormal2D(), Dir) < 0.98) return;
	SetControlRotation(FRotator(0.f, Dir.Rotation().Yaw, 0.f));
	Body->DashPressed();
	if (UVTBotNav* Nav = GetWorld()->GetSubsystem<UVTBotNav>()) ++Nav->Dashes;
}

AVTBotController::EMove AVTBotController::TickMove(AVTVendingCharacter* Body)
{
	if (Path.IsEmpty()) return GoalNode == INDEX_NONE ? EMove::Idle : EMove::Failed;
	if (StepIndex >= Path.Num()) return EMove::Arrived;

	const double Now = GetWorld()->GetTimeSeconds();
	const UCharacterMovementComponent* Movement = Body->GetCharacterMovement();
	const bool bGround = Movement->IsMovingOnGround();
	if (Body->IsDead())
	{
		StopMoving();
		return EMove::Failed;
	}
	if (Body->IsHitStunned() || (Body->bDashing && Path[StepIndex].Move != EVTBotMove::Walk))
	{
		StepStarted = LastProgressAt = Now;   // 맞아서 못 움직이는 동안은 막힌 게 아니다
		return EMove::Moving;
	}

	const FVTBotStep Step = Path[StepIndex];
	const FVector Feet = FeetOf(Body);
	const FVector To = Step.Feet - Feet;
	const double Distance = To.Size2D();
	const bool bLast = StepIndex + 1 >= Path.Num();
	const bool bNextNeedsStand = !bLast && Path[StepIndex + 1].Move != EVTBotMove::Walk;
	bool bFailed = false;

	if (Step.Move == EVTBotMove::Walk)
	{
		const bool bThere = Distance < (bNextNeedsStand ? 28.f : ArriveRadius) && FMath::Abs(To.Z) < 80.0;
		// 돌진 등으로 살짝 지나쳤으면 되돌아가지 않는다
		const bool bPassed = !bNextNeedsStand && !bLast && StepIndex > 0 && Distance < 260.0 && FMath::Abs(To.Z) < 80.0
			&& FVector::DotProduct(To.GetSafeNormal2D(), (Step.Feet - Path[StepIndex - 1].Feet).GetSafeNormal2D()) < -0.5;
		if ((bThere || bPassed) && (bGround || !bNextNeedsStand))
		{
			FinishStep(true);
			return StepIndex >= Path.Num() ? EMove::Arrived : EMove::Moving;
		}
		// 점프나 갈고리 자리 앞에서는 속도를 줄여 정확히 선다
		WalkToward(Body, Step.Feet, bNextNeedsStand || bLast ? FMath::Clamp(static_cast<float>(Distance / 160.0), 0.25f, 1.f) : 1.f);
		if (Body->bDashing && Distance < 200.0) Body->MulticastEndDash();
		if (bGround) TryDash(Body);
		if (Distance < BestDistance - 15.0)
		{
			BestDistance = Distance;
			LastProgressAt = Now;
		}
		else if (Now - LastProgressAt > StuckSeconds)
		{
			if (!bSecondJump && bGround)
			{
				bSecondJump = true;   // 한 번은 뛰어넘어 본다
				LastProgressAt = Now;
				Body->StartJump();
			}
			else
			{
				bFailed = true;
			}
		}
		if (To.Z > 120.0 && bGround) bFailed = true;   // 길에서 떨어졌다
	}
	else if (Step.Move == EVTBotMove::Hook && !bHookPulled)
	{
		// 멈춰 서서 조준하고 쏜다. 빗나가면 바로 다시 쏠 수 있다
		if (Body->bHookPulling)
		{
			bHookPulled = bTookOff = true;
		}
		else if (!bHookFired && bGround && Body->GetVelocity().Size2D() < 30.0
			&& Body->GetSkillCooldownLeft(SkillHook) <= 0.f && Body->CanUseSkill())
		{
			SetAimPoint(Step.Hook);
			Body->HookPressed();
			bHookFired = true;
			LastProgressAt = Now;
		}
		else if (!bHookFired)
		{
			LastProgressAt = Now;
		}
		if (Now - LastProgressAt > 1.5 || Now - StepStarted > 7.5) bFailed = true;
	}
	else
	{
		// 점프, 뛰어내리기, 갈고리 뒤 올라서기
		if (bGround && bTookOff)
		{
			if (Distance < 90.0 && FMath::Abs(To.Z) < 60.0)
			{
				FinishStep(true);
				return StepIndex >= Path.Num() ? EMove::Arrived : EMove::Moving;
			}
			if (LandedAt < 0.0) LandedAt = Now;
			if (FMath::Abs(To.Z) < 60.0) WalkToward(Body, Step.Feet);   // 같은 높이에 내렸으면 마저 걷는다
			if (Now - LandedAt > (FMath::Abs(To.Z) < 60.0 ? 0.8 : 0.05)) bFailed = true;
		}
		else if (bGround)
		{
			if (Step.Move == EVTBotMove::Drop)
			{
				WalkToward(Body, Step.Feet, 0.6f);
				if (Distance < 60.0 && FMath::Abs(To.Z) < 60.0) bTookOff = true;
			}
			else
			{
				WalkToward(Body, Step.Feet, 0.6f);
				Body->StartJump();
			}
		}
		else
		{
			bTookOff = true;
			LandedAt = -1.0;
			if (!Body->bHookPulling)
			{
				// 너무 빠르면 놓아서 목표를 지나치지 않게
				const double Closing = FVector::DotProduct(Body->GetVelocity(), To.GetSafeNormal2D());
				const double FallTime = FMath::Max(0.1, (Body->GetVelocity().Z + FMath::Sqrt(FMath::Max(0.0,
					FMath::Square(Body->GetVelocity().Z) - 1960.0 * FMath::Min(0.0, To.Z)))) / 980.0);
				if (Distance > 20.0) WalkToward(Body, Step.Feet, Closing * FallTime > Distance + 40.0 ? -1.f : 1.f);
				const bool bTooLow = To.Z > -15.0 && Body->GetVelocity().Z < 60.0;
				const bool bTooShort = Step.Move == EVTBotMove::Jump && Body->GetVelocity().Z < -50.0 && To.Z > -60.0 && Distance > 90.0;
				if (!bSecondJump && Step.Move != EVTBotMove::Drop && (bTooLow || bTooShort))
				{
					bSecondJump = true;
					Body->StartJump();
				}
			}
		}
		if (Now - StepStarted > (Step.Move == EVTBotMove::Hook ? 9.0 : 4.0)) bFailed = true;
	}

	if (bFailed)
	{
		FinishStep(false);
		if (++Repaths > MaxRepaths || !Repath(Body))
		{
			Path.Reset();
			return EMove::Failed;
		}
	}
	return EMove::Moving;
}

// ---------------------------------------------------------------- 탐색: 숨길 자리

float AVTBotController::ScoreHidingSpot(const FVector& Anchor) const
{
	// 멀리서 잘 안 보일수록 좋다: 사방 16곳에서 땅에 선 사람과 지붕에 선 사람의 눈 중 막힌 비율
	const FCollisionQueryParams Query(SCENE_QUERY_STAT(VTBotHide), false, GetPawn());
	const FVector Top = Anchor + FVector(0.0, 0.0, 90.0);
	int32 Blocked = 0;
	for (int32 Side = 0; Side < 16; ++Side)
	{
		const FVector Out = Anchor + FRotator(0.0, Side * 22.5, 0.0).Vector() * 1400.0;
		const double Floor = Anchor.Z - HeightAboveFloor(Anchor.Z);
		for (const double EyeZ : { 150.0, 600.0 })
		{
			Blocked += GetWorld()->LineTraceTestByChannel(Top, FVector(Out.X, Out.Y, Floor + EyeZ), ECC_Visibility, Query);
		}
	}
	const float Hidden = Blocked / 32.f;
	const float High = FMath::Clamp(static_cast<float>(HeightAboveFloor(Anchor.Z) / 400.0), 0.f, 1.f) * 0.1f;   // 지붕은 부수러 가기도 어렵다
	// 시작하자마자 보이는 자리는 피한다. 탑이 쌓였을 때의 높이로 본다
	int32 Exposed = 0;
	for (const FVector& Eye : SpawnEyes)
	{
		Exposed += !GetWorld()->LineTraceTestByChannel(Anchor + FVector(0.0, 0.0, 170.0), Eye, ECC_Visibility, Query);
	}
	return Hidden + High - (SpawnEyes.Num() > 0 ? 0.6f * Exposed / SpawnEyes.Num() : 0.f);
}

double AVTBotController::HeightAboveFloor(double Z) const
{
	double Floor = 0.0;
	for (const double Level : FloorLevels)
	{
		if (Level <= Z + 60.0) Floor = Level;
	}
	return FMath::Max(0.0, Z - Floor);
}

int32 AVTBotController::ZoneOf(const FVector& Point, const FBox2D& Area)
{
	const FVector2D Size = Area.GetSize();
	const auto Third = [](double At, double Length) { return FMath::Clamp(FMath::FloorToInt32(3.0 * At / FMath::Max(1.0, Length)), 0, 2); };
	return Third(Point.X - Area.Min.X, Size.X) + 3 * Third(Point.Y - Area.Min.Y, Size.Y);
}

int32 AVTBotController::ChooseSpot(const TArray<FSpot>& From, const FBox2D& Area, const TArray<FVector>& Taken, const TArray<FVector>& Past) const
{
	if (From.IsEmpty()) return INDEX_NONE;
	TArray<int32> Left;
	float Best = -TNumericLimits<float>::Max();
	for (int32 Index = 0; Index < From.Num(); ++Index)
	{
		Left.Add(Index);
		Best = FMath::Max(Best, From[Index].Score);
	}
	// 조건에 맞는 자리가 하나도 없으면 그 조건은 넘어간다
	const auto Keep = [&Left](TFunctionRef<bool(int32)> Wanted)
	{
		const TArray<int32> Kept = Left.FilterByPredicate([&Wanted](int32 Index) { return Wanted(Index); });
		if (Kept.Num() > 0) Left = Kept;
	};
	const auto AwayFrom = [&From](const TArray<FVector>& Others, double Distance)
	{
		return [&From, &Others, Distance](int32 Index)
		{
			return !Others.ContainsByPredicate([&](const FVector& Other) { return FVector::Dist2D(Other, From[Index].Anchor) < Distance; });
		};
	};
	Keep([&](int32 Index) { return From[Index].Score >= Best - SpotSlack; });
	Keep(AwayFrom(Taken, CrowdDistance));
	Keep(AwayFrom(Past, PastDistance));
	const bool bHigh = FMath::FRand() < HighSpotChance;
	Keep([&](int32 Index) { return (HeightAboveFloor(From[Index].Anchor.Z) >= HighSpotZ) == bHigh; });

	TArray<int32> Zones;
	for (const int32 Index : Left) Zones.AddUnique(ZoneOf(From[Index].Anchor, Area));
	const int32 Zone = Zones[FMath::RandHelper(Zones.Num())];
	Keep([&](int32 Index) { return ZoneOf(From[Index].Anchor, Area) == Zone; });
	Left.Sort([&From](int32 A, int32 B) { return From[A].Score > From[B].Score; });
	return Left[FMath::RandHelper(FMath::Clamp(FMath::CeilToInt32(Left.Num() * SpotChoice), 1, Left.Num()))];
}

void AVTBotController::TickExplore(AVTGhostPawn* Ghost)
{
	const UVTBotNav* Nav = GetWorld()->GetSubsystem<UVTBotNav>();
	if (!Nav || !Nav->IsReady() || bPlaced) return;
	const double Now = GetWorld()->GetTimeSeconds();
	const AVTGameState* GS = GetWorld()->GetGameState<AVTGameState>();
	const double Left = GS ? GS->GetRemainingTime() : 10.0;

	if (!bChoseSpots)
	{
		if (Candidates.IsEmpty() && Spots.IsEmpty())
		{
			// 제시간에 갈 수 있는 곳들 중 무작위로. 구조물이 많은 쪽만 뽑히지 않게 구역마다, 높은 곳은 따로 뽑는다
			if (!Ghost->GetCharacterMovement()->IsMovingOnGround()) return;
			TArray<float> Seconds;
			Nav->GetTravelTimes(FeetOf(Ghost), Seconds);
			SpotArea = FBox2D(ForceInit);
			// 층이 여럿인 맵: 걸어다닐 자리의 5분의 1 이상이 모인 높이를 한 층의 바닥으로 본다
			TMap<int32, int32> Levels;
			for (const int32 Node : Nav->GetUsableNodes())
			{
				const FVector& Feet = Nav->GetNodeFeet(Node);
				SpotArea += FVector2D(Feet);
				++Levels.FindOrAdd(FMath::RoundToInt32(Feet.Z / 50.0));
			}
			FloorLevels.Reset();
			for (const auto& Level : Levels)
			{
				if (Level.Value * 5 >= Nav->GetUsableNodes().Num()) FloorLevels.Add(Level.Key * 50.0);
			}
			FloorLevels.Sort();
			TArray<int32> InTime[2][9];
			for (const int32 Node : Nav->GetUsableNodes())
			{
				const FVector& Feet = Nav->GetNodeFeet(Node);
				if (AVTSubwayTrain::IsOnTrack(GetWorld(), Feet)) continue;   // 열차가 지나가는 선로에는 쌓지 않는다
				if (Seconds[Node] < (Left - 3.0) * 0.75) InTime[HeightAboveFloor(Feet.Z) >= HighSpotZ][ZoneOf(Feet, SpotArea)].Add(Node);
			}
			for (int32 High = 0; High < 2; ++High)
			{
				for (TArray<int32>& Zone : InTime[High])
				{
					for (int32 Pick = 0; Pick < (High ? 8 : 16) && Zone.Num() > 0; ++Pick)
					{
						const int32 At = FMath::RandHelper(Zone.Num());
						Candidates.Add(Zone[At]);
						Zone.RemoveAtSwap(At, 1, EAllowShrinking::No);
					}
				}
			}
			if (Candidates.IsEmpty()) return;
			SpawnEyes.Reset();
			if (AVTGameMode* GM = GetWorld()->GetAuthGameMode<AVTGameMode>())
			{
				for (int32 Side = 0; Side < 6; ++Side)
				{
					FRotator Unused;
					SpawnEyes.Add(GM->FindArenaSpawn(Side * 60.f, Unused) + FVector(0.0, 0.0, 60.0));
				}
			}
		}
		for (int32 Check = 0; Check < 6 && Candidates.Num() > 0; ++Check)
		{
			const int32 Node = Candidates.Pop(EAllowShrinking::No);
			FVector Anchor;
			if (Ghost->CanTowerStandAt(Nav->GetNodeFeet(Node), Anchor)) Spots.Add({ Anchor, Node, ScoreHidingSpot(Anchor) });
		}
		if (Candidates.Num() > 0) return;
		Spots.Sort([](const FSpot& A, const FSpot& B) { return A.Score > B.Score; });
		TArray<FVector> Taken;
		for (TActorIterator<AVTBotController> It(GetWorld()); It; ++It)
		{
			if (*It != this && It->bChoseSpots && It->Spots.Num() > 0) Taken.Add(It->Spots[0].Anchor);
		}
		const UVTBotMemory* Memory = UGameInstance::GetSubsystem<UVTBotMemory>(GetGameInstance());
		const int32 Chosen = ChooseSpot(Spots, SpotArea, Taken, Memory ? Memory->GetRecent(GetWorld()->GetMapName()) : TArray<FVector>());
		if (Chosen > 0) Spots.Swap(0, Chosen);
		bChoseSpots = true;
		if (Spots.Num() > 0) MoveToNode(Spots[0].Node);
		return;
	}
	if (Spots.IsEmpty()) return;

	const EMove Result = TickMove(Ghost);
	if (Result == EMove::Arrived)
	{
		bPlaced = Ghost->PickAnchor(Spots[0].Anchor);
		UE_LOG(LogVendingTower, Log, TEXT("[Bot] %s: 숨김 자리 %s %s (%.1f초 걸림, 점수 %.2f)"), *GetNameSafe(this),
			*Spots[0].Anchor.ToCompactString(), bPlaced ? TEXT("확정") : TEXT("거절됨"), Now - PhaseStarted, Spots[0].Score);
		UVTBotMemory* Memory = UGameInstance::GetSubsystem<UVTBotMemory>(GetGameInstance());
		if (bPlaced && Memory) Memory->Remember(GetWorld()->GetMapName(), Spots[0].Anchor);
	}
	if (Result == EMove::Failed || (Result == EMove::Arrived && !bPlaced))
	{
		// 다음으로 좋은 자리. 시간이 모자라면 가까운 데로
		Spots.RemoveAt(0);
		const FVector Feet = FeetOf(Ghost);
		while (Spots.Num() > 0 && FVector::Dist(Spots[0].Anchor, Feet) > FMath::Max(300.0, (Left - 3.0) * 450.0)) Spots.RemoveAt(0);
		if (Spots.Num() > 0) MoveToNode(Spots[0].Node);
	}
	else if (!bPlaced && Left < 0.6 && Ghost->GetCharacterMovement()->IsMovingOnGround())
	{
		// 못 도착했다: 지금 선 곳에라도
		bPlaced = Ghost->PickAnchor(FeetOf(Ghost));
		UE_LOG(LogVendingTower, Log, TEXT("[Bot] %s: 시간 부족, 지금 자리에 %s"), *GetNameSafe(this), bPlaced ? TEXT("확정") : TEXT("실패"));
		StopMoving();
		Spots.Reset();
	}
}

// ---------------------------------------------------------------- 쌓기

void AVTBotController::TickStack(AVTCranePawn* Crane)
{
	if (!Crane->CanDropNow())
	{
		DropAfter = -1.0;
		return;
	}
	const double Now = GetWorld()->GetTimeSeconds();
	const float Goal = Crane->GetSupportOffset() + DropMiss;
	const float Side = FMath::Sign(Crane->GetSwingOffset() - Goal);
	if (DropAfter < 0.0)
	{
		DropAfter = Now + DropThinkTime;
		// 두 번 더해서 대부분 가운데 근처, 가끔 크게 빗나가게
		DropMiss = 0.5f * DropError * (FMath::FRandRange(-1.f, 1.f) + FMath::FRandRange(-1.f, 1.f));
		if (!GetOwnTower()) DropMiss = 0.f;   // 첫 물건은 가운데로: 하나도 못 쌓으면 바로 탈락이라
		LastSide = 0.f;
		return;
	}
	// 흔들리는 물건이 목표를 지나는 순간 떨어뜨린다
	const bool bCrossed = LastSide != 0.f && Side != LastSide;
	LastSide = Side;
	if (bCrossed && Now >= DropAfter)
	{
		Crane->Drop();
	}
}

namespace VTMatch
{
	bool IsPlayer(const AController* Controller)
	{
		return IsValid(Controller) && (Controller->IsA<AVTPlayerController>() || Controller->IsA<AVTBotController>());
	}

	EVTMatchPhase GetPhase(const AController* Controller)
	{
		if (const AVTPlayerController* Human = Cast<AVTPlayerController>(Controller)) return Human->GetGameplayPhase();
		if (const AVTBotController* Bot = Cast<AVTBotController>(Controller)) return Bot->GetGameplayPhase();
		return EVTMatchPhase::WaitingForPlayers;
	}

	bool IsLocalHuman(const APawn* Pawn)
	{
		const APlayerController* Human = Pawn ? Cast<APlayerController>(Pawn->GetController()) : nullptr;
		return Human && Human->IsLocalController();
	}

	void MarkTowerHit(AController* Controller, AActor* Tower)
	{
		if (AVTPlayerController* Human = Cast<AVTPlayerController>(Controller)) Human->MarkTowerHit(Tower);
	}

	void ShowLandingGrade(AController* Controller, EVTLandingGrade Grade)
	{
		if (AVTPlayerController* Human = Cast<AVTPlayerController>(Controller)) Human->ShowLandingGrade(Grade);
	}
}

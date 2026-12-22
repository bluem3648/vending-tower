#include "VTBotController.h"

#include "../Combat/VTVendingCharacter.h"
#include "../Pawns/VTCranePawn.h"
#include "../Pawns/VTGhostPawn.h"
#include "../VTGameState.h"
#include "../VTPlayerController.h"
#include "../VendingTower.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"

namespace
{
	constexpr float ArriveRadius = 40.f;
	constexpr double StuckSeconds = 0.9;
	constexpr int32 MaxRepaths = 4;
	constexpr int32 BotSkillDash = 0, BotSkillThrow = 1, BotSkillHook = 2;   // AVTVendingCharacter::GetSkillCooldown 순서
	constexpr double ThrowFlySpeed = 2700.0;
}

AVTBotController::AVTBotController()
{
	PrimaryActorTick.bCanEverTick = true;
	bWantsPlayerState = true;
	bSetControlRotationFromPawnOrientation = false;   // 돌진 방향을 직접 정한다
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
	ThrowTarget.Reset();
	NextLookAt = 0.0;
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
		if (AVTVendingCharacter* Fighter = Cast<AVTVendingCharacter>(GetPawn())) TickFight(Fighter);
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
		|| Body->GetSkillCooldownLeft(BotSkillDash) > 0.f) return;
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
			&& Body->GetSkillCooldownLeft(BotSkillHook) <= 0.f && Body->CanUseSkill())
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
				WalkToward(Body, Step.Feet);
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
		for (const double EyeZ : { 150.0, 600.0 })
		{
			Blocked += GetWorld()->LineTraceTestByChannel(Top, FVector(Out.X, Out.Y, EyeZ), ECC_Visibility, Query);
		}
	}
	const float Hidden = Blocked / 32.f;
	const float High = FMath::Clamp(static_cast<float>(Anchor.Z / 400.0), 0.f, 1.f) * 0.1f;   // 지붕은 부수러 가기도 어렵다
	return Hidden + High;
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
			// 제시간에 갈 수 있는 곳들 중 무작위로
			if (!Ghost->GetCharacterMovement()->IsMovingOnGround()) return;
			TArray<float> Seconds;
			Nav->GetTravelTimes(FeetOf(Ghost), Seconds);
			TArray<int32> InTime;
			for (const int32 Node : Nav->GetUsableNodes())
			{
				if (Seconds[Node] < (Left - 3.0) * 0.75) InTime.Add(Node);
			}
			for (int32 Pick = 0; Pick < 160 && InTime.Num() > 0; ++Pick)
			{
				const int32 At = FMath::RandHelper(InTime.Num());
				Candidates.Add(InTime[At]);
				InTime.RemoveAtSwap(At, 1, EAllowShrinking::No);
			}
			if (Candidates.IsEmpty()) return;
		}
		for (int32 Check = 0; Check < 6 && Candidates.Num() > 0; ++Check)
		{
			const int32 Node = Candidates.Pop(EAllowShrinking::No);
			FVector Anchor;
			if (Ghost->CanTowerStandAt(Nav->GetNodeFeet(Node), Anchor)) Spots.Add({ Anchor, Node, ScoreHidingSpot(Anchor) });
		}
		if (Candidates.Num() > 0) return;
		Spots.Sort([](const FSpot& A, const FSpot& B) { return A.Score > B.Score; });
		// 늘 같은 구석이면 재미없으니 좋은 자리 중 아무 데나. 다른 AI 가 고른 자리 옆은 피한다
		TArray<FVector> Taken;
		for (TActorIterator<AVTBotController> It(GetWorld()); It; ++It)
		{
			if (*It != this && It->bChoseSpots && It->Spots.Num() > 0) Taken.Add(It->Spots[0].Anchor);
		}
		Spots.StableSort([&Taken](const FSpot& A, const FSpot& B)
		{
			const auto Crowded = [&Taken](const FSpot& Spot)
			{
				return Taken.ContainsByPredicate([&Spot](const FVector& Other) { return FVector::Dist2D(Other, Spot.Anchor) < 900.0; });
			};
			return !Crowded(A) && Crowded(B);
		});
		if (Spots.Num() > 1) Spots.Swap(0, FMath::RandHelper(FMath::Max(1, Spots.Num() / 4)));
		bChoseSpots = true;
		if (Spots.Num() > 0) MoveToNode(Spots[0].Node);
		return;
	}
	if (Spots.IsEmpty()) return;

	const EMove Result = TickMove(Ghost);
	if (Result == EMove::Arrived)
	{
		bPlaced = Ghost->PickAnchor(Spots[0].Anchor);
		UE_LOG(LogVendingTower, Log, TEXT("[Bot] %s: 숨김 자리 %s %s (%.1f초 걸림)"), *GetNameSafe(this),
			*Spots[0].Anchor.ToCompactString(), bPlaced ? TEXT("확정") : TEXT("거절됨"), Now - PhaseStarted);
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

// ---------------------------------------------------------------- 싸움: 돌아다니며 던지기

AVTVendingCharacter* AVTBotController::FindVisibleOpponent(const AVTVendingCharacter* Fighter, float Range) const
{
	AVTVendingCharacter* Best = nullptr;
	double Nearest = Range;
	const FVector Eyes = Fighter->GetActorLocation() + FVector(0.0, 0.0, 60.0);
	for (TActorIterator<AVTVendingCharacter> It(GetWorld()); It; ++It)
	{
		if (*It == Fighter || It->IsDead() || It->IsExplorer() || !VTMatch::IsPlayer(It->GetController())) continue;
		const double Distance = FVector::Dist(Eyes, It->GetActorLocation());
		if (Distance >= Nearest) continue;
		FCollisionQueryParams Query(SCENE_QUERY_STAT(VTBotSee), false, Fighter);
		Query.AddIgnoredActor(*It);
		if (GetWorld()->LineTraceTestByChannel(Eyes, It->GetActorLocation() + FVector(0.0, 0.0, 30.0), ECC_Visibility, Query)) continue;
		Best = *It;
		Nearest = Distance;
	}
	return Best;
}

void AVTBotController::Patrol(AVTVendingCharacter* Fighter)
{
	const UVTBotNav* Nav = GetWorld()->GetSubsystem<UVTBotNav>();
	const EMove Result = TickMove(Fighter);
	if (Result == EMove::Moving || !Nav || !Nav->IsReady() || Nav->GetUsableNodes().IsEmpty()
		|| !Fighter->GetCharacterMovement()->IsMovingOnGround()) return;
	// 다음 갈 곳: 몇 군데 뽑아서 너무 가깝지 않은 곳
	int32 Goal = INDEX_NONE;
	for (int32 Try = 0; Try < 6; ++Try)
	{
		Goal = Nav->GetUsableNodes()[FMath::RandHelper(Nav->GetUsableNodes().Num())];
		if (FVector::Dist2D(Nav->GetNodeFeet(Goal), Fighter->GetActorLocation()) > 900.0) break;
	}
	MoveToNode(Goal);
}

void AVTBotController::TickFight(AVTVendingCharacter* Fighter)
{
	if (Fighter->IsDead())
	{
		StopMoving();
		ThrowTarget.Reset();
		return;
	}

	const double Now = GetWorld()->GetTimeSeconds();
	if (AVTVendingCharacter* Target = ThrowTarget.Get())
	{
		// 던지는 동안 계속 겨눈다. 날아가는 시간만큼 앞을 본다
		const double Distance = FVector::Dist(Fighter->GetActorLocation(), Target->GetActorLocation());
		SetAimPoint(Target->GetActorLocation() + Target->GetVelocity() * (Distance / ThrowFlySpeed)
			+ ThrowMiss * (Distance / 1000.0));
		if (Fighter->ThrowReleaseAt > 0.0) return;
		ThrowTarget.Reset();
		LastProgressAt = StepStarted = Now;
	}

	const bool bWalking = !Path.IsValidIndex(StepIndex) || Path[StepIndex].Move == EVTBotMove::Walk;
	if (bWalking && Now >= NextLookAt && Fighter->GetCharacterMovement()->IsMovingOnGround()
		&& Fighter->CanUseSkill() && Fighter->GetSkillCooldownLeft(BotSkillThrow) <= 0.f)
	{
		NextLookAt = Now + 0.25;
		if (AVTVendingCharacter* Target = FindVisibleOpponent(Fighter, ThrowRange))
		{
			ThrowTarget = Target;
			ThrowMiss = FMath::VRand() * FMath::FRandRange(0.f, ThrowError);
			SetAimPoint(Target->GetActorLocation());
			Fighter->ThrowPressed();
			if (UVTBotNav* Nav = GetWorld()->GetSubsystem<UVTBotNav>()) ++Nav->Throws;
			return;
		}
	}
	Patrol(Fighter);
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

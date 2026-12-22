// AVTBotController 의 싸움 단계: 상대 탑 찾기, 부수기, 1대1 싸움, 자기 탑 지키기.
// 상대 탑 위치는 게임에서 받아 오지 않고 눈에 보였을 때만 안다.
#include "VTBotController.h"

#include "../Combat/VTVendingCharacter.h"
#include "../Items/VTStackItem.h"
#include "../Items/VTTower.h"
#include "../VTPlayerState.h"
#include "../VTSubwayTrain.h"
#include "../VendingTower.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"

namespace
{
	constexpr double ThrowFlySpeed = 2700.0;
	constexpr double PunchReach = 205.0;      // 판정 끝 155 + 반지름 50
	constexpr double SwingTop = 150.0;        // 발에서 주먹이 닿는 높이까지
	constexpr double JumpSwingRise = 230.0;   // 2단 점프로 더 닿는 높이

	double Flat(const FVector& A, const FVector& B) { return FVector::Dist2D(A, B); }
	/** 맨 위 물건의 가운데 (물건의 액터 위치는 밑면이다) */
	FVector TopCentre(const AVTTower* Tower)
	{
		const AVTStackItem* Top = Tower->GetTopItem();
		if (!Top) return Tower->GetActorLocation();
		const FVector Bottom = Top->GetActorLocation();
		return FVector(Bottom.X, Bottom.Y, (Bottom.Z + Tower->GetTopZ()) * 0.5);
	}
	/** 남은 물건 수와 맨 위 HP. 맞을 때마다 줄어든다 */
	float TowerLife(const AVTTower* Tower)
	{
		return Tower->GetItemCount() * 1000.f + IVTTowerInfo::Execute_GetTopItemHP(Tower);
	}
}

AVTTower* AVTBotController::GetOwnTower() const
{
	const AVTPlayerState* PS = GetPlayerState<AVTPlayerState>();
	AVTTower* Tower = PS ? Cast<AVTTower>(PS->Tower) : nullptr;
	return IsValid(Tower) && Tower->GetItemCount() > 0 ? Tower : nullptr;
}

bool AVTBotController::IsEnemyTower(const AVTTower* Tower) const
{
	return IsValid(Tower) && Tower->GetItemCount() > 0 && Tower->GetOwner() != this
		&& VTMatch::IsPlayer(Cast<AController>(Tower->GetOwner()));
}

bool AVTBotController::CanSee(const AVTVendingCharacter* Fighter, const FVector& Point, const AActor* Target) const
{
	FCollisionQueryParams Query(SCENE_QUERY_STAT(VTBotSee), false, Fighter);
	Query.AddIgnoredActor(Target);
	for (TActorIterator<AVTStackItem> It(GetWorld()); It; ++It)
	{
		if (It->GetOwner() == Target) Query.AddIgnoredActor(*It);
	}
	return !GetWorld()->LineTraceTestByChannel(Fighter->GetActorLocation() + FVector(0.0, 0.0, 60.0), Point, ECC_Visibility, Query);
}

AVTVendingCharacter* AVTBotController::FindVisibleOpponent(const AVTVendingCharacter* Fighter, float Range) const
{
	AVTVendingCharacter* Best = nullptr;
	double Nearest = Range;
	for (TActorIterator<AVTVendingCharacter> It(GetWorld()); It; ++It)
	{
		if (*It == Fighter || It->IsDead() || It->IsExplorer() || !VTMatch::IsPlayer(It->GetController())) continue;
		const double Distance = FVector::Dist(Fighter->GetActorLocation(), It->GetActorLocation());
		if (Distance >= Nearest || !CanSee(Fighter, It->GetActorLocation() + FVector(0.0, 0.0, 30.0), *It)) continue;
		Best = *It;
		Nearest = Distance;
	}
	return Best;
}

// ---------------------------------------------------------------- 둘러보기

void AVTBotController::LookAround(const AVTVendingCharacter* Fighter)
{
	const double Now = GetWorld()->GetTimeSeconds();
	const FVector Eyes = Fighter->GetActorLocation() + FVector(0.0, 0.0, 60.0);

	for (TActorIterator<AVTTower> It(GetWorld()); It; ++It)
	{
		if (!IsEnemyTower(*It) || KnownTowers.Contains(*It)) continue;
		const AVTStackItem* Top = It->GetTopItem();
		if (!Top || FVector::Dist(Eyes, TopCentre(*It)) > TowerSight) continue;
		if (CanSee(Fighter, TopCentre(*It), *It) || CanSee(Fighter, It->GetActorLocation() + FVector(0.0, 0.0, 40.0), *It))
		{
			KnownTowers.Add(*It);
			UE_LOG(LogVendingTower, Log, TEXT("[Bot] %s: %s 의 탑 발견 (싸움 %.1f초)"), *GetNameSafe(this),
				*GetNameSafe(It->GetOwner()), Now - PhaseStarted);
		}
	}

	// 눈으로 확인한 곳은 다시 뒤지지 않는다
	const UVTBotNav* Nav = GetWorld()->GetSubsystem<UVTBotNav>();
	if (!Nav || !Nav->IsReady()) return;
	const TArray<int32>& Nodes = Nav->GetUsableNodes();
	if (Unchecked.Num() < Nodes.Num() / 25)
	{
		Unchecked = Nodes;   // 다 봤는데도 못 찾았으면 처음부터
	}
	FCollisionQueryParams Query(SCENE_QUERY_STAT(VTBotSearch), false, Fighter);
	int32 Traces = 0;
	const int32 First = Unchecked.Num() > 0 ? FMath::RandHelper(Unchecked.Num()) : 0;
	for (int32 Step = 0; Step < Unchecked.Num() && Traces < 80; ++Step)
	{
		const int32 At = (First + Step) % Unchecked.Num();
		const FVector Spot = Nav->GetNodeFeet(Unchecked[At]) + FVector(0.0, 0.0, 60.0);
		if (FVector::DistSquared(Spot, Eyes) > FMath::Square(1300.0)) continue;
		++Traces;
		if (!GetWorld()->LineTraceTestByChannel(Eyes, Spot, ECC_Visibility, Query)) Unchecked.RemoveAtSwap(At, 1, EAllowShrinking::No);
	}
}

void AVTBotController::Search(AVTVendingCharacter* Fighter)
{
	const UVTBotNav* Nav = GetWorld()->GetSubsystem<UVTBotNav>();
	const EMove Result = TickMove(Fighter);
	if (Result == EMove::Moving || !Nav || !Nav->IsReady() || Unchecked.IsEmpty()
		|| !Fighter->GetCharacterMovement()->IsMovingOnGround()) return;
	// 아직 못 본 곳 중 가까운 편인 데로. 후보를 조금만 뽑아서 매번 다르게 돈다
	int32 Goal = INDEX_NONE;
	double Nearest = TNumericLimits<double>::Max();
	for (int32 Try = 0; Try < 10; ++Try)
	{
		const int32 Node = Unchecked[FMath::RandHelper(Unchecked.Num())];
		const double Distance = Flat(Nav->GetNodeFeet(Node), Fighter->GetActorLocation());
		if (Distance < Nearest && Node != LastSearchNode)
		{
			Nearest = Distance;
			Goal = Node;
		}
	}
	if (Goal == INDEX_NONE) return;
	LastSearchNode = Goal;
	Unchecked.RemoveSwap(Goal);   // 못 가더라도 여기만 붙잡고 있지 않게
	MoveToNode(Goal);
}

// ---------------------------------------------------------------- 탑 부수기

int32 AVTBotController::FindStrikeNode(const AVTVendingCharacter* Fighter, const AVTTower* Tower, bool& bOutNeedsJump) const
{
	const UVTBotNav* Nav = GetWorld()->GetSubsystem<UVTBotNav>();
	bOutNeedsJump = false;
	if (!Nav || !Nav->IsReady()) return INDEX_NONE;
	TArray<float> Seconds;
	Nav->GetTravelTimes(FeetOf(Fighter), Seconds);
	const FVector Base = Tower->GetActorLocation();
	const double Top = Tower->GetTopZ();
	FCollisionQueryParams Query(SCENE_QUERY_STAT(VTBotStrike), false, Fighter);
	Query.AddIgnoredActor(Tower);
	for (TActorIterator<AVTStackItem> It(GetWorld()); It; ++It) Query.AddIgnoredActor(*It);
	for (TActorIterator<AVTVendingCharacter> It(GetWorld()); It; ++It) Query.AddIgnoredActor(*It);

	int32 Best = INDEX_NONE;
	float BestCost = 1.e6f;
	for (const int32 Node : Nav->GetUsableNodes())
	{
		const FVector Feet = Nav->GetNodeFeet(Node);
		const double Distance = Flat(Feet, Base);
		if (Distance < 75.0 || Distance > 230.0 || Top < Feet.Z + 15.0 || Base.Z > Feet.Z + SwingTop + JumpSwingRise
			|| BadStrikeNodes.Contains(Node)) continue;
		const bool bJump = Base.Z > Feet.Z + SwingTop - 30.0;
		const float Cost = Seconds[Node] + (bJump ? 4.f : 0.f) + static_cast<float>(Distance / 400.0);
		if (Cost >= BestCost) continue;
		// 서 있는 곳과 탑 사이가 막혀 있으면 주먹이 안 닿는다
		const double SwingZ = FMath::Clamp(Feet.Z + 90.0, Base.Z + 20.0, FMath::Max(Base.Z + 20.0, Top - 5.0));
		if (GetWorld()->LineTraceTestByChannel(FVector(Feet.X, Feet.Y, SwingZ), FVector(Base.X, Base.Y, SwingZ), ECC_Visibility, Query)) continue;
		Best = Node;
		BestCost = Cost;
		bOutNeedsJump = bJump;
	}
	return Best;
}

int32 AVTBotController::FindThrowNode(const AVTVendingCharacter* Fighter, const AVTTower* Tower) const
{
	const UVTBotNav* Nav = GetWorld()->GetSubsystem<UVTBotNav>();
	const AVTStackItem* Top = Tower->GetTopItem();
	if (!Nav || !Nav->IsReady() || !Top) return INDEX_NONE;
	TArray<float> Seconds;
	Nav->GetTravelTimes(FeetOf(Fighter), Seconds);
	TArray<int32> Near;
	const FVector At = TopCentre(Tower);
	for (const int32 Node : Nav->GetUsableNodes())
	{
		const double Distance = FVector::Dist(Nav->GetNodeFeet(Node), At);
		if (Distance > 450.0 && Distance < ThrowRange * 0.7 && Seconds[Node] < 60.f && !BadStrikeNodes.Contains(Node)) Near.Add(Node);
	}
	Near.Sort([&Seconds](int32 A, int32 B) { return Seconds[A] < Seconds[B]; });
	FCollisionQueryParams Query(SCENE_QUERY_STAT(VTBotStrike), false, Fighter);
	Query.AddIgnoredActor(Tower);
	for (TActorIterator<AVTStackItem> It(GetWorld()); It; ++It) Query.AddIgnoredActor(*It);
	for (int32 Index = 0; Index < FMath::Min(Near.Num(), 400); ++Index)
	{
		// 던진 물건이 지나갈 만큼 뚫려 있어야 한다
		if (!GetWorld()->SweepTestByChannel(Nav->GetNodeFeet(Near[Index]) + FVector(0.0, 0.0, 150.0), At, FQuat::Identity,
			ECC_Visibility, FCollisionShape::MakeSphere(20.f), Query)) return Near[Index];
	}
	return INDEX_NONE;
}

void AVTBotController::AttackTower(AVTVendingCharacter* Fighter, AVTTower* Tower)
{
	const double Now = GetWorld()->GetTimeSeconds();
	if (StrikeTower.Get() != Tower)
	{
		StrikeTower = Tower;
		bStriking = false;
		BadStrikeNodes.Reset();
		StrikeNode = FindStrikeNode(Fighter, Tower, bStrikeJump);
		bThrowOnly = StrikeNode == INDEX_NONE;
		if (bThrowOnly) StrikeNode = FindThrowNode(Fighter, Tower);
		StopMoving();
		if (StrikeNode != INDEX_NONE) MoveToNode(StrikeNode);
	}
	if (StrikeNode == INDEX_NONE)
	{
		// 주먹도 던지기도 안 되는 자리: 잠시 잊고 돌아다닌다
		SkipTowerUntil.Add(Tower, Now + 12.0);
		UE_LOG(LogVendingTower, Verbose, TEXT("[Bot] %s: 탑을 때릴 자리가 없음 %s"), *GetNameSafe(this), *Tower->GetActorLocation().ToCompactString());
		StrikeTower.Reset();
		return;
	}

	if (bThrowOnly)
	{
		// 보이는 자리로 가서 TickThrow 가 던지게 둔다. 도착했는데 안 보이면 다른 자리
		const EMove Result = TickMove(Fighter);
		if (Result == EMove::Moving) return;
		const AVTStackItem* Top = Tower->GetTopItem();
		if (Result != EMove::Arrived || !Top || !CanSee(Fighter, TopCentre(Tower), Tower))
		{
			BadStrikeNodes.Add(StrikeNode);
			StrikeNode = FindThrowNode(Fighter, Tower);
			if (StrikeNode != INDEX_NONE) MoveToNode(StrikeNode);
		}
		return;
	}

	const FVector Base = Tower->GetActorLocation();
	const FVector Feet = FeetOf(Fighter);
	const double Distance = Flat(Feet, Base);
	if (!bStriking)
	{
		const EMove Result = TickMove(Fighter);
		if (Result == EMove::Moving) return;
		if (Result == EMove::Failed || Result == EMove::Idle)
		{
			BadStrikeNodes.Add(StrikeNode);
			StrikeNode = FindStrikeNode(Fighter, Tower, bStrikeJump);
			if (StrikeNode != INDEX_NONE) MoveToNode(StrikeNode);
			return;
		}
		StopMoving();
		bStriking = true;
		StrikeLife = TowerLife(Tower);
		StrikeProgressAt = Now;
	}

	// 맞고 밀려났으면 다시 붙는다
	const bool bGround = Fighter->GetCharacterMovement()->IsMovingOnGround();
	const float Life = TowerLife(Tower);
	if (Life < StrikeLife) StrikeProgressAt = Now;
	StrikeLife = Life;
	const bool bFar = Distance > 330.0 || (bGround && Base.Z > Feet.Z + SwingTop + JumpSwingRise) || (bGround && Tower->GetTopZ() < Feet.Z);
	if (bFar || Now - StrikeProgressAt > 3.5)
	{
		if (!bFar) BadStrikeNodes.Add(StrikeNode);
		bStriking = false;
		StrikeNode = FindStrikeNode(Fighter, Tower, bStrikeJump);
		if (StrikeNode != INDEX_NONE) MoveToNode(StrikeNode);
		return;
	}

	if (Distance > 105.0) WalkToward(Fighter, Base, 0.6f);
	const bool bInReach = Distance < PunchReach && Base.Z < Feet.Z + SwingTop - 10.0 && Tower->GetTopZ() > Feet.Z + 10.0;
	if (bInReach)
	{
		Punch(Fighter, Base);
	}
	else if (bStrikeJump && Distance < PunchReach && (bGround || Fighter->GetVelocity().Z < 40.0) && Now >= NextJumpAt)
	{
		NextJumpAt = Now + 0.3;
		Fighter->StartJump();
	}
}

void AVTBotController::Punch(AVTVendingCharacter* Fighter, const FVector& At)
{
	const double Now = GetWorld()->GetTimeSeconds();
	if (Now < NextPunchAt || Now < GuardUntil || !Fighter->GetFightController() || Fighter->IsHitStunned() || Fighter->IsAttackLocked()) return;
	Fighter->FaceAim(At);
	Fighter->PunchPressed();
	NextPunchAt = Now + FMath::FRandRange(0.05f, FMath::Max(0.05f, PunchPause));
}

// ---------------------------------------------------------------- 싸우기

void AVTBotController::UpdateGuard(AVTVendingCharacter* Fighter, const AVTVendingCharacter* Foe)
{
	const double Now = GetWorld()->GetTimeSeconds();
	if (Fighter->IsGuarding() && Now >= GuardUntil) Fighter->GuardReleased();
	if (!Foe || Foe->LastPunchTime == SeenSwing || !Foe->PendingAttacker.IsValid()) return;
	// 상대가 휘두를 때마다 한 번씩 막을지 정한다
	SeenSwing = Foe->LastPunchTime;
	const FVector To = Fighter->GetActorLocation() - Foe->GetActorLocation();
	if (To.Size2D() > 260.0 || FVector::DotProduct(To.GetSafeNormal2D(), Foe->GetActorForwardVector()) < 0.5
		|| Fighter->PendingAttacker.IsValid() || Fighter->IsHitStunned() || FMath::FRand() > GuardChance) return;
	Fighter->FaceAim(Foe->GetActorLocation());
	Fighter->GuardPressed();
	UE_LOG(LogVendingTower, Verbose, TEXT("[Bot] %s: 가드"), *GetNameSafe(this));
	GuardUntil = Now + FMath::FRandRange(0.5f, 0.9f);
}

void AVTBotController::Duel(AVTVendingCharacter* Fighter, AVTVendingCharacter* Foe)
{
	const double Now = GetWorld()->GetTimeSeconds();
	const FVector Here = Fighter->GetActorLocation();
	const FVector There = Foe->GetActorLocation();
	const double Distance = Flat(Here, There);
	const double Rise = There.Z - Here.Z;
	const bool bGround = Fighter->GetCharacterMovement()->IsMovingOnGround();
	const bool bMidMove = Path.IsValidIndex(StepIndex) && Path[StepIndex].Move != EVTBotMove::Walk;

	if (!bMidMove && Distance < 190.0 && FMath::Abs(Rise) < 110.0)
	{
		StopMoving();
		if (Foe->IsKnockedDown()) return;   // 일어날 때까지 기다려 준다
		Punch(Fighter, There);
		return;
	}

	FCollisionQueryParams Query(SCENE_QUERY_STAT(VTBotDuel), false, Fighter);
	Query.AddIgnoredActor(Foe);
	const bool bClear = !bMidMove && FMath::Abs(Rise) < 60.0 && Distance < 1300.0
		&& !GetWorld()->SweepTestByChannel(Here + FVector(0.0, 0.0, 8.0), There + FVector(0.0, 0.0, 8.0), FQuat::Identity, ECC_Pawn,
			FCollisionShape::MakeCapsule(46.f, 80.f), Query);
	if (bClear && bGround && Now >= NextSkillAt && Fighter->CanUseSkill() && !Foe->IsKnockedDown())
	{
		// 거리를 좁히는 스킬
		const bool bDash = Distance > 350.0 && Distance < 1100.0 && Fighter->GetSkillCooldownLeft(SkillDash) <= 0.f;
		const bool bHook = Distance > 600.0 && Fighter->GetSkillCooldownLeft(SkillHook) <= 0.f;
		if (bDash || bHook)
		{
			NextSkillAt = Now + FMath::FRandRange(0.7f, 1.4f) * SkillPause;
			StopMoving();
			SetAimPoint(There + Foe->GetVelocity() * (Distance / 5000.0));
			SetControlRotation(FRotator(0.0, (There - Here).Rotation().Yaw, 0.0));
			if (bDash) Fighter->DashPressed(); else Fighter->HookPressed();
			return;
		}
	}
	if (bClear)
	{
		StopMoving();
		WalkToward(Fighter, There);
		return;
	}

	// 바로 못 가면 길로
	const EMove Result = TickMove(Fighter);
	if (!bMidMove && bGround && (Result != EMove::Moving || Now >= NextChaseAt))
	{
		NextChaseAt = Now + 0.8;
		const UVTBotNav* Nav = GetWorld()->GetSubsystem<UVTBotNav>();
		const int32 Node = Nav && Nav->IsReady() ? Nav->FindNode(FeetOf(Foe)) : INDEX_NONE;
		if (Node != INDEX_NONE) MoveToNode(Node);
	}
}

bool AVTBotController::TickThrow(AVTVendingCharacter* Fighter)
{
	const double Now = GetWorld()->GetTimeSeconds();
	AActor* Target = ThrowTarget.Get();
	const auto AimAt = [](const AActor* Actor)
	{
		const AVTTower* Tower = Cast<AVTTower>(Actor);
		return Tower ? TopCentre(Tower) : Actor->GetActorLocation();
	};
	if (Target)
	{
		// 던지는 동안 계속 겨눈다. 날아가는 시간만큼 앞을 본다
		const double Distance = FVector::Dist(Fighter->GetActorLocation(), AimAt(Target));
		SetAimPoint(AimAt(Target) + Target->GetVelocity() * (Distance / ThrowFlySpeed) + ThrowMiss * (Distance / 1000.0));
		if (Fighter->ThrowReleaseAt > 0.0) return true;
		ThrowTarget.Reset();
		LastProgressAt = StepStarted = Now;
	}

	if (Now < NextSkillAt || !Fighter->GetCharacterMovement()->IsMovingOnGround()
		|| !Fighter->CanUseSkill() || Fighter->GetSkillCooldownLeft(SkillThrow) > 0.f) return false;
	Target = VisibleFoe.IsValid() && FVector::Dist(VisibleFoe->GetActorLocation(), Fighter->GetActorLocation()) < ThrowRange
		? VisibleFoe.Get() : nullptr;
	if (Target && Flat(Target->GetActorLocation(), Fighter->GetActorLocation()) < 300.0) return false;   // 붙었으면 주먹
	if (!Target)
	{
		for (const TWeakObjectPtr<AVTTower>& Known : KnownTowers)
		{
			if (!IsEnemyTower(Known.Get())) continue;
			const FVector At = AimAt(Known.Get());
			const double Distance = FVector::Dist(At, Fighter->GetActorLocation());
			if (Distance > 350.0 && Distance < ThrowRange && CanSee(Fighter, At, Known.Get())) Target = Known.Get();
		}
	}
	if (!Target) return false;
	NextSkillAt = Now + FMath::FRandRange(0.7f, 1.4f) * SkillPause;
	ThrowTarget = Target;
	ThrowMiss = FMath::VRand() * FMath::FRandRange(0.f, ThrowError);
	SetAimPoint(AimAt(Target));
	Fighter->ThrowPressed();
	if (UVTBotNav* Nav = GetWorld()->GetSubsystem<UVTBotNav>()) ++Nav->Throws;
	return true;
}

// ---------------------------------------------------------------- 무엇을 할지

void AVTBotController::ChooseGoal(AVTVendingCharacter* Fighter)
{
	const double Now = GetWorld()->GetTimeSeconds();
	AVTTower* Own = GetOwnTower();
	const FVector Here = Fighter->GetActorLocation();

	// 내 탑이 깎이면 안다 (사람도 화면에서 본다)
	const float OwnLife = Own ? TowerLife(Own) : 0.f;
	if (Own && OwnLife < LastOwnLife) AlarmUntil = Now + 9.0;
	LastOwnLife = OwnLife;
	if (Fighter->GetHealth() < LastHealth) HurtAt = Now;
	LastHealth = Fighter->GetHealth();

	// 아는 탑 중 가장 가까운 것
	AVTTower* Target = nullptr;
	double Nearest = TNumericLimits<double>::Max();
	for (auto It = KnownTowers.CreateIterator(); It; ++It)
	{
		AVTTower* Tower = It->Get();
		if (!IsEnemyTower(Tower))
		{
			It.RemoveCurrent();
			continue;
		}
		if (const double* Skip = SkipTowerUntil.Find(Tower); Skip && Now < *Skip) continue;
		// 치던 탑은 웬만하면 계속 친다
		const double Distance = FVector::Dist(Tower->GetActorLocation(), Here) - (StrikeTower.Get() == Tower ? 800.0 : 0.0);
		if (Distance < Nearest)
		{
			Nearest = Distance;
			Target = Tower;
		}
	}

	AVTVendingCharacter* Foe = VisibleFoe.Get();
	const double FoeDistance = Foe ? FVector::Dist(Foe->GetActorLocation(), Here) : TNumericLimits<double>::Max();
	const bool bAlarm = Own && Now < AlarmUntil;
	const bool bWinningRace = Target && bStriking && Own && Target->GetItemCount() <= Own->GetItemCount();
	const bool bFoeAtMyTower = Foe && bAlarm && FVector::Dist(Foe->GetActorLocation(), Own->GetActorLocation()) < 700.0;
	const bool bHurt = Now - HurtAt < 2.5;

	EGoal Next = EGoal::Search;
	if (bFoeAtMyTower) Next = EGoal::Duel;
	else if (bAlarm && !bWinningRace) Next = EGoal::Defend;
	else if (Foe && Now >= DuelBreakUntil && (FoeDistance < (Target ? 260.0 : 900.0) || (bHurt && FoeDistance < 1200.0))) Next = EGoal::Duel;
	else if (Target) Next = EGoal::Tower;

	if (Next != Plan)
	{
		UE_LOG(LogVendingTower, Verbose, TEXT("[Bot] %s: 목표 %d -> %d"), *GetNameSafe(this), static_cast<int32>(Plan), static_cast<int32>(Next));
		Plan = Next;
		GoalStarted = Now;
		StopMoving();
		bStriking = false;
		StrikeTower.Reset();
	}
	else if (Plan == EGoal::Duel && !bFoeAtMyTower && Now - GoalStarted > 8.0)
	{
		DuelBreakUntil = Now + 5.0;   // 싸움만 하다 탑을 잊지 않게
	}
	GoalTower = Plan == EGoal::Defend ? Own : Target;
}

bool AVTBotController::AvoidTrain(AVTVendingCharacter* Fighter)
{
	const FVector At = Fighter->GetActorLocation();
	const bool bGround = Fighter->GetCharacterMovement()->IsMovingOnGround();
	FVector Away;
	const auto Note = [this, &At](const TCHAR* What)
	{
		const double Now = GetWorld()->GetTimeSeconds();
		if (Now - TrainSeenAt > 1.0) UE_LOG(LogVendingTower, Verbose, TEXT("[Train] %s: %s %s"), *GetNameSafe(this), What, *At.ToCompactString());
		TrainSeenAt = Now;
	};
	if (AVTSubwayTrain::IsTrainComing(GetWorld(), At, 60.0, Away))
	{
		Note(TEXT("선로에서 나감"));
		StopMoving();
		StrikeTower.Reset();
		bStriking = false;
		if (Fighter->IsGuarding()) Fighter->GuardReleased();
		WalkToward(Fighter, At + Away * 400.0);
		if (bGround) Fighter->StartJump();   // 승강장은 선로보다 1.1m 높다
		return true;
	}
	if (!bGround || !Path.IsValidIndex(StepIndex)
		|| (VisibleFoe.IsValid() && FVector::Dist(VisibleFoe->GetActorLocation(), At) < 500.0)) return false;   // 코앞의 상대와는 계속 싸운다
	const FVector To = Path[StepIndex].Feet - FeetOf(Fighter);
	for (const double Ahead : { 100.0, 200.0, 300.0 })
	{
		if (!AVTSubwayTrain::IsTrainComing(GetWorld(), At + To.GetSafeNormal2D() * FMath::Min(Ahead, To.Size2D()), 60.0, Away)) continue;
		Note(TEXT("선로 앞에서 기다림"));
		if (Fighter->bDashing) Fighter->MulticastEndDash();
		StepStarted = LastProgressAt = GetWorld()->GetTimeSeconds();   // 기다리는 동안은 막힌 게 아니다
		return true;
	}
	return false;
}

void AVTBotController::ResetFight()
{
	KnownTowers.Reset();
	SkipTowerUntil.Reset();
	BadStrikeNodes.Reset();
	Unchecked.Reset();
	VisibleFoe.Reset();
	ThrowTarget.Reset();
	StrikeTower.Reset();
	GoalTower.Reset();
	Plan = EGoal::Search;
	bStriking = false;
	LastOwnLife = LastHealth = 0.f;
	AlarmUntil = HurtAt = -100.0;
	NextLookAt = NextSkillAt = NextPunchAt = GuardUntil = DuelBreakUntil = NextChaseAt = NextJumpAt = 0.0;
}

void AVTBotController::TickFight(AVTVendingCharacter* Fighter)
{
	if (Fighter->IsDead())
	{
		StopMoving();
		ThrowTarget.Reset();
		StrikeTower.Reset();
		bStriking = false;
		AlarmUntil = -100.0;
		return;
	}

	const double Now = GetWorld()->GetTimeSeconds();
	if (Now >= NextLookAt)
	{
		NextLookAt = Now + LookInterval * FMath::FRandRange(0.8f, 1.2f);
		LookAround(Fighter);
		VisibleFoe = FindVisibleOpponent(Fighter, 2500.f);
		// 점프나 갈고리 도중에는 마음을 바꾸지 않는다
		if (Fighter->GetCharacterMovement()->IsMovingOnGround()
			&& !(Path.IsValidIndex(StepIndex) && Path[StepIndex].Move != EVTBotMove::Walk)) ChooseGoal(Fighter);
	}
	AVTVendingCharacter* Foe = VisibleFoe.Get();
	if (Foe && Foe->IsDead()) Foe = nullptr;

	if (AvoidTrain(Fighter)) return;
	UpdateGuard(Fighter, Foe);
	if (Fighter->IsGuarding()) return;
	const bool bWalking = !Path.IsValidIndex(StepIndex) || Path[StepIndex].Move == EVTBotMove::Walk;
	if ((bWalking || ThrowTarget.IsValid()) && !bStriking && TickThrow(Fighter)) return;

	AVTTower* Tower = GoalTower.Get();
	switch (Plan)
	{
	case EGoal::Duel:
		if (Foe) Duel(Fighter, Foe);
		else if (TickMove(Fighter) != EMove::Moving) NextLookAt = 0.0;
		break;
	case EGoal::Tower:
		if (IsEnemyTower(Tower)) AttackTower(Fighter, Tower);
		else NextLookAt = 0.0;
		break;
	case EGoal::Defend:
		if (Tower && Flat(Tower->GetActorLocation(), Fighter->GetActorLocation()) > 350.0)
		{
			const EMove Result = TickMove(Fighter);
			if (Result != EMove::Moving && Fighter->GetCharacterMovement()->IsMovingOnGround())
			{
				bool bJump = false;
				const int32 Node = Result == EMove::Failed ? INDEX_NONE : FindStrikeNode(Fighter, Tower, bJump);
				if (Node == INDEX_NONE || !MoveToNode(Node)) AlarmUntil = -100.0;   // 갈 수 없으면 하던 일로
			}
		}
		break;
	default:
		Search(Fighter);
		break;
	}
}

#include "VTSubwayTrain.h"

#include "Combat/VTVendingCharacter.h"
#include "Components/AudioComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Items/VTTower.h"
#include "Net/UnrealNetwork.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"
#include "VTAudio.h"
#include "VTPauseMenuWidget.h"
#include "VTGameState.h"
#include "VendingTower.h"

namespace
{
	constexpr double CarLength = 1720.0;     // 칸 사이 틈까지
	constexpr double TrainHalfLength = 2590.0;
	constexpr double TrainHalfWidth = 153.0;
	constexpr double TrainTop = 370.0;       // 선로(액터 위치)에서 지붕까지
}

AVTSubwayTrain::AVTSubwayTrain()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	bAlwaysRelevant = true;
	SetNetUpdateFrequency(5.f);

	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Track")));
	Train = CreateDefaultSubobject<USceneComponent>(TEXT("Train"));
	Train->SetupAttachment(GetRootComponent());
	for (int32 Index = 0; Index < 3; ++Index)
	{
		UStaticMeshComponent* Car = CreateDefaultSubobject<UStaticMeshComponent>(*FString::Printf(TEXT("Car%d"), Index));
		Car->SetupAttachment(Train);
		Car->SetRelativeLocationAndRotation(FVector((1 - Index) * CarLength, 0.0, 0.0), FRotator(0.0, Index == 2 ? 180.0 : 0.0, 0.0));
		Car->SetCollisionProfileName(TEXT("NoCollision"));   // 부딪힘은 서버가 HitThings 에서 직접 본다
		Cars.Add(Car);
	}
	HeadLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("HeadLight"));
	HeadLight->SetupAttachment(Train);
	HeadLight->SetIntensityUnits(ELightUnits::Candelas);
	HeadLight->SetIntensity(60.f);
	HeadLight->SetAttenuationRadius(1400.f);
	HeadLight->SetLightColor(FLinearColor(1.f, 0.92f, 0.75f));
	HeadLight->SetCastShadows(false);
	RunSound = CreateDefaultSubobject<UAudioComponent>(TEXT("RunSound"));
	RunSound->SetupAttachment(Train);
	RunSound->bAutoActivate = false;
	RunSound->bOverrideAttenuation = true;
	RunSound->AttenuationOverrides.AttenuationShape = EAttenuationShape::Box;
	RunSound->AttenuationOverrides.AttenuationShapeExtents = FVector(TrainHalfLength, 200.0, 300.0);
	RunSound->AttenuationOverrides.FalloffDistance = 3600.f;
	for (int32 Index = 0; Index < 4; ++Index)
	{
		UPointLightComponent* Light = CreateDefaultSubobject<UPointLightComponent>(*FString::Printf(TEXT("WarningLight%d"), Index));
		Light->SetupAttachment(GetRootComponent());
		Light->SetRelativeLocation(FVector(-3300.0 + 2200.0 * Index, 0.0, 420.0));
		Light->SetIntensityUnits(ELightUnits::Candelas);
		Light->SetIntensity(45.f);
		Light->SetAttenuationRadius(1300.f);
		Light->SetLightColor(FLinearColor(1.f, 0.05f, 0.02f));
		Light->SetCastShadows(false);
		Light->SetVisibility(false);
		WarningLights.Add(Light);
	}
}

void AVTSubwayTrain::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AVTSubwayTrain, PassStart);
	DOREPLIFETIME(AVTSubwayTrain, bReverse);
}

void AVTSubwayTrain::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	for (int32 Index = 0; Index < Cars.Num(); ++Index)
	{
		Cars[Index]->SetStaticMesh(Index == 1 ? CarMesh : CabMesh);
	}
	HeadLight->SetRelativeLocation(FVector(TrainHalfLength + 60.0, 0.0, 150.0));
}

void AVTSubwayTrain::BeginPlay()
{
	Super::BeginPlay();
	Train->SetVisibility(false, true);
	if (GetNetMode() != NM_DedicatedServer)
	{
		RunSound->SetSound(LoadObject<USoundBase>(nullptr, TEXT("/Game/VendingTower/Audio/SFX_VT_Train_Run.SFX_VT_Train_Run")));
	}
}

double AVTSubwayTrain::ServerNow() const
{
	const AGameStateBase* GS = GetWorld()->GetGameState();
	return GS ? GS->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
}

void AVTSubwayTrain::SchedulePass(float Delay)
{
	if (!HasAuthority()) return;
	PassStart = ServerNow() + Delay;
	bReverse = !bReverse;
	HitThisPass.Reset();
	ForceNetUpdate();
}

bool AVTSubwayTrain::GetTrainOffset(double& OutX) const
{
	const double Gone = (ServerNow() - PassStart) * Speed;
	if (PassStart <= 0.0 || Gone < 0.0 || Gone > 2.0 * TravelHalf) return false;
	OutX = (Gone - TravelHalf) * (bReverse ? -1.0 : 1.0);
	return true;
}

bool AVTSubwayTrain::IsInLane(const FVector& Point, double Side) const
{
	const FVector Local = GetActorTransform().InverseTransformPosition(Point);
	return FMath::Abs(Local.Y) < TrainHalfWidth + Side && Local.Z > -60.0 && Local.Z < TrainTop;
}

bool AVTSubwayTrain::IsOnTrack(const UWorld* World, const FVector& Point)
{
	for (TActorIterator<AVTSubwayTrain> It(World); It; ++It)
	{
		if (It->IsInLane(Point, 60.0)) return true;
	}
	return false;
}

bool AVTSubwayTrain::IsTrainComing(const UWorld* World, const FVector& Point, double Side, FVector& OutAway)
{
	for (TActorIterator<AVTSubwayTrain> It(World); It; ++It)
	{
		const double Gone = (It->ServerNow() - It->PassStart) * It->Speed;
		if (It->PassStart <= 0.0 || Gone > 2.0 * It->TravelHalf || !It->IsInLane(Point, Side)) continue;
		const FTransform Track = It->GetActorTransform();
		const FVector Local = Track.InverseTransformPosition(Point);
		const double Tail = FMath::Max(0.0, Gone) - It->TravelHalf - TrainHalfLength - 150.0;
		if (Local.X * (It->bReverse ? -1.0 : 1.0) < Tail) continue;   // 이미 지나갔다
		OutAway = Track.TransformVectorNoScale(FVector(0.0, Local.Y >= 0.0 ? 1.0 : -1.0, 0.0));
		return true;
	}
	return false;
}

void AVTSubwayTrain::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const AVTGameState* GS = GetWorld()->GetGameState<AVTGameState>();
	const EVTMatchPhase Phase = GS ? GS->CurrentPhase : EVTMatchPhase::WaitingForPlayers;
	const double Now = ServerNow();

	if (HasAuthority())
	{
		if (LastPhase != static_cast<uint8>(Phase))
		{
			LastPhase = static_cast<uint8>(Phase);
			NextPass = Now + (Phase == EVTMatchPhase::Fight ? 22.0 : 3.0);
		}
		// 쌓는 동안에는 크레인 화면을 가리지 않게, 결과 화면에서는 탑이 잘 보이게 쉰다
		if (Now >= NextPass && Phase != EVTMatchPhase::Stack && Phase != EVTMatchPhase::Result)
		{
			NextPass = Now + FMath::FRandRange(Interval.X, Interval.Y);
			SchedulePass(WarningTime);
		}
	}

	double X = 0.0;
	const bool bRunning = Phase != EVTMatchPhase::Stack && GetTrainOffset(X);
	if (bRunning)
	{
		Train->SetRelativeLocationAndRotation(FVector(X, 0.0, 0.0), FRotator(0.0, bReverse ? 180.0 : 0.0, 0.0));
		if (HasAuthority() && Phase == EVTMatchPhase::Fight) HitThings(X);
	}
	if (GetNetMode() == NM_DedicatedServer) return;

	if (Train->IsVisible() != bRunning) Train->SetVisibility(bRunning, true);
	RunSound->SetVolumeMultiplier(VTUserSettings::GetEffectsVolume());
	if (bRunning && !RunSound->IsPlaying()) RunSound->FadeIn(0.4f, 1.f);
	if (!bRunning && RunSound->IsPlaying()) RunSound->Stop();

	const bool bComing = PassStart > 0.0 && Now < PassStart && Phase != EVTMatchPhase::Stack;
	if (bComing && AnnouncedPass != PassStart)
	{
		AnnouncedPass = PassStart;
		bHorned = false;
		VTAudio::Play2D(this, TEXT("SFX_VT_Train_Warning"), 0.55f);
	}
	if (bRunning && !bHorned && FMath::Abs(X) < TravelHalf - 1500.0)
	{
		bHorned = true;
		VTAudio::PlayAt(this, TEXT("SFX_VT_Train_Horn"), GetActorTransform().TransformPosition(FVector(bReverse ? 3500.0 : -3500.0, 0.0, 200.0)), 1.2f);
	}
	const bool bLight = (bComing || bRunning) && FMath::Fmod(Now, 0.8) < 0.45;
	for (UPointLightComponent* Light : WarningLights)
	{
		if (Light->IsVisible() != bLight) Light->SetVisibility(bLight);
	}
}

void AVTSubwayTrain::HitThings(double TrainX)
{
	const FTransform Track = GetActorTransform();
	const double Along = bReverse ? -1.0 : 1.0;
	for (TActorIterator<AVTVendingCharacter> It(GetWorld()); It; ++It)
	{
		const FVector Local = Track.InverseTransformPosition(It->GetActorLocation());
		if (HitThisPass.Contains(*It) || !IsInLane(It->GetActorLocation(), 35.0) || FMath::Abs(Local.X - TrainX) > TrainHalfLength + 40.0) continue;
		HitThisPass.Add(*It);
		// 바로 죽고, 가까운 승강장 쪽으로 높이 날아간다
		const FVector Push(Along * 500.0, (Local.Y >= 0.0 ? 1.0 : -1.0) * 620.0, 720.0);
		UE_LOG(LogVendingTower, Verbose, TEXT("[Train] %s 치임"), *GetNameSafe(It->GetController()));
		It->ApplyFighterDamage(It->GetMaxHealth(), nullptr, true, Track.TransformVectorNoScale(Push));
	}
	for (TActorIterator<AVTTower> It(GetWorld()); It; ++It)
	{
		const FVector Local = Track.InverseTransformPosition(It->GetActorLocation());
		if (HitThisPass.Contains(*It) || !IsInLane(It->GetActorLocation(), 0.0) || FMath::Abs(Local.X - TrainX) > TrainHalfLength) continue;
		HitThisPass.Add(*It);
		It->ApplyHazardDamage(TowerDamage, Track.TransformVectorNoScale(FVector(Along, 0.0, 0.0)));
	}
}

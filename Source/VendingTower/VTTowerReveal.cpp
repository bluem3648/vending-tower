#include "VTTowerReveal.h"

#include "Blueprint/WidgetTree.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/Border.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Engine/GameViewportClient.h"
#include "Engine/StaticMesh.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "Items/VTStackItem.h"
#include "Items/VTTower.h"
#include "Kismet/KismetRenderingLibrary.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "VTHUDWidget.h"
#include "VTWidgetUtils.h"

#define LOCTEXT_NAMESPACE "VTTowerReveal"

using namespace VTCartoon;

namespace
{
	constexpr float RevealSeconds = 4.f;
	constexpr float SweepSeconds = 9.f;      // 한쪽 끝에서 다른 쪽 끝까지 도는 시간
	constexpr float CameraRadius = 14.f;
	constexpr int32 YawSteps = 36;
	constexpr float YawStep = 360.f / YawSteps;
}

// ---------------------------------------------------------------- 글자

bool UVTTowerRevealWidget::Initialize()
{
	if (!Super::Initialize())
	{
		return false;
	}
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		WidgetTree->RootWidget = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("RevealRoot"));
	}
	SetIsFocusable(true);
	return true;
}

void UVTTowerRevealWidget::ShowTowers(const FText& Outcome, const FLinearColor& OutcomeFill, const TArray<FVTTowerRecord>& Towers)
{
	UOverlay* Root = WidgetTree ? Cast<UOverlay>(WidgetTree->RootWidget) : nullptr;
	if (!Root)
	{
		return;
	}
	Root->ClearChildren();

	// 빈 곳을 눌러도 이 위젯이 받도록 투명한 판을 깐다
	UBorder* Touch = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
	Touch->SetBrushColor(FLinearColor::Transparent);
	UOverlaySlot* TouchSlot = Root->AddChildToOverlay(Touch);
	TouchSlot->SetHorizontalAlignment(HAlign_Fill);
	TouchSlot->SetVerticalAlignment(VAlign_Fill);

	if (Towers.Num() > 1)
	{
		UBorder* Line = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
		Line->SetBrushColor(Navy);
		Line->SetPadding(FMargin(4.f, 0.f));
		UOverlaySlot* LineSlot = Root->AddChildToOverlay(Line);
		LineSlot->SetHorizontalAlignment(HAlign_Center);
		LineSlot->SetVerticalAlignment(VAlign_Fill);
	}

	UVerticalBox* Header = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
	UBorder* Banner = MakeCard(WidgetTree, NAME_None, OutcomeFill, 24.f, 4.f, FMargin(30.f, 8.f));
	Banner->SetContent(MakeCartoonText(WidgetTree, TEXT("RevealOutcome"), Outcome, 40, Navy, FLinearColor::White, 4, TEXT("ExtraBold"), 4.f));
	AddRow(Header, Banner, 0.f, HAlign_Center);
	AddRow(Header, MakeCartoonText(WidgetTree, TEXT("RevealTitle"), LOCTEXT("Title", "상대 탑은 여기 있었어요!"), 26,
		FLinearColor::White, Navy, 4, TEXT("ExtraBold"), 3.f), 10.f, HAlign_Center);
	UOverlaySlot* HeaderSlot = Root->AddChildToOverlay(Header);
	HeaderSlot->SetHorizontalAlignment(HAlign_Center);
	HeaderSlot->SetVerticalAlignment(VAlign_Top);
	HeaderSlot->SetPadding(FMargin(0.f, 34.f, 0.f, 0.f));

	FNumberFormattingOptions OneDecimal;
	OneDecimal.MinimumFractionalDigits = 1;
	OneDecimal.MaximumFractionalDigits = 1;
	UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
	for (int32 Index = 0; Index < Towers.Num(); ++Index)
	{
		const FVTTowerRecord& Tower = Towers[Index];
		const FLinearColor Color = UVTHUDWidget::GetTeamColor(Tower.Team);
		UBorder* Card = MakeCard(WidgetTree, *FString::Printf(TEXT("RevealCard_%d"), Index), Paper, 20.f, 4.5f, FMargin(24.f, 12.f), Color);
		UVerticalBox* Lines = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
		Card->SetContent(Lines);

		const FText Name = FText::FromString(Tower.PlayerName.IsEmpty() ? NSLOCTEXT("VTSession", "Player", "플레이어").ToString() : Tower.PlayerName);
		UTextBlock* NameText = MakeCartoonText(WidgetTree, *FString::Printf(TEXT("RevealName_%d"), Index),
			Tower.Rank > 0 ? FText::Format(LOCTEXT("RankName", "{0}위 · {1}"), FText::AsNumber(Tower.Rank), Name)
				: FText::Format(LOCTEXT("LeftName", "{0} · 나감"), Name),
			22, Navy, Navy, 0, TEXT("ExtraBold"), 0.f);
		NameText->SetJustification(ETextJustify::Center);
		AddRow(Lines, NameText, 0.f, HAlign_Center);

		const FText State = Tower.bStackedNothing ? LOCTEXT("Nothing", "하나도 못 쌓음")
			: Tower.Height <= 0.f ? LOCTEXT("Collapsed", "다 무너짐")
			: FText::Format(LOCTEXT("Height", "남은 탑 {0} m"), FText::AsNumber(Tower.Height / 100.f, &OneDecimal));
		AddRow(Lines, MakeCartoonText(WidgetTree, *FString::Printf(TEXT("RevealState_%d"), Index), State, 17,
			NavySoft, Navy, 0, TEXT("Bold"), 0.f), 4.f, HAlign_Center);

		UHorizontalBoxSlot* CardSlot = Row->AddChildToHorizontalBox(Card);
		CardSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		CardSlot->SetHorizontalAlignment(HAlign_Center);
	}
	UOverlaySlot* RowSlot = Root->AddChildToOverlay(Row);
	RowSlot->SetHorizontalAlignment(HAlign_Fill);
	RowSlot->SetVerticalAlignment(VAlign_Bottom);
	RowSlot->SetPadding(FMargin(0.f, 0.f, 0.f, 44.f));
}

FReply UVTTowerRevealWidget::NativeOnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event)
{
	OnSkip.ExecuteIfBound();
	return FReply::Handled();
}

FReply UVTTowerRevealWidget::NativeOnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event)
{
	if (Event.GetKey() == EKeys::SpaceBar || Event.GetKey() == EKeys::Enter || Event.GetKey() == EKeys::Escape
		|| Event.GetKey() == EKeys::Gamepad_FaceButton_Bottom || Event.GetKey() == EKeys::Gamepad_FaceButton_Right)
	{
		// 경기 끝에 누르고 있던 점프 키로 넘어가지 않게, 새로 누른 것만
		if (!Event.IsRepeat()) OnSkip.ExecuteIfBound();
		return FReply::Handled();
	}
	return Super::NativeOnKeyDown(Geometry, Event);
}

// ---------------------------------------------------------------- 탑 화면

AVTTowerReveal::AVTTowerReveal()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostUpdateWork;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

float AVTTowerReveal::GetSeconds(const AVTGameState& GS)
{
	return FMath::Min(RevealSeconds, GS.ResultTime / 3.f);
}

AVTTowerReveal* AVTTowerReveal::Begin(APlayerController* PC, const FText& Outcome, const FLinearColor& OutcomeFill)
{
	UWorld* World = PC ? PC->GetWorld() : nullptr;
	const AVTGameState* GS = World ? World->GetGameState<AVTGameState>() : nullptr;
	if (!GS)
	{
		return nullptr;
	}
	const int32 MyId = PC->PlayerState ? PC->PlayerState->GetPlayerId() : INDEX_NONE;
	TArray<FVTTowerRecord> Others = GS->FinalTowers.FilterByPredicate([MyId](const FVTTowerRecord& Tower) { return Tower.PlayerId != MyId; });
	if (Others.IsEmpty())
	{
		return nullptr;
	}
	Others.SetNum(FMath::Min(Others.Num(), 2));

	FActorSpawnParameters Params;
	Params.Owner = PC;
	Params.ObjectFlags |= RF_Transient;
	AVTTowerReveal* Reveal = World->SpawnActor<AVTTowerReveal>(Params);
	if (!Reveal)
	{
		return nullptr;
	}
	Reveal->Viewer = PC;
	for (const FVTTowerRecord& Tower : Others)
	{
		Reveal->AddView(Tower);
	}

	if (Reveal->Views.Num() == 1)
	{
		Reveal->Camera = World->SpawnActor<ACameraActor>(Params);
		Reveal->Camera->GetCameraComponent()->SetConstraintAspectRatio(false);
		Reveal->Camera->GetCameraComponent()->SetFieldOfView(75.f);
	}
	else if (UGameViewportClient* Viewport = World->GetGameViewport())
	{
		FVector2D Size(1280.0, 720.0);
		Viewport->GetViewportSize(Size);
		for (int32 Index = 0; Index < Reveal->Views.Num(); ++Index)
		{
			UTextureRenderTarget2D* Target = UKismetRenderingLibrary::CreateRenderTarget2D(Reveal,
				FMath::Clamp(FMath::RoundToInt32(Size.X * 0.5), 64, 1280), FMath::Clamp(FMath::RoundToInt32(Size.Y), 64, 1440), RTF_RGBA8_SRGB);
			USceneCaptureComponent2D* Capture = NewObject<USceneCaptureComponent2D>(Reveal);
			Capture->SetupAttachment(Reveal->GetRootComponent());
			Capture->SetAbsolute(true, true, true);
			Capture->bCaptureEveryFrame = false;
			Capture->bCaptureOnMovement = false;
			Capture->bAlwaysPersistRenderingState = true;
			Capture->CaptureSource = SCS_FinalToneCurveHDR;
			Capture->TextureTarget = Target;
			Capture->FOVAngle = 55.f;
			// 캡처는 기본으로 간접광을 빼서 그늘이 새까맣다
			Capture->ShowFlags.SetGlobalIllumination(true);
			Capture->ShowFlags.SetLumenGlobalIllumination(true);
			Capture->PostProcessSettings.bOverride_DynamicGlobalIlluminationMethod = true;
			Capture->PostProcessSettings.DynamicGlobalIlluminationMethod = EDynamicGlobalIlluminationMethod::Lumen;
			Capture->RegisterComponent();
			Reveal->Captures.Add(Capture);
			Reveal->Targets.Add(Target);
		}
		// 본 화면은 가려지므로 그리지 않는다. EndPlay 에서 되돌린다
		Viewport->bDisableWorldRendering = true;
	}

	if (PC->IsLocalController() && PC->GetLocalPlayer())
	{
		Reveal->Widget = CreateWidget<UVTTowerRevealWidget>(PC, UVTTowerRevealWidget::StaticClass());
		if (Reveal->Widget)
		{
			Reveal->Widget->ShowTowers(Outcome, OutcomeFill, Others);
			Reveal->Widget->AddToViewport(12);   // 순위표(15) 아래
		}
	}
	Reveal->Tick(0.f);
	return Reveal;
}

bool AVTTowerReveal::Sweep(const FVector& From, const FVector& To, FHitResult& Hit) const
{
	FCollisionObjectQueryParams Objects(ECC_WorldStatic);
	Objects.AddObjectTypesToQuery(ECC_WorldDynamic);
	FCollisionQueryParams Query(SCENE_QUERY_STAT(VTTowerReveal), false, this);
	for (TActorIterator<AVTTower> It(GetWorld()); It; ++It) Query.AddIgnoredActor(*It);
	for (TActorIterator<AVTStackItem> It(GetWorld()); It; ++It) Query.AddIgnoredActor(*It);
	bool bHit = GetWorld()->SweepSingleByObjectType(Hit, From, To, FQuat::Identity, Objects, FCollisionShape::MakeSphere(CameraRadius), Query);
	// 안쪽에서는 안 걸리는 한 겹짜리 면이 있다: 카메라 쪽에서 거꾸로도 본다
	FVector End = bHit ? Hit.Location : To;
	FHitResult Back;
	for (int32 Try = 0; Try < 6 && GetWorld()->LineTraceSingleByObjectType(Back, End, From, Objects, Query); ++Try)
	{
		bHit = true;
		Hit = Back;
		Hit.Distance = FMath::Max(0.0, FVector::Dist(From, Back.ImpactPoint) - CameraRadius);
		End = From + (To - From).GetSafeNormal() * Hit.Distance;
		if (Hit.Distance < 1.f) break;
	}
	return bHit;
}

void AVTTowerReveal::AddView(const FVTTowerRecord& Tower)
{
	FView View;
	View.Foot = Tower.Location;
	View.Focus = Tower.Location + FVector::UpVector * (15.0 + FMath::Max(Tower.Height, 60.f) * 0.5);
	View.Distance = FMath::Clamp(430.f + Tower.Height * 1.3f, 520.f, 1100.f);

	// 어느 쪽에서 봐야 탑이 가려지지 않고, 그 옆으로도 얼마나 트여 있는지
	float BestScore = -1.f;
	TArray<float> BestRow;
	int32 BestStep = 0;
	for (const float Pitch : { 18.f, 32.f, 50.f })
	{
		TArray<float> Row;
		for (int32 Step = 0; Step < YawSteps; ++Step)
		{
			const FVector Out = FRotator(Pitch, Step * YawStep, 0.f).Vector();
			FHitResult Hit;
			const double Free = Sweep(View.Focus, View.Focus + Out * View.Distance, Hit) ? Hit.Distance : View.Distance;
			const FVector Eye = View.Focus + Out * Free;
			const bool bFoot = !Sweep(View.Foot + FVector::UpVector * 30.0, Eye, Hit);
			const bool bTop = !Sweep(View.Foot + FVector::UpVector * (15.0 + Tower.Height), Eye, Hit);
			Row.Add(Free / View.Distance * (0.4 + 0.3 * bFoot + 0.3 * bTop));
		}
		for (int32 Step = 0; Step < YawSteps; ++Step)
		{
			float Around = 0.f;
			for (int32 Side = -3; Side <= 3; ++Side) Around += Row[(Step + Side + YawSteps) % YawSteps] / 7.f;
			const float Score = Row[Step] + Around - Pitch * 0.003f;   // 비슷하면 낮은 각도가 자리를 알아보기 쉽다
			if (Score > BestScore)
			{
				BestScore = Score;
				BestRow = Row;
				BestStep = Step;
				View.Pitch = Pitch;
			}
		}
	}

	const float Centre = BestStep * YawStep;
	const auto IsOpen = [&](int32 Step) { return BestRow[(Step + YawSteps * 2) % YawSteps] >= BestRow[BestStep] * 0.8f; };
	int32 Left = 0, Right = 0;
	while (Left < 6 && IsOpen(BestStep - Left - 1)) ++Left;
	while (Right < 6 && IsOpen(BestStep + Right + 1)) ++Right;
	View.FromYaw = Centre - Left * YawStep;
	View.ToYaw = Centre + Right * YawStep;
	Views.Add(View);

	// 다 무너지면 바닥과 같은 색 판만 남는다. 어디였는지 보이게 주인 색 원판을 깐다
	UStaticMeshComponent* Mark = NewObject<UStaticMeshComponent>(this);
	Mark->SetupAttachment(GetRootComponent());
	Mark->SetAbsolute(true, true, true);
	Mark->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder")));
	Mark->SetCollisionProfileName(TEXT("NoCollision"));
	Mark->SetCastShadow(false);
	Mark->SetWorldLocation(View.Foot + FVector::UpVector * 6.0);
	Mark->SetWorldScale3D(FVector(1.3, 1.3, 0.05));
	Mark->RegisterComponent();
	if (UMaterialInterface* Unlit = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/EngineDebugMaterials/M_SimpleUnlitTranslucent.M_SimpleUnlitTranslucent")))
	{
		FLinearColor Color = UVTHUDWidget::GetTeamColor(Tower.Team);
		Color.A = 0.9f;
		Mark->CreateDynamicMaterialInstance(0, Unlit)->SetVectorParameterValue(TEXT("Color"), Color);
	}
}

FTransform AVTTowerReveal::UpdateView(FView& View, float DeltaSeconds) const
{
	const float Along = 0.5f - 0.5f * FMath::Cos(PI * Elapsed / SweepSeconds);
	const FRotator Out(View.Pitch, FMath::Lerp(View.FromYaw, View.ToYaw, Along), 0.f);
	float Free = View.Distance;
	FHitResult Hit;
	if (Sweep(View.Focus, View.Focus + Out.Vector() * View.Distance, Hit))
	{
		Free = Hit.Distance;
	}
	// 막히면 바로 당기고, 트이면 천천히 물러난다
	View.Current = View.Current < 0.f || Free < View.Current ? Free : FMath::FInterpTo(View.Current, Free, DeltaSeconds, 2.f);
	const FVector Eye = View.Focus + Out.Vector() * View.Current;
	return FTransform((View.Focus - Eye).Rotation(), Eye);
}

void AVTTowerReveal::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Elapsed += DeltaSeconds;
	for (int32 Index = 0; Index < Views.Num(); ++Index)
	{
		const FTransform Eye = UpdateView(Views[Index], DeltaSeconds);
		if (Camera)
		{
			Camera->SetActorTransform(Eye);
			if (Viewer && Viewer->GetViewTarget() != Camera)
			{
				Viewer->SetViewTarget(Camera);
			}
		}
		else if (Captures.IsValidIndex(Index))
		{
			Captures[Index]->SetWorldTransform(Eye);
			Captures[Index]->CaptureScene();
		}
	}
}

void AVTTowerReveal::DrawSplit(AHUD& HUD, float Width, float Height) const
{
	for (int32 Index = 0; Index < Targets.Num(); ++Index)
	{
		HUD.DrawTexture(Targets[Index], Width * Index / Targets.Num(), 0.f, Width / Targets.Num(), Height, 0.f, 0.f, 1.f, 1.f, FLinearColor::White, BLEND_Opaque);
	}
}

void AVTTowerReveal::HideLabels()
{
	if (Widget)
	{
		Widget->SetVisibility(ESlateVisibility::Collapsed);
	}
}

void AVTTowerReveal::EndPlay(const EEndPlayReason::Type Reason)
{
	if (Captures.Num() > 0)
	{
		if (UGameViewportClient* Viewport = GetWorld() ? GetWorld()->GetGameViewport() : nullptr)
		{
			Viewport->bDisableWorldRendering = false;
		}
	}
	if (Widget)
	{
		Widget->RemoveFromParent();
		Widget = nullptr;
	}
	if (Camera)
	{
		if (IsValid(Viewer) && Viewer->GetViewTarget() == Camera)
		{
			APawn* Pawn = Viewer->GetPawnOrSpectator();
			Viewer->SetViewTarget(Pawn ? static_cast<AActor*>(Pawn) : Viewer.Get());
		}
		Camera->Destroy();
	}
	Super::EndPlay(Reason);
}

#undef LOCTEXT_NAMESPACE

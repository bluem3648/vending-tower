#include "VTTutorial.h"

#include "Blueprint/WidgetLayoutLibrary.h"
#include "Blueprint/WidgetTree.h"
#include "Camera/PlayerCameraManager.h"
#include "Combat/VTVendingCharacter.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/CapsuleComponent.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/SizeBox.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Engine/StaticMesh.h"
#include "EnhancedPlayerInput.h"
#include "EngineUtils.h"
#include "InputAction.h"
#include "Items/VTTower.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Pawns/VTCranePawn.h"
#include "Pawns/VTGhostPawn.h"
#include "UObject/ConstructorHelpers.h"
#include "VTAudio.h"
#include "VTGameMode.h"
#include "VTGameState.h"
#include "VTLoadingSubsystem.h"
#include "VTPauseMenuWidget.h"
#include "VTPlayerController.h"
#include "VTPlayerState.h"
#include "VTSessionSubsystem.h"
#include "VTWidgetUtils.h"
#include "VendingTower.h"

#define LOCTEXT_NAMESPACE "VTTutorial"

using namespace VTCartoon;

// ------------------------------------------------------------------ 화면

bool UVTTutorialWidget::Initialize()
{
	if (!Super::Initialize())
	{
		return false;
	}
	if (!WidgetTree || WidgetTree->RootWidget)
	{
		return true;
	}
	UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("TutorialRoot"));
	WidgetTree->RootWidget = Root;

	const auto Place = [Root](UWidget* What, const FAnchors& Anchors, const FVector2D& Alignment, const FVector2D& Position)
	{
		UCanvasPanelSlot* CanvasSlot = Root->AddChildToCanvas(What);
		CanvasSlot->SetAnchors(Anchors);
		CanvasSlot->SetAlignment(Alignment);
		CanvasSlot->SetPosition(Position);
		CanvasSlot->SetAutoSize(true);
	};

	// 멈춤: 화면을 살짝 어둡게
	Dim = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("TutorialDim"));
	Dim->SetBrush(RoundedBox(FLinearColor(Navy.R, Navy.G, Navy.B, 0.5f), 0.f, FLinearColor::Transparent, 0.f));
	UCanvasPanelSlot* DimSlot = Root->AddChildToCanvas(Dim);
	DimSlot->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));
	DimSlot->SetOffsets(FMargin(0.f));
	Dim->SetVisibility(ESlateVisibility::Collapsed);

	// 목표 표시
	UTextBlock* BadgeText = nullptr;
	TargetBadge = MakeBadge(WidgetTree, TEXT("TutorialTarget"), FText::GetEmpty(), Honey, Navy, 20, BadgeText, FMargin(16.f, 6.f), 3.5f);
	TargetText = BadgeText;
	TargetText->SetFont(VTWidgetUtils::MakeFont(20, TEXT("ExtraBold")));
	Place(TargetBadge, FAnchors(0.f, 0.f), FVector2D(0.5f, 1.f), FVector2D::ZeroVector);
	TargetBadge->SetVisibility(ESlateVisibility::Collapsed);

	// 위쪽 안내 카드
	LessonCard = MakeCard(WidgetTree, TEXT("TutorialCard"), FLinearColor(Paper.R, Paper.G, Paper.B, 0.97f), 24.f, 4.f, FMargin(30.f, 14.f, 30.f, 16.f));
	UVerticalBox* Lines = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("TutorialLines"));
	LessonCard->SetContent(Lines);
	LessonTitle = MakeCartoonText(WidgetTree, TEXT("TutorialTitle"), FText::GetEmpty(), 16, CoralDark, Navy, 0, TEXT("ExtraBold"), 0.f);
	LessonLine = MakeCartoonText(WidgetTree, TEXT("TutorialLine"), FText::GetEmpty(), 26, Navy, Navy, 0, TEXT("ExtraBold"), 0.f);
	AddRow(Lines, LessonTitle, 0.f, HAlign_Center);
	AddRow(Lines, LessonLine, 4.f, HAlign_Center);
	Place(LessonCard, FAnchors(0.5f, 0.f), FVector2D(0.5f, 0.f), FVector2D(0.f, 104.f));
	LessonCard->SetVisibility(ESlateVisibility::Collapsed);

	// 멈춤 안내: 큰 키 그림 + 설명
	PromptBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("TutorialPrompt"));
	PromptBox->SetRenderTransformPivot(FVector2D(0.5f, 0.5f));
	KeyRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("TutorialKeys"));
	AddRow(PromptBox, KeyRow, 0.f, HAlign_Center);
	PromptLine = MakeCartoonText(WidgetTree, TEXT("TutorialPromptLine"), FText::GetEmpty(), 34, FLinearColor::White, Navy, 5, TEXT("ExtraBold"), 4.f);
	AddRow(PromptBox, PromptLine, 22.f, HAlign_Center);
	Place(PromptBox, FAnchors(0.5f, 0.7f), FVector2D(0.5f, 0.5f), FVector2D::ZeroVector);
	PromptBox->SetVisibility(ESlateVisibility::Collapsed);

	// 성공 도장
	Stamp = MakeCartoonText(WidgetTree, TEXT("TutorialStamp"), FText::GetEmpty(), 72, Honey, FLinearColor::White, 8, TEXT("ExtraBold"), 6.f);
	Stamp->SetRenderTransformPivot(FVector2D(0.5f, 0.5f));
	Stamp->SetRenderTransformAngle(-6.f);
	Place(Stamp, FAnchors(0.5f, 0.36f), FVector2D(0.5f, 0.5f), FVector2D::ZeroVector);
	Stamp->SetVisibility(ESlateVisibility::Collapsed);

	// 끝난 뒤
	FModalShell Shell = BuildModalShell(WidgetTree, TEXT("TutorialEnd"), 560.f, LOCTEXT("EndSub", "TUTORIAL"),
		LOCTEXT("EndTitle", "튜토리얼 끝!"), Mint, 0.f, false, 0.5f);
	FinishedPanel = Shell.Root;
	UButton* Tmp = nullptr;
	AddRow(Shell.Body, MakeCartoonText(WidgetTree, TEXT("TutorialEndLine"), LOCTEXT("EndLine", "이제 진짜 상대와 겨뤄 보세요."), 18, NavySoft, Navy, 0, TEXT("Bold"), 0.f), 0.f, HAlign_Left);
	AddRow(Shell.Body, MakePillButton(WidgetTree, TEXT("TutorialPlayAI"), LOCTEXT("PlayAI", "쉬운 AI와 한 판"), Coral, FLinearColor::White, 24, 60.f, 0.f, Tmp, TEXT("ExtraBold"), 24.f, 26.f, 6.f), 20.f);
	PlayAIButton = Tmp;
	AddRow(Shell.Body, MakePillButton(WidgetTree, TEXT("TutorialMenu"), LOCTEXT("ToMenu", "메인 메뉴로"), Paper, Navy, 20, 52.f, 0.f, Tmp, TEXT("Bold"), 24.f, 24.f, 5.f), 14.f);
	MenuButton = Tmp;
	PlayAIButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandlePlayAI);
	PlayAIButton->OnHovered.AddUniqueDynamic(this, &ThisClass::HandleHovered);
	MenuButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleMenu);
	MenuButton->OnHovered.AddUniqueDynamic(this, &ThisClass::HandleHovered);
	UCanvasPanelSlot* EndSlot = Root->AddChildToCanvas(FinishedPanel);
	EndSlot->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));
	EndSlot->SetOffsets(FMargin(0.f));
	FinishedPanel->SetVisibility(ESlateVisibility::Collapsed);

	SetIsFocusable(true);
	SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	return true;
}

void UVTTutorialWidget::SetLesson(int32 Chapter, int32 NumChapters, const FText& Title, const FText& Line)
{
	LessonTitle->SetText(FText::Format(LOCTEXT("Chapter", "{0} / {1}  {2}"), Chapter, NumChapters, Title));
	LessonLine->SetText(Line);
	LessonCard->SetVisibility(ESlateVisibility::HitTestInvisible);
}

void UVTTutorialWidget::ShowPrompt(const TArray<FText>& Keys, const FText& Line, bool bAside)
{
	if (UCanvasPanelSlot* PromptSlot = Cast<UCanvasPanelSlot>(PromptBox->Slot))
	{
		PromptSlot->SetAnchors(bAside ? FAnchors(0.24f, 0.5f) : FAnchors(0.5f, 0.7f));
	}
	KeyRow->ClearChildren();
	for (const FText& Key : Keys)
	{
		// 키보드 키처럼: 아래쪽이 두꺼운 흰 판
		UBorder* Base = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
		Base->SetBrush(RoundedBox(Navy, 20.f, Navy, 0.f));
		Base->SetPadding(FMargin(5.f, 5.f, 5.f, 14.f));
		UBorder* Face = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
		Face->SetBrush(RoundedBox(FLinearColor::White, 16.f, Honey, 4.f));
		Face->SetPadding(FMargin(24.f, 14.f));
		Face->SetHorizontalAlignment(HAlign_Center);
		Face->SetVerticalAlignment(VAlign_Center);
		Face->SetContent(MakeCartoonText(WidgetTree, NAME_None, Key, 46, Navy, Navy, 0, TEXT("ExtraBold"), 0.f));
		USizeBox* Size = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
		Size->SetMinDesiredWidth(104.f);
		Size->SetMinDesiredHeight(96.f);
		Size->SetContent(Face);
		Base->SetContent(Size);
		KeyRow->AddChildToHorizontalBox(Base)->SetPadding(FMargin(7.f, 0.f));
	}
	PromptLine->SetText(Line);
	Dim->SetVisibility(ESlateVisibility::HitTestInvisible);
	PromptBox->SetVisibility(ESlateVisibility::HitTestInvisible);
	bPrompt = true;
	PromptTime = 0.f;
}

void UVTTutorialWidget::HidePrompt()
{
	Dim->SetVisibility(ESlateVisibility::Collapsed);
	PromptBox->SetVisibility(ESlateVisibility::Collapsed);
	bPrompt = false;
}

void UVTTutorialWidget::ShowStamp(const FText& Text)
{
	Stamp->SetText(Text);
	Stamp->SetVisibility(ESlateVisibility::HitTestInvisible);
	StampLeft = 1.1f;
}

void UVTTutorialWidget::SetTarget(const TOptional<FVector>& World)
{
	Target = World;
}

void UVTTutorialWidget::ShowFinished()
{
	LessonCard->SetVisibility(ESlateVisibility::Collapsed);
	Target.Reset();
	FinishedPanel->SetVisibility(ESlateVisibility::Visible);
	PlayAIButton->SetKeyboardFocus();
}

void UVTTutorialWidget::NativeTick(const FGeometry& Geometry, float DeltaSeconds)
{
	Super::NativeTick(Geometry, DeltaSeconds);

	if (bPrompt)
	{
		PromptTime += DeltaSeconds;
		const float Pop = 1.f - FMath::Clamp(PromptTime / 0.16f, 0.f, 1.f);
		PromptBox->SetRenderScale(FVector2D(1.f + 0.25f * Pop + 0.03f * FMath::Sin(PromptTime * 6.f)));
	}
	if (StampLeft > 0.f)
	{
		StampLeft -= DeltaSeconds;
		const float Age = 1.1f - StampLeft;
		Stamp->SetRenderScale(FVector2D(1.f + 0.9f * FMath::Square(1.f - FMath::Clamp(Age / 0.14f, 0.f, 1.f))));
		Stamp->SetRenderOpacity(FMath::Clamp(StampLeft / 0.25f, 0.f, 1.f));
		if (StampLeft <= 0.f) Stamp->SetVisibility(ESlateVisibility::Collapsed);
	}

	const APlayerController* PC = GetOwningPlayer();
	if (!Target.IsSet() || !PC || !PC->PlayerCameraManager)
	{
		TargetBadge->SetVisibility(ESlateVisibility::Collapsed);
		return;
	}
	const FVector2D Size = Geometry.GetLocalSize();
	const FVector Eye = PC->PlayerCameraManager->GetCameraLocation();
	const FVector Local = PC->PlayerCameraManager->GetCameraRotation().UnrotateVector(Target.GetValue() - Eye);
	FVector2D Screen;
	if (Local.X <= 1.0 || !UWidgetLayoutLibrary::ProjectWorldLocationToWidgetPosition(const_cast<APlayerController*>(PC), Target.GetValue(), Screen, false))
	{
		Screen = FVector2D(Local.Y >= 0.0 ? Size.X : 0.0, Size.Y * 0.5);   // 뒤쪽: 돌아야 할 쪽 가장자리
	}
	Screen.X = FMath::Clamp(Screen.X, 90.0, FMath::Max(90.0, Size.X - 90.0));
	Screen.Y = FMath::Clamp(Screen.Y, 250.0, FMath::Max(250.0, Size.Y - 160.0));
	if (UCanvasPanelSlot* BadgeSlot = Cast<UCanvasPanelSlot>(TargetBadge->Slot))
	{
		BadgeSlot->SetPosition(Screen);
	}
	const APawn* Pawn = PC->GetPawn();
	const int32 Meters = Pawn ? FMath::RoundToInt(FVector::Dist2D(Pawn->GetActorLocation(), Target.GetValue()) / 100.0) : 0;
	TargetText->SetText(FText::Format(LOCTEXT("Target", "▼ {0} m"), Meters));
	TargetBadge->SetVisibility(ESlateVisibility::HitTestInvisible);
}

void UVTTutorialWidget::HandleHovered()
{
	VTAudio::Play2D(this, TEXT("SFX_VT_UI_Hover"), 0.45f, FMath::FRandRange(0.96f, 1.04f));
}

void UVTTutorialWidget::HandlePlayAI()
{
	VTAudio::Play2D(this, TEXT("SFX_VT_UI_Click"), 0.78f);
	PlayAIButton->SetIsEnabled(false);
	MenuButton->SetIsEnabled(false);
	if (UVTSessionSubsystem* Sessions = GetGameInstance() ? GetGameInstance()->GetSubsystem<UVTSessionSubsystem>() : nullptr)
	{
		FVTRoomCreateOptions Options;
		Options.MaxPlayers = 1;
		Options.BotCount = 1;
		Options.BotLevel = EVTBotLevel::Easy;
		Sessions->CreateMatchWithOptions(Options);
	}
}

void UVTTutorialWidget::HandleMenu()
{
	VTAudio::Play2D(this, TEXT("SFX_VT_UI_Click"), 0.78f);
	PlayAIButton->SetIsEnabled(false);
	MenuButton->SetIsEnabled(false);
	if (UVTSessionSubsystem* Sessions = GetGameInstance() ? GetGameInstance()->GetSubsystem<UVTSessionSubsystem>() : nullptr)
	{
		Sessions->LeaveMatch();
	}
}

// ------------------------------------------------------------------ 진행

namespace
{
	constexpr float FrozenTime = 0.0001f;
	constexpr double GuardWarning = 0.16;   // 연습 상대가 주먹을 뻗기 시작하고 멈추기까지
	constexpr double GuardImpact = 0.30;
	constexpr double GuardReach = 230.0;
}

AVTTutorial::AVTTutorial()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bTickEvenWhenPaused = true;

	Beam = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Beam"));
	RootComponent = Beam;
	Beam->SetCollisionProfileName(TEXT("NoCollision"));
	Beam->SetCastShadow(false);
	Beam->SetVisibility(false);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Translucent(TEXT("/Engine/EngineDebugMaterials/M_SimpleUnlitTranslucent"));
	Beam->SetStaticMesh(Cylinder.Object);
	Beam->SetMaterial(0, Translucent.Object);
}

AVTTutorial* AVTTutorial::Get(const UWorld* World)
{
	if (World)
	{
		for (TActorIterator<AVTTutorial> It(World); It; ++It)
		{
			return *It;
		}
	}
	return nullptr;
}

void AVTTutorial::EndPlay(const EEndPlayReason::Type Reason)
{
	if (UGameplayStatics::GetGlobalTimeDilation(this) < 1.f) UGameplayStatics::SetGlobalTimeDilation(this, 1.f);
	if (Widget) Widget->RemoveFromParent();
	Super::EndPlay(Reason);
}

AVTPlayerController* AVTTutorial::GetPlayer() const
{
	return Cast<AVTPlayerController>(GetWorld()->GetFirstPlayerController());
}

void AVTTutorial::SetTarget(const TOptional<FVector>& World)
{
	Target = World;
	if (Widget) Widget->SetTarget(World.IsSet() ? TOptional<FVector>(World.GetValue() + FVector(0, 0, 210)) : World);
	Beam->SetVisibility(World.IsSet());
	if (!Cast<UMaterialInstanceDynamic>(Beam->GetMaterial(0)))
	{
		if (UMaterialInstanceDynamic* Look = Beam->CreateDynamicMaterialInstance(0))
		{
			Look->SetVectorParameterValue(TEXT("Color"), FLinearColor(1.f, 0.5f, 0.02f, 0.45f));
		}
	}
	if (World.IsSet())
	{
		Beam->SetWorldLocation(World.GetValue() + FVector(0, 0, 300));
		Beam->SetWorldScale3D(FVector(0.9f, 0.9f, 6.f));
	}
}

void AVTTutorial::Praise()
{
	const FText Words[] = { LOCTEXT("Praise1", "좋아요!"), LOCTEXT("Praise2", "잘했어요!"), LOCTEXT("Praise3", "완벽해요!") };
	if (Widget) Widget->ShowStamp(Words[static_cast<int32>(Lesson) % 3]);
	VTAudio::Play2D(this, TEXT("SFX_VT_Grade_Perfect"), 0.85f);
}

void AVTTutorial::SetLesson(EVTLesson NewLesson)
{
	Lesson = NewLesson;
	bPrompted = false;
	bPhaseAsked = false;
	Count = 0;
	PunchStart = -1.0;
	LessonStart = GetWorld()->GetTimeSeconds();
	SetTarget({});
	RefreshText();
	UE_LOG(LogVendingTower, Log, TEXT("[Tutorial] 과목 %d"), static_cast<int32>(Lesson));
}

void AVTTutorial::RefreshText()
{
	if (!Widget) return;
	int32 Chapter = 1;
	FText Title, Line;
	switch (Lesson)
	{
	case EVTLesson::Move:       Chapter = 1; Title = LOCTEXT("TMove", "움직이기"); Line = LOCTEXT("LMove", "빛나는 곳까지 가 보세요"); break;
	case EVTLesson::Jump:       Chapter = 1; Title = LOCTEXT("TMove", "움직이기"); Line = LOCTEXT("LJump", "뛰어 보세요"); break;
	case EVTLesson::DoubleJump: Chapter = 1; Title = LOCTEXT("TMove", "움직이기"); Line = LOCTEXT("LDouble", "공중에서 한 번 더 뛰어 보세요"); break;
	case EVTLesson::PickSpot:   Chapter = 2; Title = LOCTEXT("TPick", "자리 찾기"); Line = LOCTEXT("LPick", "조준선을 바닥에 맞춰 초록 판이 뜨는 곳을 고르세요"); break;
	case EVTLesson::Drop:       Chapter = 3; Title = LOCTEXT("TStack", "쌓기"); Line = LOCTEXT("LDrop", "물건이 탑 한가운데에 올 때 떨어뜨려요"); break;
	case EVTLesson::StackMore:  Chapter = 3; Title = LOCTEXT("TStack", "쌓기");
		Line = FText::Format(LOCTEXT("LStack", "가운데에 맞춰 {0}개 쌓기  ({1} / {0})"), StackGoal, FMath::Min(Count, StackGoal)); break;
	case EVTLesson::Approach:   Chapter = 4; Title = LOCTEXT("TFight", "싸우기"); Line = LOCTEXT("LApproach", "연습 상대에게 다가가세요"); break;
	case EVTLesson::Combo:      Chapter = 4; Title = LOCTEXT("TFight", "싸우기");
		Line = FText::Format(LOCTEXT("LCombo", "연달아 눌러 연속 공격  ({0} / {1})"), FMath::Min(Count, ComboGoal), ComboGoal); break;
	case EVTLesson::Guard:      Chapter = 4; Title = LOCTEXT("TFight", "싸우기"); Line = LOCTEXT("LGuard", "상대 주먹에 맞춰 누르고 있으면 막아요"); break;
	case EVTLesson::Dash:       Chapter = 5; Title = LOCTEXT("TSkill", "스킬"); Line = LOCTEXT("LDash", "돌진: 빠르게 나아가며 부딪친 상대를 넘어뜨려요"); break;
	case EVTLesson::Throw:      Chapter = 5; Title = LOCTEXT("TSkill", "스킬"); Line = LOCTEXT("LThrow", "조준선을 연습 상대에 맞추세요"); break;
	case EVTLesson::Hook:       Chapter = 5; Title = LOCTEXT("TSkill", "스킬"); Line = LOCTEXT("LHook", "조금 떨어져서 연습 상대를 조준하세요"); break;
	case EVTLesson::BreakTower: Chapter = 6; Title = LOCTEXT("TBreak", "부수기"); Line = LOCTEXT("LBreak", "상대 탑을 찾아 모두 부수면 이겨요"); break;
	case EVTLesson::Done:       Chapter = 6; Title = LOCTEXT("TBreak", "부수기"); Line = LOCTEXT("LDone", "상대 탑이 무너졌어요!"); break;
	}
	Widget->SetLesson(Chapter, NumChapters, Title, Line);
}

void AVTTutorial::Freeze(const TArray<UInputAction*>& Actions, const FText& Line)
{
	AVTPlayerController* PC = GetPlayer();
	if (!PC || bFrozen) return;
	bFrozen = true;
	bPrompted = true;
	AskedActions.Reset();
	for (UInputAction* Action : Actions) AskedActions.Add(Action);
	PC->SetOnlyActions(Actions);
	Widget->ShowPrompt(PC->GetKeyNames(Actions), Line, Lesson == EVTLesson::Drop);
	VTAudio::Play2D(this, TEXT("SFX_VT_UI_Hover"), 0.8f, 0.8f);
}

void AVTTutorial::Unfreeze()
{
	bFrozen = false;
	AskedActions.Reset();
	Widget->HidePrompt();
	if (AVTPlayerController* PC = GetPlayer()) PC->SetOnlyActions({});
}

bool AVTTutorial::IsAimedAt(const AVTPlayerController& PC, const AVTVendingCharacter& Me, const AActor& What) const
{
	const FVector Eye = PC.PlayerCameraManager ? PC.PlayerCameraManager->GetCameraLocation() : Me.GetActorLocation();
	const FVector Dir = (Me.GetAimPoint() - Eye).GetSafeNormal();
	const FVector To = What.GetActorLocation() - Eye;
	return FVector::DotProduct(To, Dir) > 0.0 && FMath::PointDistToLine(What.GetActorLocation(), Dir, Eye) < 70.f
		&& FVector::DotProduct(What.GetActorLocation() - Me.GetActorLocation(), Dir) > 0.0;
}

FVector AVTTutorial::FindMoveGoal(const APawn& Pawn) const
{
	const FVector From = Pawn.GetActorLocation();
	const FCollisionQueryParams Params(SCENE_QUERY_STAT(VTTutorialGoal), false, &Pawn);
	for (const double Length : { 1000.0, 600.0, 350.0 })
	{
		for (const double Turn : { 0.0, 25.0, -25.0, 50.0, -50.0, 90.0, -90.0, 180.0 })
		{
			const FVector To = From + FRotator(0.0, Pawn.GetActorRotation().Yaw + Turn, 0.0).Vector() * Length;
			FHitResult Hit;
			if (GetWorld()->SweepTestByChannel(From, To, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeSphere(60.f), Params)
				|| !GetWorld()->LineTraceSingleByChannel(Hit, To, To - FVector(0, 0, 300), ECC_WorldStatic, Params)) continue;
			return Hit.ImpactPoint;
		}
	}
	return From - FVector(0, 0, 90);
}

void AVTTutorial::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	AVTPlayerController* PC = GetPlayer();
	const AVTGameState* GS = GetWorld()->GetGameState<AVTGameState>();
	if (!PC || !PC->GetLocalPlayer() || !GS) return;

	if (!bStarted)
	{
		const UVTLoadingSubsystem* Loading = GetGameInstance() ? GetGameInstance()->GetSubsystem<UVTLoadingSubsystem>() : nullptr;
		if (GS->CurrentPhase != EVTMatchPhase::Explore || !Cast<AVTGhostPawn>(PC->GetPawn()) || (Loading && Loading->IsLoadingVisible())) return;
		bStarted = true;
		AddTickPrerequisiteActor(PC);   // 키를 받은 같은 프레임에 이어지게
		Widget = CreateWidget<UVTTutorialWidget>(PC, UVTTutorialWidget::StaticClass());
		Widget->AddToViewport(10);
		PC->TutorialWidget = Widget;
		VTUserSettings::SetTutorialAsked();
		SetLesson(EVTLesson::Move);
	}

	// 혼자 하는 판이라 ESC 메뉴를 열어도 멈춘다
	if (!PC->IsPauseMenuOpen())
	{
		if (bFrozen)
		{
			const UEnhancedPlayerInput* Input = Cast<UEnhancedPlayerInput>(PC->PlayerInput);
			for (const UInputAction* Action : AskedActions)
			{
				if (Input && Input->GetActionValue(Action).IsNonZero())
				{
					Unfreeze();
					break;
				}
			}
		}
		else
		{
			TickLesson(*PC);
		}
	}
	const float Want = bFrozen || PC->IsPauseMenuOpen() ? FrozenTime : 1.f;
	if (!FMath::IsNearlyEqual(UGameplayStatics::GetGlobalTimeDilation(this), Want, 0.00005f))
	{
		UGameplayStatics::SetGlobalTimeDilation(this, Want);
	}
}

void AVTTutorial::TickLesson(AVTPlayerController& PC)
{
	AVTGameMode* GM = GetWorld()->GetAuthGameMode<AVTGameMode>();
	AVTVendingCharacter* Me = Cast<AVTVendingCharacter>(PC.GetPawn());
	AVTGhostPawn* Ghost = Cast<AVTGhostPawn>(Me);
	AVTCranePawn* Crane = Cast<AVTCranePawn>(PC.GetPawn());
	const AVTPlayerState* PS = PC.GetPlayerState<AVTPlayerState>();
	const AVTTower* MyTower = PS ? Cast<AVTTower>(PS->Tower) : nullptr;
	AVTVendingCharacter* Dummy = GM ? GM->GetPracticeDummy() : nullptr;
	const double Age = GetWorld()->GetTimeSeconds() - LessonStart;
	if (!GM) return;

	switch (Lesson)
	{
	case EVTLesson::Move:
		if (!Ghost) break;
		if (!bPrompted && Age > 0.6)
		{
			SetTarget(FindMoveGoal(*Ghost));
			Freeze({ PC.MoveAction }, PC.IsUsingGamepad() ? LOCTEXT("PMovePad", "움직여 보세요. 둘러볼 때는 오른쪽 스틱을 움직여요")
				: LOCTEXT("PMove", "움직여 보세요. 둘러볼 때는 마우스를 움직여요"));
		}
		else if (Target.IsSet() && FVector::Dist2D(Ghost->GetActorLocation(), Target.GetValue()) < 130.0)
		{
			Praise();
			SetLesson(EVTLesson::Jump);
		}
		break;

	case EVTLesson::Jump:
		if (!bPrompted && Age > 0.9 && Me && !Me->GetCharacterMovement()->IsFalling()) Freeze({ PC.JumpAction }, LOCTEXT("PJump", "점프!"));
		else if (bPrompted && Me && Me->GetCharacterMovement()->IsFalling()) SetLesson(EVTLesson::DoubleJump);
		break;

	case EVTLesson::DoubleJump:
		if (!Me) break;
		if (Me->JumpCurrentCount >= 2)
		{
			Praise();
			SetLesson(EVTLesson::PickSpot);
		}
		else if (Me->GetCharacterMovement()->IsFalling())
		{
			if (!bPrompted && Me->GetVelocity().Z < 120.0) Freeze({ PC.JumpAction }, LOCTEXT("PDouble", "공중에서 한 번 더!"));
		}
		else if (Age > 0.4) SetLesson(EVTLesson::Jump);   // 놓치고 내려왔다: 다시
		break;

	case EVTLesson::PickSpot:
		if (!Ghost) break;
		if (Ghost->HasConfirmedSpot())
		{
			if (!bPhaseAsked)
			{
				bPhaseAsked = true;
				Praise();
				LessonStart = GetWorld()->GetTimeSeconds();
			}
			else if (Age > 1.2)
			{
				GM->SkipPhase();
				SetLesson(EVTLesson::Drop);
			}
		}
		else if (!bPrompted && Age > 1.5 && Ghost->IsSpotReady() && Ghost->GetCharacterMovement()->IsMovingOnGround())
		{
			Freeze({ PC.ConfirmAction }, LOCTEXT("PPick", "초록 판이 뜬 자리에 탑을 세워요"));
		}
		break;

	case EVTLesson::Drop:
		if (!Crane) break;
		if (!bPrompted && Age > 1.6 && Crane->CanDropNow() && FMath::Abs(Crane->GetSwingOffset() - Crane->GetSupportOffset()) < 5.f)
		{
			Freeze({ PC.DropAction }, LOCTEXT("PDrop", "지금! 가운데에서 떨어뜨리세요"));
		}
		else if (bPrompted) SetLesson(EVTLesson::StackMore);
		break;

	case EVTLesson::StackMore:
	{
		const int32 Items = MyTower ? MyTower->GetItemCount() : 0;
		if (Items != Count)
		{
			Count = Items;
			RefreshText();
		}
		if (Count >= StackGoal && !bPhaseAsked)
		{
			bPhaseAsked = true;
			Praise();
			LessonStart = GetWorld()->GetTimeSeconds();
		}
		else if (bPhaseAsked && Age > 1.2)
		{
			GM->SkipPhase();
			SetLesson(EVTLesson::Approach);
		}
		break;
	}

	case EVTLesson::Approach:
		if (!Me || !Dummy) break;
		SetTarget(Dummy->GetActorLocation() - FVector(0, 0, 90));
		if (FVector::Dist2D(Me->GetActorLocation(), Dummy->GetActorLocation()) < 170.0) SetLesson(EVTLesson::Combo);
		break;

	case EVTLesson::Combo:
		if (!Me || !Dummy) break;
		if (!bPrompted)
		{
			LastDummyHealth = Dummy->GetHealth();
			Freeze({ PC.PunchAction }, LOCTEXT("PCombo", "연달아 눌러 연속 공격!"));
			break;
		}
		if (!FMath::IsNearlyEqual(Dummy->GetHealth(), LastDummyHealth))
		{
			LastDummyHealth = Dummy->GetHealth();
			++Count;
			RefreshText();
		}
		if (Count >= ComboGoal)
		{
			Praise();
			SetLesson(EVTLesson::Guard);
			NextPunch = GetWorld()->GetTimeSeconds() + 1.6;
		}
		break;

	case EVTLesson::Guard:
		if (Me && Dummy) TickGuard(*Me, *Dummy);
		break;

	case EVTLesson::Dash:
		if (!Me) break;
		if (!bPrompted && Age > 1.2 && !Me->IsHitStunned() && Me->GetSkillCooldownLeft(0) <= 0.f)
		{
			Freeze({ PC.DashAction }, LOCTEXT("PDash", "돌진!"));
		}
		else if (Me->GetSkillCooldownLeft(0) > 0.f && Me->GetSkillCooldown(0) - Me->GetSkillCooldownLeft(0) > 0.7f)
		{
			Praise();
			SetLesson(EVTLesson::Throw);
		}
		break;

	case EVTLesson::Throw:
	case EVTLesson::Hook:
	{
		if (!Me || !Dummy) break;
		const bool bHook = Lesson == EVTLesson::Hook;
		const int32 Skill = bHook ? 2 : 1;
		SetTarget(Dummy->GetActorLocation() - FVector(0, 0, 90));
		const float Left = Me->GetSkillCooldownLeft(Skill);
		if (Left > 0.f)
		{
			// 갈고리는 빗나가면 바로 다시 쓸 수 있게 되므로, 걸려서 끌려갈 때까지 기다린다
			if (bHook ? Me->IsHookPulling() : Me->GetSkillCooldown(Skill) - Left > 1.f)
			{
				Praise();
				SetLesson(bHook ? EVTLesson::BreakTower : EVTLesson::Hook);
			}
		}
		else if (Age > 0.8 && !Me->IsHitStunned() && !Me->GetCharacterMovement()->IsFalling()
			&& (!bHook || FVector::Dist2D(Me->GetActorLocation(), Dummy->GetActorLocation()) > 350.0) && IsAimedAt(PC, *Me, *Dummy))
		{
			Freeze({ bHook ? PC.HookAction : PC.ThrowAction }, bHook ? LOCTEXT("PHook", "갈고리! 걸린 곳으로 날아가요") : LOCTEXT("PThrow", "물건 던지기!"));
		}
		break;
	}

	case EVTLesson::BreakTower:
		if (!EnemyTower)
		{
			if (Age < 1.0) break;
			EnemyTower = GM->SpawnTutorialTower();
			if (EnemyTower) SetTarget(EnemyTower->GetActorLocation());
		}
		else if (EnemyTower->GetItemCount() == 0)
		{
			SetLesson(EVTLesson::Done);
			Widget->ShowStamp(LOCTEXT("Win", "승리!"));
			VTAudio::Play2D(this, TEXT("SFX_VT_Win"), 0.85f);
		}
		break;

	case EVTLesson::Done:
		if (Age > 1.8 && !bPhaseAsked)
		{
			bPhaseAsked = true;
			Widget->ShowFinished();
			PC.ShowTutorialMenu();
		}
		break;
	}
}

void AVTTutorial::TickGuard(AVTVendingCharacter& Me, AVTVendingCharacter& Dummy)
{
	const double Now = GetWorld()->GetTimeSeconds();
	const bool bNear = FVector::Dist(Me.GetActorLocation(), Dummy.GetActorLocation()) < GuardReach;
	if (PunchStart < 0.0)
	{
		SetTarget(bNear ? TOptional<FVector>() : TOptional<FVector>(Dummy.GetActorLocation() - FVector(0, 0, 90)));
		if (bNear && Now >= NextPunch && !Me.IsHitStunned() && !Dummy.IsKnockedDown())
		{
			PunchStart = Now;
			Dummy.StartPracticePunch(&Me);
		}
		return;
	}
	if (!bPrompted && Now - PunchStart >= GuardWarning)
	{
		AVTPlayerController* PC = GetPlayer();
		Freeze({ PC->GuardAction }, LOCTEXT("PGuard", "누르고 있으면 막아요!"));
		return;
	}
	if (Now - PunchStart < GuardImpact) return;
	PunchStart = -1.0;
	NextPunch = Now + 2.0;
	if (!bNear) return;
	if (Dummy.LandPracticePunch(&Me))
	{
		Praise();
		SetLesson(EVTLesson::Dash);
	}
}

#undef LOCTEXT_NAMESPACE

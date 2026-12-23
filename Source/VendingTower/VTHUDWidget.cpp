#include "VTHUDWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/ProgressBar.h"
#include "Components/SizeBox.h"
#include "Components/Spacer.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Combat/VTVendingCharacter.h"
#include "Engine/Texture2D.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "HAL/FileManager.h"
#include "ImageUtils.h"
#include "Misc/Paths.h"
#include "Items/VTStackItem.h"
#include "Items/VTTower.h"
#include "Styling/SlateTypes.h"
#include "TimerManager.h"
#include "VTAudio.h"
#include "VTGameState.h"
#include "VTPlayerController.h"
#include "VTPlayerState.h"
#include "VTTowerInfo.h"
#include "VTTutorial.h"
#include "VTWidgetUtils.h"

#define LOCTEXT_NAMESPACE "VTHUD"

using namespace VTCartoon;

namespace
{
	// 스킬 칸 순서 (왼쪽부터 키보드 순서): SHIFT 돌진(0), Q 갈고리(2), E 던지기(1)
	constexpr int32 FighterSkillOrder[3] = { 0, 2, 1 };
	const TCHAR* FighterSkillIcons[3] = { TEXT("T_VT_Skill_Dash"), TEXT("T_VT_Skill_Throw"), TEXT("T_VT_Skill_Hook") };
	const TCHAR* FighterSkillKeyNames[3] = { TEXT("SHIFT"), TEXT("E"), TEXT("Q") };

	constexpr float FighterSkillTile = 78.f;     // 스킬 그림 한 변
	constexpr float FighterSkillInset = 7.f;     // 그림 안쪽 색 판까지 (흰 테두리 두께)
	constexpr float FighterPortraitSize = 96.f;
	constexpr float FighterHPBarWidth = 248.f;
	constexpr float FighterSkillPopTime = 0.24f;

	const FLinearColor FighterInk = FLinearColor::FromSRGBColor(FColor(0x1B, 0x22, 0x3D));
	const FLinearColor FighterHitRed = FLinearColor::FromSRGBColor(FColor(0xFF, 0x2A, 0x2A));

	FLinearColor FighterTeamColor(int32 Team)
	{
		switch (Team % 3)
		{
		case 1:  return Sky;
		case 2:  return Mint;
		default: return CoralDark;
		}
	}

	const TCHAR* FighterTeamPortrait(int32 Team)
	{
		switch (Team % 3)
		{
		case 1:  return TEXT("T_VT_Portrait_Blue");
		case 2:  return TEXT("T_VT_Portrait_Green");
		default: return TEXT("T_VT_Portrait_Red");
		}
	}
}

UTexture2D* UVTHUDWidget::LoadUITexture(const FString& Name)
{
	// 쿠킹된 애셋 (vt_build_content.py, VT_STEPS=ui)
	const FString AssetPath = FString::Printf(TEXT("/Game/VendingTower/UI/%s.%s"), *Name, *Name);
	if (UTexture2D* Asset = LoadObject<UTexture2D>(nullptr, *AssetPath, nullptr, LOAD_NoWarn | LOAD_Quiet))
	{
		return Asset;
	}

	// 아직 임포트 전: 저장소의 원본 PNG 를 바로 읽는다 (에디터·개발 빌드용). 한 번 읽은 건 재사용
	static TMap<FString, TWeakObjectPtr<UTexture2D>> Loaded;
	if (const TWeakObjectPtr<UTexture2D>* Found = Loaded.Find(Name))
	{
		if (Found->IsValid())
		{
			return Found->Get();
		}
	}
	const FString File = FPaths::Combine(FPaths::ProjectDir(), TEXT("Art"), TEXT("Source"), TEXT("UI"), Name + TEXT(".png"));
	if (!IFileManager::Get().FileExists(*File))
	{
		return nullptr;
	}
	UTexture2D* Texture = FImageUtils::ImportFileAsTexture2D(File);
	if (Texture)
	{
		Texture->AddToRoot();   // 몇 장뿐인 UI 그림: 게임 끝날 때까지 둔다
		Loaded.Add(Name, Texture);
	}
	return Texture;
}

bool UVTHUDWidget::Initialize()
{
	if (!Super::Initialize())
	{
		return false;
	}
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		BuildDefaultLayout();
	}
	else if (WidgetTree && !FighterPanel)
	{
		// WBP 디자이너로 꾸민 HUD: 캔버스면 싸움 UI 만 덧붙인다
		if (UCanvasPanel* Canvas = Cast<UCanvasPanel>(WidgetTree->RootWidget))
		{
			BuildFighterLayout(Canvas);
		}
	}
	return true;
}

void UVTHUDWidget::BuildDefaultLayout()
{
	UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("Root"));
	WidgetTree->RootWidget = Root;

	// ---- 위 가운데: 단계 뱃지 + 남은 시간 스티커 카드
	UBorder* TopCard = MakeCard(WidgetTree, TEXT("TopCard"), FLinearColor(Paper.R, Paper.G, Paper.B, 0.96f), 28.f, 4.f, FMargin(18.f, 10.f));
	UHorizontalBox* TopRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("TopBox"));
	TopCard->SetContent(TopRow);

	UTextBlock* PhaseTxt = nullptr;
	PhaseBadge = MakeBadge(WidgetTree, TEXT("PhaseBadge"), FText::GetEmpty(), Sky, FLinearColor::White, 18, PhaseTxt, FMargin(16.f, 6.f), 2.5f);
	PhaseText = PhaseTxt;
	PhaseText->SetFont(VTWidgetUtils::MakeFont(18, TEXT("ExtraBold")));
	TopRow->AddChildToHorizontalBox(PhaseBadge)->SetVerticalAlignment(VAlign_Center);

	TimeText = MakeCartoonText(WidgetTree, TEXT("TimeText"), FText::GetEmpty(), 34, Navy, Navy, 0, TEXT("ExtraBold"), 0.f);
	USizeBox* TimeWrap = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("TimeWrap"));
	TimeWrap->SetMinDesiredWidth(72.f);
	TimeWrap->SetContent(TimeText);
	UHorizontalBoxSlot* TimeSlot = TopRow->AddChildToHorizontalBox(TimeWrap);
	TimeSlot->SetVerticalAlignment(VAlign_Center);
	TimeSlot->SetPadding(FMargin(14.f, 0.f, 4.f, 0.f));

	UTextBlock* ScoreTxt = nullptr;
	ScoreBadge = MakeBadge(WidgetTree, TEXT("ScoreBadge"), FText::GetEmpty(), Cream, Navy, 16, ScoreTxt, FMargin(12.f, 5.f), 2.5f);
	ScoreText = ScoreTxt;
	ScoreBadge->SetVisibility(ESlateVisibility::Collapsed);
	UHorizontalBoxSlot* ScoreSlot = TopRow->AddChildToHorizontalBox(ScoreBadge);
	ScoreSlot->SetVerticalAlignment(VAlign_Center);
	ScoreSlot->SetPadding(FMargin(8.f, 0.f, 0.f, 0.f));

	if (UCanvasPanelSlot* TopSlot = Root->AddChildToCanvas(TopCard))
	{
		TopSlot->SetAnchors(FAnchors(0.5f, 0.f));
		TopSlot->SetAlignment(FVector2D(0.5f, 0.f));
		TopSlot->SetPosition(FVector2D(0.f, 22.f));
		TopSlot->SetAutoSize(true);
	}

	// ---- 왼쪽 아래: 내 탑 상태 카드 (높이 + 맨 위 HP 게이지)
	TowerCard = MakeCard(WidgetTree, TEXT("TowerCard"), FLinearColor(Paper.R, Paper.G, Paper.B, 0.94f), 22.f, 3.5f, FMargin(20.f, 14.f));
	USizeBox* TowerSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("TowerSize"));
	TowerSize->SetWidthOverride(260.f);
	UVerticalBox* Bottom = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("TowerBox"));
	TowerSize->SetContent(Bottom);
	TowerCard->SetContent(TowerSize);

	HeightText = MakeCartoonText(WidgetTree, TEXT("HeightText"), FText::GetEmpty(), 24, Navy, Navy, 0, TEXT("ExtraBold"), 0.f);
	HeightText->SetJustification(ETextJustify::Left);
	AddRow(Bottom, HeightText, 0.f, HAlign_Left);

	USizeBox* BarSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("TopHPBarSize"));
	BarSize->SetHeightOverride(14.f);
	TopHPBar = WidgetTree->ConstructWidget<UProgressBar>(UProgressBar::StaticClass(), TEXT("TopHPBar"));
	FProgressBarStyle BarStyle;
	BarStyle.SetBackgroundImage(RoundedBox(FLinearColor::FromSRGBColor(FColor(0xE6, 0xE9, 0xF2)), 7.f, Navy, 2.f));
	BarStyle.SetFillImage(RoundedBox(Mint, 7.f, FLinearColor::Transparent, 0.f));
	TopHPBar->SetWidgetStyle(BarStyle);
	TopHPBar->SetFillColorAndOpacity(Mint);
	TopHPBar->SetPercent(0.f);
	BarSize->SetContent(TopHPBar);
	AddRow(Bottom, BarSize, 8.f);

	TopHPText = MakeCartoonText(WidgetTree, TEXT("TopHPText"), FText::GetEmpty(), 15, NavySoft, Navy, 0, TEXT("Bold"), 0.f);
	TopHPText->SetJustification(ETextJustify::Left);
	AddRow(Bottom, TopHPText, 6.f, HAlign_Left);

	// 탑 카드 아래에 싸움 때 HP 명판·스킬 칸이 쌓인다 (BuildFighterLayout)
	LeftStack = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("LeftStack"));
	LeftStack->AddChildToVerticalBox(TowerCard)->SetHorizontalAlignment(HAlign_Left);
	if (UCanvasPanelSlot* StackSlot = Root->AddChildToCanvas(LeftStack))
	{
		StackSlot->SetAnchors(FAnchors(0.f, 1.f));
		StackSlot->SetAlignment(FVector2D(0.f, 1.f));
		StackSlot->SetPosition(FVector2D(28.f, -26.f));
		StackSlot->SetAutoSize(true);
	}

	// ---- 오른쪽 아래: 현재 단계 조작 안내 알약
	HintCard = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("ControlHintCard"));
	HintCard->SetBrush(PillBox(FLinearColor(Navy.R, Navy.G, Navy.B, 0.82f), FLinearColor(1.f, 1.f, 1.f, 0.3f), 2.f));
	HintCard->SetPadding(FMargin(18.f, 8.f));
	HintText = MakeCartoonText(WidgetTree, TEXT("ControlHintText"), FText::GetEmpty(), 14, FLinearColor::White, Navy, 0, TEXT("Regular"), 0.f);
	HintCard->SetContent(HintText);
	if (UCanvasPanelSlot* HintSlot = Root->AddChildToCanvas(HintCard))
	{
		HintSlot->SetAnchors(FAnchors(1.f, 1.f));
		HintSlot->SetAlignment(FVector2D(1.f, 1.f));
		HintSlot->SetPosition(FVector2D(-28.f, -26.f));
		HintSlot->SetAutoSize(true);
	}

	// ---- 가운데 위쪽: 단계 전환 배너
	BannerCard = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("BannerCard"));
	BannerCard->SetBrush(PillBox(Cream, Navy, 4.5f));
	BannerCard->SetPadding(FMargin(32.f, 14.f));
	BannerText = MakeCartoonText(WidgetTree, TEXT("BannerText"), FText::GetEmpty(), 30, Navy, FLinearColor::White, 0, TEXT("ExtraBold"), 0.f);
	BannerCard->SetContent(BannerText);
	BannerCard->SetVisibility(ESlateVisibility::Collapsed);
	if (UCanvasPanelSlot* BannerSlot = Root->AddChildToCanvas(BannerCard))
	{
		BannerSlot->SetAnchors(FAnchors(0.5f, 0.24f));
		BannerSlot->SetAlignment(FVector2D(0.5f, 0.5f));
		BannerSlot->SetAutoSize(true);
	}

	// ---- 정중앙: 착지 판정 팝업
	GradeText = MakeCartoonText(WidgetTree, TEXT("GradeText"), FText::GetEmpty(), 64, Honey, FLinearColor::White, 7, TEXT("ExtraBold"), 6.f);
	GradeText->SetVisibility(ESlateVisibility::Collapsed);
	if (UCanvasPanelSlot* GradeSlot = Root->AddChildToCanvas(GradeText))
	{
		GradeSlot->SetAnchors(FAnchors(0.5f, 0.48f));
		GradeSlot->SetAlignment(FVector2D(0.5f, 0.5f));
		GradeSlot->SetAutoSize(true);
	}

	BuildFighterLayout(Root);
}

void UVTHUDWidget::BuildFighterLayout(UCanvasPanel* Root)
{
	if (!Root || FighterPanel)
	{
		return;
	}

	// ---- 화면 테두리 빨간 번쩍임 (맞았을 때). 맨 뒤에 깔아서 다른 UI 를 가리지 않는다
	if (UTexture2D* VignetteTex = LoadUITexture(TEXT("T_VT_HitVignette")))
	{
		UImage* Image = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("HitVignette"));
		Image->SetBrushFromTexture(VignetteTex, false);
		HitVignette = Image;
	}
	else
	{
		// 그림이 없으면 두꺼운 빨간 테두리로 대신한다
		UBorder* Edge = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("HitVignette"));
		Edge->SetBrush(RoundedBox(FLinearColor::Transparent, 0.f, FLinearColor(FighterHitRed.R, FighterHitRed.G, FighterHitRed.B, 0.7f), 34.f));
		HitVignette = Edge;
	}
	HitVignette->SetVisibility(ESlateVisibility::Collapsed);
	if (UCanvasPanelSlot* VignetteSlot = Root->AddChildToCanvas(HitVignette))
	{
		VignetteSlot->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));
		VignetteSlot->SetOffsets(FMargin(0.f));
		VignetteSlot->SetZOrder(-100);
	}

	UVerticalBox* Panel = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("FighterPanel"));
	FighterPanel = Panel;

	// ---- HP 명판: 둥근 초상 스티커가 카드 왼쪽에 걸쳐 있다
	UOverlay* Plate = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("HPPlate"));
	UBorder* PlateCard = MakeCard(WidgetTree, TEXT("HPPlateCard"), FLinearColor(Paper.R, Paper.G, Paper.B, 0.96f), 22.f, 3.5f,
		FMargin(FighterPortraitSize * 0.5f + 14.f, 10.f, 18.f, 12.f));
	UVerticalBox* PlateBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("HPPlateBox"));
	PlateCard->SetContent(PlateBox);

	UHorizontalBox* NameRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("HPNameRow"));
	UTextBlock* BadgeText = nullptr;
	NameBadge = MakeBadge(WidgetTree, TEXT("HPNameBadge"), FText::FromString(TEXT("HOT PUNCH")), CoralDark, FLinearColor::White, 14, BadgeText,
		FMargin(12.f, 3.f), 2.5f);
	NameText = BadgeText;
	NameText->SetFont(VTWidgetUtils::MakeFont(14, TEXT("ExtraBold")));
	NameRow->AddChildToHorizontalBox(NameBadge)->SetVerticalAlignment(VAlign_Center);
	UHorizontalBoxSlot* GapSlot = NameRow->AddChildToHorizontalBox(WidgetTree->ConstructWidget<USpacer>(USpacer::StaticClass(), TEXT("HPNameGap")));
	GapSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	HPText = MakeCartoonText(WidgetTree, TEXT("HPText"), FText::GetEmpty(), 20, Navy, FLinearColor::White, 0, TEXT("ExtraBold"), 0.f);
	HPText->SetJustification(ETextJustify::Right);
	NameRow->AddChildToHorizontalBox(HPText)->SetVerticalAlignment(VAlign_Bottom);
	AddRow(PlateBox, NameRow, 0.f);

	// 막대: 남색 테두리 홈 안에 하얀 잔상 막대 + 색 막대 + 4칸 눈금 + 윗면 광택
	UBorder* BarFrame = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("HPBarFrame"));
	BarFrame->SetBrush(RoundedBox(FighterInk, 13.f, Navy, 3.f));
	BarFrame->SetPadding(FMargin(4.f));
	USizeBox* BarSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("HPBarSize"));
	BarSize->SetWidthOverride(FighterHPBarWidth);
	BarSize->SetHeightOverride(18.f);
	BarFrame->SetContent(BarSize);
	UOverlay* BarStack = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("HPBarStack"));
	BarSize->SetContent(BarStack);

	auto MakeBar = [this](const FName Name, const FLinearColor& Fill)
	{
		UProgressBar* Bar = WidgetTree->ConstructWidget<UProgressBar>(UProgressBar::StaticClass(), Name);
		FProgressBarStyle Style;
		Style.SetBackgroundImage(RoundedBox(FLinearColor::Transparent, 9.f, FLinearColor::Transparent, 0.f));
		Style.SetFillImage(RoundedBox(FLinearColor::White, 9.f, FLinearColor::Transparent, 0.f));
		Style.SetMarqueeImage(RoundedBox(FLinearColor::Transparent, 9.f, FLinearColor::Transparent, 0.f));
		Bar->SetWidgetStyle(Style);
		Bar->SetFillColorAndOpacity(Fill);
		Bar->SetPercent(1.f);
		return Bar;
	};
	HPLagBar = MakeBar(TEXT("HPLagBar"), Cream);
	HPBar = MakeBar(TEXT("HPBar"), Mint);
	for (UWidget* Layer : { static_cast<UWidget*>(HPLagBar), static_cast<UWidget*>(HPBar) })
	{
		UOverlaySlot* LayerSlot = BarStack->AddChildToOverlay(Layer);
		LayerSlot->SetHorizontalAlignment(HAlign_Fill);
		LayerSlot->SetVerticalAlignment(VAlign_Fill);
	}
	UHorizontalBox* Ticks = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("HPTicks"));
	for (int32 TickIndex = 0; TickIndex < 4; ++TickIndex)
	{
		UHorizontalBoxSlot* Space = Ticks->AddChildToHorizontalBox(WidgetTree->ConstructWidget<USpacer>(USpacer::StaticClass()));
		Space->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		if (TickIndex < 3)
		{
			UBorder* Line = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
			Line->SetBrush(RoundedBox(FLinearColor(FighterInk.R, FighterInk.G, FighterInk.B, 0.45f), 1.f, FLinearColor::Transparent, 0.f));
			USizeBox* LineSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
			LineSize->SetWidthOverride(2.f);
			LineSize->SetContent(Line);
			Ticks->AddChildToHorizontalBox(LineSize)->SetVerticalAlignment(VAlign_Fill);
		}
	}
	UOverlaySlot* TickSlot = BarStack->AddChildToOverlay(Ticks);
	TickSlot->SetHorizontalAlignment(HAlign_Fill);
	TickSlot->SetVerticalAlignment(VAlign_Fill);
	UBorder* Shine = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("HPBarShine"));
	Shine->SetBrush(RoundedBox(FLinearColor(1.f, 1.f, 1.f, 0.28f), 3.f, FLinearColor::Transparent, 0.f));
	USizeBox* ShineSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	ShineSize->SetHeightOverride(5.f);
	ShineSize->SetContent(Shine);
	UOverlaySlot* ShineSlot = BarStack->AddChildToOverlay(ShineSize);
	ShineSlot->SetHorizontalAlignment(HAlign_Fill);
	ShineSlot->SetVerticalAlignment(VAlign_Top);
	ShineSlot->SetPadding(FMargin(6.f, 2.f, 6.f, 0.f));
	AddRow(PlateBox, BarFrame, 6.f);

	UOverlaySlot* CardSlot = Plate->AddChildToOverlay(PlateCard);
	CardSlot->SetVerticalAlignment(VAlign_Center);
	CardSlot->SetPadding(FMargin(FighterPortraitSize * 0.5f, 0.f, 0.f, 0.f));

	USizeBox* PortraitBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("PortraitBox"));
	PortraitBox->SetWidthOverride(FighterPortraitSize);
	PortraitBox->SetHeightOverride(FighterPortraitSize);
	UOverlay* PortraitStack = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("PortraitStack"));
	PortraitBox->SetContent(PortraitStack);
	PortraitFallback = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("PortraitFallback"));
	PortraitFallback->SetBrush(RoundedBox(CoralDark, FighterPortraitSize * 0.5f, FighterInk, 5.f));
	PortraitImage = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("PortraitImage"));
	for (UWidget* Layer : { static_cast<UWidget*>(PortraitFallback), static_cast<UWidget*>(PortraitImage) })
	{
		UOverlaySlot* LayerSlot = PortraitStack->AddChildToOverlay(Layer);
		LayerSlot->SetHorizontalAlignment(HAlign_Fill);
		LayerSlot->SetVerticalAlignment(VAlign_Fill);
	}
	UOverlaySlot* PortraitSlot = Plate->AddChildToOverlay(PortraitBox);
	PortraitSlot->SetHorizontalAlignment(HAlign_Left);
	PortraitSlot->SetVerticalAlignment(VAlign_Center);
	Panel->AddChildToVerticalBox(Plate)->SetHorizontalAlignment(HAlign_Left);

	// ---- 스킬 칸: 그림 스티커 + 아래 키 이름표, 쿨타임 동안 아래부터 걷히는 그늘과 남은 초
	UHorizontalBox* SkillRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("SkillRow"));
	SkillSlots.SetNum(3);
	SkillShades.SetNum(3);
	SkillSeconds.SetNum(3);
	SkillKeys.SetNum(3);
	SkillKeyTexts.SetNum(3);
	SkillPop.Init(0.f, 3);
	SkillWasReady.Init(true, 3);
	for (int32 Index = 0; Index < 3; ++Index)
	{
		const int32 Skill = FighterSkillOrder[Index];
		UWidget* SlotWidget = MakeSkillSlot(Skill, FighterSkillIcons[Skill], FText::FromString(FighterSkillKeyNames[Skill]));
		UHorizontalBoxSlot* RowSlot = SkillRow->AddChildToHorizontalBox(SlotWidget);
		RowSlot->SetPadding(FMargin(Index == 0 ? 6.f : 0.f, 0.f, 12.f, 0.f));
	}
	UVerticalBoxSlot* RowSlot = Panel->AddChildToVerticalBox(SkillRow);
	RowSlot->SetHorizontalAlignment(HAlign_Left);
	RowSlot->SetPadding(FMargin(0.f, 10.f, 0.f, 0.f));

	FighterPanel->SetVisibility(ESlateVisibility::Collapsed);
	if (LeftStack)
	{
		UVerticalBoxSlot* PanelSlot = LeftStack->AddChildToVerticalBox(FighterPanel);
		PanelSlot->SetHorizontalAlignment(HAlign_Left);
		PanelSlot->SetPadding(FMargin(0.f, 14.f, 0.f, 0.f));
	}
	else if (UCanvasPanelSlot* PanelSlot = Root->AddChildToCanvas(FighterPanel))
	{
		PanelSlot->SetAnchors(FAnchors(0.f, 1.f));
		PanelSlot->SetAlignment(FVector2D(0.f, 1.f));
		PanelSlot->SetPosition(FVector2D(28.f, -26.f));
		PanelSlot->SetAutoSize(true);
	}
}

UWidget* UVTHUDWidget::MakeSkillSlot(int32 Skill, const FString& Icon, const FText& Key)
{
	const FString Prefix = FString::Printf(TEXT("Skill%d"), Skill);
	USizeBox* SlotSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), FName(Prefix + TEXT("Slot")));
	SlotSize->SetWidthOverride(FighterSkillTile);
	SlotSize->SetHeightOverride(FighterSkillTile + 14.f);
	SlotSize->SetRenderTransformPivot(FVector2D(0.5f, 0.45f));
	UOverlay* SlotStack = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), FName(Prefix + TEXT("Stack")));
	SlotSize->SetContent(SlotStack);

	USizeBox* TileSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), FName(Prefix + TEXT("Tile")));
	TileSize->SetWidthOverride(FighterSkillTile);
	TileSize->SetHeightOverride(FighterSkillTile);
	UOverlay* Tile = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), FName(Prefix + TEXT("TileStack")));
	TileSize->SetContent(Tile);
	UOverlaySlot* TileSlot = SlotStack->AddChildToOverlay(TileSize);
	TileSlot->SetHorizontalAlignment(HAlign_Center);
	TileSlot->SetVerticalAlignment(VAlign_Top);

	if (UTexture2D* Texture = LoadUITexture(Icon))
	{
		UImage* Image = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), FName(Prefix + TEXT("Icon")));
		Image->SetBrushFromTexture(Texture, false);
		UOverlaySlot* ImageSlot = Tile->AddChildToOverlay(Image);
		ImageSlot->SetHorizontalAlignment(HAlign_Fill);
		ImageSlot->SetVerticalAlignment(VAlign_Fill);
	}
	else
	{
		static const FLinearColor Fallback[3] = { Coral, Honey, Sky };
		UBorder* Plain = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), FName(Prefix + TEXT("Icon")));
		Plain->SetBrush(RoundedBox(Fallback[Skill % 3], 16.f, FighterInk, 4.f));
		UOverlaySlot* PlainSlot = Tile->AddChildToOverlay(Plain);
		PlainSlot->SetHorizontalAlignment(HAlign_Fill);
		PlainSlot->SetVerticalAlignment(VAlign_Fill);
	}

	// 그늘: 그림의 색 판 안쪽에 맞춰 둥글게, 아래에서부터 남은 쿨타임만큼 덮는다
	USizeBox* Shade = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), FName(Prefix + TEXT("Shade")));
	UBorder* ShadeFill = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), FName(Prefix + TEXT("ShadeFill")));
	ShadeFill->SetBrush(RoundedBox(FLinearColor(FighterInk.R, FighterInk.G, FighterInk.B, 0.68f), 12.f, FLinearColor::Transparent, 0.f));
	Shade->SetContent(ShadeFill);
	Shade->SetHeightOverride(0.f);
	Shade->SetVisibility(ESlateVisibility::Collapsed);
	UOverlaySlot* ShadeSlot = Tile->AddChildToOverlay(Shade);
	ShadeSlot->SetHorizontalAlignment(HAlign_Fill);
	ShadeSlot->SetVerticalAlignment(VAlign_Bottom);
	ShadeSlot->SetPadding(FMargin(FighterSkillInset - 1.f));

	UTextBlock* Seconds = MakeCartoonText(WidgetTree, FName(Prefix + TEXT("Seconds")), FText::GetEmpty(), 30, FLinearColor::White, FighterInk, 3, TEXT("ExtraBold"), 0.f);
	Seconds->SetVisibility(ESlateVisibility::Collapsed);
	UOverlaySlot* SecondsSlot = Tile->AddChildToOverlay(Seconds);
	SecondsSlot->SetHorizontalAlignment(HAlign_Center);
	SecondsSlot->SetVerticalAlignment(VAlign_Center);

	UTextBlock* KeyText = nullptr;
	UBorder* KeyBadge = MakeBadge(WidgetTree, FName(Prefix + TEXT("Key")), Key, Cream, Navy, 13, KeyText, FMargin(10.f, 1.f), 2.5f);
	KeyText->SetFont(VTWidgetUtils::MakeFont(13, TEXT("ExtraBold")));
	UOverlaySlot* KeySlot = SlotStack->AddChildToOverlay(KeyBadge);
	KeySlot->SetHorizontalAlignment(HAlign_Center);
	KeySlot->SetVerticalAlignment(VAlign_Bottom);

	const int32 Index = Skill == 0 ? 0 : (Skill == 2 ? 1 : 2);   // FighterSkillOrder 의 역
	SkillSlots[Index] = SlotSize;
	SkillShades[Index] = Shade;
	SkillSeconds[Index] = Seconds;
	SkillKeys[Index] = KeyBadge;
	SkillKeyTexts[Index] = KeyText;
	return SlotSize;
}

void UVTHUDWidget::NativeConstruct()
{
	Super::NativeConstruct();
	SetVisibility(ESlateVisibility::HitTestInvisible);
	// Tick 대신 0.1초마다 갱신
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(RefreshTimer, FTimerDelegate::CreateUObject(this, &UVTHUDWidget::Refresh), 0.1f, true, 0.f);
	}
}

void UVTHUDWidget::NativeDestruct()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(RefreshTimer);
		World->GetTimerManager().ClearTimer(BannerTimer);
		World->GetTimerManager().ClearTimer(GradeTimer);
	}
	Super::NativeDestruct();
}

void UVTHUDWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	TickFighter(InDeltaTime);
}

FLinearColor UVTHUDWidget::GetTeamColor(int32 Team)
{
	return FighterTeamColor(Team);
}

int32 UVTHUDWidget::GetLocalTeamIndex() const
{
	const APlayerController* PC = GetOwningPlayer();
	const APlayerState* PS = PC ? PC->GetPlayerState<APlayerState>() : nullptr;
	const UWorld* World = GetWorld();
	const AGameStateBase* GS = World ? World->GetGameState() : nullptr;
	if (!PS || !GS)
	{
		return -1;
	}
	// AVTVendingCharacter::UpdateTeamMaterial 과 같은 규칙: PlayerId 가 작은 순서대로 빨강, 파랑, 초록
	int32 Index = 0;
	for (const APlayerState* Other : GS->PlayerArray)
	{
		if (Other && Other != PS && Other->GetPlayerId() < PS->GetPlayerId())
		{
			++Index;
		}
	}
	return Index % 3;
}

void UVTHUDWidget::TickFighter(float DeltaSeconds)
{
	if (!FighterPanel)
	{
		return;
	}
	const UWorld* World = GetWorld();
	const AVTGameState* GS = World ? World->GetGameState<AVTGameState>() : nullptr;
	const EVTMatchPhase Phase = GS ? GS->CurrentPhase : EVTMatchPhase::WaitingForPlayers;
	const APlayerController* PC = GetOwningPlayer();
	const AVTVendingCharacter* Me = PC ? Cast<AVTVendingCharacter>(PC->GetPawn()) : nullptr;
	const bool bFight = Phase == EVTMatchPhase::Fight && Me;

	FighterPanel->SetVisibility(bFight ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);

	float LowHP = 0.f;
	if (Me)
	{
		const float MaxHP = FMath::Max(1.f, Me->GetMaxHealth());
		const float HP = FMath::Clamp(Me->GetHealth(), 0.f, MaxHP);

		// 맞았다: HP 가 줄었으면 화면 테두리를 번쩍, 하얀 잔상은 잠깐 머물렀다 따라 내려온다
		if (bFight && DisplayHealth >= 0.f && HP < DisplayHealth - 0.01f)
		{
			const float Lost = DisplayHealth - HP;
			VignettePeak = FMath::Clamp(0.6f + Lost / MaxHP * 2.5f, 0.6f, 1.f);
			VignetteAlpha = VignettePeak;
			LagHold = 0.4f;
		}
		if (DisplayHealth < 0.f || HP > DisplayHealth || LagHealth < HP)
		{
			LagHealth = HP;   // 처음, 또는 부활로 다시 찼다
		}
		DisplayHealth = HP;
		if (LagHold > 0.f)
		{
			LagHold -= DeltaSeconds;
		}
		else
		{
			LagHealth = FMath::Max(HP, LagHealth - MaxHP * 0.8f * DeltaSeconds);
		}

		const float Ratio = HP / MaxHP;
		if (HPBar)
		{
			HPBar->SetPercent(Ratio);
			const FLinearColor Fill = Ratio > 0.5f ? Mint : (Ratio > 0.25f ? Honey : Coral);
			HPBar->SetFillColorAndOpacity(Fill);
		}
		if (HPLagBar)
		{
			HPLagBar->SetPercent(LagHealth / MaxHP);
		}
		if (HPText)
		{
			HPText->SetText(FText::Format(LOCTEXT("FighterHP", "{0} / {1}"), FText::AsNumber(FMath::CeilToInt(HP)), FText::AsNumber(FMath::RoundToInt(MaxHP))));
			HPText->SetColorAndOpacity(FSlateColor(Ratio > 0.25f ? Navy : CoralDark));
		}

		// HP 가 바닥이면 테두리가 심장 뛰듯 은은하게
		if (bFight && !Me->IsDead() && Ratio <= 0.3f)
		{
			LowHPTime += DeltaSeconds;
			LowHP = 0.16f + 0.12f * FMath::Max(0.f, FMath::Sin(LowHPTime * 6.f));
		}
		else
		{
			LowHPTime = 0.f;
		}

		// 내 색 (빨강 HOT PUNCH / 파랑 ICE KICK / 초록)
		const int32 Team = GetLocalTeamIndex();
		if (Team >= 0 && Team != PortraitTeam)
		{
			PortraitTeam = Team;
			const FLinearColor Color = FighterTeamColor(Team);
			if (NameBadge)
			{
				NameBadge->SetBrush(PillBox(Color, Navy, 2.5f));
			}
			if (NameText)
			{
				NameText->SetText(Team == 0 ? LOCTEXT("TeamRed", "HOT PUNCH") : LOCTEXT("TeamBlue", "ICE KICK"));
				NameText->SetColorAndOpacity(FSlateColor(Team == 2 ? Navy : FLinearColor::White));
			}
			UTexture2D* Portrait = LoadUITexture(FighterTeamPortrait(Team));
			if (PortraitImage)
			{
				if (Portrait)
				{
					PortraitImage->SetBrushFromTexture(Portrait, false);
				}
				PortraitImage->SetVisibility(Portrait ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
			}
			if (PortraitFallback)
			{
				PortraitFallback->SetBrush(RoundedBox(Color, FighterPortraitSize * 0.5f, FighterInk, 5.f));
				PortraitFallback->SetVisibility(Portrait ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
			}
		}
		if (PortraitImage)
		{
			// 쓰러져 있는 동안은 초상이 흐려진다
			PortraitImage->SetColorAndOpacity(Me->IsDead() ? FLinearColor(0.45f, 0.45f, 0.5f, 0.85f) : FLinearColor::White);
		}

		// 스킬 칸
		for (int32 Index = 0; Index < SkillSlots.Num(); ++Index)
		{
			const int32 Skill = FighterSkillOrder[Index];
			const float Wait = Me->GetSkillCooldownLeft(Skill);
			const float Total = FMath::Max(0.01f, Me->GetSkillCooldown(Skill));
			const bool bReady = Wait <= 0.f && !Me->IsDead();
			if (bReady && !SkillWasReady[Index] && bFight)
			{
				SkillPop[Index] = FighterSkillPopTime;   // 다시 쓸 수 있다: 톡
			}
			SkillWasReady[Index] = bReady;

			if (USizeBox* Shade = SkillShades[Index])
			{
				const float Frac = Me->IsDead() ? 1.f : FMath::Clamp(Wait / Total, 0.f, 1.f);
				Shade->SetHeightOverride((FighterSkillTile - 2.f * (FighterSkillInset - 1.f)) * Frac);
				Shade->SetVisibility(Frac > 0.f ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
			}
			if (UTextBlock* Seconds = SkillSeconds[Index])
			{
				const bool bCounting = Wait > 0.f && !Me->IsDead();
				Seconds->SetVisibility(bCounting ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
				if (bCounting)
				{
					Seconds->SetText(FText::AsNumber(FMath::CeilToInt(Wait)));
				}
			}
			if (UBorder* Key = SkillKeys[Index])
			{
				Key->SetBrush(PillBox(bReady ? Cream : FLinearColor::FromSRGBColor(FColor(0xC9, 0xCD, 0xD8)), Navy, 2.5f));
			}
			if (UWidget* SlotWidget = SkillSlots[Index])
			{
				float Scale = 1.f;
				if (SkillPop[Index] > 0.f)
				{
					SkillPop[Index] = FMath::Max(0.f, SkillPop[Index] - DeltaSeconds);
					Scale += 0.16f * FMath::Sin(PI * (1.f - SkillPop[Index] / FighterSkillPopTime));
				}
				SlotWidget->SetRenderScale(FVector2D(Scale));
			}
		}
	}
	else
	{
		DisplayHealth = -1.f;
		LagHealth = -1.f;
		LowHPTime = 0.f;
	}

	// 화면 테두리: 맞은 번쩍임은 빠르게 빠지고, HP 바닥 박동이 그 아래 깔린다
	if (VignetteAlpha > 0.f)
	{
		VignetteAlpha = FMath::Max(0.f, VignetteAlpha - DeltaSeconds * VignettePeak / FMath::Max(0.05f, HitVignetteSeconds));
	}
	if (HitVignette)
	{
		const float Hit = VignetteAlpha > 0.f ? FMath::InterpEaseOut(0.f, VignettePeak, VignetteAlpha / FMath::Max(0.01f, VignettePeak), 2.f) : 0.f;
		const float Shown = (Phase == EVTMatchPhase::Fight) ? FMath::Max(Hit, LowHP) : 0.f;
		HitVignette->SetRenderOpacity(Shown);
		HitVignette->SetVisibility(Shown > 0.01f ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}
}

FText UVTHUDWidget::GetControlsHint(EVTMatchPhase Phase) const
{
	// 탑이 무너져 탈락했으면 남은 싸움을 보이지 않는 고스트로 관전한다
	const APlayerController* Owner = GetOwningPlayer();
	const AVTVendingCharacter* Body = Owner ? Cast<AVTVendingCharacter>(Owner->GetPawn()) : nullptr;
	if (Phase == EVTMatchPhase::Fight && Body && Body->IsSpectating())
	{
		const AVTPlayerController* PC = Cast<AVTPlayerController>(Owner);
		return PC && PC->IsUsingGamepad()
			? LOCTEXT("PadSpectate", "탈락! 관전 중  ·  왼쪽 스틱 이동  ·  A 점프  ·  B 돌진  ·  LB 갈고리")
			: LOCTEXT("HintSpectate", "탈락! 관전 중  ·  WASD 이동  ·  Space 점프  ·  Shift 돌진  ·  Q 갈고리");
	}
	if (const AVTPlayerController* PC = Cast<AVTPlayerController>(GetOwningPlayer()); PC && PC->IsUsingGamepad())
	{
		switch (Phase)
		{
		case EVTMatchPhase::Explore: return LOCTEXT("PadExplore", "왼쪽 스틱 이동  ·  A 점프  ·  B 돌진  ·  LB 갈고리  ·  RT 자리 확정");
		case EVTMatchPhase::Stack:   return LOCTEXT("PadStack", "A / RT  떨어뜨리기  ·  START 메뉴");
		case EVTMatchPhase::Fight:   return LOCTEXT("PadFight", "왼쪽 스틱 이동  ·  A 점프  ·  RT 콤보  ·  LT 가드  ·  B 돌진  ·  RB 던지기  ·  LB 갈고리");
		default:                     return FText::GetEmpty();
		}
	}
	switch (Phase)
	{
	case EVTMatchPhase::Explore: return LOCTEXT("HintExplore", "WASD 이동  ·  Space 점프  ·  Shift 돌진  ·  Q 갈고리  ·  클릭 자리 확정");
	case EVTMatchPhase::Stack:   return LOCTEXT("HintStack", "좌클릭 / Space  떨어뜨리기  ·  ESC 메뉴");
	case EVTMatchPhase::Fight:   return LOCTEXT("HintFight", "WASD 이동  ·  Space 점프  ·  좌클릭 콤보  ·  우클릭 가드  ·  Shift 돌진  ·  E 던지기  ·  Q 갈고리");
	default:                     return FText::GetEmpty();
	}
}

void UVTHUDWidget::Refresh()
{
	const UWorld* World = GetWorld();
	const AVTGameState* GS = World ? World->GetGameState<AVTGameState>() : nullptr;
	const EVTMatchPhase Phase = GS ? GS->CurrentPhase : EVTMatchPhase::WaitingForPlayers;

	if (PhaseText)
	{
		PhaseText->SetText(GetPhaseName(Phase));
	}
	if (PhaseBadge)
	{
		FLinearColor BadgeFill = Navy;
		FLinearColor BadgeTextColor = FLinearColor::White;
		switch (Phase)
		{
		case EVTMatchPhase::Explore: BadgeFill = Sky; break;
		case EVTMatchPhase::Stack:   BadgeFill = Honey; BadgeTextColor = Navy; break;
		case EVTMatchPhase::Fight:   BadgeFill = Coral; break;
		default:                     BadgeFill = NavySoft; break;
		}
		PhaseBadge->SetBrush(PillBox(BadgeFill, Navy, 2.5f));
		if (PhaseText)
		{
			PhaseText->SetColorAndOpacity(FSlateColor(BadgeTextColor));
		}
	}

	if (ScoreBadge && ScoreText)
	{
		const bool bSeries = GS && GS->IsSeries();
		ScoreBadge->SetVisibility(bSeries ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
		if (bSeries)
		{
			// 내 점수가 먼저, 나머지는 번호순: "2판 · 1 : 0"
			const APlayerState* Mine = GetOwningPlayer() ? GetOwningPlayer()->PlayerState : nullptr;
			TArray<const AVTPlayerState*> Players;
			for (const APlayerState* Player : GS->PlayerArray)
			{
				const AVTPlayerState* VTPS = Cast<AVTPlayerState>(Player);
				if (VTPS && !VTPS->IsOnlyASpectator()) Players.Add(VTPS);
			}
			Players.Sort([Mine](const AVTPlayerState& A, const AVTPlayerState& B)
			{
				return (&A == Mine) != (&B == Mine) ? &A == Mine : A.GetPlayerId() < B.GetPlayerId();
			});
			const FString Score = FString::JoinBy(Players, TEXT(" : "), [](const AVTPlayerState* PS) { return FString::FromInt(PS->RoundWins); });
			ScoreText->SetText(FText::Format(LOCTEXT("SeriesScore", "{0}판  ·  {1}"), FText::AsNumber(GS->RoundNumber), FText::FromString(Score)));
		}
	}

	const bool bTimed = (Phase == EVTMatchPhase::Explore || Phase == EVTMatchPhase::Stack || Phase == EVTMatchPhase::Fight || Phase == EVTMatchPhase::Result);
	if (Phase != LastCountdownPhase)
	{
		LastCountdownPhase = Phase;
		LastCountdownSecond = -1;
	}
	if (GS && bTimed && GS->GetRemainingTime() < AVTGameState::NoTimeLimit * 0.5f)
	{
		const int32 Secs = FMath::CeilToInt(GS->GetRemainingTime());
		if (TimeText)
		{
			TimeText->SetVisibility(ESlateVisibility::HitTestInvisible);
			TimeText->SetText(Secs >= 60
				? FText::FromString(FString::Printf(TEXT("%d:%02d"), Secs / 60, Secs % 60))
				: FText::Format(LOCTEXT("Seconds", "{0}초"), Secs));
			TimeText->SetColorAndOpacity(FSlateColor(Secs <= 5 && Phase != EVTMatchPhase::Result ? CoralDark : Navy));
		}
		const int32 Threshold = (Phase == EVTMatchPhase::Fight) ? 10 : ((Phase == EVTMatchPhase::Explore || Phase == EVTMatchPhase::Stack) ? 3 : 0);
		if (Threshold > 0 && Secs >= 1 && Secs <= Threshold && Secs != LastCountdownSecond)
		{
			LastCountdownSecond = Secs;
			const float Pitch = (Secs == 1) ? 1.25f : (Secs == 2 ? 1.15f : (Secs == 3 ? 1.06f : 0.94f));
			const float Vol = (Secs <= 3) ? 0.85f : 0.52f;
			VTAudio::Play2D(this, TEXT("SFX_VT_CountdownTick"), Vol, Pitch);
		}
	}
	else if (TimeText)
	{
		TimeText->SetVisibility(ESlateVisibility::Collapsed);
	}

	if (HintCard && HintText)
	{
		const FText Hint = GetControlsHint(Phase);
		HintCard->SetVisibility(Hint.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
		HintText->SetText(Hint);
	}
	if (const AVTPlayerController* Player = Cast<AVTPlayerController>(GetOwningPlayer()))
	{
		const TCHAR* PadNames[3] = { TEXT("B"), TEXT("RB"), TEXT("LB") };
		for (int32 Index = 0; Index < SkillKeyTexts.Num(); ++Index)
		{
			const int32 Skill = FighterSkillOrder[Index];
			if (SkillKeyTexts[Index]) SkillKeyTexts[Index]->SetText(FText::FromString(Player->IsUsingGamepad() ? PadNames[Skill] : FighterSkillKeyNames[Skill]));
		}
	}

	const APlayerController* PC = GetOwningPlayer();
	const AVTPlayerState* PS = PC ? PC->GetPlayerState<AVTPlayerState>() : nullptr;
	const bool bHasTower = PS && (Phase == EVTMatchPhase::Stack || Phase == EVTMatchPhase::Fight);

	if (TowerCard)
	{
		TowerCard->SetVisibility(bHasTower ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}

	if (HeightText)
	{
		HeightText->SetVisibility(bHasTower ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
		if (bHasTower)
		{
			FNumberFormattingOptions OneDecimal;
			OneDecimal.MinimumFractionalDigits = 1;
			OneDecimal.MaximumFractionalDigits = 1;
			HeightText->SetText(FText::Format(LOCTEXT("Height", "내 탑 {0} m"), FText::AsNumber(PS->TowerHeight / 100.f, &OneDecimal)));
		}
	}

	if (TopHPText && bHasTower)
	{
		float HP = -1.f;
		float MaxHP = -1.f;
		AActor* Tower = PS->Tower;
		if (const AVTTower* VTTower = Cast<AVTTower>(Tower))
		{
			if (const AVTStackItem* Top = VTTower->GetTopItem())
			{
				HP = Top->GetCurrentHP();
				MaxHP = Top->GetMaxHP();
			}
		}
		else if (Tower && Tower->GetClass()->ImplementsInterface(UVTTowerInfo::StaticClass()))
		{
			HP = IVTTowerInfo::Execute_GetTopItemHP(Tower);
			MaxHP = IVTTowerInfo::Execute_GetTopItemMaxHP(Tower);
		}

		const float ClampedMax = FMath::Max(MaxHP, HP);
		const float Ratio = (HP >= 0.f && ClampedMax > 0.f) ? FMath::Clamp(HP / ClampedMax, 0.f, 1.f) : 0.f;
		if (TopHPBar)
		{
			TopHPBar->SetPercent(Ratio);
			TopHPBar->SetFillColorAndOpacity(Ratio > 0.6f ? Mint : (Ratio > 0.3f ? Honey : Coral));
		}
		TopHPText->SetText(HP < 0.f
			? LOCTEXT("NoHP", "맨 위 아이템 없음")
			: FText::Format(LOCTEXT("TopHP", "맨 위 HP {0} / {1}"), FText::AsNumber(FMath::CeilToInt(HP)), FText::AsNumber(FMath::CeilToInt(ClampedMax))));
	}
}

void UVTHUDWidget::HandlePhaseChanged(EVTMatchPhase NewPhase)
{
	Refresh();

	const FText Banner = GetPhaseBanner(NewPhase);
	if (!BannerText || Banner.IsEmpty() || AVTTutorial::Get(GetWorld()))
	{
		HideBanner();
		return;
	}
	BannerText->SetText(Banner);
	if (BannerCard)
	{
		const FLinearColor Fill = NewPhase == EVTMatchPhase::Fight ? Coral : (NewPhase == EVTMatchPhase::Stack ? Honey : Sky);
		BannerCard->SetBrush(PillBox(Fill, Navy, 4.5f));
		BannerText->SetColorAndOpacity(FSlateColor(NewPhase == EVTMatchPhase::Stack ? Navy : FLinearColor::White));
		BannerCard->SetVisibility(ESlateVisibility::HitTestInvisible);
	}
	else
	{
		BannerText->SetVisibility(ESlateVisibility::HitTestInvisible);
	}

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(BannerTimer, FTimerDelegate::CreateUObject(this, &UVTHUDWidget::HideBanner), BannerSeconds, false);
	}
}

void UVTHUDWidget::ShowLandingGrade(EVTLandingGrade Grade)
{
	if (!GradeText)
	{
		return;
	}
	FLinearColor Color = Honey;
	switch (Grade)
	{
	case EVTLandingGrade::Perfect: Color = Honey; break;
	case EVTLandingGrade::Good:    Color = Mint; break;
	case EVTLandingGrade::Risky:   Color = Sky; break;
	case EVTLandingGrade::Miss:    Color = Coral; break;
	}
	GradeText->SetColorAndOpacity(FSlateColor(Color));
	GradeText->SetText(GetLandingGradeText(Grade));
	GradeText->SetVisibility(ESlateVisibility::HitTestInvisible);
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(GradeTimer, FTimerDelegate::CreateUObject(this, &UVTHUDWidget::HideGrade), LandingGradeSeconds, false);
	}
}

void UVTHUDWidget::HideBanner()
{
	if (BannerCard)
	{
		BannerCard->SetVisibility(ESlateVisibility::Collapsed);
	}
	else if (BannerText)
	{
		BannerText->SetVisibility(ESlateVisibility::Collapsed);
	}
}

void UVTHUDWidget::HideGrade()
{
	if (GradeText)
	{
		GradeText->SetVisibility(ESlateVisibility::Collapsed);
	}
}

FText UVTHUDWidget::GetPhaseName_Implementation(EVTMatchPhase Phase) const
{
	switch (Phase)
	{
	case EVTMatchPhase::WaitingForPlayers: return LOCTEXT("Waiting", "대기실");
	case EVTMatchPhase::Explore:           return LOCTEXT("Explore", "탐색");
	case EVTMatchPhase::Stack:             return LOCTEXT("Stack", "쌓기");
	case EVTMatchPhase::Fight:             return LOCTEXT("Fight", "싸움");
	case EVTMatchPhase::Result:            return LOCTEXT("Result", "결과");
	}
	return FText::GetEmpty();
}

FText UVTHUDWidget::GetPhaseBanner_Implementation(EVTMatchPhase Phase) const
{
	switch (Phase)
	{
	case EVTMatchPhase::Explore: return LOCTEXT("BannerExplore", "탑을 세울 곳을 찾으세요!");
	case EVTMatchPhase::Stack:   return LOCTEXT("BannerStack", "타이밍 맞춰 쌓으세요!");
	case EVTMatchPhase::Fight:   return LOCTEXT("BannerFight", "상대 탑을 찾아 부수세요!");
	default:                     return FText::GetEmpty();
	}
}

FText UVTHUDWidget::GetLandingGradeText_Implementation(EVTLandingGrade Grade) const
{
	switch (Grade)
	{
	case EVTLandingGrade::Perfect: return LOCTEXT("Perfect", "PERFECT!");
	case EVTLandingGrade::Good:    return LOCTEXT("Good", "GOOD");
	case EVTLandingGrade::Risky:   return LOCTEXT("Risky", "RISKY");
	case EVTLandingGrade::Miss:    return LOCTEXT("Miss", "MISS");
	}
	return FText::GetEmpty();
}

#undef LOCTEXT_NAMESPACE

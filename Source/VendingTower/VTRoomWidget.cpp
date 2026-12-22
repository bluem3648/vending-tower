#include "VTRoomWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Overlay.h"
#include "Components/ScaleBox.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/GameInstance.h"
#include "GameFramework/PlayerState.h"
#include "TimerManager.h"
#include "VTAudio.h"
#include "VTGameState.h"
#include "VTInviteWidget.h"
#include "VTPauseMenuWidget.h"
#include "VTPlayerController.h"
#include "VTPlayerState.h"
#include "VTSessionSubsystem.h"
#include "VTWidgetUtils.h"

#define LOCTEXT_NAMESPACE "VTRoom"

using namespace VTCartoon;

bool UVTRoomWidget::Initialize()
{
	if (!Super::Initialize())
	{
		return false;
	}
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		BuildDefaultLayout();
	}
	SetIsFocusable(true);
	return true;
}

UVTRoomWidget::FSlotWidgets UVTRoomWidget::BuildPlayerSlot(const FName Prefix, const FText& TeamLabel, const FLinearColor& AccentColor, const FLinearColor& TeamTextColor)
{
	FSlotWidgets Out;
	const FString P = Prefix.ToString();

	Out.Card = MakeCard(WidgetTree, *(P + TEXT("_Card")), Paper, 26.f, 4.f, FMargin(18.f, 18.f));
	UVerticalBox* Col = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), *(P + TEXT("_Col")));
	Out.Card->SetContent(Col);

	// 상단: 팀 뱃지 + "나" 뱃지
	UHorizontalBox* TopRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), *(P + TEXT("_Top")));
	Out.TeamBadge = MakeBadge(WidgetTree, *(P + TEXT("_TeamBadge")), TeamLabel, AccentColor, TeamTextColor, 12, Out.TeamText, FMargin(10.f, 5.f), 2.5f);
	TopRow->AddChildToHorizontalBox(Out.TeamBadge)->SetVerticalAlignment(VAlign_Center);

	UBorder* Gap = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), *(P + TEXT("_TopGap")));
	Gap->SetBrushColor(FLinearColor::Transparent);
	TopRow->AddChildToHorizontalBox(Gap)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));

	Out.MeBadge = MakeBadge(WidgetTree, *(P + TEXT("_MeBadge")), LOCTEXT("Me", "나"), Cream, Navy, 12, Out.MeBadgeText, FMargin(10.f, 4.f), 2.f);
	Out.MeBadge->SetVisibility(ESlateVisibility::Collapsed);
	TopRow->AddChildToHorizontalBox(Out.MeBadge)->SetVerticalAlignment(VAlign_Center);
	AddRow(Col, TopRow, 0.f);

	// 플레이어 이름
	Out.NameText = MakeCartoonText(WidgetTree, *(P + TEXT("_Name")), LOCTEXT("WaitingSlot", "빈 자리"), 26, Navy, Navy, 0, TEXT("ExtraBold"), 0.f);
	UScaleBox* NameFit = WidgetTree->ConstructWidget<UScaleBox>(UScaleBox::StaticClass(), *(P + TEXT("_NameFit")));   // 긴 이름은 카드 너비에 맞춰 작아진다
	NameFit->SetStretch(EStretch::ScaleToFitX);
	NameFit->SetStretchDirection(EStretchDirection::DownOnly);
	Out.NameText->SetMargin(FMargin(8.f, 0.f));
	NameFit->AddChild(Out.NameText);
	AddRow(Col, NameFit, 24.f, HAlign_Fill);

	Out.SubText = MakeCartoonText(WidgetTree, *(P + TEXT("_Sub")), LOCTEXT("WaitingSub", "상대를 기다리는 중..."), 15, Muted, Navy, 0, TEXT("Regular"), 0.f);
	AddRow(Col, Out.SubText, 6.f, HAlign_Center);

	// 하단 상태 뱃지
	Out.StatusBadge = MakeBadge(WidgetTree, *(P + TEXT("_Status")), LOCTEXT("Open", "입장 대기"), CreamSoft, Muted, 15, Out.StatusText, FMargin(18.f, 7.f), 2.5f);
	AddRow(Col, Out.StatusBadge, 22.f, HAlign_Center);

	return Out;
}

void UVTRoomWidget::BuildDefaultLayout()
{
	FModalShell Shell = BuildModalShell(
		WidgetTree, TEXT("RoomModal"), 860.f,
		LOCTEXT("Sub", "WAITING ROOM"),
		LOCTEXT("DefaultTitle", "자판기 타워 대결"),
		Coral, 0.f, false, 0.36f);

	WidgetTree->RootWidget = Shell.Root;
	ModalCardSize = Cast<USizeBox>(WidgetTree->FindWidget(TEXT("RoomModal_CardSize")));
	RoomTitleText = Shell.TitleText;
	UVerticalBox* Body = Shell.Body;

	// ---- 상단 방 정보 칩 바
	UHorizontalBox* MetaRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("RoomMetaRow"));
	UTextBlock* NetTxt = nullptr;
	NetworkBadge = MakeBadge(WidgetTree, TEXT("RoomNetBadge"), LOCTEXT("LAN", "LAN"), Cream, Navy, 13, NetTxt, FMargin(12.f, 5.f), 2.5f);
	NetworkBadgeText = NetTxt;
	MetaRow->AddChildToHorizontalBox(NetworkBadge)->SetVerticalAlignment(VAlign_Center);

	UTextBlock* ModeTxt = nullptr;
	UBorder* ModeBadge = MakeBadge(WidgetTree, TEXT("RoomModeBadge"), LOCTEXT("Duo", "1 : 1 대전"), SkySoft, Navy, 13, ModeTxt, FMargin(12.f, 5.f), 2.5f);
	ModeBadgeText = ModeTxt;
	UHorizontalBoxSlot* ModeSlot = MetaRow->AddChildToHorizontalBox(ModeBadge);
	ModeSlot->SetVerticalAlignment(VAlign_Center);
	ModeSlot->SetPadding(FMargin(8.f, 0.f, 0.f, 0.f));

	UTextBlock* SpeedTxt = nullptr;
	UBorder* SpeedBadge = MakeBadge(WidgetTree, TEXT("RoomSpeedBadge"), LOCTEXT("Normal", "기본 한 판"), Paper, Navy, 13, SpeedTxt, FMargin(12.f, 5.f), 2.5f);
	SpeedBadgeText = SpeedTxt;
	UHorizontalBoxSlot* SpeedSlot = MetaRow->AddChildToHorizontalBox(SpeedBadge);
	SpeedSlot->SetVerticalAlignment(VAlign_Center);
	SpeedSlot->SetPadding(FMargin(8.f, 0.f, 0.f, 0.f));

	UTextBlock* MapTxt = nullptr;
	MapBadge = MakeBadge(WidgetTree, TEXT("RoomMapBadge"), UVTSessionSubsystem::GetArenaName(0), SkySoft, Navy, 13, MapTxt, FMargin(12.f, 5.f), 2.5f);
	MapBadgeText = MapTxt;
	UHorizontalBoxSlot* MapSlot = MetaRow->AddChildToHorizontalBox(MapBadge);
	MapSlot->SetVerticalAlignment(VAlign_Center);
	MapSlot->SetPadding(FMargin(8.f, 0.f, 0.f, 0.f));

	UBorder* MetaGap = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("RoomMetaGap"));
	MetaGap->SetBrushColor(FLinearColor::Transparent);
	MetaRow->AddChildToHorizontalBox(MetaGap)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));

	UTextBlock* CountTxt = nullptr;
	UBorder* CountBadge = MakeBadge(WidgetTree, TEXT("RoomCountBadge"), FText::FromString(TEXT("1 / 2")), Cream, Navy, 14, CountTxt, FMargin(14.f, 5.f), 2.5f);
	CountBadgeText = CountTxt;
	MetaRow->AddChildToHorizontalBox(CountBadge)->SetVerticalAlignment(VAlign_Center);
	AddRow(Body, MetaRow, 0.f);

	// ---- 플레이어 슬롯 (최대 3칸)
	UHorizontalBox* SlotsRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("RoomSlotsRow"));
	Slot1 = BuildPlayerSlot(TEXT("Slot1"), LOCTEXT("P1", "P1 · HOT PUNCH"), Coral, FLinearColor::White);
	UHorizontalBoxSlot* S1 = SlotsRow->AddChildToHorizontalBox(Slot1.Card);
	S1->SetSize(FSlateChildSize(ESlateSizeRule::Fill));

	UTextBlock* Vs12Txt = nullptr;
	UBorder* VsBadge12 = MakeBadge(WidgetTree, TEXT("RoomVsBadge12"), FText::FromString(TEXT("VS")), Honey, Navy, 18, Vs12Txt, FMargin(12.f, 8.f), 3.f);
	VsBadge12->SetRenderTransformAngle(-6.f);
	VsBadge12Container = VsBadge12;
	UHorizontalBoxSlot* Vs12Slot = SlotsRow->AddChildToHorizontalBox(VsBadge12);
	Vs12Slot->SetVerticalAlignment(VAlign_Center);
	Vs12Slot->SetPadding(FMargin(10.f, 0.f));

	Slot2 = BuildPlayerSlot(TEXT("Slot2"), LOCTEXT("P2", "P2 · ICE KICK"), Sky, FLinearColor::White);
	SecondSlotContainer = Slot2.Card;
	UHorizontalBoxSlot* S2 = SlotsRow->AddChildToHorizontalBox(Slot2.Card);
	S2->SetSize(FSlateChildSize(ESlateSizeRule::Fill));

	UTextBlock* Vs23Txt = nullptr;
	UBorder* VsBadge23 = MakeBadge(WidgetTree, TEXT("RoomVsBadge23"), FText::FromString(TEXT("VS")), Honey, Navy, 18, Vs23Txt, FMargin(12.f, 8.f), 3.f);
	VsBadge23->SetRenderTransformAngle(6.f);
	VsBadge23->SetVisibility(ESlateVisibility::Collapsed);
	VsBadge23Container = VsBadge23;
	UHorizontalBoxSlot* Vs23Slot = SlotsRow->AddChildToHorizontalBox(VsBadge23);
	Vs23Slot->SetVerticalAlignment(VAlign_Center);
	Vs23Slot->SetPadding(FMargin(10.f, 0.f));

	Slot3 = BuildPlayerSlot(TEXT("Slot3"), LOCTEXT("P3", "P3 · MINT GUARD"), Mint, Navy);
	Slot3.Card->SetVisibility(ESlateVisibility::Collapsed);
	ThirdSlotContainer = Slot3.Card;
	UHorizontalBoxSlot* S3 = SlotsRow->AddChildToHorizontalBox(Slot3.Card);
	S3->SetSize(FSlateChildSize(ESlateSizeRule::Fill));

	AddRow(Body, SlotsRow, 20.f);

	// ---- 단계 시간. 방장에게만 - + 버튼이 보인다
	UBorder* RuleCard = MakeCard(WidgetTree, TEXT("RoomRuleCard"), Paper, 18.f, 2.5f, FMargin(8.f, 11.f));
	UHorizontalBox* TimeRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("RoomTimeRow"));
	const FText TimeLabels[] = { LOCTEXT("ExploreTime", "자리 찾기"), LOCTEXT("StackTime", "쌓기"), LOCTEXT("FightTime", "싸움"), LOCTEXT("Rounds", "승부") };
	for (int32 i = 0; i <= AVTGameState::RoomRoundsOption; ++i)
	{
		const FString P = FString::Printf(TEXT("RoomTime%d"), i);
		UVerticalBox* Col = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), *(P + TEXT("_Col")));
		AddRow(Col, MakeCartoonText(WidgetTree, *(P + TEXT("_Name")), TimeLabels[i], 14, NavySoft, Navy, 0, TEXT("Regular"), 0.f), 0.f, HAlign_Center);

		UHorizontalBox* Stepper = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), *(P + TEXT("_Row")));
		auto AddButton = [&](const TCHAR* Suffix, const TCHAR* Sign, TObjectPtr<UButton>& Out, TObjectPtr<UWidget>& OutWrap)
		{
			UButton* Button = nullptr;
			USizeBox* Wrap = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), *(P + Suffix + TEXT("_Wrap")));
			Wrap->SetWidthOverride(38.f);
			Wrap->SetContent(MakePillButton(WidgetTree, *(P + Suffix), FText::FromString(Sign), Honey, Navy, 20, 36.f, 0.f, Button, TEXT("ExtraBold"), 6.f, 14.f, 3.f));
			Stepper->AddChildToHorizontalBox(Wrap)->SetVerticalAlignment(VAlign_Center);
			Out = Button;
			OutWrap = Wrap;
		};
		AddButton(TEXT("_Down"), TEXT("-"), TimeDownButtons[i], TimeButtonWraps[i * 2]);

		USizeBox* ValueBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), *(P + TEXT("_ValueBox")));
		ValueBox->SetWidthOverride(i == AVTGameState::RoomRoundsOption ? 116.f : 104.f);   // 값이 바뀌어도 버튼이 움직이지 않게
		TimeTexts[i] = MakeCartoonText(WidgetTree, *(P + TEXT("_Value")), FText::GetEmpty(), i == AVTGameState::RoomRoundsOption ? 16 : 20, Navy, Navy, 0, TEXT("ExtraBold"), 0.f);
		TimeTexts[i]->SetJustification(ETextJustify::Center);
		ValueBox->SetContent(TimeTexts[i]);
		Stepper->AddChildToHorizontalBox(ValueBox)->SetVerticalAlignment(VAlign_Center);

		AddButton(TEXT("_Up"), TEXT("+"), TimeUpButtons[i], TimeButtonWraps[i * 2 + 1]);
		AddRow(Col, Stepper, 4.f, HAlign_Center);
		TimeRow->AddChildToHorizontalBox(Col)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		if (i == AVTGameState::RoomRoundsOption) RoundsColumn = Col;
	}
	RuleCard->SetContent(TimeRow);
	AddRow(Body, RuleCard, 18.f);

	// 안내 문구
	HintText = MakeCartoonText(WidgetTree, TEXT("RoomHintText"), FText::GetEmpty(), 17, Navy, Navy, 0, TEXT("Bold"), 0.f);
	AddRow(Body, HintText, 16.f, HAlign_Center);

	// ---- 하단 버튼
	UHorizontalBox* Footer = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("RoomFooter"));
	UButton* Tmp = nullptr;

	USizeBox* LeaveWrap = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("RoomLeaveWrap"));
	LeaveWrap->SetWidthOverride(150.f);
	LeaveWrap->SetContent(MakePillButton(WidgetTree, TEXT("RoomLeaveButton"), LOCTEXT("Leave", "방 나가기"), Paper, Navy, 19, 56.f, 0.f, Tmp, TEXT("Bold"), 16.f, 24.f, 5.f));
	LeaveButton = Tmp;
	Footer->AddChildToHorizontalBox(LeaveWrap);

	USizeBox* SettingsWrap = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("RoomSettingsWrap"));
	SettingsWrap->SetWidthOverride(124.f);
	SettingsWrap->SetContent(MakePillButton(WidgetTree, TEXT("RoomSettingsButton"), LOCTEXT("Settings", "설정"), Sky, FLinearColor::White, 19, 56.f, 0.f, Tmp, TEXT("Bold"), 16.f, 24.f, 5.f));
	SettingsButton = Tmp;
	UHorizontalBoxSlot* SettingsSlot = Footer->AddChildToHorizontalBox(SettingsWrap);
	SettingsSlot->SetPadding(FMargin(12.f, 0.f, 0.f, 0.f));

	USizeBox* InviteSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("RoomInviteWrap"));
	InviteSize->SetWidthOverride(170.f);
	InviteSize->SetContent(MakePillButton(WidgetTree, TEXT("RoomInviteButton"), LOCTEXT("Invite", "친구 초대"), Mint, Navy, 19, 56.f, 0.f, Tmp, TEXT("Bold"), 16.f, 24.f, 5.f));
	InviteSize->SetVisibility(ESlateVisibility::Collapsed);
	InviteButton = Tmp;
	InviteWrap = InviteSize;
	Footer->AddChildToHorizontalBox(InviteSize)->SetPadding(FMargin(12.f, 0.f, 0.f, 0.f));

	UHorizontalBoxSlot* PrimarySlot = Footer->AddChildToHorizontalBox(
		MakePillButton(WidgetTree, TEXT("RoomPrimaryButton"), LOCTEXT("Start", "게임 시작"), Coral, FLinearColor::White, 22, 56.f, 0.f, Tmp, TEXT("ExtraBold"), 24.f, 24.f, 5.f));
	PrimaryButton = Tmp;
	PrimarySlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	PrimarySlot->SetPadding(FMargin(18.f, 0.f, 0.f, 0.f));

	AddRow(Body, Footer, 14.f);
}

void UVTRoomWidget::NativeConstruct()
{
	Super::NativeConstruct();

	if (PrimaryButton)  { PrimaryButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandlePrimaryAction); PrimaryButton->OnHovered.AddUniqueDynamic(this, &ThisClass::HandleButtonHovered); }
	if (SettingsButton) { SettingsButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleSettingsClicked); SettingsButton->OnHovered.AddUniqueDynamic(this, &ThisClass::HandleButtonHovered); }
	if (LeaveButton)    { LeaveButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleLeaveClicked); LeaveButton->OnHovered.AddUniqueDynamic(this, &ThisClass::HandleButtonHovered); }

	if (InviteButton)   { InviteButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleInviteClicked); InviteButton->OnHovered.AddUniqueDynamic(this, &ThisClass::HandleButtonHovered); }

	if (TimeUpButtons[3])
	{
		TimeDownButtons[0]->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleExploreDown);
		TimeUpButtons[0]->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleExploreUp);
		TimeDownButtons[1]->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleStackDown);
		TimeUpButtons[1]->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleStackUp);
		TimeDownButtons[2]->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleFightDown);
		TimeUpButtons[2]->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleFightUp);
		TimeDownButtons[3]->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleRoundsDown);
		TimeUpButtons[3]->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleRoundsUp);
	}

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(RefreshTimer, FTimerDelegate::CreateUObject(this, &UVTRoomWidget::RefreshRoom), 0.25f, true, 0.f);
	}
	RefreshRoom();
}

void UVTRoomWidget::NativeDestruct()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(RefreshTimer);
	}
	if (SettingsMenu)
	{
		SettingsMenu->RemoveFromParent();
	}
	if (InviteWindow)
	{
		InviteWindow->RemoveFromParent();
	}
	Super::NativeDestruct();
}

void UVTRoomWidget::UpdatePlayerSlot(FSlotWidgets& SlotWidgets, const AVTPlayerState* PS, bool bIsMe, bool bIsHostSlot, const FLinearColor& AccentColor)
{
	if (!PS)
	{
		if (SlotWidgets.Card)
		{
			SlotWidgets.Card->SetBrush(RoundedBox(FLinearColor::FromSRGBColor(FColor(0xF6, 0xF5, 0xF0)), 26.f,
				FLinearColor(Navy.R, Navy.G, Navy.B, 0.35f), 3.f));
		}
		if (SlotWidgets.MeBadge) SlotWidgets.MeBadge->SetVisibility(ESlateVisibility::Collapsed);
		if (SlotWidgets.NameText)
		{
			SlotWidgets.NameText->SetText(LOCTEXT("EmptySeat", "빈 자리"));
			SlotWidgets.NameText->SetColorAndOpacity(FSlateColor(Muted));
		}
		if (SlotWidgets.SubText)
		{
			const FString Dots = FString::ChrN((DotPhase % 3) + 1, TEXT('.'));
			SlotWidgets.SubText->SetText(FText::Format(LOCTEXT("WaitingDots", "상대를 기다리는 중{0}"), FText::FromString(Dots)));
		}
		if (SlotWidgets.StatusBadge)
		{
			SlotWidgets.StatusBadge->SetBrush(PillBox(CreamSoft, FLinearColor(Muted.R, Muted.G, Muted.B, 0.6f), 2.f));
		}
		if (SlotWidgets.StatusText)
		{
			SlotWidgets.StatusText->SetText(LOCTEXT("WaitJoin", "입장 대기"));
			SlotWidgets.StatusText->SetColorAndOpacity(FSlateColor(Muted));
		}
		return;
	}

	const bool bReady = PS->bIsReady;
	if (SlotWidgets.Card)
	{
		SlotWidgets.Card->SetBrush(RoundedBox(Paper, 26.f, (bIsHostSlot || bReady) ? AccentColor : Navy, 4.f));
	}
	if (SlotWidgets.MeBadge)
	{
		SlotWidgets.MeBadge->SetVisibility(bIsMe ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	}
	if (SlotWidgets.NameText)
	{
		const FString DisplayName = PS->GetPlayerName().IsEmpty() ? NSLOCTEXT("VTSession", "Player", "플레이어").ToString() : PS->GetPlayerName();
		SlotWidgets.NameText->SetText(FText::FromString(DisplayName));
		SlotWidgets.NameText->SetColorAndOpacity(FSlateColor(Navy));
	}
	if (SlotWidgets.SubText)
	{
		SlotWidgets.SubText->SetText(bIsHostSlot ? LOCTEXT("HostDesc", "방을 만든 플레이어")
			: (PS->IsABot() ? LOCTEXT("BotDesc", "컴퓨터 상대") : LOCTEXT("GuestDesc", "도전자")));
	}
	if (SlotWidgets.StatusBadge && SlotWidgets.StatusText)
	{
		if (bIsHostSlot)
		{
			SlotWidgets.StatusBadge->SetBrush(PillBox(Honey, Navy, 2.5f));
			SlotWidgets.StatusText->SetText(LOCTEXT("HostBadge", "방장"));
			SlotWidgets.StatusText->SetColorAndOpacity(FSlateColor(Navy));
		}
		else if (bReady)
		{
			SlotWidgets.StatusBadge->SetBrush(PillBox(Mint, Navy, 2.5f));
			SlotWidgets.StatusText->SetText(LOCTEXT("ReadyBadge", "준비 완료"));
			SlotWidgets.StatusText->SetColorAndOpacity(FSlateColor(Navy));
		}
		else
		{
			SlotWidgets.StatusBadge->SetBrush(PillBox(Cream, Navy, 2.5f));
			SlotWidgets.StatusText->SetText(LOCTEXT("NotReadyBadge", "준비 중"));
			SlotWidgets.StatusText->SetColorAndOpacity(FSlateColor(Navy));
		}
	}
}

void UVTRoomWidget::RefreshRoom()
{
	++DotPhase;

	const UWorld* World = GetWorld();
	const AVTGameState* GS = World ? World->GetGameState<AVTGameState>() : nullptr;
	const AVTPlayerController* PC = Cast<AVTPlayerController>(GetOwningPlayer());
	const AVTPlayerState* MyPS = PC ? PC->GetPlayerState<AVTPlayerState>() : nullptr;
	const UVTSessionSubsystem* Sessions = GetGameInstance() ? GetGameInstance()->GetSubsystem<UVTSessionSubsystem>() : nullptr;

	const bool bSteam = Sessions && Sessions->IsUsingSteam();
	if (NetworkBadge)
	{
		NetworkBadge->SetBrush(PillBox(bSteam ? MintSoft : Cream, Navy, 2.5f));
	}
	if (NetworkBadgeText)
	{
		NetworkBadgeText->SetText(bSteam ? LOCTEXT("Steam", "Steam") : LOCTEXT("LAN", "LAN"));
	}

	const int32 MaxPlayers = GS ? FMath::Clamp(GS->MaxMatchPlayers, 1, 3) : 2;
	const bool bSolo = MaxPlayers == 1;
	const bool bTrio = MaxPlayers >= 3;
	const bool bQuick = GS && GS->bQuickMatch;

	if (ModalCardSize)
	{
		ModalCardSize->SetWidthOverride(bSolo ? 860.f : 1000.f);
	}
	if (RoomTitleText)
	{
		const FString Title = (GS && !GS->RoomName.IsEmpty()) ? GS->RoomName : NSLOCTEXT("VTSession", "DefaultRoom", "자판기 타워 대결").ToString();
		RoomTitleText->SetText(FText::FromString(Title));
	}
	if (ModeBadgeText)
	{
		const FText Levels[] = { LOCTEXT("Easy", "쉬움"), LOCTEXT("Medium", "보통"), LOCTEXT("Hard", "어려움") };
		const FText ModeLabel = GS && GS->BotCount > 0
			? FText::Format(LOCTEXT("BotMode", "AI 대전 · {0}"), Levels[FMath::Clamp(static_cast<int32>(GS->BotLevel), 0, 2)])
			: bSolo
			? LOCTEXT("Solo", "혼자 연습")
			: (bTrio ? LOCTEXT("Trio", "1 : 1 : 1 난투") : LOCTEXT("Duo", "1 : 1 대전"));
		ModeBadgeText->SetText(ModeLabel);
	}
	if (SpeedBadgeText)
	{
		// "한 판"이라는 말이 3판 2선승과 헷갈리지 않게
		SpeedBadgeText->GetParent()->SetVisibility(GS && GS->IsSeries() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
		SpeedBadgeText->SetText(bQuick ? LOCTEXT("Quick", "빠른 한 판") : LOCTEXT("Normal", "기본 한 판"));
	}
	if (MapBadge && MapBadgeText)
	{
		const int32 Arena = UVTSessionSubsystem::FindArenaIndex(World);
		MapBadge->SetVisibility(Arena == INDEX_NONE ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
		if (Arena != INDEX_NONE) MapBadgeText->SetText(UVTSessionSubsystem::GetArenaName(Arena));
	}
	if (SecondSlotContainer)
	{
		SecondSlotContainer->SetVisibility(MaxPlayers >= 2 ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	}
	if (VsBadge12Container)
	{
		VsBadge12Container->SetVisibility(MaxPlayers >= 2 ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	}
	if (ThirdSlotContainer)
	{
		ThirdSlotContainer->SetVisibility(MaxPlayers >= 3 ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	}
	if (VsBadge23Container)
	{
		VsBadge23Container->SetVisibility(MaxPlayers >= 3 ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	}

	// 플레이어 정렬: 방장 P1, 나머지 도전자는 PlayerId 오름차순으로 P2/P3
	const AVTPlayerState* HostPS = nullptr;
	TArray<const AVTPlayerState*> Challengers;
	if (GS)
	{
		for (APlayerState* BasePS : GS->PlayerArray)
		{
			const AVTPlayerState* VTPS = Cast<AVTPlayerState>(BasePS);
			if (!VTPS || VTPS->IsOnlyASpectator())
			{
				continue;
			}
			if (VTPS->bIsHost && !HostPS)
			{
				HostPS = VTPS;
			}
			else
			{
				Challengers.Add(VTPS);
			}
		}
		Challengers.Sort([](const AVTPlayerState& A, const AVTPlayerState& B)
		{
			return A.GetPlayerId() < B.GetPlayerId();
		});
		if (!HostPS && Challengers.Num() > 0)
		{
			HostPS = Challengers[0];
			Challengers.RemoveAt(0);
		}
	}

	const int32 TotalPlayers = (HostPS ? 1 : 0) + Challengers.Num();
	const AVTPlayerState* Guest1PS = Challengers.IsValidIndex(0) ? Challengers[0] : nullptr;
	const AVTPlayerState* Guest2PS = Challengers.IsValidIndex(1) ? Challengers[1] : nullptr;

	if (CountBadgeText)
	{
		CountBadgeText->SetText(FText::Format(LOCTEXT("PlayerCount", "{0} / {1}명"), TotalPlayers, MaxPlayers));
	}
	if (LastPlayerCount >= 0 && TotalPlayers > LastPlayerCount)
	{
		VTAudio::Play2D(this, TEXT("SFX_VT_MatchFound"), 0.72f);
	}
	LastPlayerCount = TotalPlayers;

	UpdatePlayerSlot(Slot1, HostPS, HostPS && HostPS == MyPS, true, Coral);
	UpdatePlayerSlot(Slot2, Guest1PS, Guest1PS && Guest1PS == MyPS, false, Sky);
	UpdatePlayerSlot(Slot3, Guest2PS, Guest2PS && Guest2PS == MyPS, false, Mint);

	const bool bAmHost = MyPS ? MyPS->bIsHost : (PC && PC->GetNetMode() != NM_Client);
	for (int32 i = 0; i < AVTGameState::NumRoomTimes; ++i)
	{
		if (!GS || !TimeTexts[i])
		{
			break;
		}
		const float Time = GS->GetRoomTime(i);
		const int32 Seconds = FMath::RoundToInt(Time);
		TimeTexts[i]->SetText(Seconds < 60
			? FText::Format(LOCTEXT("Seconds", "{0}초"), FText::AsNumber(Seconds))
			: Seconds % 60 == 0 ? FText::Format(LOCTEXT("Minutes", "{0}분"), FText::AsNumber(Seconds / 60))
			: FText::Format(LOCTEXT("MinutesSeconds", "{0}분 {1}초"), FText::AsNumber(Seconds / 60), FText::AsNumber(Seconds % 60)));

		TimeButtonWraps[i * 2]->SetVisibility(bAmHost ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
		TimeButtonWraps[i * 2 + 1]->SetVisibility(bAmHost ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
		TimeDownButtons[i]->SetIsEnabled(AVTGameState::StepRoomTime(i, Time, -1) < Time);
		TimeUpButtons[i]->SetIsEnabled(AVTGameState::StepRoomTime(i, Time, 1) > Time);
	}

	if (GS && RoundsColumn && TimeTexts[3])
	{
		RoundsColumn->SetVisibility(bSolo ? ESlateVisibility::Collapsed : ESlateVisibility::Visible);
		TimeTexts[3]->SetText(!GS->IsSeries() ? LOCTEXT("OneRound", "한 판")
			: bTrio ? LOCTEXT("FirstToTwo", "먼저 2승") : LOCTEXT("BestOfThree", "3판 2선승"));
		TimeButtonWraps[6]->SetVisibility(bAmHost ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
		TimeButtonWraps[7]->SetVisibility(bAmHost ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
		TimeDownButtons[3]->SetIsEnabled(GS->IsSeries());
		TimeUpButtons[3]->SetIsEnabled(!GS->IsSeries());
	}

	const bool bEnoughPlayers = TotalPlayers >= MaxPlayers;
	if (InviteWrap)
	{
		InviteWrap->SetVisibility(!bEnoughPlayers && Sessions && Sessions->CanInviteFriends() ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	}
	bool bGuestsReady = true;
	for (const AVTPlayerState* Challenger : Challengers)
	{
		if (!Challenger || !Challenger->bIsReady)
		{
			bGuestsReady = false;
			break;
		}
	}
	const bool bCanStart = bEnoughPlayers && bGuestsReady;

	if (PrimaryButton)
	{
		if (bAmHost)
		{
			PrimaryButton->SetIsEnabled(bCanStart);
			ApplyButtonColors(PrimaryButton, bCanStart ? Coral : Paper, bCanStart ? FLinearColor::White : Muted, 24.f, 4.f);
			if (UTextBlock* Label = Cast<UTextBlock>(PrimaryButton->GetContent()))
			{
				Label->SetText(LOCTEXT("StartMatch", "게임 시작"));
			}
		}
		else
		{
			const bool bMyReady = MyPS && MyPS->bIsReady;
			PrimaryButton->SetIsEnabled(true);
			ApplyButtonColors(PrimaryButton, bMyReady ? Honey : Mint, Navy, 24.f, 4.f);
			if (UTextBlock* Label = Cast<UTextBlock>(PrimaryButton->GetContent()))
			{
				Label->SetText(bMyReady ? LOCTEXT("CancelReady", "준비 취소") : LOCTEXT("Ready", "준비 완료"));
			}
		}
	}

	if (HintText)
	{
		if (bAmHost)
		{
			if (!bEnoughPlayers)
			{
				HintText->SetText(bTrio
					? LOCTEXT("HintNeedPlayersTrio", "플레이어가 모두 입장하면 시작할 수 있어요")
					: LOCTEXT("HintNeedPlayer", "상대가 입장하면 게임을 시작할 수 있어요"));
			}
			else if (!bGuestsReady)
			{
				HintText->SetText(bTrio
					? LOCTEXT("HintNeedReadyTrio", "모든 도전자가 준비 버튼을 누르면 시작할 수 있어요")
					: LOCTEXT("HintNeedReady", "상대가 준비 버튼을 누르면 시작할 수 있어요"));
			}
			else
			{
				HintText->SetText(LOCTEXT("HintReadyToStart", "모두 준비 완료! 게임 시작을 눌러 주세요"));
			}
		}
		else
		{
			HintText->SetText((MyPS && MyPS->bIsReady)
				? LOCTEXT("HintWaitHost", "방장이 게임을 시작하길 기다리고 있어요")
				: LOCTEXT("HintPressReady", "준비가 되면 오른쪽 버튼을 눌러 주세요"));
		}
	}
}

void UVTRoomWidget::HandleButtonHovered()
{
	VTAudio::Play2D(this, TEXT("SFX_VT_UI_Hover"), 0.45f, FMath::FRandRange(0.96f, 1.04f));
}

void UVTRoomWidget::HandlePrimaryAction()
{
	VTAudio::Play2D(this, TEXT("SFX_VT_UI_Click"), 0.78f);
	AVTPlayerController* PC = Cast<AVTPlayerController>(GetOwningPlayer());
	if (!PC)
	{
		return;
	}
	const AVTPlayerState* MyPS = PC->GetPlayerState<AVTPlayerState>();
	const bool bAmHost = MyPS ? MyPS->bIsHost : (PC->GetNetMode() != NM_Client);

	if (bAmHost)
	{
		PC->ServerRequestStartMatch();
	}
	else
	{
		PC->ServerSetReady(!(MyPS && MyPS->bIsReady));
	}
}

void UVTRoomWidget::StepTime(int32 Which, bool bUp)
{
	VTAudio::Play2D(this, TEXT("SFX_VT_UI_Click"), 0.7f, bUp ? 1.08f : 0.94f);
	if (AVTPlayerController* PC = Cast<AVTPlayerController>(GetOwningPlayer()))
	{
		PC->ServerStepRoomTime(static_cast<uint8>(Which), bUp);
	}
	RefreshRoom();   // 방장은 서버라서 바로 바뀐다
}

void UVTRoomWidget::HandleSettingsClicked()
{
	VTAudio::Play2D(this, TEXT("SFX_VT_PauseOpen"), 0.72f);
	if (!SettingsMenu)
	{
		SettingsMenu = CreateWidget<UVTPauseMenuWidget>(GetOwningPlayer(), UVTPauseMenuWidget::StaticClass());
		if (!SettingsMenu)
		{
			return;
		}
		SettingsMenu->OnClosed.AddUObject(this, &ThisClass::HandleSettingsClosed);
	}
	SettingsMenu->SetSettingsOnly(true);
	SettingsMenu->AddToViewport(80);
	SettingsMenu->SetKeyboardFocus();
}

void UVTRoomWidget::CloseSettingsMenu()
{
	if (SettingsMenu)
	{
		SettingsMenu->RemoveFromParent();
	}
	if (InviteWindow)
	{
		InviteWindow->RemoveFromParent();
	}
}

void UVTRoomWidget::HandleInviteClicked()
{
	VTAudio::Play2D(this, TEXT("SFX_VT_PauseOpen"), 0.72f);
	if (!InviteWindow)
	{
		InviteWindow = CreateWidget<UVTInviteWidget>(GetOwningPlayer(), UVTInviteWidget::StaticClass());
		if (!InviteWindow)
		{
			return;
		}
		InviteWindow->OnClosed.AddUObject(this, &ThisClass::HandleSettingsClosed);
	}
	InviteWindow->AddToViewport(80);
	InviteWindow->PrepareForOpen();
}

void UVTRoomWidget::HandleSettingsClosed()
{
	SetKeyboardFocus();
}

void UVTRoomWidget::HandleLeaveClicked()
{
	VTAudio::Play2D(this, TEXT("SFX_VT_UI_Click"), 0.75f);
	if (LeaveButton)
	{
		LeaveButton->SetIsEnabled(false);
	}
	if (UGameInstance* GI = GetGameInstance())
	{
		if (UVTSessionSubsystem* Sessions = GI->GetSubsystem<UVTSessionSubsystem>())
		{
			Sessions->LeaveMatch();
		}
	}
}

#undef LOCTEXT_NAMESPACE

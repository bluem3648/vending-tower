#include "VTInviteWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/ScrollBox.h"
#include "Components/ScrollBoxSlot.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Engine/GameInstance.h"
#include "VTAudio.h"
#include "VTWidgetUtils.h"

#define LOCTEXT_NAMESPACE "VTInvite"

using namespace VTCartoon;

void UVTFriendRowProxy::HandleClicked()
{
	if (UVTInviteWidget* Widget = Owner.Get())
	{
		Widget->InviteRow(RowIndex);
	}
}

bool UVTInviteWidget::Initialize()
{
	if (!Super::Initialize())
	{
		return false;
	}
	SetIsFocusable(true);
	if (!WidgetTree || WidgetTree->RootWidget)
	{
		return true;
	}

	FModalShell Shell = BuildModalShell(WidgetTree, TEXT("InviteModal"), 620.f, LOCTEXT("Sub", "INVITE"),
		LOCTEXT("Title", "친구 초대"), Mint, 0.f, true, 0.6f);
	WidgetTree->RootWidget = Shell.Root;
	CloseButton = Shell.CloseButton;

	AddRow(Shell.Body, MakeCartoonText(WidgetTree, TEXT("InviteHint"), LOCTEXT("Hint", "지금 Steam에 접속 중인 친구예요"), 16, Muted, Navy, 0, TEXT("Regular"), 0.f), 0.f, HAlign_Left);

	UBorder* Frame = MakeCard(WidgetTree, TEXT("InviteFrame"), Paper, 24.f, 3.5f, FMargin(14.f, 12.f));
	USizeBox* Height = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("InviteHeight"));
	Height->SetHeightOverride(320.f);
	Frame->SetContent(Height);
	UOverlay* Stack = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("InviteStack"));
	Height->SetContent(Stack);
	List = WidgetTree->ConstructWidget<UScrollBox>(UScrollBox::StaticClass(), TEXT("InviteList"));
	List->SetConsumeMouseWheel(EConsumeMouseWheel::Always);
	UOverlaySlot* ListSlot = Stack->AddChildToOverlay(List);
	ListSlot->SetHorizontalAlignment(HAlign_Fill);
	ListSlot->SetVerticalAlignment(VAlign_Fill);
	Message = MakeCartoonText(WidgetTree, TEXT("InviteMessage"), FText::GetEmpty(), 18, Navy, Navy, 0, TEXT("Bold"), 0.f);
	Message->SetJustification(ETextJustify::Center);
	UOverlaySlot* MessageSlot = Stack->AddChildToOverlay(Message);
	MessageSlot->SetHorizontalAlignment(HAlign_Center);
	MessageSlot->SetVerticalAlignment(VAlign_Center);
	AddRow(Shell.Body, Frame, 12.f);

	UHorizontalBox* Footer = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("InviteFooter"));
	UButton* Tmp = nullptr;
	Footer->AddChildToHorizontalBox(MakePillButton(WidgetTree, TEXT("InviteRefreshButton"), LOCTEXT("Refresh", "새로고침"), Sky, FLinearColor::White, 19, 54.f, 0.f, Tmp, TEXT("Bold"), 16.f, 24.f, 5.f))
		->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	RefreshButton = Tmp;
	UHorizontalBoxSlot* DoneSlot = Footer->AddChildToHorizontalBox(MakePillButton(WidgetTree, TEXT("InviteDoneButton"), LOCTEXT("Close", "닫기"), Paper, Navy, 19, 54.f, 0.f, Tmp, TEXT("Bold"), 16.f, 24.f, 5.f));
	DoneSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	DoneSlot->SetPadding(FMargin(14.f, 0.f, 0.f, 0.f));
	DoneButton = Tmp;
	AddRow(Shell.Body, Footer, 16.f);
	return true;
}

void UVTInviteWidget::NativeConstruct()
{
	Super::NativeConstruct();
	if (CloseButton)   CloseButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleCloseClicked);
	if (DoneButton)    DoneButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleCloseClicked);
	if (RefreshButton) RefreshButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleRefreshClicked);
	if (UVTSessionSubsystem* Sessions = GetSessions(); Sessions && !FriendsHandle.IsValid())
	{
		FriendsHandle = Sessions->OnFriendsRead.AddUObject(this, &ThisClass::ShowFriends);
	}
}

void UVTInviteWidget::NativeDestruct()
{
	if (UVTSessionSubsystem* Sessions = GetSessions())
	{
		Sessions->OnFriendsRead.Remove(FriendsHandle);
	}
	FriendsHandle.Reset();
	Super::NativeDestruct();
}

UVTSessionSubsystem* UVTInviteWidget::GetSessions() const
{
	const UGameInstance* GI = GetGameInstance();
	return GI ? GI->GetSubsystem<UVTSessionSubsystem>() : nullptr;
}

void UVTInviteWidget::ShowMessage(const FText& Text)
{
	if (Message)
	{
		Message->SetText(Text);
		Message->SetVisibility(Text.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
	}
}

void UVTInviteWidget::PrepareForOpen()
{
	ShowFriends(TArray<FVTFriendInfo>());
	ShowMessage(LOCTEXT("Reading", "친구 목록을 불러오는 중..."));
	if (UVTSessionSubsystem* Sessions = GetSessions())
	{
		Sessions->ReadFriends();
	}
	SetKeyboardFocus();
}

void UVTInviteWidget::ShowFriends(const TArray<FVTFriendInfo>& Friends)
{
	if (!List)
	{
		return;
	}
	List->ClearChildren();
	InviteButtons.Reset();
	Proxies.Reset();
	++Generation;
	ShowMessage(Friends.IsEmpty() ? LOCTEXT("NoFriends", "접속 중인 친구가 없어요") : FText::GetEmpty());

	for (int32 Index = 0; Index < Friends.Num(); ++Index)
	{
		const FString P = FString::Printf(TEXT("Friend%d_%d"), Generation, Index);
		UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), *P);

		UVerticalBox* Info = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), *(P + TEXT("_Info")));
		UTextBlock* Name = MakeCartoonText(WidgetTree, *(P + TEXT("_Name")), FText::FromString(Friends[Index].Name), 19, Navy, Navy, 0, TEXT("Bold"), 0.f);
		UTextBlock* State = MakeCartoonText(WidgetTree, *(P + TEXT("_State")), Friends[Index].bPlayingThisGame
			? LOCTEXT("InGame", "이 게임을 하는 중") : LOCTEXT("Online", "접속 중"), 14, Friends[Index].bPlayingThisGame ? CoralDark : Muted, Navy, 0, TEXT("Regular"), 0.f);
		for (UTextBlock* Line : { Name, State })
		{
			Line->SetJustification(ETextJustify::Left);
			Line->SetTextOverflowPolicy(ETextOverflowPolicy::Ellipsis);   // 긴 이름은 버튼에 닿기 전에 줄인다
			Line->SetClipping(EWidgetClipping::ClipToBounds);
		}
		AddRow(Info, Name, 0.f);
		AddRow(Info, State, 2.f);
		UHorizontalBoxSlot* InfoSlot = Row->AddChildToHorizontalBox(Info);
		InfoSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		InfoSlot->SetVerticalAlignment(VAlign_Center);

		UButton* Button = nullptr;
		USizeBox* Wrap = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), *(P + TEXT("_Wrap")));
		Wrap->SetWidthOverride(120.f);
		Wrap->SetContent(MakePillButton(WidgetTree, *(P + TEXT("_Invite")), LOCTEXT("Invite", "초대"), Mint, Navy, 17, 42.f, 0.f, Button, TEXT("Bold"), 10.f, 18.f, 4.f));
		UHorizontalBoxSlot* ButtonSlot = Row->AddChildToHorizontalBox(Wrap);
		ButtonSlot->SetVerticalAlignment(VAlign_Center);
		ButtonSlot->SetPadding(FMargin(12.f, 0.f, 6.f, 0.f));

		UVTFriendRowProxy* Proxy = NewObject<UVTFriendRowProxy>(this);
		Proxy->RowIndex = Index;
		Proxy->Owner = this;
		Button->OnClicked.AddDynamic(Proxy, &UVTFriendRowProxy::HandleClicked);
		Proxies.Add(Proxy);
		InviteButtons.Add(Button);

		if (UScrollBoxSlot* RowSlot = Cast<UScrollBoxSlot>(List->AddChild(Row)))
		{
			RowSlot->SetPadding(FMargin(4.f, Index ? 12.f : 2.f, 0.f, 2.f));
			RowSlot->SetHorizontalAlignment(HAlign_Fill);
		}
	}
}

void UVTInviteWidget::InviteRow(int32 RowIndex)
{
	UVTSessionSubsystem* Sessions = GetSessions();
	const bool bSent = Sessions && Sessions->InviteFriend(RowIndex);
	VTAudio::Play2D(this, bSent ? TEXT("SFX_VT_UI_Click") : TEXT("SFX_VT_AnchorInvalid"), 0.75f);
	if (InviteButtons.IsValidIndex(RowIndex))
	{
		UButton* Button = InviteButtons[RowIndex];
		if (UTextBlock* Label = Cast<UTextBlock>(Button->GetContent()))
		{
			Label->SetText(bSent ? LOCTEXT("Sent", "보냈어요") : LOCTEXT("Failed", "실패"));
		}
		ApplyButtonColors(Button, bSent ? Cream : Coral, bSent ? Navy : FLinearColor::White, 18.f, 3.5f);
	}
}

void UVTInviteWidget::CloseWindow()
{
	VTAudio::Play2D(this, TEXT("SFX_VT_PauseClose"), 0.70f);
	RemoveFromParent();
	OnClosed.Broadcast();
}

FReply UVTInviteWidget::NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	const FKey Key = InKeyEvent.GetKey();
	if (Key == EKeys::Escape || Key == EKeys::Gamepad_FaceButton_Right)
	{
		CloseWindow();
		return FReply::Handled();
	}
	return Super::NativeOnKeyDown(InGeometry, InKeyEvent);
}

void UVTInviteWidget::HandleCloseClicked()
{
	CloseWindow();
}

void UVTInviteWidget::HandleRefreshClicked()
{
	VTAudio::Play2D(this, TEXT("SFX_VT_UI_Click"), 0.75f);
	PrepareForOpen();
}

#undef LOCTEXT_NAMESPACE

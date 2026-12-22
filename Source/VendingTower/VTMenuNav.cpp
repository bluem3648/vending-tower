#include "VTMenuNav.h"

#include "Framework/Application/IInputProcessor.h"
#include "Framework/Application/SlateApplication.h"
#include "VTPauseMenuWidget.h"
#include "Widgets/SWidget.h"

namespace
{
	const FName ButtonType(TEXT("SButton"));


	bool IsMoveKey(const FKey& Key)
	{
		return Key == EKeys::Gamepad_DPad_Up || Key == EKeys::Gamepad_DPad_Down || Key == EKeys::Gamepad_DPad_Left || Key == EKeys::Gamepad_DPad_Right
			|| Key == EKeys::Gamepad_LeftStick_Up || Key == EKeys::Gamepad_LeftStick_Down || Key == EKeys::Gamepad_LeftStick_Left || Key == EKeys::Gamepad_LeftStick_Right;
	}
}

class FVTMenuNavInput : public IInputProcessor
{
public:
	explicit FVTMenuNavInput(UVTMenuNavSubsystem* InOwner) : Owner(InOwner) {}

	virtual void Tick(const float DeltaTime, FSlateApplication& SlateApp, TSharedRef<ICursor> Cursor) override {}

	virtual bool HandleKeyDownEvent(FSlateApplication& SlateApp, const FKeyEvent& Event) override
	{
		if (!Owner.IsValid()) return false;
		const FKey Key = Event.GetKey();
		Owner->bPad = Key.IsGamepadKey();
		if (!IsMoveKey(Key) && Key != EKeys::Gamepad_FaceButton_Bottom) return false;

		// 메뉴는 위젯 자신에게 초점을 준다 (FInputModeUIOnly). 게임 화면에 초점이 있으면 건드리지 않는다
		const TSharedPtr<SWidget> Focused = SlateApp.GetUserFocusedWidget(Event.GetUserIndex());
		if (!Focused.IsValid() || Focused->GetType() != TEXT("SObjectWidget")) return false;
		const TSharedPtr<SWidget> First = UVTMenuNavSubsystem::FindFirstButton(Focused.ToSharedRef());
		if (!First.IsValid()) return false;
		SlateApp.SetUserFocus(Event.GetUserIndex(), First, EFocusCause::Navigation);
		return true;
	}

	virtual bool HandleMouseMoveEvent(FSlateApplication& SlateApp, const FPointerEvent& Event) override
	{
		if (Owner.IsValid() && Event.GetCursorDelta().SizeSquared() > 4.0) Owner->bPad = false;
		return false;
	}

	virtual const TCHAR* GetDebugName() const override { return TEXT("VTMenuNav"); }

private:
	TWeakObjectPtr<UVTMenuNavSubsystem> Owner;
};

void UVTMenuNavSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	if (!IsRunningCommandlet()) VTUserSettings::ApplyLanguage();
	if (IsRunningCommandlet() || !FSlateApplication::IsInitialized()) return;
	Input = MakeShared<FVTMenuNavInput>(this);
	FSlateApplication::Get().RegisterInputPreProcessor(Input);
	Ticker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &ThisClass::HandleTick));
}

void UVTMenuNavSubsystem::Deinitialize()
{
	Highlight(nullptr);
	FTSTicker::RemoveTicker(Ticker);
	if (Input.IsValid() && FSlateApplication::IsInitialized())
	{
		FSlateApplication::Get().UnregisterInputPreProcessor(Input);
	}
	Input.Reset();
	Super::Deinitialize();
}

TSharedPtr<SWidget> UVTMenuNavSubsystem::FindFirstButton(const TSharedRef<SWidget>& Root)
{
	if (!Root->GetVisibility().IsVisible() || !Root->GetVisibility().AreChildrenHitTestVisible() || !Root->IsEnabled()) return nullptr;
	if (Root->GetType() == ButtonType && Root->SupportsKeyboardFocus()) return Root;
	FChildren* Children = Root->GetChildren();
	for (int32 Index = 0; Children && Index < Children->Num(); ++Index)
	{
		if (const TSharedPtr<SWidget> Found = FindFirstButton(Children->GetChildAt(Index))) return Found;
	}
	return nullptr;
}

void UVTMenuNavSubsystem::Highlight(const TSharedPtr<SWidget>& Button)
{
	if (Highlighted.Pin() == Button) return;
	if (const TSharedPtr<SWidget> Old = Highlighted.Pin())
	{
		Old->SetRenderTransform(TOptional<FSlateRenderTransform>());
	}
	Highlighted = Button;
	if (Button.IsValid())
	{
		Button->SetRenderTransformPivot(FVector2D(0.5, 0.5));
		Button->SetRenderTransform(FSlateRenderTransform(FScale2D(1.07f)));
	}
}

bool UVTMenuNavSubsystem::HandleTick(float DeltaTime)
{
	const TSharedPtr<SWidget> Focused = bPad ? FSlateApplication::Get().GetUserFocusedWidget(0) : nullptr;
	Highlight(Focused.IsValid() && (Focused->GetType() == ButtonType || Focused->GetType() == TEXT("SSlider")) && Focused->IsEnabled() ? Focused : nullptr);
	return true;
}

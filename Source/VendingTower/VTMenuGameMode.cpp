#include "VTMenuGameMode.h"

#include "Blueprint/UserWidget.h"
#include "VTAudio.h"
#include "VTMainMenuWidget.h"

AVTMenuGameMode::AVTMenuGameMode()
{
	PlayerControllerClass = AVTMenuPlayerController::StaticClass();
	DefaultPawnClass = nullptr;
}

void AVTMenuPlayerController::BeginPlay()
{
	Super::BeginPlay();

	if (!IsLocalController())
	{
		return;
	}

	if (MenuWidgetClass.IsNull())
	{
		MenuWidgetClass = TSoftClassPtr<UVTMainMenuWidget>(FSoftObjectPath(TEXT("/Game/VendingTower/UI/WBP_VT_MainMenu.WBP_VT_MainMenu_C")));
	}

	TSubclassOf<UVTMainMenuWidget> Class = MenuWidgetClass.LoadSynchronous();
	if (!Class)
	{
		Class = UVTMainMenuWidget::StaticClass();
	}

	if (UVTMainMenuWidget* Menu = CreateWidget<UVTMainMenuWidget>(this, Class))
	{
		Menu->AddToViewport();
		FInputModeUIOnly Mode;
		Mode.SetWidgetToFocus(Menu->TakeWidget());
		SetInputMode(Mode);
		SetShowMouseCursor(true);
	}
	VTAudio::PlayBGM(this, TEXT("BGM_VT_Menu"), 0.28f);
}

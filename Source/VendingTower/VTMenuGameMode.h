#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/PlayerController.h"
#include "VTMenuGameMode.generated.h"

class UVTMainMenuWidget;

/** 메인 메뉴 전용 컨트롤러. 메뉴 위젯을 띄우고 마우스를 보여준다 */
UCLASS()
class VENDINGTOWER_API AVTMenuPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	/** 비어 있으면 /Game/VendingTower/UI/WBP_VT_MainMenu, 그것도 없으면 C++ 기본 레이아웃 */
	UPROPERTY(EditDefaultsOnly, Category = "VT|UI")
	TSoftClassPtr<UVTMainMenuWidget> MenuWidgetClass;

protected:
	virtual void BeginPlay() override;
};

/** L_MainMenu 의 GameMode Override. 매치 로직이 돌지 않는다 */
UCLASS()
class VENDINGTOWER_API AVTMenuGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	AVTMenuGameMode();
};

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "VTTypes.h"
#include "VTPlayerController.generated.h"

class UVTHUDWidget;
class UVTResultWidget;

/**
 * 매치 중 플레이어 컨트롤러.
 * A: UI 생성·갱신 / B: 단계별 입력 매핑 교체 (OnPhaseChanged 를 BP 에서 구현)
 * 블루프린트 자식: BP_VT_PlayerController
 */
UCLASS()
class VENDINGTOWER_API AVTPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "VT|UI")
	TSubclassOf<UVTHUDWidget> HUDWidgetClass;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "VT|UI")
	TSubclassOf<UVTResultWidget> ResultWidgetClass;

	UPROPERTY(BlueprintReadOnly, Category = "VT|UI")
	TObjectPtr<UVTHUDWidget> HUDWidget;

	UPROPERTY(BlueprintReadOnly, Category = "VT|UI")
	TObjectPtr<UVTResultWidget> ResultWidget;

	/**
	 * 단계가 바뀌면 이 기기에서 한 번 (로컬 컨트롤러만). 팀원 B가 BP 에서 입력·카메라를 바꾼다.
	 * UI 처리는 C++ 에서 이미 끝난 뒤에 불리므로 Parent 호출이 필요 없다.
	 */
	UFUNCTION(BlueprintImplementableEvent, Category = "VT")
	void OnPhaseChanged(EVTMatchPhase NewPhase);

	/**
	 * 착지 판정 글자("딱!" 등)를 이 플레이어 화면 중앙에 0.8초 띄운다.
	 * 서버에서 불러도 되고(해당 클라이언트로 전달됨), 로컬에서 불러도 된다.
	 */
	UFUNCTION(BlueprintCallable, Category = "VT|UI")
	void ShowLandingGrade(EVTLandingGrade Grade);

	/** 결과가 끝나면 서버가 부른다. 세션을 지우고 메인 메뉴로 */
	UFUNCTION(Client, Reliable)
	void ClientLeaveMatch();

	/** GameState 가 부른다 */
	void HandlePhaseChanged(EVTMatchPhase NewPhase);

protected:
	virtual void BeginPlay() override;

	UFUNCTION(Client, Reliable)
	void ClientShowLandingGrade(EVTLandingGrade Grade);

	void ShowLandingGradeLocal(EVTLandingGrade Grade);
	void EnsureWidgets();
};

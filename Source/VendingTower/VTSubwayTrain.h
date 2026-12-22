#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "VTSubwayTrain.generated.h"

class AVTVendingCharacter;
class UAudioComponent;
class UPointLightComponent;
class UStaticMesh;
class UStaticMeshComponent;

/**
 * 지하철역 맵의 선로를 지나가는 열차. 맵에 놓은 자리가 역 한가운데이고, 액터의 앞(X) 방향이 선로 방향이다.
 * 서버는 언제 어느 쪽으로 지나갈지만 정해서 복제하고, 위치는 모든 기기가 서버 시각으로 똑같이 계산한다.
 * 싸움 단계에서 선로에 있는 캐릭터는 치이면 바로 죽어 가까운 승강장으로 날아가고, 선로에 쌓은 탑은 맨 위 물건이 피해를 입는다.
 */
UCLASS()
class VENDINGTOWER_API AVTSubwayTrain : public AActor
{
	GENERATED_BODY()

public:
	AVTSubwayTrain();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	/** 서버 전용. Delay 초 뒤에 열차가 터널에서 출발한다 */
	void SchedulePass(float Delay);

	/** 열차가 지나가는 자리인지 (AI가 탑 자리로 고르지 않게) */
	static bool IsOnTrack(const UWorld* World, const FVector& Point);

	/** 안내음이 나온 뒤 열차가 이 자리를 아직 다 지나가지 않았는지. Side: 선로 옆 여유. OutAway: 가까운 승강장 쪽 (AI가 피하게) */
	static bool IsTrainComing(const UWorld* World, const FVector& Point, double Side, FVector& OutAway);

	/** 지금 지나가는 중인지, 그렇다면 열차 한가운데의 선로 방향 위치 */
	bool GetTrainOffset(double& OutX) const;

	/** 맨 앞칸(운전석이 +X 쪽)과 가운데 칸 */
	UPROPERTY(EditAnywhere, Category = "VT")
	TObjectPtr<UStaticMesh> CabMesh;

	UPROPERTY(EditAnywhere, Category = "VT")
	TObjectPtr<UStaticMesh> CarMesh;

	UPROPERTY(EditAnywhere, Category = "VT")
	float Speed = 2600.f;

	/** 한가운데에서 이만큼 떨어진 곳에서 나타나고 사라진다. 터널 안이어야 한다 */
	UPROPERTY(EditAnywhere, Category = "VT")
	float TravelHalf = 7500.f;

	/** 다음 열차까지의 시간(초) */
	UPROPERTY(EditAnywhere, Category = "VT")
	FVector2D Interval = FVector2D(32.0, 45.0);

	/** 안내음이 나오고 열차가 출발할 때까지(초) */
	UPROPERTY(EditAnywhere, Category = "VT")
	float WarningTime = 3.5f;

	UPROPERTY(EditAnywhere, Category = "VT")
	float TowerDamage = 40.f;

private:
	double ServerNow() const;
	bool IsInLane(const FVector& Point, double Side) const;
	void HitThings(double TrainX);

	UPROPERTY(VisibleAnywhere, Category = "VT")
	TObjectPtr<USceneComponent> Train;

	UPROPERTY(VisibleAnywhere, Category = "VT")
	TArray<TObjectPtr<UStaticMeshComponent>> Cars;

	UPROPERTY(VisibleAnywhere, Category = "VT")
	TObjectPtr<UPointLightComponent> HeadLight;

	UPROPERTY(VisibleAnywhere, Category = "VT")
	TArray<TObjectPtr<UPointLightComponent>> WarningLights;

	UPROPERTY(VisibleAnywhere, Category = "VT")
	TObjectPtr<UAudioComponent> RunSound;

	/** 열차가 터널에서 출발하는 서버 시각. 0 이면 예정이 없다 */
	UPROPERTY(Replicated)
	double PassStart = 0.0;

	UPROPERTY(Replicated)
	bool bReverse = false;

	double NextPass = 0.0;          // 서버: 다음 안내를 시작할 시각
	double AnnouncedPass = 0.0;     // 이 기기에서 안내음을 낸 열차
	bool bHorned = false;
	uint8 LastPhase = 255;
	TSet<TWeakObjectPtr<AActor>> HitThisPass;
};

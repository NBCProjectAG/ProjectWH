#pragma once

#include "CoreMinimal.h"
#include "Components/StaticMeshComponent.h"
#include "WHFloatingOrbComponent.generated.h"

class UPointLightComponent;

/**
 * 캐릭터 옆에 떠다니는 오브. 겉모습 전용이라 서버 제외 모든 머신에서 각자 움직인다.
 * 위치는 캐릭터에 붙여서(카메라도 캐릭터에 붙어 있으니 화면에서 출렁이지 않게) 둥둥 떠다니는 idle만 더한다.
 * 캐릭터가 확 돌아도 오브 자리는 천천히 돌아오고, 달리면 부드럽게 만든 속도만큼 살짝 뒤로 처진다.
 */
UCLASS(ClassGroup = (WH), meta = (BlueprintSpawnableComponent))
class PROJECTWH_API UWHFloatingOrbComponent : public UStaticMeshComponent
{
	GENERATED_BODY()

public:
	UWHFloatingOrbComponent();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	/** 오브 머티리얼을 바꾼다 (nullptr = BP에 넣은 기본). 오브 조명 색은 머티리얼의 Color 파라미터를 따른다 */
	void SetOrbMaterial(UMaterialInterface* NewMaterial);

	/** 무언가를 흡수했을 때 오브가 한 번 커졌다 돌아오고 조명이 번쩍인다 (겉모습 전용) */
	void PlayAbsorbPulse();

protected:
	virtual void OnRegister() override;
	virtual void BeginPlay() override;

	/** 오브가 주변을 비추는 조명 세기 (cd) / 닿는 거리 (cm). 얼굴 바로 옆이라 1만 넘어도 얼굴이 하얗게 날아간다 */
	UPROPERTY(EditAnywhere, Category = "WH|Orb|Light", meta = (ClampMin = "0.0"))
	float LightIntensity = 0.6f;

	UPROPERTY(EditAnywhere, Category = "WH|Orb|Light", meta = (ClampMin = "0.0"))
	float LightRadius = 250.f;

	/** 캐릭터 기준 위치 (X 앞, Y 오른쪽, Z 위). 캐릭터 Yaw를 천천히 따라 돈다 */
	UPROPERTY(EditAnywhere, Category = "WH|Orb")
	FVector Offset = FVector(20.f, 28.f, 42.f);

	/** 달릴 때 뒤로 처지는 정도 (초). 처지는 거리 = 부드럽게 만든 속도 × 이 값 */
	UPROPERTY(EditAnywhere, Category = "WH|Orb", meta = (ClampMin = "0.0"))
	float TrailTime = 0.03f;

	/** 처짐에 쓰는 속도를 부드럽게 만드는 빠르기. 낮을수록 출발·정지·꺾기 때 천천히 처지고 돌아온다 */
	UPROPERTY(EditAnywhere, Category = "WH|Orb", meta = (ClampMin = "0.1"))
	float TrailSmoothing = 4.f;

	/** 이보다 더 처지지 않는다 (cm) */
	UPROPERTY(EditAnywhere, Category = "WH|Orb", meta = (ClampMin = "0.0"))
	float MaxLag = 15.f;

	/** 캐릭터가 돌 때 목표 방향이 따라 도는 빠르기. 낮을수록 천천히 옆자리로 돌아온다 */
	UPROPERTY(EditAnywhere, Category = "WH|Orb", meta = (ClampMin = "0.1"))
	float YawFollowSpeed = 3.f;

	/** idle 위아래 폭 (cm) / 한 번 오르내리는 시간 (초) */
	UPROPERTY(EditAnywhere, Category = "WH|Orb|Idle")
	float BobHeight = 4.f;

	UPROPERTY(EditAnywhere, Category = "WH|Orb|Idle", meta = (ClampMin = "0.1"))
	float BobPeriod = 2.8f;

	/** idle 앞뒤·좌우로 천천히 흐르는 폭 (cm) */
	UPROPERTY(EditAnywhere, Category = "WH|Orb|Idle")
	float DriftRadius = 2.5f;

private:
	/** 캐릭터 기준 오브 위치 (idle + 처짐 포함) */
	FVector GetRelativeOffset() const;
	void UpdateLightColor();

	UPROPERTY(Transient)
	TObjectPtr<UPointLightComponent> OrbLight;

	/** BP에 넣은 기본 머티리얼 (원소 해제 때 돌아갈 것) */
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> DefaultMaterial;

	/** 흡수 반짝임: 시작 후 지난 시간 (음수 = 안 함), 반짝이기 전 크기 */
	float PulseTime = -1.f;
	FVector PulseBaseScale = FVector::OneVector;

	FVector SmoothVelocity = FVector::ZeroVector;
	float SmoothYaw = 0.f;
	float IdleTime = 0.f;
};

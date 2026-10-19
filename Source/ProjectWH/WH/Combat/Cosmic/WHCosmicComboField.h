#pragma once

#include "CoreMinimal.h"
#include "WH/Combat/WHPersistentField.h"
#include "WHCosmicComboField.generated.h"

class AWHCosmicCollapse;
class UNiagaraSystem;

/**
 * AWHCosmicComboField — 코스믹 조합 스킬2 칸 장판. 조합마다 이 클래스의 BP 하나 (옵션 조합):
 * - b 수정 감옥: TickVFXRingCount(테두리에 솟는 수정) + RootSeconds(처음 닿을 때 묶음), 3틱
 * - f 은하 맥동: TickVFX(중심 고리 충격파) + StaggerSeconds(맥동마다 짧은 경직), 5틱
 * - d 사건의 지평선: VFXComponent(블랙홀) + PullSpeed + 끝날 때 EndVFX·EndCollapseMinMass 붕괴
 * 틱마다 안의 적에게 피해(기본 장판) + MassPerTick 별가루. 별가루로는 붕괴시키지 않는다 (붕괴는 끝 붕괴만).
 */
UCLASS()
class PROJECTWH_API AWHCosmicComboField : public AWHPersistentField
{
	GENERATED_BODY()

protected:
	virtual void BeginPlay() override;
	virtual void OnServerTickTarget(AActor* Target) override;
	virtual void OnFieldEnded() override;

	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic", meta = (ClampMin = "0"))
	int32 MassPerTick = 1;

	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic")
	TSubclassOf<AWHCosmicCollapse> CollapseClass;

	/** > 0: 처음 닿은 적을 이 시간(초) 동안 그 자리에 묶는다 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic", meta = (ClampMin = "0.0", Units = "s"))
	float RootSeconds = 0.0f;

	/** > 0: 틱마다 안의 적을 이 시간(초) 동안 경직시킨다 (하던 행동을 끊고 그 자리에 멈춤) */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic", meta = (ClampMin = "0.0", Units = "s"))
	float StaggerSeconds = 0.0f;

	/** 경직 휘청임 세기 단계 (1~4, WH Combat 설정의 표). 0 = 몬스터 기본값 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic", meta = (ClampMin = "0", ClampMax = "4"))
	int32 StaggerImpulseLevel = 0;

	/** > 0: 장판이 살아 있는 동안 안의 적을 중심으로 이 속도(cm/s)로 끌어당긴다 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic", meta = (ClampMin = "0.0"))
	float PullSpeed = 0.0f;

	/** 틱마다 띄우는 VFX. TickVFXRingCount > 0이면 장판 테두리를 따라 그만큼, 0이면 중심에 하나 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|VFX")
	TObjectPtr<UNiagaraSystem> TickVFX;

	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|VFX", meta = (ClampMin = "0.01"))
	float TickVFXScale = 1.0f;

	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|VFX", meta = (ClampMin = "0"))
	int32 TickVFXRingCount = 0;

	/** 테두리 VFX를 장판 반지름의 몇 배 자리에 둘지 (1 = 판정 테두리) */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|VFX", meta = (ClampMin = "0.0"))
	float TickVFXRingRadiusScale = 1.0f;

	/** true: 대기 VFX(구)를 시전자 → 장판 방향으로 돌려 놓는다. 기울인 메시(띠)가 시전자 쪽으로 기울어 보이게 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|VFX")
	bool bFaceWindupVFXFromInstigator = false;

	/** 틱마다 화면 흔들림 단계 (0~5) */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|VFX", meta = (ClampMin = "0", ClampMax = "5"))
	int32 TickShakeLevel = 0;

	/** 끝날 때 중심에 띄우는 VFX */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|VFX")
	TObjectPtr<UNiagaraSystem> EndVFX;

	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|VFX", meta = (ClampMin = "0.01"))
	float EndVFXScale = 1.0f;

	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|VFX", meta = (ClampMin = "0", ClampMax = "5"))
	int32 EndShakeLevel = 0;

	/** > 0: 끝날 때 장판 안에서 별가루가 이만큼 이상인 적이 전부 붕괴 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic", meta = (ClampMin = "0"))
	int32 EndCollapseMinMass = 0;

private:
	// 틱 연출은 서버 신호가 아니라 각 머신이 자기 타이머로 튼다. 클라이언트에서 장판(=WindupVFX 구)이 늦게 도착해도
	// 구의 맥동 커브와 같은 시계로 돌아서 어긋나지 않는다. 피해는 그대로 서버 틱.
	void PlayTickVFX();
	FTimerHandle TickVFXTimerHandle;

	void TickPull();
	float GetFieldRadius() const;

	TSet<TWeakObjectPtr<AActor>> RootedActors;
	FTimerHandle PullTimerHandle;
};

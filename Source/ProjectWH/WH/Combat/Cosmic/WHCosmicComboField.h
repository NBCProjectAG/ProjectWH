#pragma once

#include "CoreMinimal.h"
#include "WH/Combat/WHPersistentField.h"
#include "WHCosmicComboField.generated.h"

class ACharacter;
class AWHCosmicCollapse;
class UNiagaraSystem;
class USoundAttenuation;
class USoundBase;

/**
 * AWHCosmicComboField — 코스믹 조합 스킬2 칸 장판. 조합마다 이 클래스의 BP 하나 (옵션 조합):
 * - b 수정 감옥: bContainEnemies(안의 적은 못 나가고 밖의 적은 못 들어옴) + CollapseSpreadMass(안에서 붕괴 → 안의 적에게 별가루), 3틱
 * - f 은하 맥동: TickVFX(중심 고리 충격파) + StaggerSeconds(맥동마다 짧은 경직), 5틱
 * - d 사건의 지평선: VFXComponent(블랙홀) + PullSpeed + 끝날 때 EndVFX·EndCollapseMinMass 붕괴
 * 틱마다 안의 적에게 피해(기본 장판) + MassPerTick 별가루. 별가루로는 붕괴시키지 않는다 (붕괴는 끝 붕괴만).
 */
UCLASS()
class PROJECTWH_API AWHCosmicComboField : public AWHPersistentField
{
	GENERATED_BODY()

public:
	/** 서버: 붕괴가 Location에서 터졌다. 이 장판 안이면 CollapseSpreadMass를 안의 다른 적에게 퍼뜨린다 */
	void OnCollapseInside(const AActor* CollapseInstigator, const FVector& Location, AActor* CollapsedTarget);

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

	/** 경직 휘청임 세기 단계 (1~4, WH Combat 설정의 표). 0 = 몬스터 기본값. StaggerSeconds·bStunContained 경직에 쓴다 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic", meta = (ClampMin = "0", ClampMax = "4"))
	int32 StaggerImpulseLevel = 0;

	/** true: 장판이 켜진 순간 안에 있던 적은 못 나가고, 밖의 적은 못 들어온다 (테두리 = 보이지 않는 벽) */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic")
	bool bContainEnemies = false;

	/** true: 갇힌 적은 장판이 끝날 때까지 경직 + 제자리 묶임 (공격·방어·이동 전부 못 함). 휘청임 세기는 StaggerImpulseLevel */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic", meta = (EditCondition = "bContainEnemies"))
	bool bStunContained = false;

	/** 가두기 벽 두께(cm). 몸(캡슐) 반지름에 더해 벽에서 이만큼 떨어뜨린다 — 캡슐 밖으로 나온 얼굴·팔이 벽을 뚫고 보이지 않게 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic", meta = (ClampMin = "0.0", Units = "cm", EditCondition = "bContainEnemies"))
	float ContainWallPadding = 0.0f;

	/** 벽 쪽 적을 제자리로 밀어내는 속도(cm/s). 한 번에 옮기면 툭 튀어서 이 속도로 나눠 민다. 적 이동 속도보다 커야 벽을 못 뚫는다 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic", meta = (ClampMin = "1.0", Units = "CentimetersPerSecond", EditCondition = "bContainEnemies"))
	float ContainPushSpeed = 800.0f;

	/** > 0: 이 장판 안에서 붕괴가 터지면 안의 다른 적에게 별가루를 이만큼 준다 (다 찬 적은 연달아 붕괴) */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic", meta = (ClampMin = "0"))
	int32 CollapseSpreadMass = 0;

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

	/** 틱(맥동)마다 장판 중심에서 한 번 나는 소리 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Sound")
	TObjectPtr<USoundBase> TickSound;

	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Sound")
	TObjectPtr<USoundAttenuation> TickSoundAttenuation;

	/** 틱마다 화면 흔들림 단계 (0~5) */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|VFX", meta = (ClampMin = "0", ClampMax = "5"))
	int32 TickShakeLevel = 0;

	/** 끝날 때 중심에 띄우는 VFX */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|VFX")
	TObjectPtr<UNiagaraSystem> EndVFX;

	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|VFX", meta = (ClampMin = "0.01"))
	float EndVFXScale = 1.0f;

	/** EndVFX 위치를 중심에서 이만큼 옮긴다 (연출만, 판정은 중심 그대로) */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|VFX")
	FVector EndVFXOffset = FVector::ZeroVector;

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
	void TickContain();
	static void RootInPlace(ACharacter* Character);
	float GetFieldRadius() const;

	TSet<TWeakObjectPtr<AActor>> RootedActors;
	FTimerHandle PullTimerHandle;

	/** 장판이 켜진 순간 안에 있던 적 (갇힌 적) */
	TSet<TWeakObjectPtr<AActor>> ContainedActors;
	bool bContainStarted = false;
	bool bFieldEnded = false;
	FTimerHandle ContainTimerHandle;
};

#pragma once

#include "CoreMinimal.h"
#include "WH/Combat/WHProjectile.h"
#include "WHCosmicBeam.generated.h"

class AWHCosmicCollapse;
class UNiagaraSystem;

/**
 * AWHCosmicBeam — 조합 c 성광포 (스킬1 칸).
 * 시전자 앞에 붙어 ChargeSeconds 동안 모은 뒤 BeamSeconds 동안 관통 레이저를 쏜다. 레이저는 시전자가 보는 쪽
 * (락온 중이면 대상)을 따라 돈다. 맞는 동안 TickInterval마다 피해 + 별가루(붕괴 안 함)가 쌓이고, 끝나는 순간
 * 맞은 적 중 별가루가 EndCollapseMinMass 이상인 적이 전부 붕괴한다.
 * 투사체 생성 흐름(피해 GE·소스 태그)을 그대로 쓰려고 AWHProjectile을 상속하지만 움직이거나 부딪히지 않는다.
 * 시전자를 그 자리에 묶어 두는 건 어빌리티의 HoldAfterLaunchSeconds.
 */
UCLASS()
class PROJECTWH_API AWHCosmicBeam : public AWHProjectile
{
	GENERATED_BODY()

public:
	AWHCosmicBeam();

	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void BeginPlay() override;

	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Beam", meta = (ClampMin = "0.0", Units = "s"))
	float ChargeSeconds = 0.8f;

	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Beam", meta = (ClampMin = "0.1", Units = "s"))
	float BeamSeconds = 2.0f;

	/** 벽이 없을 때 레이저 길이 (cm). 벽(WorldStatic)에 닿으면 거기서 끊긴다 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Beam", meta = (ClampMin = "100.0"))
	float BeamLength = 2500.0f;

	/** 판정 굵기 (반지름, cm) */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Beam", meta = (ClampMin = "1.0"))
	float BeamRadius = 70.0f;

	/** 피해·별가루 간격 (초) */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Beam", meta = (ClampMin = "0.05", Units = "s"))
	float TickInterval = 0.25f;

	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Beam", meta = (ClampMin = "0"))
	int32 MassPerTick = 1;

	/** 끝날 때 이만큼 이상 별가루가 쌓인 (레이저에 맞은) 적이 붕괴. 0 = 끝 붕괴 없음 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Beam", meta = (ClampMin = "0"))
	int32 EndCollapseMinMass = 3;

	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Beam")
	TSubclassOf<AWHCosmicCollapse> CollapseClass;

	/** 모으는 동안 시전자 앞에 띄우는 VFX */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Beam")
	TObjectPtr<UNiagaraSystem> ChargeVFX;

	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Beam", meta = (ClampMin = "0.01"))
	float ChargeVFXScale = 1.0f;

	/** 레이저 VFX(VFXComponent)의 끝점 User 벡터 (월드 위치) */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Beam")
	FName BeamEndParameter = TEXT("Beam End");

	/** 레이저가 나가는 순간 화면 흔들림 단계 (0~5). 맞는 동안 틱마다는 ImpactShakeLevel·ImpactVFX(끝점) */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Beam", meta = (ClampMin = "0", ClampMax = "5"))
	int32 FireShakeLevel = 2;

private:
	void StartBeam();
	void EndBeam();
	void TickBeamDamage();

	/** 레이저 끝 (벽에서 끊김) */
	FVector GetBeamEnd() const;

	TSet<TWeakObjectPtr<AActor>> HitActors;
	FTimerHandle DamageTimerHandle;
};

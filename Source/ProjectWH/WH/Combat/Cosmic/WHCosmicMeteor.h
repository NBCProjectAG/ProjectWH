#pragma once

#include "CoreMinimal.h"
#include "WHCosmicProjectile.h"
#include "WHCosmicMeteor.generated.h"

class UNiagaraSystem;
class USoundAttenuation;
class USoundBase;

/**
 * AWHCosmicMeteor — 조합 e 운석 강림 (스킬1 칸).
 * 조준한 곳(락온 대상, 아니면 공격 방향 TargetDistance 앞 바닥) 하늘에 포털이 열리고, FallDelay 뒤 운석이
 * 비스듬히 떨어진다. 닿으면 일반 투사체처럼 터진다: ImpactRadius 피해·별가루 + bCollapseAtImpact 붕괴 중심.
 * 포털 자리로 옮기는 건 서버, 떨어지는 움직임은 복제된다.
 */
UCLASS()
class PROJECTWH_API AWHCosmicMeteor : public AWHCosmicProjectile
{
	GENERATED_BODY()

public:
	AWHCosmicMeteor();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

protected:
	virtual void BeginPlay() override;

	/** 락온 대상이 없을 때 공격 방향으로 이만큼 앞 (cm) */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Meteor", meta = (ClampMin = "0.0"))
	float TargetDistance = 900.0f;

	/** 포털: 떨어질 곳 위로 이 높이, 시전자 쪽으로 PortalBackOffset만큼 (비스듬히 떨어진다) */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Meteor", meta = (ClampMin = "0.0"))
	float PortalHeight = 1100.0f;

	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Meteor")
	float PortalBackOffset = 450.0f;

	/** 포털이 열리고 운석이 떨어지기 시작할 때까지 (초) */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Meteor", meta = (ClampMin = "0.0", Units = "s"))
	float FallDelay = 1.0f;

	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Meteor", meta = (ClampMin = "1.0"))
	float FallSpeed = 2600.0f;

	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Meteor")
	TObjectPtr<UNiagaraSystem> PortalVFX;

	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Meteor", meta = (ClampMin = "0.01"))
	float PortalVFXScale = 1.0f;

	/** 포털을 하늘에 눕혀 땅을 내려다보게 (끄면 떨어지는 방향을 향함) */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Meteor")
	bool bPortalFacesDown = true;

	/** 떨어지는 소리. 운석이 땅에 닿는 순간에 소리의 FallSoundImpactTime이 오도록 맞춰 튼다 (모자라면 앞부분을 건너뜀) */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Meteor|Sound")
	TObjectPtr<USoundBase> FallSound;

	/** FallSound 안에서 '쾅'이 시작하는 곳 (초) */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Meteor|Sound", meta = (ClampMin = "0.0", Units = "s"))
	float FallSoundImpactTime = 0.0f;

	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Meteor|Sound")
	TObjectPtr<USoundAttenuation> FallSoundAttenuation;

private:
	void StartFall();

	/** 모든 머신(데디 제외): 땅에 닿는 시각을 계산해 FallSound를 맞춰 튼다 */
	void ScheduleFallSound();
	void PlayFallSound(float StartTime);
	FTimerHandle FallSoundTimerHandle;
	FVector FallSoundLocation = FVector::ZeroVector;

	UFUNCTION()
	void OnRep_Falling();

	/** 떨어지기 시작하면 운석 VFX를 켠다 (그 전엔 포털만) */
	UPROPERTY(ReplicatedUsing = OnRep_Falling)
	bool bFalling = false;

	FVector FallTarget = FVector::ZeroVector;
};

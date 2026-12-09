#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "WH/Combat/WHPersistentField.h"
#include "WHCosmicWormholeField.generated.h"

class AWHCosmicCollapse;
class UNiagaraComponent;
class UAudioComponent;
class UNiagaraSystem;
class USoundBase;

/**
 * AWHCosmicWormholeField — 코스믹 조합 f 은하 맥동 (스킬2 칸).
 * 대기(마법진)가 끝나는 순간 범위 안에 있던 적이 타겟으로 고정되고, 타겟마다 머리 위에 작은 마법진이 펼쳐져
 * 별조각이 StrikeCount번 떨어진다. 한 발 = 피해 + MassPerStrike 별가루 + 경직 (서버, 타이머).
 * 별조각의 생성·낙하·폭발 타이밍은 마법진 NS 안에서 돈다 — 여기서는 같은 값을 User 파라미터로 넘길 뿐.
 * 타겟이 죽으면 목록에서 빠지고(복제) 그 마법진은 펼칠 때의 역순으로 접힌다. (코드 이름의 Wormhole = 머리 위 마법진)
 */
UCLASS()
class PROJECTWH_API AWHCosmicWormholeField : public AWHPersistentField
{
	GENERATED_BODY()

public:
	AWHCosmicWormholeField();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

protected:
	virtual void BeginPlay() override;

	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Wormhole", meta = (ClampMin = "1"))
	int32 StrikeCount = 6;

	/** 별조각 사이 간격 (초) */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Wormhole", meta = (ClampMin = "0.01", Units = "s"))
	float StrikeInterval = 0.35f;

	/** 마법진이 펼쳐지고 발마다 별조각이 떨어지기 시작하기까지 (초). 마법진 NS의 펼침 속도에 맞춘다. StrikeInterval보다 짧게 (발마다 루프 안 이 시각에 생성) */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Wormhole", meta = (ClampMin = "0.0", Units = "s"))
	float StrikeLeadSeconds = 0.1f;

	/** 별조각이 마법진에서 머리까지 떨어지는 시간 (초). 첫 피해 = 마법진이 열리고 StrikeLeadSeconds + 이만큼 뒤.
	 *  StrikeInterval보다 길어도 됨 (폭발 NS를 첫 조각이 닿는 순간에 켬) */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Wormhole", meta = (ClampMin = "0.0", Units = "s"))
	float StrikeFallSeconds = 0.25f;

	/** 0 = 범위 안 전부. 넘으면 장판 중심에서 가까운 순 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Wormhole", meta = (ClampMin = "0"))
	int32 MaxTargets = 0;

	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Wormhole", meta = (ClampMin = "0"))
	int32 MassPerStrike = 1;

	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Wormhole")
	TSubclassOf<AWHCosmicCollapse> CollapseClass;

	/** > 0: 한 발마다 이 시간(초) 경직 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Wormhole", meta = (ClampMin = "0.0", Units = "s"))
	float StaggerSeconds = 0.0f;

	/** 경직 휘청임 세기 단계 (1~4, WH Combat 설정의 표). 0 = 몬스터 기본값 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Wormhole", meta = (ClampMin = "0", ClampMax = "4"))
	int32 StaggerImpulseLevel = 0;

	/** 한 발(조각이 닿는 순간)마다 화면 흔들림 단계 (0~5). 타겟 수와 상관없이 한 번 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Wormhole", meta = (ClampMin = "0", ClampMax = "5"))
	int32 StrikeShakeLevel = 0;

	/** 타겟 ASC에 이 태그가 붙으면 죽은 것으로 보고 마법진을 닫는다 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Wormhole")
	FGameplayTag TargetDeadTag;

	/** 타겟마다 하나, 머리 위에: 마법진 + 떨어지는 별조각 (한 번 재생 NS, 발 수·간격·낙하는 User 파라미터) */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Wormhole|VFX")
	TObjectPtr<UNiagaraSystem> WormholeVFX;

	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Wormhole|VFX", meta = (ClampMin = "0.01"))
	float WormholeVFXScale = 1.0f;

	/** 마법진 높이: 타겟 몸(캡슐) 꼭대기에서 이만큼 위 (cm). 별조각은 이 높이를 StrikeFallSeconds 동안 떨어진다 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Wormhole|VFX", meta = (ClampMin = "0.0", Units = "cm"))
	float WormholeHeightAboveHead = 150.0f;

	/** 마지막 조각이 닿은 뒤 마법진이 닫히며 사라지는 시간 (초). 마법진 수명 = 장판 길이 + 이것 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Wormhole|VFX", meta = (ClampMin = "0.0", Units = "s"))
	float WormholeLingerSeconds = 0.3f;

	/** 타겟마다 머리 위 마법진이 펼쳐질 때 그 자리에서 한 번. 감쇠는 FieldSoundAttenuation */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Wormhole|Sound")
	TObjectPtr<USoundBase> PortalOpenSound;

	/** 별조각이 마법진에서 떨어지기 시작할 때마다 그 자리에서 (타겟마다). 감쇠는 FieldSoundAttenuation */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Wormhole|Sound")
	TObjectPtr<USoundBase> StrikeFallSound;

	/** 별조각 소리 음높이 무작위 범위 (같은 소리 반복이 티 나지 않게) */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Wormhole|Sound", meta = (ClampMin = "0.1"))
	float StrikeFallSoundPitchMin = 0.9f;

	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Wormhole|Sound", meta = (ClampMin = "0.1"))
	float StrikeFallSoundPitchMax = 1.1f;

	/** 타겟이 죽어 마법진이 닫힐 때 아직 울리는 별조각 소리를 이 시간(초)에 걸쳐 끈다 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Wormhole|Sound", meta = (ClampMin = "0.0", Units = "s"))
	float StrikeFallSoundFadeOutSeconds = 0.1f;

	/** 타겟마다 하나, 머리 꼭대기에: 조각이 닿을 때마다 터지는 폭발 (같은 User 파라미터로 발마다 반복) */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Wormhole|VFX")
	TObjectPtr<UNiagaraSystem> StrikeHitVFX;

	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Wormhole|VFX", meta = (ClampMin = "0.01"))
	float StrikeHitVFXScale = 1.0f;

	/** 두 NS의 User 파라미터 이름 — 위 값들을 그대로 넘겨 NS 타이밍을 서버 피해 시각과 맞춘다 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Wormhole|VFX")
	FName StrikeCountParameter = TEXT("Strike_Count");

	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Wormhole|VFX")
	FName StrikeIntervalParameter = TEXT("Strike_Interval");

	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Wormhole|VFX")
	FName StrikeFallSecondsParameter = TEXT("Strike_Fall_Seconds");

	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Wormhole|VFX")
	FName StrikeLeadSecondsParameter = TEXT("Strike_Lead_Seconds");

	/** 마법진 NS: 조각 속도 벡터 (높이 ÷ 낙하 시간, 아래로) */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Wormhole|VFX")
	FName StrikeFallVelocityParameter = TEXT("Strike_Fall_Velocity");

	/** 마법진 NS: 마법진 파티클 수명 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Wormhole|VFX")
	FName WormholeLifetimeParameter = TEXT("Blackhole_Lifetime");

	/** 마법진 NS: 이 나이에 다 닫힘 (= 수명, 닫히기 시작은 NS의 펼침 속도만큼 앞) */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Wormhole|VFX")
	FName WormholeCloseAgeParameter = TEXT("Circle_Close_Age");

private:
	/** 서버: 대기 끝, 범위 안 적을 타겟으로 고정 */
	void LockTargets();

	/** 서버: 한 발 */
	void ServerStrike();

	bool IsTargetDead(const AActor* Target) const;

	UFUNCTION()
	void OnRep_Targets();

	/** 지금 Targets에 맞춰 마법진을 열고(새 타겟) 닫는다(빠진 타겟). 클라 전용 */
	void SyncWormholes();

	/** 클라: 한 발마다 화면 흔들림 (서버 피해와 같은 일정) */
	void PlayStrikeShake();

	/** 살아 있는 타겟. 죽으면 서버가 빼고, 클라는 그 마법진을 닫는다 */
	UPROPERTY(ReplicatedUsing = OnRep_Targets)
	TArray<TObjectPtr<AActor>> Targets;

	struct FWormhole
	{
		TWeakObjectPtr<UNiagaraComponent> Portal;
		TWeakObjectPtr<UNiagaraComponent> Hit;
		TArray<TWeakObjectPtr<UAudioComponent>> FallSounds;
		FTimerHandle HitStartTimer;
		FTimerHandle FallSoundTimer;
		int32 FallSoundsPlayed = 0;
		float PortalStartTime = 0.0f;
	};
	TMap<TWeakObjectPtr<AActor>, FWormhole> Wormholes;

	int32 StrikesDone = 0;
	FTimerHandle LockTimerHandle;
	FTimerHandle StrikeTimerHandle;

	int32 ShakesDone = 0;
	FTimerHandle ShakeTimerHandle;
};

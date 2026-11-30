#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "WHMotionData.generated.h"

class UAnimMontage;
class UMaterialInterface;
class USoundBase;

/**
 * 영웅 하나의 회피·대쉬 동작과 연출 값. UWHHeroData::MotionData가 가리킨다.
 * 회피·대쉬 GA는 영웅끼리 같이 쓰는 로직이라 영웅마다 다른 값은 여기서 읽는다.
 * 안쪽 에셋은 하드 참조 — HeroData의 Game 번들로 이 에셋이 로드될 때 같이 올라와야 한다.
 */
UCLASS(BlueprintType, Const)
class PROJECTWH_API UWHMotionData : public UDataAsset
{
	GENERATED_BODY()

public:
	// ── 회피 (UWHAbility_Dodge) ──

	/** 몸 방향은 그대로 두고 회피 방향(몸 기준 앞·뒤·좌·우 중 가까운 쪽)의 루트 모션 몽타주를 튼다 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Dodge")
	TObjectPtr<UAnimMontage> DodgeForwardMontage;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Dodge")
	TObjectPtr<UAnimMontage> DodgeBackwardMontage;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Dodge")
	TObjectPtr<UAnimMontage> DodgeLeftMontage;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Dodge")
	TObjectPtr<UAnimMontage> DodgeRightMontage;

	/** 회피 몽타주가 끝나면 이어 트는 같은 방향의 급정지 몽타주. 이 구간은 무적·행동 잠금 없이 모습만 이어지고 이동·공격·점프·회피로 끊긴다 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Dodge")
	TObjectPtr<UAnimMontage> DodgeForwardRecoverMontage;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Dodge")
	TObjectPtr<UAnimMontage> DodgeBackwardRecoverMontage;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Dodge")
	TObjectPtr<UAnimMontage> DodgeLeftRecoverMontage;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Dodge")
	TObjectPtr<UAnimMontage> DodgeRightRecoverMontage;

	/** 락온 중 회피: 구르기 (앞·좌·우·왼뒤·오른뒤, 정뒤는 왼뒤·오른뒤 중 가까운 쪽). 급정지 없이 구르기만 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Dodge|LockOn")
	TObjectPtr<UAnimMontage> RollForwardMontage;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Dodge|LockOn")
	TObjectPtr<UAnimMontage> RollLeftMontage;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Dodge|LockOn")
	TObjectPtr<UAnimMontage> RollRightMontage;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Dodge|LockOn")
	TObjectPtr<UAnimMontage> RollBackLeftMontage;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Dodge|LockOn")
	TObjectPtr<UAnimMontage> RollBackRightMontage;

	/** 구르기 시작 후 이 시간(초)부터 이동 입력이 있으면 끊고 이동으로 (바닥에서 굴러가는 도중엔 끊지 않는다) */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Dodge|LockOn", meta = (ClampMin = "0.0"))
	float RollRunExitStartTime = 0.f;

	/** 회피 몽타주 시작 후 이 시간(초)부터 이동 입력이 있으면 회피를 끊고 달리기로 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Dodge", meta = (ClampMin = "0.0"))
	float RunExitStartTime = 0.f;

	/** 위에서 끊을 때 블렌드 시간(초) */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Dodge", meta = (ClampMin = "0.0"))
	float RunExitBlendTime = 0.f;

	// ── 저스트 회피 연출 (AWHCharacter) ──

	/** 회피로 공격을 씹은 순간: 슬로우(배율, 실제 초) → 원래 속도로 부드럽게 복귀(실제 초) */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PerfectDodge", meta = (ClampMin = "0.05", ClampMax = "1.0"))
	float DodgeSlowDilation = 1.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PerfectDodge", meta = (ClampMin = "0.0"))
	float DodgeSlowDuration = 0.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PerfectDodge", meta = (ClampMin = "0.0"))
	float DodgeSlowRecoverTime = 0.f;

	/** 회피로 씹은 순간 본인 화면에서 줄이는 시야각(도) */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PerfectDodge", meta = (ClampMin = "0.0"))
	float DodgeZoomFOV = 0.f;

	/** 잔상 머티리얼 (스칼라 Opacity를 받는 머티리얼). 속성별 머티리얼이 없을 때 쓴다 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PerfectDodge")
	TObjectPtr<UMaterialInterface> DodgeGhostMaterial;

	/** 속성(Fire, Ice, Cosmic ...)별 잔상 머티리얼 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PerfectDodge")
	TMap<FName, TObjectPtr<UMaterialInterface>> DodgeGhostElementMaterials;

	/** 잔상을 남기는 시간, 간격, 잔상 하나가 사라지는 시간(초), 처음 진하기(0~1) */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PerfectDodge", meta = (ClampMin = "0.0"))
	float DodgeGhostDuration = 0.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PerfectDodge", meta = (ClampMin = "0.01"))
	float DodgeGhostInterval = 0.05f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PerfectDodge", meta = (ClampMin = "0.01"))
	float DodgeGhostLifetime = 0.01f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PerfectDodge", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float DodgeGhostOpacity = 0.f;

	/** 잔상이 나오기 시작할 때 트는 소리. 마지막 잔상이 사라지는 순간 DodgeGhostSoundFadeOut(초) 동안 줄여 끝낸다 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PerfectDodge")
	TObjectPtr<USoundBase> DodgeGhostSound;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PerfectDodge", meta = (ClampMin = "0.0"))
	float DodgeGhostSoundFadeOut = 0.05f;

	// ── 대쉬 (UWHAbility_Dash, AWHCharacter 카메라) ──

	/** 몸을 눕혀 날아가는 구간. 누르자마자 이 자세로 들어가 DashDuration 동안 나아간다 (이동은 DashDistance) */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Dash")
	TObjectPtr<UAnimMontage> DashLoopMontage;

	/** 착지 구간 (제자리). 이 구간은 이동·다른 행동·다음 대쉬로 끊을 수 있어, 이동 입력이 있으면 바로 질주로 이어진다 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Dash")
	TObjectPtr<UAnimMontage> DashEndMontage;

	/** 착지 몽타주 시작 시간(초). 점프 착지 모션의 발 닿는 지점부터 쓴다 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Dash", meta = (ClampMin = "0"))
	float DashEndStartTime = 0.f;

	/** 날아가는 시간(초) */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Dash", meta = (ClampMin = "0.05"))
	float DashDuration = 0.05f;

	/** DashDuration 동안 일정한 속도로 나아가는 거리(cm) */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Dash", meta = (ClampMin = "0"))
	float DashDistance = 0.f;

	/** 대쉬 중 더하는 시야각(도) */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Dash", meta = (ClampMin = "0.0"))
	float DashFOVAdd = 0.f;

	/** 대쉬 중 화면 가장자리 속도선·방사형 블러 (포스트 프로세스 머티리얼, 스칼라 Intensity 0~1) */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Dash")
	TObjectPtr<UMaterialInterface> DashSpeedMaterial;
};

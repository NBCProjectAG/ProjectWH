#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "WHAnimInstance.generated.h"

class ACharacter;
class UAnimMontage;
class UCharacterMovementComponent;

/**
 * 캐릭터 이동/점프 상태 계산. ABP는 이 값들로 Ground / JumpStart / Fall / Land 상태를 전환한다.
 * 데디케이티드 서버에서도 돌 수 있도록 로컬 플레이어 접근 없이 소유 Pawn만 본다.
 */
UCLASS()
class PROJECTWH_API UWHAnimInstance : public UAnimInstance
{
	GENERATED_BODY()

public:
	virtual void NativeUpdateAnimation(float DeltaSeconds) override;

	/** 비전투 멈춤 몽타주 재생. 본인 클라이언트가 고르고, 서버는 RPC로 받은 값 그대로 튼다 */
	void PlayNonCombatStop(bool bMirror, bool bSprint, float PlayRate, float StartTime);

	/** 질주 급회전 몽타주 재생. 멈춤과 같이 본인 클라이언트가 고르고, 서버는 RPC로 받은 값 그대로 튼다 */
	void PlaySprintTurn(bool bMirror, float PlayRate, float StartTime);

	/** 걷기/달리기 블렌드 입력. 수평 속도 / MaxWalkSpeed */
	UPROPERTY(BlueprintReadOnly, Category = "WH|Locomotion")
	float Speed = 0.f;

	/** 이동 입력 중. 꺼지면 멈춤 동작. 다른 플레이어(시뮬레이티드 프록시)는 입력을 모르므로 속도가 줄지 않는 동안으로 판정 */
	UPROPERTY(BlueprintReadOnly, Category = "WH|Locomotion")
	bool bHasAcceleration = false;

	/** 질주 중. 다른 플레이어도 보이도록 속도로 판정한다 (Speed > SprintSpeedThreshold) */
	UPROPERTY(BlueprintReadOnly, Category = "WH|Locomotion")
	bool bSprinting = false;

	UPROPERTY(EditDefaultsOnly, Category = "WH|Locomotion")
	float SprintSpeedThreshold = 1.15f;

	/** 달리기·질주 루프 재생 속도. 이동 속도와 애니 루트 속도의 차이 중 절반(로그 기준)을 재생 속도로 맞춘다 */
	UPROPERTY(BlueprintReadOnly, Category = "WH|Locomotion")
	float RunPlayRate = 1.f;

	/** 스트라이드 워핑 보폭 배율. 재생 속도로 못 맞춘 나머지를 보폭으로 맞춘다. 달리기 중이 아니면 1 */
	UPROPERTY(BlueprintReadOnly, Category = "WH|Locomotion")
	float StrideScale = 1.f;

	/** 스트라이드 워핑 방향 (컴포넌트 공간, +Y = 앞). 평소엔 앞, 락온 중엔 이동 방향 (옆·뒷걸음 보폭) */
	UPROPERTY(BlueprintReadOnly, Category = "WH|Locomotion")
	FVector StrideDirection = FVector(0.f, 1.f, 0.f);

	/** 맨손 달리기 루프의 루트 이동 속도(cm/s). 전투·비전투 달리기는 같은 루프를 속도에 맞춰 돌린다 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Locomotion")
	float NonCombatRunAnimSpeed = 320.f;

	/** 질주 루프의 루트 이동 속도(cm/s). 질주 중(bSprinting)에는 이 속도를 기준으로 재생 속도·보폭을 맞춘다 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Locomotion")
	float NonCombatSprintAnimSpeed = 480.f;

	/**
	 * 비전투 멈춤 몽타주(원본 / 좌우 반전). 앞부분이 달리기 루프와 같은 동작이라, 이동 입력이 끊기면
	 * 달리던 자세 그대로 이어 틀고 감속에 가장 가까운 지점부터 루트 모션으로 멈춘다
	 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Locomotion")
	TObjectPtr<UAnimMontage> NonCombatStopMontage;

	UPROPERTY(EditDefaultsOnly, Category = "WH|Locomotion")
	TObjectPtr<UAnimMontage> NonCombatStopMirrorMontage;

	/** 반전본 t초 자세 = 달리기 루프 (t + 이 값)초 자세. 반전이라 루프 반 바퀴만큼 어긋난다 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Locomotion")
	float NonCombatStopMirrorPhase = 0.367f;

	/** 이보다 늦은 지점은 달리기 자세와 어긋난다(감속 시작 0.93초). 이 안에서 가장 늦은 같은 자세 지점부터 튼다 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Locomotion")
	float NonCombatStopLatestEntry = 0.9f;

	/**
	 * 질주 멈춤 몽타주(L: 왼발 디딤 다음 오른발로 브레이크 / R: 반대). 앞부분 한 바퀴가 질주 루프와 같은 동작이라
	 * 비전투 멈춤과 같은 방식으로 질주 자세 그대로 이어 튼다. 둘 다 있으면 질주 중(bSprinting) 멈출 때 쓴다
	 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Locomotion")
	TObjectPtr<UAnimMontage> NonCombatSprintStopMontage;

	UPROPERTY(EditDefaultsOnly, Category = "WH|Locomotion")
	TObjectPtr<UAnimMontage> NonCombatSprintStopRMontage;

	/** 질주 멈춤 L/R의 t초 자세 = 질주 루프 (t × NonCombatSprintStopLeadRate + 이 값)초 자세 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Locomotion")
	FVector2D NonCombatSprintStopPhase = FVector2D(4.f / 60.f, 20.f / 60.f);

	/** 질주 멈춤 앞부분은 질주 루프를 이 재생 속도로(720cm/s 질주 때 루프 재생 속도) 튼 동작 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Locomotion")
	float NonCombatSprintStopLeadRate = 1.2f;

	/**
	 * 질주 멈춤 앞부분(루프 한 바퀴)의 루트 이동 속도(cm/s). 질주 루프는 보폭 맞춤으로 실제 속도를 따라가지만 몽타주는 재생 속도만
	 * 바뀌므로, 실제 속도 / 이 값으로 틀어야 들어갈 때 발이 미끄러지지 않는다 (게임 질주 속도와 같아 보통 1.0)
	 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Locomotion")
	float NonCombatSprintStopLeadSpeed = 720.f;

	/** 질주 멈춤 브레이크 시작(앞부분 루프 한 바퀴 끝, 몽타주 시간). 이 안에서 가장 늦은 같은 자세 지점부터 튼다 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Locomotion")
	float NonCombatSprintStopLatestEntry = 27.f / 60.f;

	/**
	 * 질주 급회전 몽타주(L: 왼발 디딤 다음 오른발로 버티고 왼쪽으로 돈다 / R: 반대). 앞부분이 질주 멈춤과 같아 같은 위상 계산
	 * (NonCombatSprintStopPhase·LeadRate·LatestEntry)으로 튼다. 둘 다 있으면 질주 중 반대쪽으로 누를 때 쓴다
	 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Locomotion")
	TObjectPtr<UAnimMontage> NonCombatSprintTurnMontage;

	UPROPERTY(EditDefaultsOnly, Category = "WH|Locomotion")
	TObjectPtr<UAnimMontage> NonCombatSprintTurnRMontage;

	/** 진행 방향과 이동 입력이 이 각도(도) 이상 벌어지면 급회전 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Locomotion")
	float NonCombatSprintTurnAngle = 120.f;

	/** 멈추는 중 다시 이동 입력이 들어오면 멈춤 몽타주를 끊는 블렌드 시간 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Locomotion")
	float NonCombatStopCancelBlend = 0.15f;

	/** 비전투 출발(Run01_Start) -> 달리기 루프로 넘어간다. ABP NC_RunStartSM 의 전환 조건 */
	UPROPERTY(BlueprintReadOnly, Category = "WH|Locomotion")
	bool bRunStartDone = false;

	/** 출발 모션의 이 시간(초)부터는 달리기 루프 0초부터와 같은 동작이다 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Locomotion")
	float NonCombatRunStartLoopTime = 0.533f;

	/** 달리기에 들어갈 때 이보다 빠르면(착지, 멈추다 다시 이동) 출발 모션 없이 바로 루프 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Locomotion")
	float NonCombatRunStartMaxSpeed = 150.f;

	/** 출발 모션이 이 시간(초)보다 덜 지났으면 아직 달리기 자세가 아니라, 멈춤 몽타주 없이 바로 선다 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Locomotion")
	float NonCombatRunStartStopMinTime = 0.3f;

	/** 비전투 달리기 무릎 벌림 보정(ABP NK3_IKL/IKR) 알파. 출발 첫 발은 선 자세에서 뒤로 차서 보정이 허벅지를 바깥으로 벌린다 */
	UPROPERTY(BlueprintReadOnly, Category = "WH|Locomotion")
	float RunKneeOutAlpha = 1.f;

	/** 출발 모션 이 구간(초)에서 무릎 벌림 보정을 0 -> 1로 올린다. 끝은 루프와 같아지는 지점 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Locomotion")
	FVector2D NonCombatRunStartKneeOutRange = FVector2D(0.2f, 0.533f);

	/** 무릎 벌림 보정은 달리기 루프(Run01) 전용이라 질주 루프에선 끈다. ABP 질주 블렌드(SB_Blend)와 같은 시간에 걸쳐 내리고 올린다 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Locomotion")
	float SprintKneeOutBlendTime = 0.2f;

	UPROPERTY(EditDefaultsOnly, Category = "WH|Locomotion")
	FVector2D RunPlayRateRange = FVector2D(0.85f, 1.2f);

	UPROPERTY(EditDefaultsOnly, Category = "WH|Locomotion")
	FVector2D StrideScaleRange = FVector2D(0.75f, 1.3f);

	UPROPERTY(EditDefaultsOnly, Category = "WH|Locomotion")
	float StrideInterpSpeed = 10.f;

	/** 전투 자세(State.Combat). 대기 WZ ↔ BM 전환 */
	UPROPERTY(BlueprintReadOnly, Category = "WH|Locomotion")
	bool bCombat = false;

	/** 락온 중(질주 제외): 대상을 본 채 조그 (뒷걸음·게걸음) */
	UPROPERTY(BlueprintReadOnly, Category = "WH|LockOn")
	bool bLockOnStrafe = false;

	/** 몸 기준 이동 방향 (도, 0 앞, +90 오른쪽, ±180 뒤). 멈추면 마지막 방향 유지 (정지 모션 방향) */
	UPROPERTY(BlueprintReadOnly, Category = "WH|LockOn")
	float MoveDirection = 0.f;

	/** 옆걸음을 엉덩이를 뒤로 튼 세트(BL·BR)로. 뒤쪽으로 가면 켜지고 앞쪽으로 오면 꺼진다 (사이는 유지) */
	UPROPERTY(BlueprintReadOnly, Category = "WH|LockOn")
	bool bStrafeBackward = false;

	/** 조그 루프 애니의 루트 이동 속도 (cm/s). 락온 중엔 재생 속도는 그대로 두고 보폭만 이동 속도에 맞춘다 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|LockOn", meta = (ClampMin = "1.0"))
	float LockOnJogAnimSpeed = 248.f;

	/** |MoveDirection|이 이 각도를 넘으면 뒤 세트로 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|LockOn")
	float StrafeBackwardEnterAngle = 110.f;

	/** |MoveDirection|이 이 각도보다 작으면 앞 세트로 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|LockOn")
	float StrafeBackwardExitAngle = 70.f;

	UPROPERTY(BlueprintReadOnly, Category = "WH|Jump")
	bool bFalling = false;

	UPROPERTY(BlueprintReadOnly, Category = "WH|Jump")
	bool bJumped = false;

	/** 점프했거나 일정 시간 이상 낙하 중. 대시(짧은 Falling)로는 켜지지 않는다. */
	UPROPERTY(BlueprintReadOnly, Category = "WH|Jump")
	bool bInAir = false;

	UPROPERTY(BlueprintReadOnly, Category = "WH|Jump")
	bool bOnGround = true;

	UPROPERTY(BlueprintReadOnly, Category = "WH|Jump")
	bool bToJump = false;

	UPROPERTY(BlueprintReadOnly, Category = "WH|Jump")
	bool bToFall = false;

	/** 점프 시작 모션을 JumpStartDuration만 쓰고 낙하 루프로 넘긴다 */
	UPROPERTY(BlueprintReadOnly, Category = "WH|Jump")
	bool bStartDone = false;

	/** 착지 모션을 LandDuration만 쓰고 이동 상태로 돌아간다 */
	UPROPERTY(BlueprintReadOnly, Category = "WH|Jump")
	bool bLandInterrupt = false;

	UPROPERTY(BlueprintReadOnly, Category = "WH|Jump")
	float FallTime = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "WH|Jump")
	float LandTimer = 10.f;

	/** 점프 시작 발. 1이면 Foot_L이 앞 */
	UPROPERTY(BlueprintReadOnly, Category = "WH|Jump")
	float JumpFoot = 0.f;

	/** 0 Light_L, 1 Light_R */
	UPROPERTY(BlueprintReadOnly, Category = "WH|Jump")
	float LandVariant = 0.f;

	/** 질주 중 땅을 떠남 → 질주 점프 모션(아니면 전투 여부와 상관없이 일반 점프). 다음에 땅을 떠날 때까지 유지(착지까지 같은 값) */
	UPROPERTY(BlueprintReadOnly, Category = "WH|Jump")
	bool bSprintJump = false;

	/** 질주 점프를 오른발로 밂(Foot_L이 앞). 이륙·공중·착지 모두 반전 클립 */
	UPROPERTY(BlueprintReadOnly, Category = "WH|Jump")
	bool bJumpMirror = false;

	/** 질주 점프 후 이동 입력을 유지한 채 착지 → 착지하며 바로 질주 */
	UPROPERTY(BlueprintReadOnly, Category = "WH|Jump")
	bool bSprintLand = false;

	/** 착지 상태 가산(Land 모션) 알파. 서 있으면 1, 달리기 속도면 0 */
	UPROPERTY(BlueprintReadOnly, Category = "WH|Jump")
	float LandAdditiveAlpha = 1.f;

	/** 비전투 점프 시작 모션은 끝 자세가 낙하 루프와 맞물려 거의 끝까지 쓴다 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Jump")
	float NonCombatJumpStartDuration = 0.9f;

	/** 비전투 착지(Jump01_End, 발 닿는 0.2초부터) 길이 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Jump")
	float NonCombatLandDuration = 0.7f;

	/** 질주 점프 이륙 모션 길이 (끝 자세가 낙하 루프와 맞물림) */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Jump")
	float NonCombatSprintJumpStartDuration = 0.667f;

	/** 착지 → 질주 모션 길이 (원본 / 반전). 끝 자세 = 질주 루프 처음 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Jump")
	FVector2D NonCombatSprintLandDuration = FVector2D(0.3f, 0.533f);

	/** 점프 없이 이 시간(초) 이상 떨어져야 낙하 상태로 본다 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Jump")
	float FallStartDelay = 0.25f;

	UPROPERTY(EditDefaultsOnly, Category = "WH|Jump")
	FName LeftFootBone = TEXT("Foot_L");

	UPROPERTY(EditDefaultsOnly, Category = "WH|Jump")
	FName RightFootBone = TEXT("Foot_R");

	/** 풋 IK 컨트롤 릭 노드 알파. 공중, 몽타주 재생 중, 데디케이티드 서버에서는 0 */
	UPROPERTY(BlueprintReadOnly, Category = "WH|FootIK")
	float FootIKAlpha = 0.f;

	/** 골반을 내릴 높이(cm, 0 이하). 낮은 쪽 발이 지면에 닿도록 한다 */
	UPROPERTY(BlueprintReadOnly, Category = "WH|FootIK")
	float PelvisOffset = 0.f;

	/** 골반을 내린 뒤 기준으로 각 발 IK 목표를 올릴 높이(cm) */
	UPROPERTY(BlueprintReadOnly, Category = "WH|FootIK")
	float LeftFootIKOffset = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "WH|FootIK")
	float RightFootIKOffset = 0.f;

	/** 지면 기울기에 맞춘 발 회전(컴포넌트 공간, 애니메이션 회전 앞에 곱함) */
	UPROPERTY(BlueprintReadOnly, Category = "WH|FootIK")
	FRotator LeftFootSlope = FRotator::ZeroRotator;

	UPROPERTY(BlueprintReadOnly, Category = "WH|FootIK")
	FRotator RightFootSlope = FRotator::ZeroRotator;

	/** 평지보다 이만큼 높은 지면까지 발을 올린다(cm) */
	UPROPERTY(EditDefaultsOnly, Category = "WH|FootIK")
	float FootTraceUp = 45.f;

	/** 평지보다 이만큼 낮은 지면까지 발을 내린다(cm) */
	UPROPERTY(EditDefaultsOnly, Category = "WH|FootIK")
	float FootTraceDown = 45.f;

	/** 계단을 오를 때 뒷발에 맞추느라 골반이 너무 내려가지 않게 막는다(cm) */
	UPROPERTY(EditDefaultsOnly, Category = "WH|FootIK")
	float MaxPelvisDrop = 20.f;

	UPROPERTY(EditDefaultsOnly, Category = "WH|FootIK")
	float PelvisInterpSpeed = 8.f;

	/** 발끝이 계단 앞면에 박히지 않도록 발끝 아래 지면도 본다 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|FootIK")
	FName LeftToeBone = TEXT("Toe_L");

	UPROPERTY(EditDefaultsOnly, Category = "WH|FootIK")
	FName RightToeBone = TEXT("Toe_R");

	/** 이보다 가파른 지면(도)에는 발 회전을 맞추지 않는다 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|FootIK")
	float MaxFootSlopeAngle = 35.f;

	UPROPERTY(EditDefaultsOnly, Category = "WH|FootIK")
	float FootIKInterpSpeed = 15.f;

	UPROPERTY(EditDefaultsOnly, Category = "WH|FootIK")
	float FootIKAlphaInterpSpeed = 10.f;

private:
	void UpdateFootIK(float DeltaSeconds, const ACharacter* Character);

	void UpdateStride(float DeltaSeconds, float GroundSpeed);

	void UpdateNonCombatStop(float DeltaSeconds, const ACharacter* Character);

	void UpdateRunStart(float DeltaSeconds, float GroundSpeed);

	/** 발 아래 지면을 찾아 평지 대비 높이와 기울기 회전을 돌려준다. 못 찾으면 false */
	bool TraceFoot(const ACharacter* Character, FName FootBone, FName ToeBone, float& OutOffset, FRotator& OutSlope) const;

	/** 한 지점 아래로 레이를 쏴 지면을 찾는다 */
	bool TraceGround(const ACharacter* Character, const FVector& Location, float GroundZ, FHitResult& OutHit) const;

	float LeftFootOffset = 0.f;
	float RightFootOffset = 0.f;
	float PrevSpeed = 0.f;
	bool bPrevHasAcceleration = false;
	/** 직전 프레임 bSprinting. 입력을 뗀 프레임엔 최고 속도가 달리기로 내려가 이미 속도가 깎여 있다 */
	bool bPrevSprinting = false;
	bool bPrevOnGround = true;
	/** 수평 속도(cm/s) 이번 / 직전 프레임. 질주 멈춤 재생 속도용 (입력을 뗀 프레임엔 이미 깎여 있다) */
	float GroundSpeedCm = 0.f;
	float PrevGroundSpeed = 0.f;
	bool bSkipRunStart = false;
};

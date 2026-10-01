#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "WHAnimInstance.generated.h"

class ACharacter;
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

	/** 걷기/달리기 블렌드 입력. 수평 속도 / MaxWalkSpeed */
	UPROPERTY(BlueprintReadOnly, Category = "WH|Locomotion")
	float Speed = 0.f;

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

	UPROPERTY(EditDefaultsOnly, Category = "WH|Jump")
	float JumpStartDuration = 0.3f;

	UPROPERTY(EditDefaultsOnly, Category = "WH|Jump")
	float LandDuration = 0.5f;

	/** 점프 없이 이 시간(초) 이상 떨어져야 낙하 상태로 본다 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Jump")
	float FallStartDelay = 0.25f;

	UPROPERTY(EditDefaultsOnly, Category = "WH|Jump")
	FName LeftFootBone = TEXT("Foot_L");

	UPROPERTY(EditDefaultsOnly, Category = "WH|Jump")
	FName RightFootBone = TEXT("Foot_R");
};

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "WHCharacterMovementComponent.generated.h"

/**
 * 근접 콤보 중 몸 회전이 이동 시스템 밖(캐릭터 Tick)이라 서버·본인 클라의 루트 모션 전진 위치가 몇 cm씩 어긋난다.
 * 그 구간에만 작은 오차는 보정하지 않고 클라 위치를 받는다. 한 번의 오차와 한 타의 합계를 제한해 위치 조작은 막는다.
 */
UCLASS()
class PROJECTWH_API UWHCharacterMovementComponent : public UCharacterMovementComponent
{
	GENERATED_BODY()

public:
	/** 서버: 근접 콤보 한 타가 시작될 때 켜고(합계 초기화), 공격이 끝나면 끈다 */
	void SetMeleeLenientCorrection(bool bEnable);

	/** 본인 클라이언트: 질주를 켠다. 이동 입력이 없어지면 스스로 꺼진다. 저장된 이동 플래그로 서버에 전달된다 */
	void SetWantsToSprint(bool bEnable) { bWantsToSprint = bEnable; }
	bool IsSprinting() const { return bWantsToSprint; }

	/** 본인 클라이언트: 다음 이동에서 속도를 정면 질주 속도로 올린다 (대쉬 착지를 이동 입력으로 끊을 때). 같은 이동 플래그로 서버도 같은 프레임에 올린다 */
	void SetSprintCarry(bool bEnable) { bSprintCarry = bEnable; }
	bool HasSprintCarry() const { return bSprintCarry; }

	virtual float GetMaxSpeed() const override;
	virtual void UpdateFromCompressedFlags(uint8 Flags) override;
	virtual FNetworkPredictionData_Client* GetPredictionData_Client() const override;

protected:
	/** 질주 최고 속도 = MaxWalkSpeed × 이 배율 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Movement", meta = (ClampMin = "1.0"))
	float SprintSpeedMultiplier = 1.55f;

	virtual void UpdateCharacterStateBeforeMovement(float DeltaSeconds) override;

	/** 근접 중 보정 없이 받아 주는 한 번의 오차 (cm) */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Network", meta = (ClampMin = "0.0"))
	float MeleeMaxClientError = 15.0f;

	/** 근접 한 타 동안 받아 주는 오차 합계 (cm). 넘으면 평소처럼 서버가 바로잡는다 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Network", meta = (ClampMin = "0.0"))
	float MeleeClientErrorBudget = 30.0f;

	virtual bool ServerExceedsAllowablePositionError(float ClientTimeStamp, float DeltaTime, const FVector& Accel, const FVector& ClientWorldLocation, const FVector& RelativeClientLocation, UPrimitiveComponent* ClientMovementBase, FName ClientBaseBoneName, uint8 ClientMovementMode) override;
	virtual bool ServerShouldUseAuthoritativePosition(float ClientTimeStamp, float DeltaTime, const FVector& Accel, const FVector& ClientWorldLocation, const FVector& RelativeClientLocation, UPrimitiveComponent* ClientMovementBase, FName ClientBaseBoneName, uint8 ClientMovementMode) override;

private:
	bool bWantsToSprint = false;
	bool bSprintCarry = false;
	bool bMeleeLenientCorrection = false;
	float MeleeErrorBudgetLeft = 0.f;
};

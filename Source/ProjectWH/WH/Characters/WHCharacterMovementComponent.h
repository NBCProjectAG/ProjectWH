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

protected:
	/** 근접 중 보정 없이 받아 주는 한 번의 오차 (cm) */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Network", meta = (ClampMin = "0.0"))
	float MeleeMaxClientError = 15.0f;

	/** 근접 한 타 동안 받아 주는 오차 합계 (cm). 넘으면 평소처럼 서버가 바로잡는다 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Network", meta = (ClampMin = "0.0"))
	float MeleeClientErrorBudget = 30.0f;

	virtual bool ServerExceedsAllowablePositionError(float ClientTimeStamp, float DeltaTime, const FVector& Accel, const FVector& ClientWorldLocation, const FVector& RelativeClientLocation, UPrimitiveComponent* ClientMovementBase, FName ClientBaseBoneName, uint8 ClientMovementMode) override;
	virtual bool ServerShouldUseAuthoritativePosition(float ClientTimeStamp, float DeltaTime, const FVector& Accel, const FVector& ClientWorldLocation, const FVector& RelativeClientLocation, UPrimitiveComponent* ClientMovementBase, FName ClientBaseBoneName, uint8 ClientMovementMode) override;

private:
	bool bMeleeLenientCorrection = false;
	float MeleeErrorBudgetLeft = 0.f;
};

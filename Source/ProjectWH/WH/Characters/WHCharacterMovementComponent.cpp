#include "WHCharacterMovementComponent.h"

void UWHCharacterMovementComponent::SetMeleeLenientCorrection(bool bEnable)
{
	bMeleeLenientCorrection = bEnable;
	MeleeErrorBudgetLeft = bEnable ? MeleeClientErrorBudget : 0.f;
}

bool UWHCharacterMovementComponent::ServerExceedsAllowablePositionError(float ClientTimeStamp, float DeltaTime, const FVector& Accel, const FVector& ClientWorldLocation, const FVector& RelativeClientLocation, UPrimitiveComponent* ClientMovementBase, FName ClientBaseBoneName, uint8 ClientMovementMode)
{
	if (bMeleeLenientCorrection && PackNetworkMovementMode() == ClientMovementMode)
	{
		// 한 번의 오차와 남은 합계 안이면 오차로 보지 않는다 (합계 차감·클라 위치 채택은 ServerShouldUseAuthoritativePosition)
		const float Error = (UpdatedComponent->GetComponentLocation() - ClientWorldLocation).Size();
		if (Error <= MeleeMaxClientError && Error <= MeleeErrorBudgetLeft)
		{
			return false;
		}
	}

	return Super::ServerExceedsAllowablePositionError(ClientTimeStamp, DeltaTime, Accel, ClientWorldLocation, RelativeClientLocation, ClientMovementBase, ClientBaseBoneName, ClientMovementMode);
}

bool UWHCharacterMovementComponent::ServerShouldUseAuthoritativePosition(float ClientTimeStamp, float DeltaTime, const FVector& Accel, const FVector& ClientWorldLocation, const FVector& RelativeClientLocation, UPrimitiveComponent* ClientMovementBase, FName ClientBaseBoneName, uint8 ClientMovementMode)
{
	// 오차 검사를 통과한 이동에서만 불린다. 근접 중엔 받아 주는 오차를 모두 합계에서 빼서 조금씩 쌓는 조작도 막는다
	if (bMeleeLenientCorrection)
	{
		const float Error = (UpdatedComponent->GetComponentLocation() - ClientWorldLocation).Size();
		if (Error <= MeleeErrorBudgetLeft)
		{
			MeleeErrorBudgetLeft -= Error;
			return true;
		}
	}

	return Super::ServerShouldUseAuthoritativePosition(ClientTimeStamp, DeltaTime, Accel, ClientWorldLocation, RelativeClientLocation, ClientMovementBase, ClientBaseBoneName, ClientMovementMode);
}

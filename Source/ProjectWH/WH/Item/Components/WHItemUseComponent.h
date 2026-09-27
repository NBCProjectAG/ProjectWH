// WHItemUseComponent.h

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "WHItemUseComponent.generated.h"

UCLASS(ClassGroup = (WH), meta = (BlueprintSpawnableComponent))
class PROJECTWH_API UWHItemUseComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UWHItemUseComponent();

	// UI가 호출하는 요청 함수. 클라이언트에서는 서버 RPC로 전달한다.
	void RequestUseItem(FGuid ItemInstanceId);

private:
	UFUNCTION(Server, Reliable)
	void ServerUseItem(FGuid ItemInstanceId);

	// 서버에서만 아이템 검증, GE 적용, 수량 차감을 수행한다.
	void UseItemOnServer(FGuid ItemInstanceId);
};
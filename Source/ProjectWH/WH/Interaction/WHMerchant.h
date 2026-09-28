#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WHMerchant.generated.h"

class UCapsuleComponent;
class USkeletalMeshComponent;
class UWHMerchantComponent;

/**
 * AWHMerchant — PCG 던전에 스폰하는 비밀상인. F → 상점 (UWHMerchantComponent).
 * 메시와 판매 목록(Merchant Component)은 BP 자식에서 채운다.
 */
UCLASS()
class PROJECTWH_API AWHMerchant : public AActor
{
	GENERATED_BODY()

public:
	AWHMerchant();

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Merchant")
	TObjectPtr<UCapsuleComponent> Capsule;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Merchant")
	TObjectPtr<USkeletalMeshComponent> Mesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Merchant")
	TObjectPtr<UWHMerchantComponent> MerchantComponent;
};

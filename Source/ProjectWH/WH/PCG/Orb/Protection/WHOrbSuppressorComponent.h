#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "WHOrbSuppressorComponent.generated.h"

class AWHProtectionOrb;

/** 소유자 주변의 보호 구슬 효과만 일시 중단한다. */
UCLASS(ClassGroup = (WH), meta = (BlueprintSpawnableComponent))
class PROJECTWH_API UWHOrbSuppressorComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UWHOrbSuppressorComponent();
	virtual void Deactivate() override;

protected:
	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType,
		FActorComponentTickFunction* ThisTickFunction) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

	UPROPERTY(EditAnywhere, Category = "WH|Orb Suppressor", meta = (ClampMin = "0.0"))
	float ContactRadius = 40.f;

	UPROPERTY(EditAnywhere, Category = "WH|Orb Suppressor", meta = (ClampMin = "0.02"))
	float CheckInterval = 0.05f;
	
	/** 켜면 접촉한 보호 구슬 하나와 이 컴포넌트의 소유자를 함께 소모한다. */
	UPROPERTY(EditAnywhere, Category = "WH|Orb Suppressor")
	bool bConsumeBothOnContact = false;

private:
	TSet<TWeakObjectPtr<AWHProtectionOrb>> Contacts;
	void ClearContacts();
};

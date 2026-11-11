//WHBreakableComponent.h

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "WHBreakTypes.h"
#include "WHBreakableComponent.generated.h"

// 허용 조건은 이 컴포넌트가 검사하고,
// 실제 파괴와 재생성은 해당 오브젝트가 처리한다.
UCLASS(
	ClassGroup = (WH),
	meta = (BlueprintSpawnableComponent))
class PROJECTWH_API UWHBreakableComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UWHBreakableComponent();

	UFUNCTION(BlueprintPure, Category = "WH|Break")
	bool CanAcceptBreakRequest(
		const FWHBreakRequestStruct& Request) const;

	// 실제 공격자 종류로부터 공격 원인을 구한다.
	UFUNCTION(BlueprintPure, Category = "WH|Break")
	static EWHBreakSourceType GetAttackSource(AActor* Attacker);

	static bool IsAttackSource(EWHBreakSourceType Source);

	/** Adds a source to the native default for a specific breakable actor type. */
	void AllowSource(EWHBreakSourceType Source) { AllowedSources.AddUnique(Source); }

protected:
	// 비어 있으면 모든 파괴 요청을 거부한다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Break")
	TArray<EWHBreakSourceType> AllowedSources;

	// 공격 요청에만 적용한다.
	// 비어 있으면 공격 태그에 제한을 두지 않는다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Break")
	FGameplayTagContainer RequiredAttackTags;
};

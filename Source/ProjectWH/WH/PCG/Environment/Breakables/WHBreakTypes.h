//WHBreakTypes.h

#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "WHBreakTypes.generated.h"

class AActor;

UENUM(BlueprintType)
enum class EWHBreakSourceType : uint8
{
	None,
	PlayerAttack,
	PlayerInteraction,
	MonsterAttack,
	BossAttack,
	Gimmick
};

USTRUCT(BlueprintType)
struct PROJECTWH_API FWHBreakRequestStruct
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WH|Break")
	EWHBreakSourceType Source = EWHBreakSourceType::None;

	// 투사체 자체가 아니라 실제 공격자나 기믹 실행자를 넣는다.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WH|Break")
	TObjectPtr<AActor> InstigatorActor = nullptr;

	// 특정 보스 패턴 등의 구분에 사용한다.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WH|Break")
	FGameplayTagContainer AttackTags;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WH|Break")
	FVector HitLocation = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WH|Break")
	FVector Direction = FVector::UpVector;
};
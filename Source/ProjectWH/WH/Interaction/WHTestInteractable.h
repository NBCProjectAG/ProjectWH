#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WHInteractableComponent.h"
#include "WHTestInteractable.generated.h"

class UStaticMeshComponent;
class UTextRenderComponent;

/** 테스트 맵 전용 상호작용 효과 */
UENUM(BlueprintType)
enum class EWHTestInteractType : uint8
{
	ToggleInvulnerable UMETA(DisplayName = "무적 켜기/끄기"),
	AddAttackPower UMETA(DisplayName = "공격력 +100"),
	Kill UMETA(DisplayName = "즉사")
};

/** F → 상호작용한 플레이어에게 테스트 효과 적용 (서버) */
UCLASS(ClassGroup = (WH), meta = (BlueprintSpawnableComponent))
class PROJECTWH_API UWHTestInteractableComponent : public UWHInteractableComponent
{
	GENERATED_BODY()

public:
	virtual void Interact(APawn* Instigator) override;

	void SetTestType(EWHTestInteractType InType);

	UPROPERTY(EditAnywhere, Category = "WH|Test")
	EWHTestInteractType TestType = EWHTestInteractType::ToggleInvulnerable;

	UPROPERTY(EditAnywhere, Category = "WH|Test")
	float AttackPowerAmount = 100.f;
};

/**
 * AWHTestInteractable — 테스트 맵(L_WHTestArena)에 두는 디버그용 상호작용 물체.
 * 배치한 인스턴스에서 TestType만 바꿔 쓴다. 머리 위 글자는 TestType에서 자동으로 채운다.
 */
UCLASS()
class PROJECTWH_API AWHTestInteractable : public AActor
{
	GENERATED_BODY()

public:
	AWHTestInteractable();

	virtual void OnConstruction(const FTransform& Transform) override;

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Test")
	TObjectPtr<UStaticMeshComponent> Mesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Test")
	TObjectPtr<UTextRenderComponent> Label;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Test")
	TObjectPtr<UWHTestInteractableComponent> TestComponent;
};

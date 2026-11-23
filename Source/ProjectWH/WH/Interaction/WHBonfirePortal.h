#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WHInteractableComponent.h"
#include "WHBonfirePortal.generated.h"

class UStaticMeshComponent;
class UCapsuleComponent;

/**
 * UWHBonfirePortalComponent — 화톳불 방 포탈. 상호작용 = 출발 투표 시작.
 * 누군가 화톳불과 상호작용해 포탈이 열렸고, 투표 중/붕괴 중/재제안 쿨다운이 아닐 때만 가능.
 */
UCLASS(ClassGroup = (WH), meta = (BlueprintSpawnableComponent))
class PROJECTWH_API UWHBonfirePortalComponent : public UWHInteractableComponent
{
	GENERATED_BODY()

public:
	UWHBonfirePortalComponent();

	virtual bool CanInteract(const APawn* Instigator) const override;
	virtual void Interact(APawn* Instigator) override;
};

/** AWHBonfirePortal — 화톳불 방에 레벨이 배치하는 포탈 */
UCLASS()
class PROJECTWH_API AWHBonfirePortal : public AActor
{
	GENERATED_BODY()

public:
	AWHBonfirePortal();
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;

protected:
	/** Legacy root retained so existing Blueprint Niagara attachments keep their transforms. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Bonfire")
	TObjectPtr<UStaticMeshComponent> Mesh;

	/** Invisible, passable interaction volume. Adjust its capsule size and relative location in the Blueprint. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Bonfire")
	TObjectPtr<UCapsuleComponent> InteractionBounds;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Bonfire")
	TObjectPtr<UWHBonfirePortalComponent> PortalComponent;

	/** Cave portal opt-in: replace the placeholder mesh collision with a passable capsule. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Bonfire")
	bool bUsePassableInteractionBounds = false;

private:
	void ApplyInteractionCollision();
};

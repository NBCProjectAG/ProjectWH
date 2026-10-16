#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WHTrapArrowProjectile.generated.h"

class AWHArrowLauncherTrap;
class UProjectileMovementComponent;
class USphereComponent;
class UStaticMeshComponent;

/** Server-authoritative arrow; its mesh is assigned in a Blueprint child. */
UCLASS(Blueprintable)
class PROJECTWH_API AWHTrapArrowProjectile : public AActor
{
	GENERATED_BODY()

public:
	AWHTrapArrowProjectile();
	void Configure(AWHArrowLauncherTrap* InLauncher, float Speed, float Lifetime);

protected:
	virtual void BeginPlay() override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Trap|Arrow")
	TObjectPtr<USphereComponent> CollisionSphere;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Trap|Arrow")
	TObjectPtr<UStaticMeshComponent> ArrowMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Trap|Arrow")
	TObjectPtr<UProjectileMovementComponent> ProjectileMovement;

private:
	UFUNCTION()
	void HandleHit(UPrimitiveComponent* HitComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp,
		FVector NormalImpulse, const FHitResult& Hit);

	TWeakObjectPtr<AWHArrowLauncherTrap> Launcher;
};

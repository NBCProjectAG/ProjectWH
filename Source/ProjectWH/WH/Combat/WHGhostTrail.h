#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WHGhostTrail.generated.h"

class UPoseableMeshComponent;
class USkeletalMeshComponent;
class UMaterialInterface;
class UMaterialInstanceDynamic;

/**
 * 잔상 하나. 만든 순간의 스켈레탈 메시 자세를 그대로 멈춰 두고, 머티리얼의 Opacity를 Lifetime 동안 InOpacity → 0으로 내린 뒤 사라진다.
 * 보이기만 하는 효과라 클라이언트에서만 만든다 (AWHCharacter::SpawnDodgeGhost).
 */
UCLASS(NotPlaceable)
class PROJECTWH_API AWHGhostTrail : public AActor
{
	GENERATED_BODY()

public:
	AWHGhostTrail();

	void Init(const USkeletalMeshComponent* Source, UMaterialInterface* Material, float InLifetime, float InOpacity);

	virtual void Tick(float DeltaSeconds) override;

private:
	UPROPERTY()
	TObjectPtr<UPoseableMeshComponent> PoseMesh;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> MID;

	float Lifetime = 0.3f;
	float Opacity = 1.f;
	float Age = 0.f;
};

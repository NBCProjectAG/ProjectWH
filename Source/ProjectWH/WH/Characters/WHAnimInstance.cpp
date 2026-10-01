#include "WHAnimInstance.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Components/SkeletalMeshComponent.h"

void UWHAnimInstance::NativeUpdateAnimation(float DeltaSeconds)
{
	Super::NativeUpdateAnimation(DeltaSeconds);

	const ACharacter* Character = Cast<ACharacter>(TryGetPawnOwner());
	const UCharacterMovementComponent* Movement = Character ? Character->GetCharacterMovement() : nullptr;
	if (!Movement)
	{
		return;
	}

	const FVector Velocity = Movement->Velocity;
	Speed = Movement->MaxWalkSpeed > 0.f ? Velocity.Size2D() / Movement->MaxWalkSpeed : 0.f;

	bFalling = Movement->IsFalling();
	bJumped = Character->JumpCurrentCount > 0;

	FallTime = bFalling ? FallTime + DeltaSeconds : 0.f;
	bInAir = bFalling && (bJumped || FallTime > FallStartDelay);
	bOnGround = !bInAir;

	LandTimer = bOnGround ? LandTimer + DeltaSeconds : 0.f;

	// 점프 시작 발은 지상에서 계속 갱신하다 공중에서 고정, 착지 변형은 공중에서 계속 갱신하다 착지에서 고정
	if (bOnGround)
	{
		if (const USkeletalMeshComponent* Mesh = GetSkelMeshComponent())
		{
			const FVector LeftFoot = Mesh->GetBoneLocation(LeftFootBone, EBoneSpaces::ComponentSpace);
			const FVector RightFoot = Mesh->GetBoneLocation(RightFootBone, EBoneSpaces::ComponentSpace);
			JumpFoot = LeftFoot.Y > RightFoot.Y ? 1.f : 0.f;
		}
	}
	else
	{
		LandVariant = 1.f - JumpFoot;
	}

	bToJump = bInAir && bJumped;
	bToFall = bInAir && !bJumped;
	bStartDone = FallTime > JumpStartDuration;
	bLandInterrupt = LandTimer > LandDuration;
}

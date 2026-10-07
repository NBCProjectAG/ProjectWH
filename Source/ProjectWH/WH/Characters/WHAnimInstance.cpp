#include "WHAnimInstance.h"
#include "WHCharacter.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"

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

	bHasAcceleration = Character->GetLocalRole() == ROLE_SimulatedProxy
		? Speed > KINDA_SMALL_NUMBER && Speed >= PrevSpeed - KINDA_SMALL_NUMBER
		: !Movement->GetCurrentAcceleration().IsNearlyZero();
	PrevSpeed = Speed;
	bSprinting = Speed > SprintSpeedThreshold;

	const UAbilitySystemComponent* ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Character);
	bCombat = ASC && ASC->HasMatchingGameplayTag(FGameplayTag::RequestGameplayTag(TEXT("State.Combat"), false));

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
	// 이동 입력 중이면 발이 닿자마자 달리기로, 높은 착지는 이동이 풀릴 때까지 착지 모션 유지
	const AWHCharacter* WHCharacter = Cast<AWHCharacter>(Character);
	bLandInterrupt = (LandTimer > LandDuration || bHasAcceleration) && !(WHCharacter && WHCharacter->IsHeavyLanding());

	// 착지 모션은 선 자세 기준 가산이라 달리기 자세에 그대로 더하면 이미 접힌 무릎이 180도 가까이 꺾인다
	LandAdditiveAlpha = 1.f - FMath::Clamp(Speed, 0.f, 1.f);

	UpdateStride(DeltaSeconds, Velocity.Size2D());
	UpdateFootIK(DeltaSeconds, Character);
}

void UWHAnimInstance::UpdateStride(float DeltaSeconds, float GroundSpeed)
{
	float TargetPlayRate = 1.f;
	float TargetStride = 1.f;
	// 달리기 루프 중에만 맞춘다. 정지·착지·몽타주는 원래 모션 그대로
	const float AnimSpeed = bSprinting ? SprintAnimSpeed : RunAnimSpeed;
	if (bOnGround && bHasAcceleration && !IsAnyMontagePlaying() && AnimSpeed > 0.f && GroundSpeed > KINDA_SMALL_NUMBER)
	{
		const float Ratio = GroundSpeed / AnimSpeed;
		TargetPlayRate = FMath::Clamp(FMath::Sqrt(Ratio), RunPlayRateRange.X, RunPlayRateRange.Y);
		TargetStride = FMath::Clamp(Ratio / TargetPlayRate, StrideScaleRange.X, StrideScaleRange.Y);
	}
	RunPlayRate = FMath::FInterpTo(RunPlayRate, TargetPlayRate, DeltaSeconds, StrideInterpSpeed);
	StrideScale = FMath::FInterpTo(StrideScale, TargetStride, DeltaSeconds, StrideInterpSpeed);
}

void UWHAnimInstance::UpdateFootIK(float DeltaSeconds, const ACharacter* Character)
{
	// 보이는 쪽만 바꾸는 보정이라 서버에서는 계산하지 않는다
	if (GetWorld()->GetNetMode() == NM_DedicatedServer)
	{
		return;
	}

	// 회피/스킬 몽타주는 발 위치가 모션에 정해져 있어 IK를 끈다
	const bool bEnable = bOnGround && !IsAnyMontagePlaying();
	FootIKAlpha = FMath::FInterpTo(FootIKAlpha, bEnable ? 1.f : 0.f, DeltaSeconds, FootIKAlphaInterpSpeed);

	float LeftTarget = 0.f;
	float RightTarget = 0.f;
	FRotator LeftSlopeTarget = FRotator::ZeroRotator;
	FRotator RightSlopeTarget = FRotator::ZeroRotator;
	if (bEnable)
	{
		TraceFoot(Character, LeftFootBone, LeftToeBone, LeftTarget, LeftSlopeTarget);
		TraceFoot(Character, RightFootBone, RightToeBone, RightTarget, RightSlopeTarget);
	}

	LeftFootOffset = FMath::FInterpTo(LeftFootOffset, LeftTarget, DeltaSeconds, FootIKInterpSpeed);
	RightFootOffset = FMath::FInterpTo(RightFootOffset, RightTarget, DeltaSeconds, FootIKInterpSpeed);
	LeftFootSlope = FMath::RInterpTo(LeftFootSlope, LeftSlopeTarget, DeltaSeconds, FootIKInterpSpeed);
	RightFootSlope = FMath::RInterpTo(RightFootSlope, RightSlopeTarget, DeltaSeconds, FootIKInterpSpeed);

	// 캡슐은 높은 쪽 지면에 서 있으므로 낮은 쪽 발이 닿도록 골반을 내린다. 계단을 오를 때 쭈그려 보이지 않게 하강폭은 제한
	const float PelvisTarget = FMath::Max(FMath::Min3(LeftFootOffset, RightFootOffset, 0.f), -MaxPelvisDrop);
	PelvisOffset = FMath::FInterpTo(PelvisOffset, PelvisTarget, DeltaSeconds, PelvisInterpSpeed);
	LeftFootIKOffset = LeftFootOffset - PelvisOffset;
	RightFootIKOffset = RightFootOffset - PelvisOffset;
}

bool UWHAnimInstance::TraceFoot(const ACharacter* Character, FName FootBone, FName ToeBone, float& OutOffset, FRotator& OutSlope) const
{
	const USkeletalMeshComponent* Mesh = GetSkelMeshComponent();
	if (!Mesh)
	{
		return false;
	}

	// 캡슐 바닥이 평지 높이. 발목의 수평 위치에서 위아래로 쏜다
	const float GroundZ = Character->GetActorLocation().Z - Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	FHitResult Hit;
	if (!TraceGround(Character, Mesh->GetSocketLocation(FootBone), GroundZ, Hit))
	{
		return false;
	}

	OutOffset = Hit.ImpactPoint.Z - GroundZ;
	FVector GroundNormal = Hit.ImpactNormal;

	// 발목 지면의 기울기로 예측한 높이보다 발끝 지면이 확실히 높으면 계단 모서리. 발끝이 박히지 않게 그 높이에 맞춘다
	FHitResult ToeHit;
	const FVector Toe = Mesh->GetSocketLocation(ToeBone);
	if (TraceGround(Character, Toe, GroundZ, ToeHit) && Hit.ImpactNormal.Z > KINDA_SMALL_NUMBER)
	{
		const FVector Delta = Toe - Hit.ImpactPoint;
		const float PredictedToeZ = Hit.ImpactPoint.Z - (Hit.ImpactNormal.X * Delta.X + Hit.ImpactNormal.Y * Delta.Y) / Hit.ImpactNormal.Z;
		if (ToeHit.ImpactPoint.Z > PredictedToeZ + 2.f)
		{
			OutOffset = ToeHit.ImpactPoint.Z - GroundZ;
			GroundNormal = ToeHit.ImpactNormal;
		}
	}

	const FVector LocalNormal = Mesh->GetComponentTransform().InverseTransformVectorNoScale(GroundNormal);
	if (FMath::RadiansToDegrees(FMath::Acos(LocalNormal.Z)) <= MaxFootSlopeAngle)
	{
		OutSlope = FQuat::FindBetweenNormals(FVector::UpVector, LocalNormal).Rotator();
	}
	return true;
}

bool UWHAnimInstance::TraceGround(const ACharacter* Character, const FVector& Location, float GroundZ, FHitResult& OutHit) const
{
	const FVector Start(Location.X, Location.Y, GroundZ + FootTraceUp);
	const FVector End(Location.X, Location.Y, GroundZ - FootTraceDown);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(WHFootIK), false, Character);
	return GetWorld()->LineTraceSingleByChannel(OutHit, Start, End, ECC_Visibility, Params) && !OutHit.bStartPenetrating;
}

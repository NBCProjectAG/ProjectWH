#include "WHCharacterMovementComponent.h"
#include "GameFramework/Character.h"
#include "WHCharacter.h"
#include "WH/Combat/WHLockOnComponent.h"
#include "AbilitySystemComponent.h"

namespace
{
	/** 질주 여부(와 질주 속도 올림 요청)를 이동마다 저장해 서버로 보내고, 보정 재생 때 되돌린다 */
	class FWHSavedMove : public FSavedMove_Character
	{
		typedef FSavedMove_Character Super;

	public:
		virtual void Clear() override
		{
			Super::Clear();
			bSavedWantsToSprint = false;
			bSavedSprintCarry = false;
		}

		virtual uint8 GetCompressedFlags() const override
		{
			uint8 Result = Super::GetCompressedFlags();
			if (bSavedWantsToSprint)
			{
				Result |= FLAG_Custom_0;
			}
			if (bSavedSprintCarry)
			{
				Result |= FLAG_Custom_1;
			}
			return Result;
		}

		virtual bool CanCombineWith(const FSavedMovePtr& NewMove, ACharacter* InCharacter, float MaxDelta) const override
		{
			const FWHSavedMove* WHNewMove = static_cast<const FWHSavedMove*>(NewMove.Get());
			if (bSavedWantsToSprint != WHNewMove->bSavedWantsToSprint || bSavedSprintCarry || WHNewMove->bSavedSprintCarry)
			{
				return false;
			}
			return Super::CanCombineWith(NewMove, InCharacter, MaxDelta);
		}

		virtual void SetMoveFor(ACharacter* InCharacter, float InDeltaTime, FVector const& NewAccel, FNetworkPredictionData_Client_Character& ClientData) override
		{
			Super::SetMoveFor(InCharacter, InDeltaTime, NewAccel, ClientData);
			if (const UWHCharacterMovementComponent* Movement = Cast<UWHCharacterMovementComponent>(InCharacter->GetCharacterMovement()))
			{
				bSavedWantsToSprint = Movement->IsSprinting();
				bSavedSprintCarry = Movement->HasSprintCarry();
			}
		}

		virtual void PrepMoveFor(ACharacter* InCharacter) override
		{
			Super::PrepMoveFor(InCharacter);
			if (UWHCharacterMovementComponent* Movement = Cast<UWHCharacterMovementComponent>(InCharacter->GetCharacterMovement()))
			{
				Movement->SetWantsToSprint(bSavedWantsToSprint);
				Movement->SetSprintCarry(bSavedSprintCarry);
			}
		}

	private:
		bool bSavedWantsToSprint = false;
		bool bSavedSprintCarry = false;
	};

	class FWHNetworkPredictionData_Client : public FNetworkPredictionData_Client_Character
	{
	public:
		explicit FWHNetworkPredictionData_Client(const UCharacterMovementComponent& ClientMovement)
			: FNetworkPredictionData_Client_Character(ClientMovement)
		{
		}

		virtual FSavedMovePtr AllocateNewMove() override
		{
			return FSavedMovePtr(new FWHSavedMove());
		}
	};
}

float UWHCharacterMovementComponent::GetMaxSpeed() const
{
	const float Speed = Super::GetMaxSpeed();
	if (LockOnMaxWalkSpeed > 0.f && IsMovingOnGround() && IsLockOnStrafing())
	{
		return LockOnMaxWalkSpeed;
	}
	return bWantsToSprint && (IsMovingOnGround() || IsFalling()) ? Speed * SprintSpeedMultiplier : Speed;
}

bool UWHCharacterMovementComponent::IsLockOnStrafing() const
{
	if (bWantsToSprint || !IsLockedOn())
	{
		return false;
	}

	// 대쉬도 질주처럼 진행 방향을 본다
	static const FGameplayTagContainer DashTags = FGameplayTagContainer::CreateFromArray(TArray<FGameplayTag>{
		FGameplayTag::RequestGameplayTag(TEXT("State.Dashing"), false),
		FGameplayTag::RequestGameplayTag(TEXT("State.DashRecovery"), false) });
	const UAbilitySystemComponent* ASC = CastChecked<AWHCharacter>(CharacterOwner)->GetAbilitySystemComponent();
	return !(ASC && ASC->HasAnyMatchingGameplayTags(DashTags));
}

FRotator UWHCharacterMovementComponent::ComputeOrientToMovementRotation(const FRotator& CurrentRotation, float DeltaTime, FRotator& DeltaRotation) const
{
	if (IsLockOnStrafing())
	{
		if (bHoldFacingAfterSprint)
		{
			return CurrentRotation;
		}
		const AActor* Target = CastChecked<AWHCharacter>(CharacterOwner)->GetLockOnComponent()->GetLockTarget();
		return FRotator(0.f, (Target->GetActorLocation() - UpdatedComponent->GetComponentLocation()).Rotation().Yaw, 0.f);
	}
	return Super::ComputeOrientToMovementRotation(CurrentRotation, DeltaTime, DeltaRotation);
}

void UWHCharacterMovementComponent::UpdateFromCompressedFlags(uint8 Flags)
{
	Super::UpdateFromCompressedFlags(Flags);
	bWantsToSprint = (Flags & FSavedMove_Character::FLAG_Custom_0) != 0;
	bSprintCarry = (Flags & FSavedMove_Character::FLAG_Custom_1) != 0;
}

FNetworkPredictionData_Client* UWHCharacterMovementComponent::GetPredictionData_Client() const
{
	if (!ClientPredictionData)
	{
		UWHCharacterMovementComponent* MutableThis = const_cast<UWHCharacterMovementComponent*>(this);
		MutableThis->ClientPredictionData = new FWHNetworkPredictionData_Client(*this);
	}
	return ClientPredictionData;
}

void UWHCharacterMovementComponent::UpdateCharacterStateBeforeMovement(float DeltaSeconds)
{
	Super::UpdateCharacterStateBeforeMovement(DeltaSeconds);

	// 대쉬 착지를 이동 입력으로 끊은 이동: 서버도 같은 이동에서 속도를 올려야 보정으로 깎이지 않는다
	if (bSprintCarry)
	{
		bSprintCarry = false;
		if (bWantsToSprint && IsMovingOnGround())
		{
			Velocity = UpdatedComponent->GetForwardVector().GetSafeNormal2D() * GetMaxSpeed();
		}
	}

	// 땅에서 이동 입력을 놓으면 질주가 끝난다. 서버도 클라가 보낸 가속도로 같은 판정을 한다
	if (bWantsToSprint && IsMovingOnGround() && GetCurrentAcceleration().IsNearlyZero())
	{
		bWantsToSprint = false;
	}

	// 락온 중 질주·대쉬(진행 방향을 보는 구간)가 끝나면 멈춘 방향 그대로 서 있다가, 다시 이동 입력이 들어오면 대상을 본다.
	// 서버는 클라가 보낸 질주 플래그·가속도와 같은 대쉬 태그로 같은 판정을 한다
	const bool bLockOnStrafing = IsLockOnStrafing();
	const bool bFreeFacing = IsLockedOn() && !bLockOnStrafing;
	if (bPrevLockOnFreeFacing && bLockOnStrafing)
	{
		bHoldFacingAfterSprint = true;
	}
	if (!GetCurrentAcceleration().IsNearlyZero() || !IsLockedOn())
	{
		bHoldFacingAfterSprint = false;
	}
	bPrevLockOnFreeFacing = bFreeFacing;
}

bool UWHCharacterMovementComponent::IsLockedOn() const
{
	const AWHCharacter* WHCharacter = Cast<AWHCharacter>(CharacterOwner);
	const UWHLockOnComponent* LockOn = WHCharacter ? WHCharacter->GetLockOnComponent() : nullptr;
	return LockOn && LockOn->IsLockedOn();
}

void UWHCharacterMovementComponent::SetMeleeLenientCorrection(bool bEnable)
{
	bMeleeLenientCorrection = bEnable;
	MeleeErrorBudgetLeft = bEnable ? MeleeClientErrorBudget : 0.f;
}

bool UWHCharacterMovementComponent::ServerExceedsAllowablePositionError(float ClientTimeStamp, float DeltaTime, const FVector& Accel, const FVector& ClientWorldLocation, const FVector& RelativeClientLocation, UPrimitiveComponent* ClientMovementBase, FName ClientBaseBoneName, uint8 ClientMovementMode)
{
	if (bMeleeLenientCorrection && PackNetworkMovementMode() == ClientMovementMode)
	{
		// 한 번의 오차와 남은 합계 안이면 오차로 보지 않는다 (합계 차감·클라 위치 채택은 ServerShouldUseAuthoritativePosition)
		const float Error = (UpdatedComponent->GetComponentLocation() - ClientWorldLocation).Size();
		if (Error <= MeleeMaxClientError && Error <= MeleeErrorBudgetLeft)
		{
			return false;
		}
	}

	return Super::ServerExceedsAllowablePositionError(ClientTimeStamp, DeltaTime, Accel, ClientWorldLocation, RelativeClientLocation, ClientMovementBase, ClientBaseBoneName, ClientMovementMode);
}

bool UWHCharacterMovementComponent::ServerShouldUseAuthoritativePosition(float ClientTimeStamp, float DeltaTime, const FVector& Accel, const FVector& ClientWorldLocation, const FVector& RelativeClientLocation, UPrimitiveComponent* ClientMovementBase, FName ClientBaseBoneName, uint8 ClientMovementMode)
{
	// 오차 검사를 통과한 이동에서만 불린다. 근접 중엔 받아 주는 오차를 모두 합계에서 빼서 조금씩 쌓는 조작도 막는다
	if (bMeleeLenientCorrection)
	{
		const float Error = (UpdatedComponent->GetComponentLocation() - ClientWorldLocation).Size();
		if (Error <= MeleeErrorBudgetLeft)
		{
			MeleeErrorBudgetLeft -= Error;
			return true;
		}
	}

	return Super::ServerShouldUseAuthoritativePosition(ClientTimeStamp, DeltaTime, Accel, ClientWorldLocation, RelativeClientLocation, ClientMovementBase, ClientBaseBoneName, ClientMovementMode);
}

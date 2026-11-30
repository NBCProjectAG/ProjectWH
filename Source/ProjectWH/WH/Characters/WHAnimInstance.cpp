#include "WHAnimInstance.h"
#include "WHCharacter.h"
#include "WH/Combat/WHLockOnComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimStateMachineTypes.h"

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
	PrevGroundSpeed = GroundSpeedCm;
	GroundSpeedCm = Velocity.Size2D();
	Speed =Movement->MaxWalkSpeed > 0.f ? Velocity.Size2D() / Movement->MaxWalkSpeed : 0.f;

	bHasAcceleration = Character->GetLocalRole() == ROLE_SimulatedProxy
		? Speed > KINDA_SMALL_NUMBER && Speed >= PrevSpeed - KINDA_SMALL_NUMBER
		: !Movement->GetCurrentAcceleration().IsNearlyZero();
	PrevSpeed = Speed;
	bPrevSprinting = bSprinting;
	bSprinting = Speed > SprintSpeedThreshold;

	const UAbilitySystemComponent* ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Character);
	bCombat = ASC && ASC->HasMatchingGameplayTag(FGameplayTag::RequestGameplayTag(TEXT("State.Combat"), false));

	// 락온 이동: 방향은 입력(가속) 쪽, 다른 플레이어 화면은 속도 쪽. 멈춰 가면 마지막 방향을 유지한다
	const AWHCharacter* WHCharacter = Cast<AWHCharacter>(Character);
	const UWHLockOnComponent* LockOn = WHCharacter ? WHCharacter->GetLockOnComponent() : nullptr;
	bLockOnStrafe = LockOn && LockOn->IsLockedOnForAnimation() && !bSprinting;	const FVector Accel = Movement->GetCurrentAcceleration();
	const FVector MoveVector = !Accel.IsNearlyZero() ? Accel : (Velocity.Size2D() > 5.f ? Velocity : FVector::ZeroVector);
	if (!MoveVector.IsNearlyZero())
	{
		MoveDirection = FRotator::NormalizeAxis(MoveVector.Rotation().Yaw - Character->GetActorRotation().Yaw);
		if (FMath::Abs(MoveDirection) > StrafeBackwardEnterAngle)
		{
			bStrafeBackward = true;
		}
		else if (FMath::Abs(MoveDirection) < StrafeBackwardExitAngle)
		{
			bStrafeBackward = false;
		}
	}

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

	// 질주 점프는 땅을 떠나는 순간 정하고, 착지 → 질주는 발이 닿는 순간 정한다 (착지 중엔 JumpFoot이 다시 바뀐다)
	if (bPrevOnGround && !bOnGround)
	{
		// 질주 중에만 질주 점프. 그 외(질주 멈춘 직후의 전투 상태 포함)는 전투 여부와 상관없이 일반 점프
		bSprintJump = bSprinting;
		bJumpMirror = bSprintJump && JumpFoot > 0.5f;
	}
	else if (!bPrevOnGround && bOnGround)
	{
		bSprintLand = bSprintJump && bSprinting && bHasAcceleration;
	}
	bPrevOnGround = bOnGround;

	bToJump = bInAir && bJumped;
	bToFall = bInAir && !bJumped;
	// 점프 모션은 질주 점프 / 일반 점프 두 가지만 쓴다
	bStartDone = FallTime > (bSprintJump ? NonCombatSprintJumpStartDuration : NonCombatJumpStartDuration);
	// 이동 입력 중이면 발이 닿자마자 달리기로, 높은 착지는 이동이 풀릴 때까지 착지 모션 유지
	// 착지 → 질주는 모션 끝(= 질주 루프 처음)까지 쓰고, 입력을 떼면 바로 끊는다
	const float LandTime = NonCombatLandDuration;
	const bool bLandDone = bSprintLand
		? LandTimer > (bJumpMirror ? NonCombatSprintLandDuration.Y : NonCombatSprintLandDuration.X) || !bHasAcceleration
		: LandTimer > LandTime || bHasAcceleration;
	bLandInterrupt = bLandDone && !(WHCharacter && WHCharacter->IsHeavyLanding());

	// 착지 모션은 선 자세 기준 가산이라 달리기 자세에 그대로 더하면 이미 접힌 무릎이 180도 가까이 꺾인다
	LandAdditiveAlpha = 1.f - FMath::Clamp(Speed, 0.f, 1.f);

	UpdateStride(DeltaSeconds, Velocity.Size2D());
	UpdateRunStart(DeltaSeconds, Velocity.Size2D());
	UpdateNonCombatStop(DeltaSeconds, Character);
	UpdateFootIK(DeltaSeconds, Character);
}

void UWHAnimInstance::UpdateNonCombatStop(float DeltaSeconds, const ACharacter* Character)
{
	const bool bJustReleased = bPrevHasAcceleration && !bHasAcceleration;
	const bool bJustPressed = !bPrevHasAcceleration && bHasAcceleration;
	bPrevHasAcceleration = bHasAcceleration;

	// 락온 이동은 자체 정지 모션(락온 상태 머신)을 쓴다. 단 질주를 멈출 땐 락온이 아닐 때처럼 질주 정지 모션을 튼다
	// (몽타주 루트 모션 동안엔 몸이 대상 쪽으로 돌지 않아 감속하며 미끄러지지 않는다)
	if (bLockOnStrafe && !bSprinting && !bPrevSprinting)
	{
		return;
	}

	// 서버와 조종하는 클라이언트만 튼다. 다른 플레이어 화면은 루트 모션 몽타주 복제로 따라온다
	if (Character->GetLocalRole() == ROLE_SimulatedProxy || !NonCombatStopMontage || !NonCombatStopMirrorMontage)
	{
		return;
	}

	// 다시 누른 순간에만 끊는다. 서버는 RPC가 입력 끊긴 이동보다 먼저 올 수 있어 가속 중이라는 것만으로 끊으면 안 된다
	if (bJustPressed)
	{
		for (UAnimMontage* Montage : { NonCombatStopMontage.Get(), NonCombatStopMirrorMontage.Get(), NonCombatSprintStopMontage.Get(), NonCombatSprintStopRMontage.Get() })
		{
			if (Montage && Montage_IsPlaying(Montage))
			{
				Montage_Stop(NonCombatStopCancelBlend, Montage);
			}
		}
		return;
	}

	// 멈춤·급회전 중 점프하면 끊는다 (몽타주가 점프 모션을 덮고, 급회전은 루트 모션이 공중 이동도 덮어쓴다). 대쉬·공격은 같은 슬롯 몽타주라 알아서 끊는다
	if (bFalling || Character->bPressedJump)
	{
		for (UAnimMontage* Montage : { NonCombatStopMontage.Get(), NonCombatStopMirrorMontage.Get(), NonCombatSprintStopMontage.Get(),
			NonCombatSprintStopRMontage.Get(), NonCombatSprintTurnMontage.Get(), NonCombatSprintTurnRMontage.Get() })
		{
			if (Montage && Montage_IsPlaying(Montage))
			{
				Montage_Stop(NonCombatStopCancelBlend, Montage);
			}
		}
	}

	// 질주 중 진행 방향 반대쪽(NonCombatSprintTurnAngle 이상)으로 누르면 급회전. 앞부분이 질주 멈춤과 같아 위상 계산도 같다
	bool bTurn = false;
	if (!bJustReleased && bHasAcceleration && (bSprinting || bPrevSprinting) && NonCombatSprintTurnMontage && NonCombatSprintTurnRMontage)
	{
		const FVector2D Input(Character->GetCharacterMovement()->GetCurrentAcceleration());
		const FVector2D Move(Character->GetCharacterMovement()->Velocity);
		bTurn = !Input.IsNearlyZero() && !Move.IsNearlyZero()
			&& FVector2D::DotProduct(Input.GetSafeNormal(), Move.GetSafeNormal()) <= FMath::Cos(FMath::DegreesToRadians(NonCombatSprintTurnAngle));
	}

	// 위상은 본인 클라이언트의 달리기 기준으로 고르고 서버에 그대로 보낸다
	if ((!bJustReleased && !bTurn) || !bOnGround || IsAnyMontagePlaying() || !Character->IsLocallyControlled())
	{
		return;
	}

	if (GetCurrentStateName(GetStateMachineIndex(TEXT("GroundStance"))) != TEXT("Run"))
	{
		return;
	}
	const FName MachineName = TEXT("NC_RunStartSM");
	const int32 MachineIndex = GetStateMachineIndex(MachineName);
	const FBakedAnimationStateMachine* Machine = GetStateMachineInstanceDesc(MachineName);
	if (!Machine)
	{
		return;
	}
	const FName RunState = GetCurrentStateName(MachineIndex);
	const int32 StateIndex = Machine->FindStateIndex(RunState);
	float RunTime = GetRelevantAnimTime(MachineIndex, StateIndex);
	float LoopLength = GetRelevantAnimLength(MachineIndex, StateIndex);
	// 출발 모션은 NonCombatRunStartLoopTime 만큼 앞당기면 달리기 루프와 같은 위상
	if (RunState == TEXT("NCStart"))
	{
		if (RunTime < NonCombatRunStartStopMinTime)
		{
			return;
		}
		RunTime -= NonCombatRunStartLoopTime;
		LoopLength -= NonCombatRunStartLoopTime;
	}
	if (LoopLength <= KINDA_SMALL_NUMBER)
	{
		return;
	}

	// 이번 프레임만큼 진행한 달리기 위치와 같은 자세인 지점 중 감속에 가장 가까운 곳. 반전본(질주는 R)은 반 바퀴 어긋난 자세
	const bool bSprint = bTurn || ((bSprinting || bPrevSprinting) && NonCombatSprintStopMontage && NonCombatSprintStopRMontage);
	// 질주 멈춤 앞부분은 루프를 LeadRate로 튼 동작이라 루프 시간으로 계산하고 몽타주 시간으로 되돌린다
	const float LeadRate = bSprint && NonCombatSprintStopLeadRate > 0.f ? NonCombatSprintStopLeadRate : 1.f;
	const float Latest = bSprint ? NonCombatSprintStopLatestEntry * LeadRate : NonCombatStopLatestEntry;
	RunTime += DeltaSeconds * RunPlayRate;
	auto LatestEntry = [Latest, RunTime, LoopLength](float Offset)
	{
		const float Phase = FMath::Fmod(FMath::Fmod(RunTime - Offset, LoopLength) + LoopLength, LoopLength);
		return FMath::Max(Phase + FMath::FloorToFloat((Latest - Phase) / LoopLength) * LoopLength, 0.f);
	};
	const float Entry = LatestEntry(bSprint ? NonCombatSprintStopPhase.X : 0.f);
	const float MirrorEntry = LatestEntry(bSprint ? NonCombatSprintStopPhase.Y : NonCombatStopMirrorPhase);
	bool bMirror = MirrorEntry > Entry;
	float StartLoopTime = FMath::Max(Entry, MirrorEntry);
	// 질주는 다음 디딤까지 기다리는 것보다 방금 지나간 다른 발 디딤이 더 가까우면 그 발로 바로 브레이크를 건다 (기다림·어긋남 모두 반 걸음의 절반 이하).
	// 어긋난 자세는 몽타주 관성화 블렌드 인이 메운다
	if (bSprint)
	{
		const float Wait = Latest - StartLoopTime;
		const float Passed = FMath::Min(Entry, MirrorEntry) + LoopLength - Latest;
		if (Passed < Wait)
		{
			bMirror = !bMirror;
			StartLoopTime = Latest;
		}
	}
	const float StartTime = StartLoopTime / LeadRate;
	const float StopRate = bSprint && NonCombatSprintStopLeadSpeed > 0.f
		? FMath::Max(FMath::Max(GroundSpeedCm, PrevGroundSpeed) / NonCombatSprintStopLeadSpeed, 0.1f) : RunPlayRate;
	AWHCharacter* WHCharacter = Character->HasAuthority() ? nullptr : Cast<AWHCharacter>(TryGetPawnOwner());
	if (bTurn)
	{
		// 이동 방향 회전이 이번 프레임에 이미 입력 쪽으로 돌기 시작했다. 루트 모션 회전은 몸 방향 기준이라 진행 방향으로 되돌려 정확히 반대로 돌게 한다
		if (ACharacter* Owner = Cast<ACharacter>(TryGetPawnOwner()))
		{
			Owner->SetActorRotation(FRotator(0.f, Character->GetCharacterMovement()->Velocity.Rotation().Yaw, 0.f));
		}
		PlaySprintTurn(bMirror, StopRate, StartTime);
		if (WHCharacter)
		{
			WHCharacter->ServerPlaySprintTurn(bMirror, StopRate, StartTime);
		}
		return;
	}
	PlayNonCombatStop(bMirror, bSprint, StopRate, StartTime);
	if (WHCharacter)
	{
		WHCharacter->ServerPlayNonCombatStop(bMirror, bSprint, StopRate, StartTime);
	}
}

void UWHAnimInstance::UpdateRunStart(float DeltaSeconds, float GroundSpeed)
{
	const FName MachineName = TEXT("NC_RunStartSM");
	const FName StartState = TEXT("NCStart");
	const int32 MachineIndex = GetStateMachineIndex(MachineName);
	const FBakedAnimationStateMachine* Machine = GetStateMachineInstanceDesc(MachineName);
	const bool bInRun = Machine && bOnGround && GetCurrentStateName(GetStateMachineIndex(TEXT("GroundStance"))) == TEXT("Run");
	const bool bStarting = bInRun && GetCurrentStateName(MachineIndex) == StartState;

	// 달리기에 들어가기 전 속도로 출발 모션을 쓸지 정하고, 출발 중에는 그대로 둔다
	if (!bStarting)
	{
		bSkipRunStart = GroundSpeed > NonCombatRunStartMaxSpeed;
		bRunStartDone = bSkipRunStart;
		// 달리기 루프에서만 1(질주 루프는 0). 출발 중에 달리기를 벗어나면(짧게 눌렀다 뗌) 빠지는 동안 그대로 둔다. 바로 1로 올리면 한 프레임에 허벅지가 바깥으로 튄다
		if (bInRun)
		{
			RunKneeOutAlpha = SprintKneeOutBlendTime > 0.f
				? FMath::FInterpConstantTo(RunKneeOutAlpha, bSprinting ? 0.f : 1.f, DeltaSeconds, 1.f / SprintKneeOutBlendTime)
				: (bSprinting ? 0.f : 1.f);
		}
		return;
	}

	// 이번 프레임에 출발 모션 끝(= 루프 처음 자세)을 넘으면 루프로
	const int32 StateIndex = Machine->FindStateIndex(StartState);
	const float StartTime = GetRelevantAnimTime(MachineIndex, StateIndex);
	bRunStartDone = bSkipRunStart || StartTime + DeltaSeconds * RunPlayRate >= GetRelevantAnimLength(MachineIndex, StateIndex);
	RunKneeOutAlpha = bSkipRunStart ? 1.f : FMath::GetMappedRangeValueClamped(NonCombatRunStartKneeOutRange, FVector2D(0.f, 1.f), StartTime);
}

void UWHAnimInstance::PlayNonCombatStop(bool bMirror, bool bSprint, float PlayRate, float StartTime)
{
	UAnimMontage* Montage = bSprint ? (bMirror ? NonCombatSprintStopRMontage : NonCombatSprintStopMontage)
		: (bMirror ? NonCombatStopMirrorMontage : NonCombatStopMontage);
	if (Montage)
	{
		Montage_Play(Montage, PlayRate, EMontagePlayReturnType::MontageLength, StartTime);
	}
}

void UWHAnimInstance::PlaySprintTurn(bool bMirror, float PlayRate, float StartTime)
{
	if (UAnimMontage* Montage = bMirror ? NonCombatSprintTurnRMontage : NonCombatSprintTurnMontage)
	{
		Montage_Play(Montage, PlayRate, EMontagePlayReturnType::MontageLength, StartTime);
	}
}

void UWHAnimInstance::UpdateStride(float DeltaSeconds, float GroundSpeed)
{
	float TargetPlayRate = 1.f;
	float TargetStride = 1.f;
	// 달리기 루프 중에만 맞춘다. 정지·착지·몽타주는 원래 모션 그대로
	// 락온 조그는 재생 속도를 건드리지 않고(배속처럼 보임) 보폭만 이동 방향으로 늘린다
	const float AnimSpeed = bLockOnStrafe ? LockOnJogAnimSpeed : (bSprinting ? NonCombatSprintAnimSpeed : NonCombatRunAnimSpeed);
	if (bOnGround && bHasAcceleration && !IsAnyMontagePlaying() && AnimSpeed > 0.f && GroundSpeed > KINDA_SMALL_NUMBER)
	{
		const float Ratio = GroundSpeed / AnimSpeed;
		TargetPlayRate = bLockOnStrafe ? 1.f : FMath::Clamp(FMath::Sqrt(Ratio), RunPlayRateRange.X, RunPlayRateRange.Y);
		TargetStride = FMath::Clamp(Ratio / TargetPlayRate, StrideScaleRange.X, StrideScaleRange.Y);
	}
	RunPlayRate = FMath::FInterpTo(RunPlayRate, TargetPlayRate, DeltaSeconds, StrideInterpSpeed);
	StrideScale = FMath::FInterpTo(StrideScale, TargetStride, DeltaSeconds, StrideInterpSpeed);

	// 몸 기준 MoveDirection(0 앞, +90 오른쪽) → 컴포넌트 공간 (+Y 앞, +X 왼쪽: 조그 L 루트가 +X)
	const float DirRad = FMath::DegreesToRadians(MoveDirection);
	const FVector TargetDirection = bLockOnStrafe ? FVector(-FMath::Sin(DirRad), FMath::Cos(DirRad), 0.f) : FVector(0.f, 1.f, 0.f);
	StrideDirection = FMath::VInterpTo(StrideDirection, TargetDirection, DeltaSeconds, StrideInterpSpeed).GetSafeNormal(KINDA_SMALL_NUMBER, TargetDirection);
}

void UWHAnimInstance::UpdateFootIK(float DeltaSeconds, const ACharacter* Character)
{
	// 보이는 쪽만 바꾸는 보정이라 서버에서는 계산하지 않는다
	if (GetWorld()->GetNetMode() == NM_DedicatedServer)
	{
		return;
	}

	// 회피/스킬 몽타주는 발 위치가 모션에 정해져 있어 IK를 끈다.
	// 비전투 멈춤은 이동 모션이라 켜 둔다 (끄면 골반이 올라가고 무릎이 벌어졌다가 대기에서 다시 모인다)
	bool bMontageBlocksIK = false;
	for (const FAnimMontageInstance* Instance : MontageInstances)
	{
		bMontageBlocksIK |= Instance && Instance->Montage != NonCombatStopMontage && Instance->Montage != NonCombatStopMirrorMontage
			&& Instance->Montage != NonCombatSprintStopMontage && Instance->Montage != NonCombatSprintStopRMontage
			&& Instance->Montage != NonCombatSprintTurnMontage && Instance->Montage != NonCombatSprintTurnRMontage;
	}
	const bool bEnable = bOnGround && !bMontageBlocksIK;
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

	// 캡슐 바닥에서 바닥 간격(이동 컴포넌트가 띄워 두는 ~2cm)을 뺀 높이가 평지. 안 빼면 평지에서도 골반을 내려 무릎이 안쪽으로 모인다.
	// 발목의 수평 위치에서 위아래로 쏜다
	const FFindFloorResult& Floor = Character->GetCharacterMovement()->CurrentFloor;
	const float GroundZ = Character->GetActorLocation().Z - Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight()
		- (Floor.bBlockingHit ? Floor.FloorDist : 0.f);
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

#include "WHLockOnComponent.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemInterface.h"
#include "Blueprint/UserWidget.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/WidgetComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "WH/Boss/WHBossMonsterBase.h"
#include "WH/Combat/WHCombatMessageTypes.h"
#include "WH/Core/Message/WHMessageTags.h"
#include "WH/Monster/Boss/Lich/PhaseTwo/WHLichLifeVessel.h"
#include "WH/Monster/WHMonsterCharacterBase.h"
#include "WH/PCG/Environment/Breakables/WHBreakableProp.h"
#include "WH/UI/InGame/WHLockOnMarkerWidget.h"
#include "Components/StaticMeshComponent.h"
#include "Net/UnrealNetwork.h"
#include "WH/Characters/WHCharacter.h"

const FName UWHLockOnComponent::TargetAnchorTag(TEXT("WHLockOnAnchor"));

UWHLockOnComponent::UWHLockOnComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	// 카메라 팔(PostPhysics)이 이번 프레임 컨트롤 회전을 쓰기 전에 돌린다
	PrimaryComponentTick.TickGroup = TG_PrePhysics;
	SetIsReplicatedByDefault(true);

	MarkerWidgetClass = UWHLockOnMarkerWidget::StaticClass();
}

void UWHLockOnComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	HideMarker();
	Super::EndPlay(EndPlayReason);
}

bool UWHLockOnComponent::IsLockableActor(const AActor* Actor)
{
	if (!IsValid(Actor))
	{
		return false;
	}

	if (const auto* Vessel = Cast<AWHLichLifeVessel>(Actor))
	{
		return !Vessel->bBroken;
	}

	if (const AWHMonsterCharacterBase* Monster = Cast<AWHMonsterCharacterBase>(Actor))
	{
		return !Monster->IsDead();
	}

	if (const AWHBossMonsterBase* Boss = Cast<AWHBossMonsterBase>(Actor))
	{
		const UAbilitySystemComponent* ASC = Boss->GetAbilitySystemComponent();
		const FGameplayTag DeadTag = FGameplayTag::RequestGameplayTag(TEXT("State.Debuff.Dead"), false);
		return !(ASC && DeadTag.IsValid() && ASC->HasMatchingGameplayTag(DeadTag));
	}

	// 파괴 가능한 오브젝트(오두막 등): 부서지기 전까지 몬스터처럼 취급 (bBroken은 모두에게 복제)
	if (const AWHBreakableProp* Prop = Cast<AWHBreakableProp>(Actor))
	{
		return !Prop->bBroken;
	}

	return false;
}

AActor* UWHLockOnComponent::GetLockTarget() const
{
	AActor* Target = LockTarget.Get();
	return IsLockableActor(Target) ? Target : nullptr;
}

APlayerController* UWHLockOnComponent::GetLocalController() const
{
	const APawn* Pawn = Cast<APawn>(GetOwner());
	APlayerController* PC = Pawn ? Cast<APlayerController>(Pawn->GetController()) : nullptr;
	return PC && PC->IsLocalController() ? PC : nullptr;
}

void UWHLockOnComponent::ToggleLockOn()
{
	if (!GetLocalController())
	{
		return;
	}

	SetLockTarget(LockTarget.IsValid() ? nullptr : FindInitialTarget());
}

void UWHLockOnComponent::SwitchTarget(float Direction)
{
	const APlayerController* PC = GetLocalController();
	AActor* Current = GetLockTarget();
	if (!PC || !PC->PlayerCameraManager || !Current || FMath::IsNearlyZero(Direction))
	{
		return;
	}

	// 카메라에서 본 지금 대상의 방향을 기준으로, 그쪽(오른쪽 = Yaw 증가)에서 가장 덜 돌아간 적
	const FVector CameraLocation = PC->PlayerCameraManager->GetCameraLocation();
	const float CurrentYaw = (GetTargetPoint(Current) - CameraLocation).Rotation().Yaw;

	TArray<AActor*> Candidates;
	GatherCandidates(Candidates);

	AActor* Best = nullptr;
	float BestDelta = TNumericLimits<float>::Max();
	for (AActor* Candidate : Candidates)
	{
		if (Candidate == Current)
		{
			continue;
		}

		const float Delta = FMath::FindDeltaAngleDegrees(CurrentYaw, (GetTargetPoint(Candidate) - CameraLocation).Rotation().Yaw);
		if (Delta * Direction > 0.f && FMath::Abs(Delta) < BestDelta)
		{
			BestDelta = FMath::Abs(Delta);
			Best = Candidate;
		}
	}

	if (Best)
	{
		SetLockTarget(Best, Direction > 0.f ? 1 : -1);
	}
}

void UWHLockOnComponent::SetLockTarget(AActor* NewTarget, int32 SwitchDirection)
{
	AActor* PreviousTarget = LockTarget.Get();
	if (!PreviousTarget || !NewTarget || PreviousTarget == NewTarget)
	{
		SwitchDirection = 0;
	}
	LockTarget = NewTarget;
	bTrackingCamera = false;

	if (NewTarget)
	{
		LastTargetLocation = GetTargetPoint(NewTarget);
		LastSeenTime = GetWorld()->GetTimeSeconds();
		ShowMarker(NewTarget);
	}
	else
	{
		HideMarker();
	}

	SetComponentTickEnabled(NewTarget != nullptr);

	if (!GetOwner()->HasAuthority())
	{
		Server_SetLockTarget(NewTarget, SwitchDirection);
	}
	else
	{
		OnServerLockTargetChanged();
		BroadcastLockOnChanged(SwitchDirection);
	}
}

void UWHLockOnComponent::Server_SetLockTarget_Implementation(AActor* NewTarget, int32 SwitchDirection)
{
	AActor* PreviousTarget = LockTarget.Get();
	LockTarget = IsLockableActor(NewTarget) ? NewTarget : nullptr;
	if (!PreviousTarget || !LockTarget.IsValid() || PreviousTarget == LockTarget.Get())
	{
		SwitchDirection = 0;
	}
	OnServerLockTargetChanged();
	BroadcastLockOnChanged(SwitchDirection);
}

void UWHLockOnComponent::OnServerLockTargetChanged()
{
	bReplicatedLockedOn = LockTarget.IsValid();
	if (bReplicatedLockedOn)
	{
		if (AWHCharacter* Character = Cast<AWHCharacter>(GetOwner()))
		{
			Character->EnterCombatState();
		}
	}
}

bool UWHLockOnComponent::IsLockedOnForAnimation() const
{
	const APawn* Pawn = Cast<APawn>(GetOwner());
	return Pawn && Pawn->GetLocalRole() == ROLE_SimulatedProxy ? bReplicatedLockedOn : IsLockedOn();
}

void UWHLockOnComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(UWHLockOnComponent, bReplicatedLockedOn, COND_SkipOwner);
}

void UWHLockOnComponent::BroadcastLockOnChanged(int32 SwitchDirection) const
{
	FWHLockOnChangedMessageStruct Message;
	Message.Owner = GetOwner();
	Message.Target = LockTarget.Get();
	Message.SwitchDirection = SwitchDirection;
	WHMessageTags::Broadcast(this, WHMessageTags::Combat_LockOnChanged, Message);
}

void UWHLockOnComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	if (!GetLocalController())
	{
		SetComponentTickEnabled(false);
		return;
	}

	AActor* Target = GetLockTarget();

	// 3. 대상이 죽으면 그 자리 근처 적으로 옮기고, 없으면 푼다
	if (!Target)
	{
		SetLockTarget(FindNearestTo(LastTargetLocation, LockTarget.Get()));
		return;
	}

	const FVector TargetPoint = GetTargetPoint(Target);
	const float BreakDistance = MaxLockDistance * MaxDistanceBreakScale;
	if (FVector::DistSquared(GetOwner()->GetActorLocation(), TargetPoint) > FMath::Square(BreakDistance))
	{
		SetLockTarget(nullptr);
		return;
	}

	// 4. 순간이동·고속 이동·높은 점프로 카메라가 따라가기 전에 화면 밖으로 나가면 푼다
	if (!IsOnScreen(Target))
	{
		SetLockTarget(nullptr);
		return;
	}

	// 5. 벽 뒤로 숨어도 잠시 유지
	const float Now = GetWorld()->GetTimeSeconds();
	if (HasLineOfSight(Target))
	{
		LastSeenTime = Now;
	}
	else if (Now - LastSeenTime > LostSightGraceTime)
	{
		SetLockTarget(nullptr);
		return;
	}

	if (MarkerComponent && MarkerComponent->GetAttachParent() == Target->GetRootComponent())
	{
		if (auto* Anchor = Target->FindComponentByTag<USceneComponent>(TargetAnchorTag))
			MarkerComponent->AttachToComponent(Anchor, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
	}
	LastTargetLocation = TargetPoint;
	TrackCamera(DeltaTime);
}

void UWHLockOnComponent::TrackCamera(float DeltaTime)
{
	APlayerController* PC = GetLocalController();
	const AActor* Target = GetLockTarget();
	if (!PC || !PC->PlayerCameraManager || !Target)
	{
		return;
	}

	// 7. 화면 중앙에서 일정 각도를 벗어나면 그때부터 따라가고, 중앙 가까이 돌아오면 멈춘다
	const APlayerCameraManager* Camera = PC->PlayerCameraManager;
	// 카메라 위치가 아니라 캐릭터 기준으로 각도를 잡는다 (카메라는 피치에 따라 움직여서 기준이 되면 계속 가팔라진다)
	const FVector Pivot = GetOwner()->GetActorLocation();
	FRotator Desired = (GetTargetPoint(Target) - Pivot).Rotation();
	Desired.Pitch = FMath::Clamp(Desired.Pitch + CameraPitchOffset,
		FMath::Max(LockPitchMin, Camera->ViewPitchMin), FMath::Min(LockPitchMax, Camera->ViewPitchMax));
	Desired.Roll = 0.f;

	const float OffAngle = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(
		FVector::DotProduct(Camera->GetCameraRotation().Vector(), Desired.Vector()), -1.f, 1.f)));

	if (!bTrackingCamera && OffAngle > CameraDeadZoneAngle)
	{
		bTrackingCamera = true;
	}
	else if (bTrackingCamera && OffAngle < CameraRecenterAngle)
	{
		bTrackingCamera = false;
	}

	if (bTrackingCamera)
	{
		PC->SetControlRotation(FMath::RInterpTo(PC->GetControlRotation(), Desired, DeltaTime, CameraTrackSpeed));
	}
}

FVector UWHLockOnComponent::GetTargetPoint(const AActor* Target)
{
	if (const auto* Anchor = Target->FindComponentByTag<USceneComponent>(TargetAnchorTag))
	{
		return Anchor->GetComponentLocation();
	}
	if (const auto* Vessel = Cast<AWHLichLifeVessel>(Target); Vessel && Vessel->Crystal)
	{
		return Vessel->Crystal->Bounds.Origin;
	}

	// 프롭은 피벗이 바닥일 수 있어 메시 중심을 본다 (가림 판정이 땅에 막히지 않게)
	if (const AWHBreakableProp* Prop = Cast<AWHBreakableProp>(Target))
	{
		if (Prop->PropMesh)
		{
			return Prop->PropMesh->Bounds.Origin;
		}
	}
	return Target->GetActorLocation();
}

bool UWHLockOnComponent::IsOnScreen(const AActor* Target) const
{
	const APlayerController* PC = GetLocalController();
	FVector2D ScreenPosition;
	if (!PC || !PC->ProjectWorldLocationToScreen(GetTargetPoint(Target), ScreenPosition, true))
	{
		return false;
	}

	int32 SizeX = 0;
	int32 SizeY = 0;
	PC->GetViewportSize(SizeX, SizeY);
	return ScreenPosition.X >= 0.f && ScreenPosition.Y >= 0.f && ScreenPosition.X <= SizeX && ScreenPosition.Y <= SizeY;
}

bool UWHLockOnComponent::HasLineOfSight(const AActor* Target) const
{
	const APlayerController* PC = GetLocalController();
	if (!PC || !PC->PlayerCameraManager)
	{
		return false;
	}

	// 벽·지형(WorldStatic)만 가린다. 다른 몬스터·투사체는 가리지 않는다
	FCollisionQueryParams Params(SCENE_QUERY_STAT(WHLockOnSight), false, GetOwner());
	Params.AddIgnoredActor(Target);
	return !GetWorld()->LineTraceTestByObjectType(PC->PlayerCameraManager->GetCameraLocation(), GetTargetPoint(Target),
		FCollisionObjectQueryParams(ECC_WorldStatic), Params);
}

void UWHLockOnComponent::GatherCandidates(TArray<AActor*>& OutCandidates) const
{
	FCollisionQueryParams Params(SCENE_QUERY_STAT(WHLockOnGather), false, GetOwner());
	TArray<FOverlapResult> Overlaps;
	GetWorld()->OverlapMultiByObjectType(Overlaps, GetOwner()->GetActorLocation(), FQuat::Identity,
		FCollisionObjectQueryParams(ECC_Pawn), FCollisionShape::MakeSphere(MaxLockDistance), Params);

	for (const FOverlapResult& Overlap : Overlaps)
	{
		AActor* Actor = Overlap.GetActor();
		// 6. 벽 뒤에 있어 안 보이는 적은 걸 수 없다
		if (IsLockableActor(Actor) && !OutCandidates.Contains(Actor) && IsOnScreen(Actor) && HasLineOfSight(Actor))
		{
			OutCandidates.Add(Actor);
		}
	}
}

AActor* UWHLockOnComponent::FindInitialTarget() const
{
	const APlayerController* PC = GetLocalController();
	if (!PC || !PC->PlayerCameraManager)
	{
		return nullptr;
	}

	TArray<AActor*> Candidates;
	GatherCandidates(Candidates);

	// 8. 화면 정면 원뿔 안에서 가장 가까운 적. 원뿔 안에 없으면 화면 중앙에 가장 가까운 적
	const FVector CameraLocation = PC->PlayerCameraManager->GetCameraLocation();
	const FVector CameraForward = PC->PlayerCameraManager->GetCameraRotation().Vector();
	const float ConeCos = FMath::Cos(FMath::DegreesToRadians(AcquireConeAngle));
	const FVector OwnerLocation = GetOwner()->GetActorLocation();

	AActor* BestInCone = nullptr;
	float BestDistanceSq = TNumericLimits<float>::Max();
	AActor* BestByAngle = nullptr;
	float BestCos = -2.f;
	for (AActor* Candidate : Candidates)
	{
		const FVector Point = GetTargetPoint(Candidate);
		const float Cos = FVector::DotProduct(CameraForward, (Point - CameraLocation).GetSafeNormal());
		if (Cos >= ConeCos)
		{
			const float DistanceSq = FVector::DistSquared(OwnerLocation, Point);
			if (DistanceSq < BestDistanceSq)
			{
				BestDistanceSq = DistanceSq;
				BestInCone = Candidate;
			}
		}
		if (Cos > BestCos)
		{
			BestCos = Cos;
			BestByAngle = Candidate;
		}
	}

	return BestInCone ? BestInCone : BestByAngle;
}

AActor* UWHLockOnComponent::FindNearestTo(const FVector& Location, const AActor* Exclude) const
{
	TArray<AActor*> Candidates;
	GatherCandidates(Candidates);

	AActor* Best = nullptr;
	float BestDistanceSq = FMath::Square(AutoSwitchRadius);
	for (AActor* Candidate : Candidates)
	{
		const float DistanceSq = FVector::DistSquared(Location, GetTargetPoint(Candidate));
		if (Candidate != Exclude && DistanceSq <= BestDistanceSq)
		{
			BestDistanceSq = DistanceSq;
			Best = Candidate;
		}
	}
	return Best;
}

void UWHLockOnComponent::ShowMarker(AActor* Target)
{
	if (!MarkerWidgetClass || !Target->GetRootComponent())
	{
		return;
	}

	if (!MarkerComponent)
	{
		MarkerComponent = NewObject<UWidgetComponent>(GetOwner(), TEXT("LockOnMarker"));
		MarkerComponent->SetWidgetSpace(EWidgetSpace::Screen);
		MarkerComponent->SetWidgetClass(MarkerWidgetClass);
		MarkerComponent->SetDrawSize(MarkerDrawSize);
		MarkerComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		MarkerComponent->RegisterComponent();
	}

	MarkerComponent->AttachToComponent(Target->GetRootComponent(), FAttachmentTransformRules::SnapToTargetNotIncludingScale);
	MarkerComponent->SetRelativeLocation(FVector(0.f, 0.f, MarkerHeightOffset));
	if (auto* Anchor = Target->FindComponentByTag<USceneComponent>(TargetAnchorTag))
	{
		MarkerComponent->AttachToComponent(Anchor, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
	}
	else if (Target->IsA<AWHLichLifeVessel>())
	{
		MarkerComponent->SetWorldLocation(GetTargetPoint(Target));
	}
	else if (Cast<AWHBreakableProp>(Target))
	{
		// 프롭은 움직이지 않으니 메시 중심에 한 번 맞춰 둔다
		MarkerComponent->SetWorldLocation(GetTargetPoint(Target) + FVector(0.f, 0.f, MarkerHeightOffset));
	}
	MarkerComponent->SetVisibility(true);
}

void UWHLockOnComponent::HideMarker()
{
	if (MarkerComponent)
	{
		MarkerComponent->SetVisibility(false);
		MarkerComponent->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
	}
}

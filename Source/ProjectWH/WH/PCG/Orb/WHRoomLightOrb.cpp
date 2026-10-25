//WHRoomLightOrb.cpp

#include "WHRoomLightOrb.h"

#include "Components/SceneComponent.h"
#include "Components/SplineComponent.h"
#include "Engine/World.h"
#include "Components/SphereComponent.h"
#include "GameFramework/PlayerState.h"
#include "WH/PCG/WHRoomComponent.h"
#include "WH/PCG/WHRoomMonsterSpawnerComponent.h"
#include "GameFramework/GameStateBase.h"
#include "Net/UnrealNetwork.h"
#include "AbilitySystemComponent.h"
#include "GameplayEffectTypes.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "WH/AbilitySystem/Attribute/WHCharacterAttributeSet.h"
#include "WH/Characters/WHCharacter.h"
#include "WH/Monster/WHMonsterCharacterBase.h"
#include "Components/BoxComponent.h"
#include "Components/ChildActorComponent.h"
#include "AbilitySystemGlobals.h"
#include "WH/PCG/RoomTraps/WHTrapDamageEffect.h"
#include "CollisionQueryParams.h"
#include "Engine/OverlapResult.h"
#include "WH/Combat/WHCombatStatics.h"
#include "TimerManager.h"


AWHRoomLightOrb::AWHRoomLightOrb()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.bStartWithTickEnabled = true;

    bReplicates = true;
    bAlwaysRelevant = true;

    // 액터 기준점은 방에 고정한다.
    // 이동 시각과 속도를 복제하여 구슬 묶음의 위치를 계산한다.
    SetReplicateMovement(false);

    OrbAnchorRoot =
        CreateDefaultSubobject<USceneComponent>(TEXT("OrbAnchorRoot"));

    SetRootComponent(OrbAnchorRoot);
    OrbAnchorRoot->SetMobility(EComponentMobility::Movable);

    MovingOrbRoot =
        CreateDefaultSubobject<USceneComponent>(TEXT("MovingOrbRoot"));

    MovingOrbRoot->SetupAttachment(OrbAnchorRoot);
    MovingOrbRoot->SetMobility(EComponentMobility::Movable);
    
    ActivationTrigger =
    CreateDefaultSubobject<USphereComponent>(TEXT("ActivationTrigger"));
    ActivationTrigger->SetupAttachment(MovingOrbRoot);
    ActivationTrigger->SetSphereRadius(80.f);
    ActivationTrigger->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    ActivationTrigger->SetCollisionResponseToAllChannels(ECR_Ignore);
    ActivationTrigger->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
    ActivationTrigger->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Overlap);
    ActivationTrigger->SetGenerateOverlapEvents(true);
    
        //레이저용 피해판정
    LaserHitBox = CreateDefaultSubobject<UBoxComponent>(TEXT("LaserHitBox"));
    LaserHitBox->SetupAttachment(MovingOrbRoot);
    LaserHitBox->SetBoxExtent(FVector(35.f, 35.f, 200.f));
    LaserHitBox->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    LaserHitBox->SetCollisionResponseToAllChannels(ECR_Ignore);
    LaserHitBox->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
    LaserHitBox->SetGenerateOverlapEvents(true);

    NetUpdateFrequency = 20.f;
    MinNetUpdateFrequency = 10.f;
    
    OrbAbilitySystem =
    CreateDefaultSubobject<UAbilitySystemComponent>(TEXT("OrbAbilitySystem"));
    OrbAbilitySystem->SetIsReplicated(true);
    OrbAbilitySystem->SetReplicationMode(
        EGameplayEffectReplicationMode::Minimal);

    OrbAttributes =
        CreateDefaultSubobject<UWHCharacterAttributeSet>(TEXT("OrbAttributes"));
}

void AWHRoomLightOrb::BeginPlay()
{
    Super::BeginPlay();

    OrbAbilitySystem->AddAttributeSetSubobject(OrbAttributes.Get());
    OrbAbilitySystem->InitAbilityActorInfo(this, this);

    ActivationTrigger->OnComponentBeginOverlap.AddDynamic(this, &AWHRoomLightOrb::OnActivationOverlap);
    
    LaserHitBox->OnComponentBeginOverlap.AddDynamic(this, &AWHRoomLightOrb::OnLaserBeginOverlap);

    LaserHitBox->SetCollisionEnabled(bLaserDealsDamage
            ? ECollisionEnabled::QueryOnly
            : ECollisionEnabled::NoCollision);

    if (HasAuthority())
    {
        bMovementActive = !bStartInactive;
        bBreakHandled = false;
        bOrbEndingPlay = false;

        const TWeakObjectPtr<AWHRoomLightOrb> WeakOrb(this);

        OrbAbilitySystem->GameplayEffectApplicationQueries.Add(
            FGameplayEffectApplicationQuery::CreateLambda(
                [WeakOrb](
                    const FActiveGameplayEffectsContainer& Container,
                    const FGameplayEffectSpec& Spec) -> bool
                {
                    const AWHRoomLightOrb* Orb = WeakOrb.Get();

                    // 파괴된 구슬이면 멤버 함수를 호출하지 않고 효과를 거부한다.
                    if (!IsValid(Orb))
                    {
                        return false;
                    }

                    return Orb->CanApplyOrbGameplayEffect(Container, Spec);
                }));

        CurrentHealth = FMath::Max(1.f, MaxHealth);

        OrbAttributes->InitMaxHealth(CurrentHealth);
        OrbAttributes->InitHealth(CurrentHealth);
        OrbAttributes->InitDefense(0.f);

        OrbAbilitySystem->GetGameplayAttributeValueChangeDelegate(
            UWHCharacterAttributeSet::GetHealthAttribute())
            .AddUObject(this, &AWHRoomLightOrb::HandleOrbHealthChanged);

        ReplicatedOrbLocation = GetOrbWorldLocation();
        bOrbLocationReady = true;
        PublishHealthView();
    }

    if (MovementMode == EWHLightOrbMovementMode::SplinePatrol)
    {
        FindPatrolSpline();
    }
    
    if (HasAuthority() && bDestroyOnRoomClear)
    {
        BindRoomClearCleanup();
    }
}

void AWHRoomLightOrb::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);

    DOREPLIFETIME(AWHRoomLightOrb, MovementMode);
    DOREPLIFETIME(AWHRoomLightOrb, PatrolSpeed);
    DOREPLIFETIME(AWHRoomLightOrb, InitialPatrolDistance);
    DOREPLIFETIME(AWHRoomLightOrb, OrbitStartServerTime);
    DOREPLIFETIME(AWHRoomLightOrb, bOrbitReady);
    DOREPLIFETIME(AWHRoomLightOrb, bMovementActive);
    DOREPLIFETIME(AWHRoomLightOrb, ReplicatedOrbLocation);
    DOREPLIFETIME(AWHRoomLightOrb, bOrbLocationReady);
    DOREPLIFETIME(AWHRoomLightOrb, CurrentHealth);
    DOREPLIFETIME(AWHRoomLightOrb, HealthView);
}

bool AWHRoomLightOrb::FindPatrolSpline()
{
    AActor* ParentRoom = GetParentActor();

    if (!IsValid(ParentRoom) || RouteComponentTag.IsNone())
    {
        return false;
    }

    TArray<USplineComponent*> Splines;
    ParentRoom->GetComponents<USplineComponent>(Splines);

    USplineComponent* FoundSpline = nullptr;
    int32 MatchCount = 0;

    for (USplineComponent* Spline : Splines)
    {
        if (IsValid(Spline)
            && Spline->ComponentHasTag(RouteComponentTag))
        {
            FoundSpline = Spline;
            ++MatchCount;
        }
    }

    // 어떤 경로를 사용할지 모호하지 않도록 정확히 하나만 허용한다.
    if (MatchCount != 1 || !IsValid(FoundSpline))
    {
        return false;
    }

    if (!FoundSpline->IsClosedLoop()
        || FoundSpline->GetSplineLength() <= KINDA_SMALL_NUMBER)
    {
        return false;
    }

    PatrolSpline = FoundSpline;
    MissingRouteSeconds = 0.f;

    return true;
}

void AWHRoomLightOrb::UpdateOrbMovement(float DeltaSeconds)
{
    
    if (MovementMode == EWHLightOrbMovementMode::FollowPlayer
    || MovementMode == EWHLightOrbMovementMode::FleePlayer
    || MovementMode == EWHLightOrbMovementMode::FollowMonster)
    {
        TickDynamicMovement(DeltaSeconds);
        return;
    }
    
    // 고정형은 배치된 위치를 유지한다.
    if (MovementMode == EWHLightOrbMovementMode::Stationary)
    {
        return;
    }

    if (!PatrolSpline.IsValid() && !FindPatrolSpline())
    {
        MissingRouteSeconds += DeltaSeconds;

        if (HasAuthority()
            && MissingRouteSeconds >= 2.f
            && !bRouteErrorLogged)
        {
            bRouteErrorLogged = true;

            UE_LOG(LogTemp, Error,
                TEXT("[WHRoomLightOrb] %s: Place this actor as a ")
                TEXT("room Child Actor. The parent room must contain ")
                TEXT("exactly one non-empty, closed spline with ")
                TEXT("Component Tag '%s'."),
                *GetName(),
                *RouteComponentTag.ToString());
        }

        return;
    }

    UWorld* World = GetWorld();
    AGameStateBase* GameState =
        World ? World->GetGameState() : nullptr;

    if (!IsValid(GameState))
    {
        return;
    }

    USplineComponent* Spline = PatrolSpline.Get();
    const float SplineLength = Spline->GetSplineLength();

    if (SplineLength <= KINDA_SMALL_NUMBER)
    {
        return;
    }

    // 시작 시각은 서버에서만 결정한다.
    if (HasAuthority() && !bOrbitReady)
    {
        OrbitStartServerTime =
            GameState->GetServerWorldTimeSeconds();

        bOrbitReady = true;
        ForceNetUpdate();
    }

    if (!bOrbitReady)
    {
        return;
    }

    const double ElapsedTime = FMath::Max(
        0.0,
        GameState->GetServerWorldTimeSeconds()
            - OrbitStartServerTime);

    const double TotalDistance =
        FMath::Max(0.f, InitialPatrolDistance)
        + ElapsedTime * FMath::Max(0.f, PatrolSpeed);

    const float DistanceOnSpline = static_cast<float>(
        FMath::Fmod(TotalDistance,
            static_cast<double>(SplineLength)));

    const FVector OrbLocation =
        Spline->GetLocationAtDistanceAlongSpline(
            DistanceOnSpline,
            ESplineCoordinateSpace::World);

    MovingOrbRoot->SetWorldLocation(OrbLocation);
}

FVector AWHRoomLightOrb::GetOrbWorldLocation() const
{
    return MovingOrbRoot
        ? MovingOrbRoot->GetComponentLocation()
        : GetActorLocation();
}

AActor* AWHRoomLightOrb::FindMovementTarget() const
{
    AActor* ParentRoom = GetParentActor();
    UWHRoomComponent* Room = ParentRoom
        ? ParentRoom->FindComponentByClass<UWHRoomComponent>()
        : nullptr;

    AActor* Nearest = nullptr;
    float BestDistanceSquared = TNumericLimits<float>::Max();

    auto Consider = [&](AActor* Candidate)
    {
        if (!IsValid(Candidate))
        {
            return;
        }

        const float DistanceSquared = FVector::DistSquared2D(
            GetOrbWorldLocation(), Candidate->GetActorLocation());

        if (DistanceSquared < BestDistanceSquared)
        {
            BestDistanceSquared = DistanceSquared;
            Nearest = Candidate;
        }
    };

    if (Room)
    {
        if (MovementMode == EWHLightOrbMovementMode::FollowMonster)
        {
            for (AActor* Monster : Room->GetLivingRoomMonsters())
            {
                Consider(Monster);
            }
        }
        else
        {
            for (APlayerState* Player : Room->GetPlayersInRoom())
            {
                Consider(Player ? Player->GetPawn() : nullptr);
            }
        }

        return Nearest;
    }

    UWorld* World = GetWorld();
    if (!World)
    {
        return nullptr;
    }

    if (MovementMode == EWHLightOrbMovementMode::FollowMonster)
    {
        for (TActorIterator<AWHMonsterCharacterBase> It(World); It; ++It)
        {
            if (!It->IsDead())
            {
                Consider(*It);
            }
        }
    }
    else
    {
        for (FConstPlayerControllerIterator It =
             World->GetPlayerControllerIterator(); It; ++It)
        {
            APlayerController* Controller = It->Get();
            AWHCharacter* Player = Controller
                ? Cast<AWHCharacter>(Controller->GetPawn())
                : nullptr;

            if (Player && !Player->IsDead())
            {
                Consider(Player);
            }
        }
    }

    return Nearest;
}

void AWHRoomLightOrb::TickDynamicMovement(float DeltaSeconds)
{
    if (!MovingOrbRoot)
    {
        return;
    }

    if (!HasAuthority())
    {
        // 서버가 복제한 구슬 위치를 화면에서 부드럽게 따라간다.
        if (bOrbLocationReady)
        {
            const FVector SmoothedLocation = FMath::VInterpTo(
                MovingOrbRoot->GetComponentLocation(),
                ReplicatedOrbLocation,
                DeltaSeconds,
                12.f);

            MovingOrbRoot->SetWorldLocation(SmoothedLocation);
        }
        return;
    }

    if (!bMovementActive)
    {
        return;
    }

    AActor* Target = FindMovementTarget();
    if (!Target)
    {
        return;
    }
    
    if (MovementMode == EWHLightOrbMovementMode::FollowPlayer
    && RailAxis != EWHLightOrbRailAxis::None)
    {
        const FTransform AnchorTransform =
            OrbAnchorRoot->GetComponentTransform();

        // 구체 기준 좌표로 바꾼다.
        // 방이 회전하면 구체의 레일 방향도 함께 회전한다.
        const FVector CurrentLocal =
            AnchorTransform.InverseTransformPositionNoScale(
                MovingOrbRoot->GetComponentLocation());

        const FVector TargetLocal =
            AnchorTransform.InverseTransformPositionNoScale(
                Target->GetActorLocation());

        const float Limit = FMath::Max(0.f, MaxTravelRadius);
        const float Speed = FMath::Max(0.f, MoveSpeed);

        FVector NextLocal = CurrentLocal;

        if (RailAxis == EWHLightOrbRailAxis::X)
        {
            const float DesiredX =
                FMath::Clamp(TargetLocal.X, -Limit, Limit);

            NextLocal.X = FMath::FInterpConstantTo(
                CurrentLocal.X,
                DesiredX,
                DeltaSeconds,
                Speed);
        }
        else
        {
            const float DesiredY =
                FMath::Clamp(TargetLocal.Y, -Limit, Limit);

            NextLocal.Y = FMath::FInterpConstantTo(
                CurrentLocal.Y,
                DesiredY,
                DeltaSeconds,
                Speed);
        }

        const FVector NextWorld =
            AnchorTransform.TransformPositionNoScale(NextLocal);

        MovingOrbRoot->SetWorldLocation(NextWorld);
        ReplicatedOrbLocation = NextWorld;
        return;
    }

    const FVector Current = MovingOrbRoot->GetComponentLocation();
    FVector Direction = Target->GetActorLocation() - Current;
    Direction.Z = 0.f;

    const float Distance = Direction.Size();

    if (MovementMode == EWHLightOrbMovementMode::FleePlayer)
    {
        if (Distance > FleeDetectionRadius || Distance < KINDA_SMALL_NUMBER)
        {
            return;
        }
        Direction *= -1.f;
    }
    else if (Distance <= StopDistance)
    {
        return;
    }

    FVector Next = Current
        + Direction.GetSafeNormal()
            * FMath::Max(0.f, MoveSpeed)
            * DeltaSeconds;

    // 구슬의 기본 높이를 유지한다.
    Next.Z = Current.Z;

    // 방 밖으로 끝없이 이동하지 않도록 최초 배치점 기준으로 제한한다.
    const FVector Anchor = OrbAnchorRoot->GetComponentLocation();
    FVector Offset = Next - Anchor;
    Offset.Z = 0.f;

    const float Radius = FMath::Max(0.f, MaxTravelRadius);
    if (Offset.SizeSquared() > FMath::Square(Radius))
    {
        Next = Anchor + Offset.GetSafeNormal() * Radius;
        Next.Z = Current.Z;
    }

    MovingOrbRoot->SetWorldLocation(Next);
    ReplicatedOrbLocation = MovingOrbRoot->GetComponentLocation();
}

void AWHRoomLightOrb::ActivateOrb()
{
    if (!HasAuthority() || bMovementActive)
    {
        return;
    }

    bMovementActive = true;
    ForceNetUpdate();
}

void AWHRoomLightOrb::OnActivationOverlap(
    UPrimitiveComponent* OverlappedComponent,
    AActor* OtherActor,
    UPrimitiveComponent* OtherComponent,
    int32 OtherBodyIndex,
    bool bFromSweep,
    const FHitResult& SweepResult)
{
    if (!HasAuthority() || !bEnableContactActivation || !bStartInactive
        || !IsValid(OtherActor) || OtherActor == this)
    {
        return;
    }

    if (ActivationActorClass
        && !OtherActor->IsA(ActivationActorClass))
    {
        return;
    }

    ActivateOrb();
}

float AWHRoomLightOrb::ApplyOrbDamage(float DamageAmount)
{
    if (!HasAuthority()
    || !bCanBeDestroyed
    || bBreakHandled
    || bBreakQueued
    || bOrbEndingPlay
    || IsActorBeingDestroyed()
    || !OrbAbilitySystem
    || !OrbAttributes
    || DamageAmount <= 0.f
    || !IsRoomBreakAllowed())
    {
        return 0.f;
    }

    const float AppliedDamage = FMath::Min(
        FMath::Max(0.f, OrbAttributes->GetHealth()),
        DamageAmount);

    if (AppliedDamage <= 0.f)
    {
        return 0.f;
    }

    OrbAbilitySystem->ApplyModToAttribute(
        UWHCharacterAttributeSet::GetHealthAttribute(),
        EGameplayModOp::Additive,
        -AppliedDamage);

    return AppliedDamage;
}

float AWHRoomLightOrb::TakeDamage(
    float DamageAmount,
    FDamageEvent const& DamageEvent,
    AController* EventInstigator,
    AActor* DamageCauser)
{
    return ApplyOrbDamage(DamageAmount);
}


UAbilitySystemComponent*
AWHRoomLightOrb::GetAbilitySystemComponent() const
{
    // Attribute replication resolves this interface even for indestructible or ending orbs.
    // Damage eligibility is enforced by ApplyOrbDamage and CanApplyOrbGameplayEffect.
    return OrbAbilitySystem.Get();
}

void AWHRoomLightOrb::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    // 다른 종료 처리보다 먼저 후속 효과를 차단한다.
    bOrbEndingPlay = true;
    
    GetWorldTimerManager().ClearTimer(OrbBreakTimerHandle);

    if (OrbAbilitySystem)
    {
        OrbAbilitySystem->GetGameplayAttributeValueChangeDelegate(
            UWHCharacterAttributeSet::GetHealthAttribute())
            .RemoveAll(this);
    }

    if (UWHRoomComponent* Room = CleanupRoom.Get())
    {
        Room->OnRoomStateChanged.RemoveAll(this);
    }

    CleanupRoom.Reset();
    
    Super::EndPlay(EndPlayReason);
}

void AWHRoomLightOrb::HandleOrbHealthChanged(const FOnAttributeChangeData& Data)
{
    if (!HasAuthority()
        || !bCanBeDestroyed
        || bBreakHandled
        || bBreakQueued
        || bOrbEndingPlay
        || IsActorBeingDestroyed())
    {
        return;
    }

    CurrentHealth = FMath::Clamp(
        Data.NewValue, 0.f, FMath::Max(1.f, MaxHealth));
    
    PublishHealthView();

    if (CurrentHealth <= 0.f && IsRoomBreakAllowed())
    {
        // 현재 GAS 피해 후처리가 끝날 때까지 구슬을 유지한다.
        // 추가 효과는 예약 상태를 검사하여 차단한다.
        bBreakQueued = true;

        OrbBreakTimerHandle =
            GetWorldTimerManager().SetTimerForNextTick(
                this,
                &AWHRoomLightOrb::BreakOrb);
    }
}

void AWHRoomLightOrb::BreakOrb()
{
    if (!HasAuthority()
    || bBreakHandled
    || !bBreakQueued
    || bOrbEndingPlay
    || IsActorBeingDestroyed())
    {
        return;
    }

    bBreakHandled = true;
    bBreakQueued = false;
    
    PublishHealthView();
    OnOrbBroken.Broadcast(this);

    // 파괴하기 전에 지정된 구슬의 이동을 시작시킨다.
    for (const TObjectPtr<AWHRoomLightOrb>& Entry : ActivateOnBreak)
    {
        AWHRoomLightOrb* TargetOrb = Entry.Get();

        if (IsValid(TargetOrb) && TargetOrb != this)
        {
            TargetOrb->ActivateOrb();
        }
    }
    
    AActor* ParentRoom = GetParentActor();

    if (IsValid(ParentRoom)
        && !DestroyRoomChildTagOnBreak.IsNone())
    {
        TArray<UChildActorComponent*> ChildActors;
        ParentRoom->GetComponents<UChildActorComponent>(ChildActors);

        for (UChildActorComponent* ChildComponent : ChildActors)
        {
            AActor* Child = ChildComponent
                ? ChildComponent->GetChildActor()
                : nullptr;

            if (IsValid(Child) && Child != this
                && Child->ActorHasTag(DestroyRoomChildTagOnBreak))
            {
                Child->Destroy();
            }
        }
    }

    if (bClearRoomOnBreak && IsValid(ParentRoom))
    {
        if (UWHRoomComponent* Room =
            ParentRoom->FindComponentByClass<UWHRoomComponent>())
        {
            if (bDespawnMonstersOnClear)
            {
                Room->ClearRoomAndDespawnMonsters();
            }
            else
            {
                Room->ClearRoom();
            }
        }
    }

    Destroy();
}

void AWHRoomLightOrb::OnLaserBeginOverlap(
    UPrimitiveComponent* OverlappedComponent,
    AActor* OtherActor,
    UPrimitiveComponent* OtherComponent,
    int32 OtherBodyIndex,
    bool bFromSweep,
    const FHitResult& SweepResult)
{
    ApplyLaserDamageOnce(OtherActor);
}

bool AWHRoomLightOrb::IsRoomBreakAllowed() const
{
    const bool bNeedsRoom =
        bClearRoomOnBreak
        || bRequireRoomMonstersDefeatedBeforeBreak;

    if (!bNeedsRoom)
    {
        return true;
    }

    AActor* ParentRoom = GetParentActor();

    const UWHRoomComponent* Room = IsValid(ParentRoom)
        ? ParentRoom->FindComponentByClass<UWHRoomComponent>()
        : nullptr;

    if (!Room
        || Room->GetRoomState() != EWHRoomStateType::Active)
    {
        return false;
    }

    if (bRequireRoomMonstersDefeatedBeforeBreak
        && !Room->GetLivingRoomMonsters().IsEmpty())
    {
        return false;
    }

    return true;
}

bool AWHRoomLightOrb::CanApplyOrbGameplayEffect(
    const FActiveGameplayEffectsContainer& Container,
    const FGameplayEffectSpec& Spec) const
{
    if (!HasAuthority()
        || !bCanBeDestroyed
        || bBreakHandled
        || bBreakQueued
        || bOrbEndingPlay
        || IsActorBeingDestroyed())
    {
        return false;
    }

    return IsRoomBreakAllowed();
}

void AWHRoomLightOrb::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);

    const FVector PreviousBoxLocation = LaserHitBox
        ? LaserHitBox->GetComponentLocation()
        : GetOrbWorldLocation();

    const bool bHadSplinePosition = bOrbitReady;

    UpdateOrbMovement(DeltaSeconds);

    // 스플라인 최초 배치는 이동 구간으로 판정하지 않는다.
    const bool bFirstSplinePlacement =
        MovementMode == EWHLightOrbMovementMode::SplinePatrol
        && !bHadSplinePosition;

    const FVector SweepStart =
        bFirstSplinePlacement && LaserHitBox
            ? LaserHitBox->GetComponentLocation()
            : PreviousBoxLocation;

    UpdateLaserDamage(SweepStart);
}

bool AWHRoomLightOrb::CanLaserDealDamage() const
{
    if (!HasAuthority()
        || !bLaserDealsDamage
        || bBreakHandled
        || !OrbAbilitySystem
        || !LaserHitBox
        || LaserDamage <= 0.f)
    {
        return false;
    }

    AActor* ParentRoom = GetParentActor();

    // TestArena에 단독 배치한 레이저도 시험할 수 있다.
    if (!ParentRoom)
    {
        return true;
    }

    const UWHRoomComponent* Room =
        ParentRoom->FindComponentByClass<UWHRoomComponent>();

    return Room
        && Room->GetRoomState() == EWHRoomStateType::Active;
}

void AWHRoomLightOrb::ApplyLaserDamageOnce(AActor* TargetActor)
{
    if (!CanLaserDealDamage())
    {
        return;
    }

    AWHCharacter* Player = Cast<AWHCharacter>(TargetActor);

    if (!IsValid(Player) || Player->IsDead())
    {
        return;
    }

    const TWeakObjectPtr<AActor> Key(TargetActor);
    
    if (bSpawnMonstersOnLaserContact
    && !LaserSpawnContacts.Contains(Key))
    {
        // 소환 중 재진입해도 한 번만 처리한다.
        LaserSpawnContacts.Add(Key);
        TrySpawnLaserContactMonsters();

        if (IsActorBeingDestroyed() || !CanLaserDealDamage())
        {
            return;
        }
    }

    if (LaserContacts.Contains(Key))
    {
        return;
    }

    UAbilitySystemComponent* TargetASC =
        UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(
            TargetActor);

    const FGameplayTag DodgeTag =
    FGameplayTag::RequestGameplayTag(TEXT("State.Dodging"), false);

    if (!TargetASC
        || FWHCombatStatics::IsInvulnerable(TargetASC)
        || (DodgeTag.IsValid()
            && TargetASC->HasMatchingGameplayTag(DodgeTag)))
    {
        return;
    }

    const FGameplayTag DamageTag =
        FGameplayTag::RequestGameplayTag(
            TEXT("Data.Trap.Damage"), false);

    if (!DamageTag.IsValid())
    {
        return;
    }

    FGameplayEffectSpecHandle Spec =
        OrbAbilitySystem->MakeOutgoingSpec(
            UWHTrapDamageEffect::StaticClass(),
            1.f,
            OrbAbilitySystem->MakeEffectContext());

    if (!Spec.IsValid())
    {
        return;
    }

    // 피해 적용 중 다른 접촉 이벤트가 발생해도 중복 처리하지 않는다.
    LaserContacts.Add(Key);

    Spec.Data->SetSetByCallerMagnitude(DamageTag, LaserDamage);

    OrbAbilitySystem->ApplyGameplayEffectSpecToTarget(
        *Spec.Data.Get(), TargetASC);
}

void AWHRoomLightOrb::UpdateLaserDamage(
    const FVector& PreviousBoxLocation)
{
    UWorld* World = GetWorld();

    if (!CanLaserDealDamage() || !World)
    {
        LaserContacts.Reset();
        LaserSpawnContacts.Reset();
        return;
    }

    const FVector CurrentBoxLocation =
        LaserHitBox->GetComponentLocation();

    const FQuat BoxRotation =
        LaserHitBox->GetComponentQuat();

    const FCollisionShape BoxShape =
        FCollisionShape::MakeBox(
            LaserHitBox->GetScaledBoxExtent());

    FCollisionObjectQueryParams ObjectParams;
    ObjectParams.AddObjectTypesToQuery(ECC_Pawn);

    FCollisionQueryParams QueryParams(
        SCENE_QUERY_STAT(OrbLaserDamage),
        false,
        this);

    TSet<TWeakObjectPtr<AActor>> CurrentContacts;
    TSet<TWeakObjectPtr<AActor>> Candidates;

    // 현재 레이저 안에 있는 플레이어를 검사한다.
    // 방이 시작될 때 이미 안에 있던 플레이어도 여기서 검출된다.
    TArray<FOverlapResult> Overlaps;

    World->OverlapMultiByObjectType(
        Overlaps,
        CurrentBoxLocation,
        BoxRotation,
        ObjectParams,
        BoxShape,
        QueryParams);

    for (const FOverlapResult& Overlap : Overlaps)
    {
        AActor* Actor = Overlap.GetActor();
        AWHCharacter* Player = Cast<AWHCharacter>(Actor);

        if (!IsValid(Player) || Player->IsDead())
        {
            continue;
        }

        const TWeakObjectPtr<AActor> Key(Actor);
        CurrentContacts.Add(Key);
        Candidates.Add(Key);
    }

    // 레이저가 한 프레임 사이에 통과한 구간도 검사한다.
    if (!PreviousBoxLocation.Equals(
            CurrentBoxLocation, KINDA_SMALL_NUMBER))
    {
        TArray<FHitResult> Hits;

        World->SweepMultiByObjectType(
            Hits,
            PreviousBoxLocation,
            CurrentBoxLocation,
            BoxRotation,
            ObjectParams,
            BoxShape,
            QueryParams);

        for (const FHitResult& Hit : Hits)
        {
            AActor* Actor = Hit.GetActor();
            AWHCharacter* Player = Cast<AWHCharacter>(Actor);

            if (IsValid(Player) && !Player->IsDead())
            {
                Candidates.Add(TWeakObjectPtr<AActor>(Actor));
            }
        }
    }

    for (const TWeakObjectPtr<AActor>& Candidate : Candidates)
    {
        ApplyLaserDamageOnce(Candidate.Get());
    }

    // 기존 처리 기록 중 아직 레이저 안에 있는 대상만 유지한다.
    // 무적·회피 때문에 처리를 건너뛴 대상은 기록에 새로 넣지 않는다.
    for (auto It = LaserContacts.CreateIterator(); It; ++It)
    {
        if (!CurrentContacts.Contains(*It))
        {
            It.RemoveCurrent();
        }
    }
    
    for (auto It = LaserSpawnContacts.CreateIterator(); It; ++It)
    {
        if (!CurrentContacts.Contains(*It))
        {
            It.RemoveCurrent();
        }
    }
}

void AWHRoomLightOrb::BindRoomClearCleanup()
{
    AActor* ParentRoom = GetParentActor();

    UWHRoomComponent* Room = IsValid(ParentRoom)
        ? ParentRoom->FindComponentByClass<UWHRoomComponent>()
        : nullptr;

    if (!IsValid(Room))
    {
        return;
    }

    CleanupRoom = Room;

    Room->OnRoomStateChanged.AddUObject(
        this,
        &AWHRoomLightOrb::HandleRoomStateChanged);

    // 방 완료 뒤에 Child Actor가 만들어진 경우도 처리한다.
    HandleRoomStateChanged(Room);
}

void AWHRoomLightOrb::HandleRoomStateChanged(UWHRoomComponent* Room)
{
    if (!HasAuthority()
        || !bDestroyOnRoomClear
        || !IsValid(Room)
        || Room->GetRoomState() != EWHRoomStateType::Cleared)
    {
        return;
    }

    // BreakOrb()는 호출하지 않는다.
    // 이 구슬의 파괴 연쇄나 방 완료 처리를 다시 실행하지 않기 위해서다.
    bOrbEndingPlay = true;
    Destroy();
}

void AWHRoomLightOrb::PublishHealthView()
{
    if (!HasAuthority())
    {
        return;
    }

    HealthView.bReady = true;
    HealthView.bDamageable = bCanBeDestroyed;
    HealthView.bBroken = bBreakHandled;
    HealthView.Maximum = FMath::Max(1.f, MaxHealth);
    HealthView.Current = FMath::Clamp(
        CurrentHealth,
        0.f,
        HealthView.Maximum);

    OnRep_HealthView();
    ForceNetUpdate();
}

void AWHRoomLightOrb::OnRep_HealthView()
{
    OnOrbHealthViewChanged.Broadcast(this, HealthView);
}


void AWHRoomLightOrb::TrySpawnLaserContactMonsters()
{
    if (!HasAuthority() || LaserContactSpawnerTag.IsNone())
    {
        return;
    }

    AActor* ParentRoom = GetParentActor();

    if (!IsValid(ParentRoom))
    {
        return;
    }

    TArray<UWHRoomMonsterSpawnerComponent*> Spawners;
    ParentRoom->GetComponents<UWHRoomMonsterSpawnerComponent>(Spawners);

    UWHRoomMonsterSpawnerComponent* Selected = nullptr;

    for (UWHRoomMonsterSpawnerComponent* Spawner : Spawners)
    {
        if (!IsValid(Spawner)
            || !Spawner->ComponentHasTag(LaserContactSpawnerTag))
        {
            continue;
        }

        if (Selected)
        {
            UE_LOG(LogTemp, Warning,
                TEXT("레이저 접촉 스포너 태그가 중복되었습니다: %s"),
                *LaserContactSpawnerTag.ToString());

            return;
        }

        Selected = Spawner;
    }

    if (Selected)
    {
        Selected->SpawnWave();
    }
    else
    {
        UE_LOG(LogTemp, Warning,
            TEXT("레이저 접촉 스포너를 찾지 못했습니다: %s"),
            *LaserContactSpawnerTag.ToString());
    }
}

bool AWHRoomLightOrb::CanBreakByInteraction() const
{
    return HasAuthority()
        && bCanBeDestroyed
        && !bBreakHandled
        && !bBreakQueued
        && !bOrbEndingPlay
        && !IsActorBeingDestroyed()
        && OrbAbilitySystem
        && OrbAttributes
        && OrbAttributes->GetHealth() > 0.f
        && IsRoomBreakAllowed();
}

void AWHRoomLightOrb::BreakByInteraction()
{
    if (!CanBreakByInteraction())
    {
        return;
    }

    // 기존 체력 소진 및 파괴 후 처리를 그대로 사용한다.
    ApplyOrbDamage(OrbAttributes->GetHealth());
}

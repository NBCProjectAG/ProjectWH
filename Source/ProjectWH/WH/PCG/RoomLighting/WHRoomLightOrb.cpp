//WHRoomLightOrb.cpp

#include "WHRoomLightOrb.h"

#include "Components/SceneComponent.h"
#include "Components/SplineComponent.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "Net/UnrealNetwork.h"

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
}

void AWHRoomLightOrb::BeginPlay()
{
    Super::BeginPlay();

    // 스플라인 순회 방식일 때만 경로를 찾는다.
    if (MovementMode == EWHLightOrbMovementMode::SplinePatrol)
    {
        FindPatrolSpline();
    }
}

void AWHRoomLightOrb::GetLifetimeReplicatedProps(
    TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);

    DOREPLIFETIME(AWHRoomLightOrb, MovementMode);
    DOREPLIFETIME(AWHRoomLightOrb, PatrolSpeed);
    DOREPLIFETIME(AWHRoomLightOrb, InitialPatrolDistance);
    DOREPLIFETIME(AWHRoomLightOrb, OrbitStartServerTime);
    DOREPLIFETIME(AWHRoomLightOrb, bOrbitReady);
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

void AWHRoomLightOrb::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    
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
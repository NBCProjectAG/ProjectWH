#include "WHChampionRoarPulse.h"
#include "WH/Monster/Boss/Shared/WHChampionPushComponent.h"
#include "WH/Monster/WHMonsterCharacterBase.h"
#include "WH/Combat/WHCombatStatics.h"
#include "AbilitySystemGlobals.h"
#include "AbilitySystemComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/CapsuleComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/GameStateBase.h"
#include "Net/UnrealNetwork.h"
#include "UObject/ConstructorHelpers.h"
AWHChampionRoarPulse::AWHChampionRoarPulse()
{
    bReplicates = true; bAlwaysRelevant = true; PrimaryActorTick.bCanEverTick = true;
    Pressure = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("RoarPressure")); SetRootComponent(Pressure);
    Dust = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("RoarDust")); Dust->SetupAttachment(Pressure);
    Dust->SetAbsolute(false, true, true);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Ground(TEXT("/Game/WH/Monster/VFX/Champion/SM_ChampionGroundWave.SM_ChampionGroundWave"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Air(TEXT("/Game/WH/Monster/VFX/Champion/M_ChampionRoarPressure.M_ChampionRoarPressure"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Soil(TEXT("/Game/WH/Monster/VFX/Champion/M_ChampionRoarDust.M_ChampionRoarDust"));
    Pressure->SetStaticMesh(Sphere.Object); Pressure->SetMaterial(0, Air.Object);
    Dust->SetStaticMesh(Ground.Object); Dust->SetMaterial(0, Soil.Object);
    for (auto* Part : {Pressure.Get(), Dust.Get()})
    {
        Part->SetCollisionEnabled(ECollisionEnabled::NoCollision); Part->SetGenerateOverlapEvents(false);
        Part->SetCanEverAffectNavigation(false); Part->SetCastShadow(false);
    }
    Pressure->SetWorldScale3D(FVector(.001f)); Dust->SetWorldScale3D(FVector(.001f));
}
float AWHChampionRoarPulse::PushGoal(float Current, float Limit, float Step)
{
    return Current >= Limit ? Current : FMath::Min(Limit, Current + FMath::Max(0.f, Step));
}
void AWHChampionRoarPulse::Initialize(float Limit, float Distance, float Duration, float Travel)
{
    Radius = FMath::Max(1.f, Limit); PushDistance = FMath::Max(0.f, Distance);
    PushDuration = FMath::Max(.05f, Duration); TravelTime = FMath::Max(.1f, Travel);
    const auto* GS = GetWorld()->GetGameState(); StartedAt = GS ? GS->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
    SetLifeSpan(TravelTime + .25f);
}
void AWHChampionRoarPulse::BeginPlay()
{
    Super::BeginPlay();
    if (GetNetMode() != NM_DedicatedServer)
    { PressureMID = Pressure->CreateDynamicMaterialInstance(0); DustMID = Dust->CreateDynamicMaterialInstance(0); }
}
void AWHChampionRoarPulse::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    auto* Boss = Cast<AWHMonsterCharacterBase>(GetOwner());
    if (HasAuthority() && (!Boss || Boss->IsDead())) { Destroy(); return; }
    const auto* GS = GetWorld()->GetGameState();
    const double Now = GS ? GS->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
    if (StartedAt <= 0.) return;
    const float Age = FMath::Max(0.f, float(Now - StartedAt));
    const float Alpha = FMath::Clamp(Age / TravelTime, 0.f, 1.f);
    const float Front = FMath::Max(1.f, Radius * Alpha);
    const float Fade = FMath::Min(FMath::Clamp(Age / .06f, 0.f, 1.f), 1.f - FMath::SmoothStep(.65f, 1.f, Alpha));
    if (PressureMID) PressureMID->SetScalarParameterValue(TEXT("PulseOpacity"), Fade);
    if (DustMID) DustMID->SetScalarParameterValue(TEXT("PulseOpacity"), Fade);
    // 기본 구체 반경 50cm 기준으로 확장. 지면 먼지는 높이를 유지하고 옆으로만 넓힌다.
    Pressure->SetWorldScale3D(FVector(Front / 50.f, Front / 50.f, Front / 75.f));
    Dust->SetWorldScale3D(FVector(Front / 100.f, Front / 100.f, .65f));
    Dust->SetWorldLocation(GetActorLocation() - FVector(0,0,110));
    if (!HasAuthority() || (Alpha >= 1.f && PreviousRadius >= Radius)) return;
    for (TActorIterator<ACharacter> It(GetWorld()); It; ++It)
    {
        auto* V = *It;
        if (!V->IsPlayerControlled() || Processed.Contains(V)) continue;
        const FVector Pos = V->GetActorLocation();
        const float D = FVector::Dist2D(Pos, GetActorLocation());
        const float R = V->GetCapsuleComponent()->GetScaledCapsuleRadius();
        if (D - R > Front || D + R < PreviousRadius) continue;
        Processed.Add(V);
        const float BossDistance = FVector::Dist2D(Pos, Boss->GetActorLocation());
        // 다른 층까지 밀지 않고, 벽 뒤의 상대는 압력파를 차단한다.
        if (BossDistance >= Radius || FMath::Abs(Pos.Z - GetActorLocation().Z) > 250.f) continue;
        auto* ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(V);
        if (!ASC || FWHCombatStatics::IsInvulnerable(ASC) || ASC->HasMatchingGameplayTag(FGameplayTag::RequestGameplayTag(TEXT("State.Debuff.Dead")))) continue;
        FCollisionQueryParams Q(SCENE_QUERY_STAT(ChampionRoar), false, GetOwner()); Q.AddIgnoredActor(V); Q.AddIgnoredActor(this);
        if (GetWorld()->LineTraceTestByChannel(GetActorLocation(), Pos, ECC_Visibility, Q)) continue;
        const float Goal = PushGoal(BossDistance, Radius, PushDistance);
        auto* Existing = V->FindComponentByClass<UWHChampionPushComponent>();
        if (Goal > BossDistance && (!Existing || !Existing->IsPushing()))
            UWHChampionPushComponent::PushToChargeRange(V, Boss, Goal, (Goal - BossDistance) / PushDuration);
    }
    PreviousRadius = Front;
}
void AWHChampionRoarPulse::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(AWHChampionRoarPulse, StartedAt); DOREPLIFETIME(AWHChampionRoarPulse, Radius); DOREPLIFETIME(AWHChampionRoarPulse, TravelTime);
}

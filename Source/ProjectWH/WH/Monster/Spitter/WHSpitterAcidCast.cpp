#include "WHSpitterAcidCast.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "GameplayEffect.h"
#include "WH/Combat/WHCombatStatics.h"
#include "WH/Monster/WHMonsterCharacterBase.h"
#include "WH/Monster/Poison/WHMonsterPoisonComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/GameStateBase.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"
#include "UObject/ConstructorHelpers.h"

AWHSpitterAcidCast::AWHSpitterAcidCast()
{
    bReplicates = true;
    SetNetUpdateFrequency(30.f);
    PrimaryActorTick.bCanEverTick = true;
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
    Liquid = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("LiquidStream"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    for (auto* Mesh : {Liquid.Get()})
    {
        Mesh->SetupAttachment(RootComponent);
        Mesh->SetStaticMesh(Sphere.Object);
        Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Mesh->SetCanEverAffectNavigation(false);
        Mesh->SetCastShadow(false);
        Mesh->SetReceivesDecals(false);
    }
}

void AWHSpitterAcidCast::BeginPlay()
{
    Super::BeginPlay();
    CreatedAt = PreviousServerTime = ServerTime();
}

double AWHSpitterAcidCast::ServerTime() const
{
    const auto* GS = GetWorld()->GetGameState();
    return GS ? GS->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
}

float AWHSpitterAcidCast::Gravity() const
{
    return 8.f * Settings.ArcHeight / FMath::Square(FMath::Max(.2f, Settings.FlightTime));
}

FVector AWHSpitterAcidCast::EvaluateArc(FVector Origin, FVector Velocity, float G, float T)
{
    return Origin + Velocity * T - FVector(0, 0, .5f * G * T * T);
}

FVector AWHSpitterAcidCast::LaunchVelocity(FVector Origin, FVector Target, float FlightTime, float ArcHeight)
{
    const float T = FMath::Max(.2f, FlightTime);
    return (Target - Origin) / T + FVector(0, 0, 4.f * ArcHeight / T);
}

void AWHSpitterAcidCast::Initialize(const FWHSpitterAcidSettings& InSettings, FVector Target)
{
    if (!HasAuthority()) return;
    Settings = InSettings;
    Settings.FlightTime = FMath::Clamp(Settings.FlightTime, .2f, 3.f);
    Settings.ArcHeight = FMath::Clamp(Settings.ArcHeight, 20.f, 600.f);
    TargetPoint = Target;
    ForceNetUpdate();
}

void AWHSpitterAcidCast::AddPacket(FVector Mouth, FVector Aim)
{
    if (!HasAuthority() || bEmissionFinished || Packets.Num() >= 40) return;
    TargetPoint = Aim;
    auto& Packet = Packets.AddDefaulted_GetRef();
    Packet.Origin = Mouth;
    Packet.StartTime = ServerTime();
    // Only new packets use the updated aim. Existing packets keep their launch velocity.
    const float Angle = Packets.Num() * 2.39996f;
    const FVector Landing = TargetPoint + FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0) * 14.f;
    Packet.Velocity = LaunchVelocity(Mouth, Landing, Settings.FlightTime, Settings.ArcHeight);
    ForceNetUpdate();
}

void AWHSpitterAcidCast::FinishEmission()
{
    if (HasAuthority()) { bEmissionFinished = true; ForceNetUpdate(); }
}

void AWHSpitterAcidCast::SimulateCollisions(double Now)
{
    FCollisionObjectQueryParams Objects;
    Objects.AddObjectTypesToQuery(ECC_WorldStatic);
    Objects.AddObjectTypesToQuery(ECC_WorldDynamic);
    Objects.AddObjectTypesToQuery(ECC_Pawn);
    FCollisionQueryParams Query(SCENE_QUERY_STAT(SpitterAcid), false, GetOwner());
    Query.AddIgnoredActor(this);
    // Friendly monsters do not intercept the stream. World geometry still blocks it.
    for (TActorIterator<AWHMonsterCharacterBase> It(GetWorld()); It; ++It) Query.AddIgnoredActor(*It);
    for (auto& Packet : Packets)
    {
        if (Packet.bHit) continue;
        float From = FMath::Max(0.f, float(PreviousServerTime - Packet.StartTime));
        const float To = FMath::Max(0.f, float(Now - Packet.StartTime));
        while (From < To)
        {
            const float End = FMath::Min(To, From + .025f);
            FHitResult Hit;
            const FVector A = EvaluateArc(Packet.Origin, Packet.Velocity, Gravity(), From);
            const FVector B = EvaluateArc(Packet.Origin, Packet.Velocity, Gravity(), End);
            if (GetWorld()->SweepSingleByObjectType(Hit, A, B, FQuat::Identity, Objects,
                FCollisionShape::MakeSphere(FMath::Clamp(Settings.StreamRadius, 2.f, 30.f)), Query))
            {
                Packet.bHit = true; Packet.HitPoint = Hit.ImpactPoint;
                Packet.HitTime = Packet.StartTime + FMath::Lerp(From, End, Hit.Time);
                ApplyImpact(Hit);
                ForceNetUpdate(); break;
            }
            From = End;
        }
        if (!Packet.bHit && To > Settings.FlightTime + 2.f)
        {
            Packet.bHit = true; Packet.HitTime = Now;
            Packet.HitPoint = EvaluateArc(Packet.Origin, Packet.Velocity, Gravity(), To);
            ForceNetUpdate();
        }
    }
}

void AWHSpitterAcidCast::DrawLiquid(double Now)
{
    Liquid->ClearInstances();
    int32 Index = 0;
    for (const auto& Packet : Packets)
    {
        const float Age = float(Now - Packet.StartTime);
        if (Age < 0) continue;
        if (!Packet.bHit && Age < Settings.FlightTime + 2.f)
        {
            for (int32 J=0; J<7; ++J)
            {
                const float T = Age - J * .018f;
                if (T < 0) break;
                FVector P = EvaluateArc(Packet.Origin, Packet.Velocity, Gravity(), T);
                P += FVector(FMath::Sin(T*24+Index), FMath::Cos(T*19+Index), FMath::Sin(T*31)) * (J ? 1.8f : 0.f);
                const FVector V = Packet.Velocity - FVector(0,0,Gravity()*T);
                const float R = Settings.StreamRadius * (1.f - .075f*J) * (1.f+.13f*FMath::Sin(Index*3+T*11));
                Liquid->AddInstance(FTransform(V.Rotation(), P, FVector(FMath::Max(R*1.3f,V.Size()*.011f),R,R)/50.f), true);
            }
        }
        if (Packet.bHit)
        {
            const float T = float(Now - Packet.HitTime);
            if (T >= 0 && T < .62f)
            {
                for (int32 J=0; J<7; ++J)
                {
                    const float A = J * 2.39996f + Index;
                    const FVector V(FMath::Cos(A)*180.f,FMath::Sin(A)*180.f,150.f+(J%3)*45.f);
                    const FVector P = Packet.HitPoint + FVector(0,0,4) + V*T - FVector(0,0,490*T*T);
                    if (P.Z < Packet.HitPoint.Z+2) continue;
                    const float R = (3.f+(J%3)*1.5f)*(1.f-T/.7f);
                    Liquid->AddInstance(FTransform(FRotator::ZeroRotator,P,FVector(R,R,R*1.4f)/50.f),true);
                }
            }
        }
        ++Index;
    }
}

void AWHSpitterAcidCast::ApplyImpact(const FHitResult& Hit)
{
    AActor* Target = Hit.GetActor();
    if (!HasAuthority() || !IsValid(Target) || Target == GetOwner()) return;
    const double Now = ServerTime();
    const double* NextHit = NextHitTimes.Find(Target);
    if (NextHit && Now < *NextHit) return;
    auto* Source = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(GetOwner());
    auto* Dest = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Target);
    if (!Source || !Dest) return;
    const auto Dead = FGameplayTag::RequestGameplayTag(TEXT("State.Debuff.Dead"));
    const auto Dodge = FGameplayTag::RequestGameplayTag(TEXT("State.Dodging"), false);
    if (Dest->HasMatchingGameplayTag(Dead) || FWHCombatStatics::IsInvulnerable(Dest)
        || (Dodge.IsValid() && Dest->HasMatchingGameplayTag(Dodge))) return;
    // Use server processing time, not old packet times: delayed frames must not burst damage.
    // Invulnerable/dodging contacts above do not consume the target's hit cooldown.
    const float Interval = FMath::IsFinite(Settings.HitInterval) ? FMath::Max(.1f, Settings.HitInterval) : 1.f;
    NextHitTimes.Add(Target, Now + Interval);
    // Apply poison before direct-hit damage can grant hit invulnerability.
    // Poison remains independent when direct-hit damage is set to zero in BP.
    if (Settings.bApplyPoison)
        if (auto* PoisonSystem = GetWorld()->GetSubsystem<UWHMonsterPoisonSubsystem>())
            PoisonSystem->ApplyPoison(GetOwner(), Target, Settings.Poison);
    if (!Settings.DamageEffect || Settings.DamageMultiplier <= 0.f) return;
    auto Context = Source->MakeEffectContext();
    Context.AddSourceObject(this); Context.AddHitResult(Hit, true);
    auto Spec = Source->MakeOutgoingSpec(Settings.DamageEffect, 1.f, Context);
    if (!Spec.IsValid()) return;
    Spec.Data->SetSetByCallerMagnitude(FGameplayTag::RequestGameplayTag(TEXT("Data.Damage.Coefficient")), Settings.DamageMultiplier);
    Spec.Data->SetSetByCallerMagnitude(FGameplayTag::RequestGameplayTag(TEXT("Data.Damage.Flat")), 0.f);
    Source->ApplyGameplayEffectSpecToTarget(*Spec.Data.Get(), Dest);
}

void AWHSpitterAcidCast::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    const double Now=ServerTime();
    if (HasAuthority())
    {
        SimulateCollisions(Now);
        const bool bSettled=bEmissionFinished && !Packets.ContainsByPredicate([](const FWHSpitterAcidPacket& P){return !P.bHit;});
        const bool bExpired = bSettled && !Packets.ContainsByPredicate([Now](const FWHSpitterAcidPacket& P){return Now < P.HitTime + .7;});
        if (bExpired || Now > CreatedAt + 12.) {Destroy();return;}
    }
    if (GetNetMode()!=NM_DedicatedServer)
    {
        if (Settings.LiquidMaterial && AppliedMaterial!=Settings.LiquidMaterial)
        {
            AppliedMaterial=Settings.LiquidMaterial;
            Liquid->SetMaterial(0,AppliedMaterial);
        }
        DrawLiquid(Now);
    }
    PreviousServerTime=Now;
}

void AWHSpitterAcidCast::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(AWHSpitterAcidCast,Settings);DOREPLIFETIME(AWHSpitterAcidCast,TargetPoint);
    DOREPLIFETIME(AWHSpitterAcidCast,Packets);
    DOREPLIFETIME(AWHSpitterAcidCast,bEmissionFinished);
}

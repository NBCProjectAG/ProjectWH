#include "WHReaperGreatCrescent.h"
#include "WHLichReaperTrail.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerController.h"
#include "Net/UnrealNetwork.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "WH/Combat/WHCombatStatics.h"
#include "WH/PCG/RoomTraps/WHTrapDamageEffect.h"

namespace
{
    constexpr float GreatCrescentSpeed = 2400.f;

}

AWHReaperGreatCrescent::AWHReaperGreatCrescent()
{
    bReplicates=true;
    bAlwaysRelevant=true;
    PrimaryActorTick.bCanEverTick=true;
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("LeadingEdge")));
    Blade=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("GreatCrescent"));
    Blade->SetupAttachment(RootComponent);
    Blade->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Blade->SetCastShadow(false);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Mesh(TEXT("/Game/WH/Monster/VFX/Lich/CrescentWave/SM_LichCrescentWave"));
    Blade->SetStaticMesh(Mesh.Object);
    Blade->SetRelativeRotation(FRotator(0,90,0));
}

void AWHReaperGreatCrescent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME_CONDITION(AWHReaperGreatCrescent,LaunchPoint,COND_InitialOnly);
    DOREPLIFETIME_CONDITION(AWHReaperGreatCrescent,LaunchTime,COND_InitialOnly);
    DOREPLIFETIME_CONDITION(AWHReaperGreatCrescent,HeightChange,COND_InitialOnly);
}

void AWHReaperGreatCrescent::BeginPlay()
{
    Super::BeginPlay();
    if (AActor* Boss=GetOwner())
        if (auto* Trail=Boss->FindComponentByClass<UWHLichReaperTrail>())
            Trail->ReleaseCrescent();
    if (HasAuthority())
    {
        LaunchPoint=GetActorLocation();
        LaunchTime=GetWorld()->GetTimeSeconds();
        HeightChange=TargetHeight-LaunchPoint.Z;
    }
    Blade->SetRelativeLocation(FVector(-Radius,0,0));
    Blade->SetRelativeScale3D(FVector(VisualScale));
}

FVector AWHReaperGreatCrescent::LeadingPoint(float Distance) const
{
    return LaunchPoint+GetActorForwardVector()*Distance+FVector::UpVector*HeightChange*FMath::SmoothStep(0.f,550.f,Distance);
}

void AWHReaperGreatCrescent::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    const auto* GS=GetWorld()->GetGameState();
    if (!GS) return;
    const float Distance=FMath::Max(Travelled,float(GS->GetServerWorldTimeSeconds()-LaunchTime)*GreatCrescentSpeed);
    const float Next=HasAuthority()?FMath::Min(Distance,TravelDistance):Distance;
    SetActorLocation(LeadingPoint(Next));
    if (!HasAuthority()) return;
    auto* Source=UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(GetOwner());
    const auto Dead=FGameplayTag::RequestGameplayTag(TEXT("State.Debuff.Dead"));
    if (!Source || Source->HasMatchingGameplayTag(Dead)) { Destroy(); return; }
    const FVector Forward=GetActorForwardVector(), Right=GetActorRightVector();
    for (auto It=GetWorld()->GetPlayerControllerIterator();It;++It)
    {
        APawn* Pawn=It->Get()?It->Get()->GetPawn():nullptr;
        if (!Pawn || HitPlayers.Contains(Pawn)) continue;
        auto* ASC=UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Pawn);
        if (!ASC || ASC->HasMatchingGameplayTag(Dead) || ASC->HasMatchingGameplayTag(FGameplayTag::RequestGameplayTag(TEXT("State.Dodging"))) || FWHCombatStatics::IsInvulnerable(ASC)) continue;
        const FVector Center=Pawn->GetActorLocation();
        // Sweep samples on the curved leading edge between simulation steps.
        for (int32 I=0; I<=48; ++I)
        {
            const float Angle=FMath::DegreesToRadians(-142.5f+285.f*I/48.f);
            const FVector Offset=Radius*((FMath::Cos(Angle)-1.f)*Forward+FMath::Sin(Angle)*Right);
            const FVector Closest=FMath::ClosestPointOnSegment(Center,LeadingPoint(Travelled)+Offset,GetActorLocation()+Offset);
            if (FVector::Dist2D(Closest,Center)>Pawn->GetSimpleCollisionRadius()+24.f || FMath::Abs(Closest.Z-Center.Z)>Pawn->GetSimpleCollisionHalfHeight()+22.f) continue;
            HitPlayers.Add(Pawn);
            auto Context=Source->MakeEffectContext(); Context.AddInstigator(GetOwner(),this);
            FGameplayEffectSpec Spec(GetDefault<UWHTrapDamageEffect>(),Context,1.f);
            Spec.SetSetByCallerMagnitude(FGameplayTag::RequestGameplayTag(TEXT("Data.Trap.Damage")),Damage);
            ASC->ApplyGameplayEffectSpecToSelf(Spec);
            break;
        }
    }
    Travelled=Next;
    if (Next>=TravelDistance) Destroy();
}

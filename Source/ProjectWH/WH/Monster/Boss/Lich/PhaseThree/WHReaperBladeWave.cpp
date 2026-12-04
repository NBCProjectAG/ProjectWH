#include "WHReaperBladeWave.h"
#include "Components/BoxComponent.h"
#include "ProceduralMeshComponent.h"
#include "GameFramework/Character.h"
#include "AbilitySystemGlobals.h"
#include "AbilitySystemComponent.h"
#include "WH/Combat/WHCombatStatics.h"
#include "WH/PCG/RoomTraps/WHTrapDamageEffect.h"
#include "Materials/MaterialInterface.h"

AWHReaperBladeWave::AWHReaperBladeWave()
{
    bReplicates = true;
    SetReplicateMovement(true);
    PrimaryActorTick.bCanEverTick = true;
    Hull = CreateDefaultSubobject<UBoxComponent>(TEXT("WaveCollision"));
    SetRootComponent(Hull);
    Hull->InitBoxExtent(FVector(11,75,14));
    Hull->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    Hull->SetCollisionObjectType(ECC_WorldDynamic);
    Hull->SetCollisionResponseToAllChannels(ECR_Ignore);
    for (auto Channel : {ECC_WorldStatic,ECC_WorldDynamic,ECC_Pawn})
        Hull->SetCollisionResponseToChannel(Channel,ECR_Block);
    Crescent = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("BladeArc"));
    Crescent->SetupAttachment(Hull);
    Crescent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Crescent->SetCastShadow(false);
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Mat(TEXT("/Game/WH/Monster/VFX/Lich/M_LichOrbWind"));
    Crescent->SetMaterial(0,Mat.Object);
}

void AWHReaperBladeWave::BeginPlay()
{
    Super::BeginPlay();
    SetActorTickEnabled(HasAuthority());
    if (HasAuthority()) SetLifeSpan(1.8f);
    Hull->IgnoreActorWhenMoving(GetOwner(),true);
    if (!HasAuthority()) Hull->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    if (GetNetMode()==NM_DedicatedServer) return;
    TArray<FVector> V;
    TArray<int32> Indices;
    TArray<FLinearColor> Colors;
    TArray<FVector2D> UV;
    for (int32 I=0; I<=32; ++I)
    {
        const float T=I/16.f-1.f, Belly=1-T*T;
        for (int32 J=0; J<3; ++J)
        {
            V.Add(FVector(22*Belly-J*12*Belly, T*78, T*12+(J==1?7*Belly:0)));
            Colors.Add(J==0?FLinearColor(.8,.42,1,1):J==1?FLinearColor(.4,.07,.85,1):FLinearColor(.065,.006,.15,.45));
            UV.Add(FVector2D(I/32.f,J*.5f));
        }
        if (!I) continue;
        for (int32 J=0; J<2; ++J)
        {
            int32 A=(I-1)*3+J,B=A+3;
            Indices.Append({A,B,A+1,B,B+1,A+1,A+1,B,A,A+1,B+1,B});
        }
    }
    Crescent->CreateMeshSection_LinearColor(0,V,Indices,{},UV,Colors,{},false);
}

void AWHReaperBladeWave::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    const auto* Caster=Cast<ACharacter>(GetOwner());
    auto* Source=Caster?UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(GetOwner()):nullptr;
    const auto Dead=FGameplayTag::RequestGameplayTag(TEXT("State.Debuff.Dead"));
    if (!Source || Source->HasMatchingGameplayTag(Dead)) {Destroy(); return;}
    const FVector End=GetActorLocation()+GetActorForwardVector()*1200.f*DeltaSeconds;
    FHitResult Hit;
    SetActorLocation(End,true,&Hit);
    if (!Hit.bBlockingHit) return;
    auto* P=Cast<APawn>(Hit.GetActor());
    if (P && !P->IsPlayerControlled()) {Hull->IgnoreActorWhenMoving(P,true); return;}
    if (auto* ASC=UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(P))
    {
        if (!FWHCombatStatics::IsInvulnerable(ASC) && !ASC->HasMatchingGameplayTag(Dead) &&
            !ASC->HasMatchingGameplayTag(FGameplayTag::RequestGameplayTag(TEXT("State.Dodging"))))
        {
            auto Context=Source->MakeEffectContext(); Context.AddInstigator(GetOwner(),this);
            FGameplayEffectSpec Spec(GetDefault<UWHTrapDamageEffect>(),Context,1.f);
            Spec.SetSetByCallerMagnitude(FGameplayTag::RequestGameplayTag(TEXT("Data.Trap.Damage")),Damage);
            ASC->ApplyGameplayEffectSpecToSelf(Spec);
        }
    }
    Destroy();
}

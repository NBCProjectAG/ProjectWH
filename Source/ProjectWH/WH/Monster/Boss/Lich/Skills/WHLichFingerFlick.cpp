#include "WHLichFingerFlick.h"
#include "WH/Monster/Boss/Lich/Movement/WHLichFacing.h"
#include "WHLichOrb.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "WH/Monster/Boss/Shared/WHChampionPushComponent.h"
#include "WH/Monster/WHMonsterCharacterBase.h"
#include "WH/Combat/WHCombatStatics.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "Animation/AnimSequence.h"
#include "Components/SkeletalMeshComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Sound/SoundBase.h"
#include "Kismet/GameplayStatics.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/StaticMesh.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
constexpr float FlickRelease=.5f;
constexpr float FlickLength=1.f;
}

UWHLichFingerFlick::UWHLichFingerFlick()
{
    Range=100.f;
    Cost=.15f;
    SetIsReplicatedByDefault(true);
    PrimaryComponentTick.bCanEverTick=true;
    PrimaryComponentTick.bStartWithTickEnabled=false;
}
void UWHLichFingerFlick::BeginPlay()
{
    Super::BeginPlay();
    Combat=GetOwner()->FindComponentByClass<UWHLichCombatAI>();
    Spells=GetOwner()->FindComponentByClass<UWHLichOrbCast>();
}
bool UWHLichFingerFlick::InReach(APawn* Target) const
{
    if (!IsValid(Target) || !Target->IsPlayerControlled()) return false;
    const FVector Delta=Target->GetActorLocation()-GetOwner()->GetActorLocation();
    const bool bHovering = Combat && Combat->UsesEmpoweredOrb();
    if (bHovering && FMath::Abs(Delta.Z) > Combat->PostVesselHoverHeight + Range) return false;
    if ((bHovering ? Delta.SizeSquared2D() : Delta.SizeSquared())>FMath::Square(Range)) return false;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(LichFingerFlick),false,GetOwner());
    Query.AddIgnoredActor(Target);
    return !GetWorld()->LineTraceTestByChannel(GetOwner()->GetActorLocation(),Target->GetActorLocation(),ECC_Visibility,Query);
}
bool UWHLichFingerFlick::CanPlanFor_Implementation(APawn* Target) const
{
    if (!Spells || !Spells->CanChooseSpell() || StartTime>=0. || GetWorld()->GetTimeSeconds()<ReadyAt || !InReach(Target)) return false;
    if (!Combat || !Combat->UsesEmpoweredOrb()) return Motion != nullptr;
    FVector Destination;
    return Combat->FindEscapeDestination(*Target, EscapeDistance, Destination);
}
bool UWHLichFingerFlick::StartSkill_Implementation(APawn* Target)
{
    auto* Boss=Cast<AWHMonsterCharacterBase>(GetOwner());
    auto* Character=Cast<ACharacter>(Target);
    if (!Boss || !Boss->HasAuthority() || Boss->IsDead() || !Character || !CanPlanFor_Implementation(Target)) return false;
    Victim=Character;
    StartTime=GetWorld()->GetTimeSeconds();
    ReadyAt=StartTime+Cooldown;
    bReleased=false;
    bEscaping = Combat && Combat->UsesEmpoweredOrb();
    if (bEscaping) Combat->PlayCombatBlinkVeil(false);
    else Spells->PlayCast(Motion,Motion->GetPlayLength()/FlickLength);
    SetComponentTickEnabled(true);
    return true;
}
void UWHLichFingerFlick::TickComponent(float Dt,ELevelTick Tick,FActorComponentTickFunction* Fn)
{
    Super::TickComponent(Dt,Tick,Fn);
    if (!GetOwner()->HasAuthority() || StartTime < 0.)
    {
        SetComponentTickEnabled(false);
        return;
    }
    auto* Boss=CastChecked<AWHMonsterCharacterBase>(GetOwner());
    if (Boss->IsDead() || Spells->bHeavyStaggerActive) {CancelSkill_Implementation();return;}
    const double Age=GetWorld()->GetTimeSeconds()-StartTime;
    if (bEscaping)
    {
        if (!bReleased && Age >= .30)
        {
            bReleased = true;
            FVector Destination;
            if (Victim.IsValid() && Combat->FindEscapeDestination(*Victim.Get(), EscapeDistance, Destination)
                && Boss->TeleportTo(Destination, Boss->GetActorRotation(), false, false))
            {
                Boss->GetCharacterMovement()->StopMovementImmediately();
                Boss->ForceNetUpdate();
            }
            Combat->PlayCombatBlinkVeil(true);
        }
        if (Age >= .65) CancelSkill_Implementation();
        return;
    }
    if (!bReleased && Age>=FlickRelease)
    {
        bReleased=true;
        const FVector Tip=Spells->Body->GetSocketLocation(TEXT("middle_03_r"));
        ACharacter* Target=Victim.Get();
        ReleasePush(Target,Tip,InReach(Target));
    }
    if (Age>=FlickLength) CancelSkill_Implementation();
}
void UWHLichFingerFlick::ReleasePush(ACharacter* Target,const FVector& Tip,bool bInReach)
{
    auto* Boss=CastChecked<AWHMonsterCharacterBase>(GetOwner());
    if (!Boss->HasAuthority() || Boss->IsDead()) return;
    FCollisionQueryParams Sight(SCENE_QUERY_STAT(LichSnapSight),false,Boss);
    Sight.AddIgnoredActor(Target);
    if (Target && GetWorld()->LineTraceTestByChannel(Boss->GetActorLocation(),Target->GetActorLocation(),ECC_Visibility,Sight)) bInReach=false;
    const FVector Aim=Target ? Target->GetActorLocation()+FVector::UpVector*32.f : Tip+WHLichFacing::Forward(*Boss)*Range;
    bool bHit=false;
    if (Target && bInReach)
    {
        auto* ASC=UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Target);
        if (ASC && !FWHCombatStatics::IsInvulnerable(ASC)
            && !ASC->HasMatchingGameplayTag(FGameplayTag::RequestGameplayTag(TEXT("State.Dodging")))
            && !ASC->HasMatchingGameplayTag(FGameplayTag::RequestGameplayTag(TEXT("State.Debuff.Dead"))))
        {
            const float Gap=FVector::Dist2D(Target->GetActorLocation(),Boss->GetActorLocation());
            bHit=Gap>UE_KINDA_SMALL_NUMBER && PushDistance>0.f;
            UWHChampionPushComponent::PushToChargeRange(Target,Boss,Gap+PushDistance,PushDistance/FMath::Max(.05f,PushTime));
        }
    }
    PlaySnap(Tip,Aim,bHit);
}
void UWHLichFingerFlick::CancelSkill_Implementation()
{
    if (StartTime<0.) return;
    StartTime=-1.;
    Victim.Reset();
    SetComponentTickEnabled(false);
    const auto* Boss=CastChecked<AWHMonsterCharacterBase>(GetOwner());
    if (bEscaping)
    {
        if (!bReleased) Combat->PlayCombatBlinkVeil(true);
        bEscaping = false;
    }
    else if (!Boss->IsDead() && !Spells->bHeavyStaggerActive) Spells->FinishCast();
}
void UWHLichFingerFlick::PlaySnap_Implementation(FVector_NetQuantize10 Location,FVector_NetQuantize10 Aim,bool bHit)
{
    if (GetNetMode()==NM_DedicatedServer) return;
    FActorSpawnParameters Params;
    Params.Owner=GetOwner();
    Params.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    const FVector Delta=FVector(Aim)-FVector(Location);
    if (!Delta.IsNearlyZero())
        if (auto* Pulse=GetWorld()->SpawnActor<AWHLichFlickPressure>(Location,Delta.Rotation(),Params))
            Pulse->Initialize(Delta,PressureRim);
    if (Flash) UNiagaraFunctionLibrary::SpawnSystemAtLocation(this,Flash,Location,FRotator::ZeroRotator,FVector(.35f));
    if (Crack) UGameplayStatics::PlaySoundAtLocation(this,Crack,Location,.7f);
    if (bHit && ImpactSound) UGameplayStatics::PlaySoundAtLocation(this,ImpactSound,Aim,ImpactVolume);
}

AWHLichFlickPressure::AWHLichFlickPressure()
{
    PrimaryActorTick.bCanEverTick=true;
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Origin")));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Bell(TEXT("/Game/WH/Monster/VFX/Banshee/SM_BansheeScreamBell"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Refraction(TEXT("/Game/WH/Monster/VFX/Banshee/M_BansheeScreamRefraction"));
    Air=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Refraction"));
    Edge=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("CompressionFront"));
    for (UStaticMeshComponent* Shell : {Air.Get(),Edge.Get()})
    {
        Shell->SetupAttachment(GetRootComponent());
        Shell->SetStaticMesh(Bell.Object);
        Shell->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Shell->SetGenerateOverlapEvents(false);
        Shell->SetCanEverAffectNavigation(false);
        Shell->SetCastShadow(false);
    }
    Air->SetMaterial(0,Refraction.Object);
    Edge->SetTranslucentSortPriority(1);
}
void AWHLichFlickPressure::Initialize(const FVector& Delta,UMaterialInterface* Rim)
{
    const float Reach=FMath::Clamp(Delta.Size()+95.f,95.f,215.f);
    const float Radius=Reach*.32f;
    SetActorScale3D(FVector(Reach,Radius,Radius)/100.f);
    AirMID=Air->CreateDynamicMaterialInstance(0);
    if (Rim) EdgeMID=Edge->CreateDynamicMaterialInstance(0,Rim);
    else Edge->SetVisibility(false);
    SetLifeSpan(.24f);
    UpdatePulse();
}
void AWHLichFlickPressure::Tick(float Dt)
{
    Super::Tick(Dt);
    Age+=Dt;
    UpdatePulse();
}
void AWHLichFlickPressure::UpdatePulse()
{
    const float T=FMath::Clamp(Age/.24f,0.f,1.f);
    const float Front=.08f+.90f*(1.f-FMath::Square(1.f-T));
    const float Fade=1.f-FMath::SmoothStep(.50f,1.f,T);
    for (UMaterialInstanceDynamic* Material : {AirMID.Get(),EdgeMID.Get()})
        if (Material)
        {
            Material->SetScalarParameterValue(TEXT("WaveAge"),Age);
            Material->SetScalarParameterValue(TEXT("WaveFade"),Fade);
            Material->SetScalarParameterValue(TEXT("WaveFront"),Front);
        }
}

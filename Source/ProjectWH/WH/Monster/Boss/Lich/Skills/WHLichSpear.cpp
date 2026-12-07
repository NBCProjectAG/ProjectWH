#include "WHLichSpear.h"
#include "WH/PCG/RoomTraps/WHTrapDamageEffect.h"
#include "EngineUtils.h"
#include "WHLichRainFinale.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/DecalComponent.h"
#include "WH/Monster/Boss/Lich/Movement/WHLichFacing.h"
#include "WHLichRoyalSeal.h"
#include "WHLichOrb.h"
#include "WH/Monster/WHMonsterCharacterBase.h"
#include "WH/Combat/WHCombatStatics.h"
#include "AbilitySystemGlobals.h"
#include "AbilitySystemComponent.h"
#include "Animation/AnimSequence.h"
#include "GameFramework/Character.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerController.h"
#include "Components/StaticMeshComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/MaterialBillboardComponent.h"
#include "UObject/ConstructorHelpers.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundWave.h"

namespace
{
    constexpr float WingWarningRadiusMultiplier=3.f;
    constexpr float WingImpactLife=.24f;
    constexpr float RainFlightTime=.18f;
    constexpr float SpearRiseTime=.45f;
    constexpr float SubmergeTime=.34f;
    constexpr float WaterAfterglow=.42f;
    constexpr float WaveTime=.48f;
    constexpr float FinalHold=.65f;
    const FRotator WaterTilt(20.f,0.f,8.f);

    FVector RainSourceAbove(const AActor& Boss)
    {
        const auto* Character=Cast<ACharacter>(&Boss);
        const float Top=Character ? Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 100.f;
        return Boss.GetActorLocation()+FVector::UpVector*(Top+260.f);
    }
}

UWHLichSpearRack::UWHLichSpearRack()
{
    SetIsReplicatedByDefault(true);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Plane(TEXT("/Engine/BasicShapes/Plane"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Ink(TEXT("/Game/WH/Monster/VFX/Lich/BlackSpear/M_ReaperSpearSeal"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Beam(TEXT("/Game/WH/Monster/VFX/Lich/RainFinale/M_RainFinaleBeam"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Warning(TEXT("/Game/WH/Monster/VFX/Champion/M_ChampionStompWarning"));
    LaserCylinder=Cylinder.Object;
    LaserMaterial=Beam.Object;
    LaserWarningMaterial=Warning.Object;
    static ConstructorHelpers::FObjectFinder<UStaticMesh> PuffMesh(TEXT("/Engine/BasicShapes/Sphere"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> PuffMaterial(TEXT("/Game/WH/Monster/VFX/Lich/BlackSpear/M_SealLaserImpact"));
    ImpactSphere=PuffMesh.Object;
    ImpactMaterial=PuffMaterial.Object;
    SealPlane=Plane.Object;
    SealMaterial=Ink.Object;
    PrimaryComponentTick.bCanEverTick=true;
    Range=1100.f;
    Cost=.65f;
    PairOffsets={FVector(24,81,154),FVector(16,102,103),FVector(8,137,40)};
    AimBones={TEXT("UpperChest"),TEXT("J_Bip_C_UpperChest"),TEXT("Chest"),TEXT("J_Bip_C_Chest"),TEXT("spine_04"),TEXT("spine_03"),TEXT("mixamorig:Spine2")};
}
void UWHLichSpearRack::BeginPlay()
{
    Super::BeginPlay();
    Combat=GetOwner()->FindComponentByClass<UWHLichCombatAI>();
    Spells=GetOwner()->FindComponentByClass<UWHLichOrbCast>();
    OnRep_WingStart();
}
UAnimSequence* UWHLichSpearRack::GetSummonAnimation() const
{
    return SummonAnimation ? SummonAnimation.Get() : (Spells ? Spells->RainAnimation.Get() : nullptr);
}
bool UWHLichSpearRack::CanPlanFor_Implementation(APawn* Target) const
{
    if (Combat && Combat->IsTransformedReaper())
        return !Combat->IsChangingPhase() && WingStart<0. && GetWorld()->GetTimeSeconds()>=NextSummon && IsValid(Target) && Spells && SealMaterial && SealPlane;
    return (!Combat || (!Combat->IsChangingPhase() && !Combat->IsTransformedReaper())) && IsValid(Target) && Spells && GetSummonAnimation() && !PairOffsets.IsEmpty() && SpearMesh && SpearMaterial
        && Stock.IsEmpty() && SummonEnds==0. && GetWorld()->GetTimeSeconds()>=NextSummon;
}
bool UWHLichSpearRack::StartSkill_Implementation(APawn* Target)
{
    if (!GetOwner()->HasAuthority() || !CanPlanFor(Target) || !Spells->CanChooseSpell()) return false;
    if (Combat && Combat->IsTransformedReaper())
    {
        auto* Boss=CastChecked<ACharacter>(GetOwner());
        const FVector Up=FVector::UpVector;
        const auto* Mesh=Combat->GetReaperVisual();
        const FVector Chest=Mesh ? Mesh->GetSocketLocation(TEXT("Bip001-Spine2"))
            : Boss->GetActorLocation()+Up*(.65f*Combat->GetReaperHeight()-Boss->GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
        const FVector Facing=WHLichFacing::Forward(*Boss);
        WingFrame=FTransform(FRotator(0,Facing.Rotation().Yaw,0),Chest-Facing*WingDepth);
        LaserTarget=Target;
        ShotsFired=0;
        bShotArmed=false;
        WingStart=GetWorld()->GetTimeSeconds();
        OnRep_WingStart();
        GetOwner()->ForceNetUpdate();
        return true;
    }
    SummonEnds=GetWorld()->GetTimeSeconds()+GetSummonAnimation()->GetPlayLength();
    bStockCreated=false;
    Spells->PlayCast(GetSummonAnimation(),1.f);
    return true;
}
void UWHLichSpearRack::CancelSkill_Implementation()
{
    if (WingStart>=0. && GetOwner()->HasAuthority()) EndVolley();
    if (SummonEnds>0.)
    {
        const auto* Boss=Cast<AWHMonsterCharacterBase>(GetOwner());
        if (Spells && Boss && !Boss->IsDead() && !Spells->bHeavyStaggerActive) Spells->FinishCast();
        SummonEnds=0.;
    }
}
void UWHLichSpearRack::CancelForPhaseChange()
{
    CancelSkill_Implementation();
    WingStart=-1.;
    OnRep_WingStart();
    GetOwner()->ForceNetUpdate();
    ClearStock();
    // Fired direct shots are no longer in Stock. Retire only this boss's projectiles.
    for (TActorIterator<AWHLichSpear> It(GetWorld()); It; ++It)
        if (It->GetOwner()==GetOwner()) It->Destroy();
}
void UWHLichSpearRack::ClearStock()
{
    for (AWHLichSpear* Spear:Stock) if (IsValid(Spear)) Spear->Destroy();
    if (ActiveRain.IsValid()) ActiveRain->Destroy();
    ActiveRain.Reset();
    Stock.Reset();
    Pending.Reset();
}
void UWHLichSpearRack::EndPlay(const EEndPlayReason::Type Reason)
{
    ClearWingSeals();
    ClearStock();
    Super::EndPlay(Reason);
}
APawn* UWHLichSpearRack::ChooseTarget() const
{
    APawn* Main=Spells->Casting ? Spells->Aim.Get() : nullptr;
    APawn* Best=nullptr;
    double BestScore=MAX_dbl;
    for (auto It=GetWorld()->GetPlayerControllerIterator();It;++It)
    {
        APawn* P=It->Get()?It->Get()->GetPawn().Get():nullptr;
        const auto* ASC=UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(P);
        if (!P || !ASC || ASC->HasMatchingGameplayTag(FGameplayTag::RequestGameplayTag(TEXT("State.Debuff.Dead")))) continue;
        const float Dist=FVector::Dist(GetOwner()->GetActorLocation(),P->GetActorLocation());
        if (Dist>Range || (!Main && Dist>SoloRange)) continue;
        FCollisionQueryParams Q(SCENE_QUERY_STAT(LichSpearSight),false,GetOwner());Q.AddIgnoredActor(P);
        if (GetWorld()->LineTraceTestByChannel(GetOwner()->GetActorLocation()+FVector(0,0,60),P->GetActorLocation(),ECC_Visibility,Q)) continue;
        const double Score=Dist+(PreferOtherTarget && P==Main ? Range+1.f : 0.f);
        if (Score<BestScore) {Best=P;BestScore=Score;}
    }
    return Best;
}
void UWHLichSpearRack::TickComponent(float Dt,ELevelTick Tick,FActorComponentTickFunction* Fn)
{
    Super::TickComponent(Dt,Tick,Fn);
    auto* Boss=Cast<AWHMonsterCharacterBase>(GetOwner());
    if (!Boss || Boss->IsDead())
    {
        ClearWingSeals();
        if (GetOwner()->HasAuthority()) { ClearStock(); SummonEnds=0.; WingStart=-1.; GetOwner()->ForceNetUpdate(); }
        SetComponentTickEnabled(false);
        return;
    }
    if (WingStart>=0.)
    {
        auto* GS=GetWorld()->GetGameState();
        const double Time=GS ? GS->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
        if (GetOwner()->HasAuthority()) AdvanceVolley(Time);
        if (WingStart>=0. && GetNetMode()!=NM_DedicatedServer)
        {
            DrawWingSeals();
            DrawWingLaser(Time);
        }
        return;
    }
    if (!GetOwner()->HasAuthority() || !Spells) return;
    const double Now=GetWorld()->GetTimeSeconds();
    if (Combat && (Combat->IsChangingPhase() || Combat->IsTransformedReaper())) return;
    if (IsValid(Spells->Finale) || Spells->bHeavyStaggerActive)
    {
        CancelSkill_Implementation();
        if (Pending.IsValid()) Pending->CancelWarning();
        Pending.Reset();return;
    }
    if (SummonEnds>0.)
    {
        if (!bStockCreated && Now>=SummonEnds-GetSummonAnimation()->GetPlayLength()*(1.f-SpawnFraction))
        {
            bStockCreated=true;
            for (int32 I=0;I<PairOffsets.Num()*2;++I)
            {
                FActorSpawnParameters P;P.Owner=Boss;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
                auto* Spear=GetWorld()->SpawnActor<AWHLichSpear>(Boss->GetActorLocation(),Boss->GetActorRotation(),P);
                if (Spear) {Spear->Configure(I);Stock.Add(Spear);}
            }
        }
        if (Now>=SummonEnds) {SummonEnds=0.;Spells->FinishCast();}
        return;
    }
    const auto* Seal = Boss->FindComponentByClass<UWHLichRoyalSeal>();
    if (Seal && Seal->IsSkillRunning_Implementation())
    {
        if (Pending.IsValid()) Pending->CancelWarning();
        Pending.Reset();
        return;
    }
    if (auto* Spear=Pending.Get())
    {
        if (Now<Spear->FireTime()) return;
        Spear->Fire();
        if (Spear->GetPhase()==EWHLichSpearPhase::Rising) ActiveRain=Spear;
        Stock.Remove(Spear);Pending.Reset();
        NextShot=Now+FMath::Max(.1f,ShotInterval);
        if (Stock.IsEmpty()) NextSummon=Now+SummonCooldown;
        return;
    }
    if (ActiveRain.IsValid() || Stock.IsEmpty() || Now<NextScan) return;
    const float Lead=FMath::Max(.05f,WarningTime);
    if (Now+Lead<NextShot) return;
    NextScan=Now+ScanInterval;
    if (auto* P=ChooseTarget())
    {
        auto* Spear=Stock[0].Get();
        if (!IsValid(Spear)) {Stock.RemoveAt(0);return;}
        Spear->Arm(P,Lead);Pending=Spear;
    }
}

AWHLichSpear::AWHLichSpear()
{
    PrimaryActorTick.bCanEverTick=true;
    bReplicates=true;bAlwaysRelevant=true;
    Blade=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Spear"));
    Needles=CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("RainSpears"));
    Needles->SetupAttachment(Blade);
    Needles->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Needles->SetCanEverAffectNavigation(false);
    Needles->SetCastShadow(false);
    TipFlash=CreateDefaultSubobject<UMaterialBillboardComponent>(TEXT("TipFlash"));
    TipFlash->SetupAttachment(Blade);
    TipFlash->SetVisibility(false);
    FlightTrail=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("FlightTrail"));
    FlightTrail->SetupAttachment(Blade);
    FlightTrail->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    FlightTrail->SetCanEverAffectNavigation(false);
    FlightTrail->SetCastShadow(false);
    FlightTrail->SetVisibility(false);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> TrailShape(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    FlightTrail->SetStaticMesh(TrailShape.Object);
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Dissolve(TEXT("/Game/WH/Monster/Weapons/Lich/BlackSpear/M_LichSpearUnweave"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Sparks(TEXT("/Game/WH/Monster/Weapons/Lich/BlackSpear/M_LichLooseMana"));
    UnweaveMaterial=Dissolve.Object;
    Needles->SetNumCustomDataFloats(1);
    ManaMotes=CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("LooseMana"));
    ManaMotes->SetupAttachment(Blade);
    ManaMotes->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    ManaMotes->SetCanEverAffectNavigation(false);
    ManaMotes->SetCastShadow(false);
    ManaMotes->SetStaticMesh(TrailShape.Object);
    ManaMotes->SetMaterial(0,Sparks.Object);
    WaterSurface=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("RainWaterSurface"));
    FinalSpear=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("RainFinalSpear"));
    FinalSpear->SetupAttachment(Blade);
    FinalSpear->SetAbsolute(true,true,true);
    FinalSpear->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    FinalSpear->SetCanEverAffectNavigation(false);
    FinalSpear->SetVisibility(false);
    WaterSurface->SetupAttachment(Blade);
    WaterSurface->SetAbsolute(true,true,true);
    WaterSurface->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    WaterSurface->SetCanEverAffectNavigation(false);
    WaterSurface->SetCastShadow(false);
    WaterSurface->SetVisibility(false);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Plane(TEXT("/Engine/BasicShapes/Plane"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Water(TEXT("/Game/WH/Monster/Weapons/Lich/BlackSpear/M_LichRainWater"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Entering(TEXT("/Game/WH/Monster/Weapons/Lich/BlackSpear/M_LichRainEnteringSpear"));
    ImpactSurface=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("RainGroundShockwave"));
    ImpactSurface->SetupAttachment(Blade);
    ImpactSurface->SetAbsolute(true,true,true);
    ImpactSurface->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    ImpactSurface->SetCanEverAffectNavigation(false);
    ImpactSurface->SetCastShadow(false);
    ImpactSurface->SetVisibility(false);
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Burst(TEXT("/Game/WH/Monster/Weapons/Lich/BlackSpear/M_LichSpearGroundBurst"));
    static ConstructorHelpers::FObjectFinder<USoundWave> Boom(TEXT("/Game/WH/Monster/Audio/Champion/SW_ChampionGroundImpact"));
    GroundImpactSound=Boom.Object;
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Fracture(TEXT("/Game/WH/Monster/Weapons/Lich/BlackSpear/M_LichSpearFracture"));
    StoneFractureMaterial=Fracture.Object;
    ImpactSurface->SetStaticMesh(Plane.Object);
    ImpactSurface->SetMaterial(0,Burst.Object);
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> DustMaterial(TEXT("/Game/WH/Monster/Weapons/Lich/BlackSpear/M_LichRainStoneDust"));
    FineDust=CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("RainLandingDust"));
    FineDust->SetupAttachment(Blade);
    FineDust->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    FineDust->SetCanEverAffectNavigation(false);
    FineDust->SetCastShadow(false);
    FineDust->SetNumCustomDataFloats(1);
    FineDust->SetStaticMesh(Plane.Object);
    FineDust->SetMaterial(0,DustMaterial.Object);
    WaterSurface->SetStaticMesh(Plane.Object);
    WaterSurface->SetMaterial(0,Water.Object);
    EnteringMaterial=Entering.Object;
    RainTrails=CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("RainTipTrails"));
    RainTrails->SetupAttachment(Blade);
    RainTrails->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    RainTrails->SetCanEverAffectNavigation(false);
    RainTrails->SetCastShadow(false);
    FlightTrail->SetRelativeRotation(FRotator(90.f,0.f,0.f));
    SetRootComponent(Blade);Blade->SetCollisionEnabled(ECollisionEnabled::NoCollision);Blade->SetCanEverAffectNavigation(false);
}
double AWHLichSpear::Clock() const
{
    const auto* GS=GetWorld()->GetGameState();
    return GS ? GS->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
}
void AWHLichSpear::UpdateStored()
{
    if (!Settings || !Settings->PairOffsets.IsValidIndex(Slot/2)) return;
    const float Side=Slot%2==0 ? -1.f : 1.f;
    const FVector Offset=Settings->PairOffsets[Slot/2];
    const FVector F=WHLichFacing::Forward(*GetOwner());
    const FVector R=FVector::CrossProduct(F,FVector::UpVector);
    const FVector Tip=GetOwner()->GetActorLocation()+R*(Side*Offset.Y)+F*Offset.X
        +FVector(0,0,Offset.Z+Settings->BobHeight*FMath::Sin(Clock()*Settings->BobRate+Slot));
    FRotator Facing=F.Rotation();
    Facing.Pitch+=Settings->RestPitch;
    Facing.Yaw+=Side*Settings->RestInwardYaw;
    SetActorLocationAndRotation(Tip,Facing);
}
void AWHLichSpear::Configure(int32 Index){
    Slot=Index;
    const auto* AI=GetOwner()->FindComponentByClass<UWHLichCombatAI>();
    bRainShot=AI && AI->UsesEmpoweredOrb();
    Settings=GetOwner()->FindComponentByClass<UWHLichSpearRack>();
    UpdateStored();
    ForceNetUpdate();
}
namespace
{

    FVector GetSpearAimPoint(const APawn& Target,const UWHLichSpearRack& Rack)
    {
        const ACharacter* Character=Cast<ACharacter>(&Target);
        if (!Character) return Target.GetActorLocation()+FVector::UpVector*Rack.AimOffset;
        const UCapsuleComponent* Capsule=Character->GetCapsuleComponent();
        const FVector Center=Capsule->GetComponentLocation();
        const FVector Up=Capsule->GetUpVector();
        const float HalfHeight=Capsule->GetScaledCapsuleHalfHeight();
        if (const USkeletalMeshComponent* Mesh=Character->GetMesh())
        {
            for (const FName Bone : Rack.AimBones)
            {
                if (Mesh->GetBoneIndex(Bone)==INDEX_NONE) continue;
                const FVector Chest=Mesh->GetSocketLocation(Bone);
                const float Height=FVector::DotProduct(Chest-Center,Up);
                if (Height>0.f && Height<HalfHeight) return Chest+Up*Rack.AimOffset;
            }
        }
        return Center+Up*(HalfHeight*Rack.FallbackHeight+Rack.AimOffset);
    }
}

void AWHLichSpear::Arm(APawn* P,float Duration)
{
    UpdateStored();
    State.Phase=EWHLichSpearPhase::Warning;
    State.Origin=GetActorLocation()-GetActorForwardVector()*Settings->PivotDistance;
    State.InitialDirection=GetActorForwardVector();
    State.Direction=(GetSpearAimPoint(*P,*Settings)-State.Origin).GetSafeNormal();
    RainTarget=P;
    if (bRainShot) State.Direction=FVector::UpVector;
    State.Start=Clock();State.Duration=Duration;ForceNetUpdate();
}
void AWHLichSpear::CancelWarning(){State.Phase=EWHLichSpearPhase::Stored;ForceNetUpdate();}
void AWHLichSpear::Fire()
{
    const FVector LaunchTip=State.Origin+FVector(State.Direction)*Settings->PivotDistance;
    SetActorLocationAndRotation(LaunchTip,State.Direction.Rotation());
    State.Origin=LaunchTip;
    if (bRainShot && RainTarget.IsValid())
    {
        State.Phase=EWHLichSpearPhase::Rising;
        State.Start=Clock();
        State.Duration=SpearRiseTime+SubmergeTime;
        State.WaterCenter=RainSourceAbove(*GetOwner());
        RainCenter=GetOwner()->GetActorLocation();
        ForceNetUpdate();
        return;
    }
    State.Phase=EWHLichSpearPhase::Flight;State.Start=Clock();SetLifeSpan(Settings->FlightLifetime);ForceNetUpdate();
}
void AWHLichSpear::Tick(float Dt)
{
    Super::Tick(Dt);
    if (!GetOwner()) return;
    if (!Settings) Settings=GetOwner()->FindComponentByClass<UWHLichSpearRack>();
    if (!Settings) return;
    if (!Material && GetNetMode()!=NM_DedicatedServer)
    {
        auto* Rack=Settings.Get();
        if (Rack->SpearMesh && Rack->SpearMaterial)
        {
            Blade->SetStaticMesh(Rack->SpearMesh);
            Material=Blade->CreateDynamicMaterialInstance(0,Rack->SpearMaterial);
            if (Rack->TipMaterial)
            {
                TipGlow=UMaterialInstanceDynamic::Create(Rack->TipMaterial,this);
                auto* TrailMaterial=FlightTrail->CreateDynamicMaterialInstance(0,Rack->TipMaterial);
                TrailMaterial->SetScalarParameterValue(TEXT("FlightTrail"),1.f);
                TipFlash->AddElement(TipGlow,nullptr,false,Rack->FlashSize,Rack->FlashSize,nullptr);
            }
        }
    }
    const float Age=FMath::Max(0.f,float(Clock()-State.Start));
    if (State.Phase==EWHLichSpearPhase::Rising || State.Phase==EWHLichSpearPhase::Rain)
    {
        TipFlash->SetVisibility(false);
        FlightTrail->SetVisibility(false);
        if (Material && LastGlow!=0.f) {Material->SetScalarParameterValue(TEXT("Flare"),0.f);LastGlow=0.f;}
        if (State.Phase==EWHLichSpearPhase::Rising)
        {
            const FVector Source=State.WaterCenter;
            const FVector Path=Source-FVector(State.Origin);
            const float Submerged=FMath::Clamp((Age-SpearRiseTime)/SubmergeTime,0.f,1.f);
            const FVector Tip=FVector(State.Origin)+Path*FMath::Clamp(Age/SpearRiseTime,0.f,1.f)
                +Path.GetSafeNormal()*155.f*Submerged;
            SetActorLocationAndRotation(Tip,Path.Rotation());
            if (Age>=SpearRiseTime && GetNetMode()!=NM_DedicatedServer)
            {
                UpdateWater(Age-SpearRiseTime,0.f);
                if (!EnteringInstance && EnteringMaterial)
                    EnteringInstance=Blade->CreateDynamicMaterialInstance(0,EnteringMaterial);
                if (EnteringInstance) EnteringInstance->SetScalarParameterValue(TEXT("Submerged"),Submerged);
            }
            if (HasAuthority() && Age>=State.Duration)
            {
                State.Phase=EWHLichSpearPhase::Rain;
                const FVector BossPos=GetOwner()->GetActorLocation();
                const FVector ToTarget=RainTarget.IsValid()?RainTarget->GetActorLocation()-BossPos:WHLichFacing::Forward(*GetOwner());
                FVector Start=BossPos+ToTarget.GetSafeNormal2D()*FMath::Min(Settings->RainStartOffset,static_cast<float>(ToTarget.Size2D()));
                FHitResult Floor;
                if (GetWorld()->LineTraceSingleByObjectType(Floor,Start+FVector::UpVector*80.f,Start-FVector::UpVector*2000.f,
                    FCollisionObjectQueryParams(ECC_WorldStatic),FCollisionQueryParams(SCENE_QUERY_STAT(LichRainStart),true,GetOwner())))
                    Start.Z=Floor.ImpactPoint.Z;
                else if (RainTarget.IsValid()) Start.Z=RainTarget->GetNavAgentLocation().Z;
                RainCenter=Start;
                State.Origin=RainCenter;
                State.Start=Clock();
                State.Duration=FMath::Max(.5f,Settings->RainDuration);
                NextImpact=State.Start+RainFlightTime;
                ForceNetUpdate();
            }
        }
        else TickRain(Dt,Age);
        return;
    }
    float Glow=0.f;
    if (State.Phase==EWHLichSpearPhase::Stored) UpdateStored();
    else
    {

        if (State.Phase==EWHLichSpearPhase::Warning)
        {
            const float Progress=FMath::Clamp(Age/(State.Duration*Settings->TurnFraction),0.f,1.f);
            const float TurnAlpha=FMath::SmoothStep(0.f,1.f,Progress);
            const FQuat Aim=FQuat::Slerp(State.InitialDirection.Rotation().Quaternion(),State.Direction.Rotation().Quaternion(),TurnAlpha);
            SetActorLocationAndRotation(State.Origin+Aim.GetForwardVector()*Settings->PivotDistance,Aim);
            Glow=.18f+.82f*FMath::Square(FMath::Clamp(Age/State.Duration,0.f,1.f));
        }
        else
        {
            SetActorRotation(State.Direction.Rotation());
            // The warning flash ends on release. The wake grows behind the moving blade.
            if (TipGlow && Settings->TrailLength>0.f && Settings->TrailWidth>0.f)
            {
                const float Length=FMath::Min(Age*Settings->FlightSpeed,Settings->TrailLength);
                FlightTrail->SetRelativeLocation(FVector(-Settings->TrailOffset-Length*.5f,0.f,0.f));
                FlightTrail->SetRelativeScale3D(FVector(Settings->TrailWidth/100.f,Settings->TrailWidth/100.f,Length/100.f));
                FlightTrail->SetVisibility(true);
            }
            const FVector Next=State.Origin+FVector(State.Direction)*(Settings->FlightSpeed*Age);
            if (HasAuthority())
            {
                FCollisionQueryParams Q(SCENE_QUERY_STAT(LichSpearHit),false,GetOwner());Q.AddIgnoredActor(this);
                FCollisionObjectQueryParams Objects;Objects.AddObjectTypesToQuery(ECC_Pawn);
                Objects.AddObjectTypesToQuery(ECC_WorldStatic);Objects.AddObjectTypesToQuery(ECC_WorldDynamic);
                FHitResult Hit;
                if (GetWorld()->SweepSingleByObjectType(Hit,GetActorLocation(),Next,FQuat::Identity,Objects,FCollisionShape::MakeSphere(Settings->HitRadius),Q))
                {Strike(Hit,Settings->DamageId);Destroy();return;}
            }
            SetActorLocation(Next);
        }
    }
    if (Material && !FMath::IsNearlyEqual(LastGlow,Glow))
    {
        Material->SetScalarParameterValue(TEXT("Flare"),Glow);
        if (TipGlow)
        {
            TipGlow->SetScalarParameterValue(TEXT("Flare"),Glow);
            TipFlash->SetVisibility(Glow>0.f);
        }
        LastGlow=Glow;
    }
}
void AWHLichSpear::Strike(const FHitResult& Hit,FName DamageId)
{
    auto* C=Cast<ACharacter>(Hit.GetActor());
    auto* ASC=UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(C);
    auto* Rack=GetOwner()->FindComponentByClass<UWHLichSpearRack>();
    if (!C || !C->IsPlayerControlled() || !ASC || !Rack || DamageId.IsNone() || FWHCombatStatics::IsInvulnerable(ASC)
        || ASC->HasMatchingGameplayTag(FGameplayTag::RequestGameplayTag(TEXT("State.Dodging")))
        || ASC->HasMatchingGameplayTag(FGameplayTag::RequestGameplayTag(TEXT("State.Debuff.Dead")))) return;
    FWHCombatStatics::ApplyRowDamage(GetOwner(),this,ASC,DamageId,&Hit);
}
void AWHLichSpear::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(AWHLichSpear,RainCenter);
    DOREPLIFETIME(AWHLichSpear,Slot);
    DOREPLIFETIME(AWHLichSpear,State);
}

void AWHLichSpear::UpdateWater(float Age,float Closing)
{
    if (!WaterMaterial)
    {
        WaterMaterial=WaterSurface->CreateDynamicMaterialInstance(0);
        WaterSurface->SetWorldLocationAndRotation(State.WaterCenter,WaterTilt);
        WaterSurface->SetWorldScale3D(FVector(2.8f,2.8f,1.f));
        WaterSurface->SetVisibility(true);
    }
    if (WaterMaterial)
    {
        WaterMaterial->SetScalarParameterValue(TEXT("WaveAge"),Age);
        WaterMaterial->SetScalarParameterValue(TEXT("Closing"),Closing);
    }
}

void AWHLichSpear::TickRain(float Dt,float Age)
{
    Blade->SetVisibility(false);
    SetActorLocationAndRotation(State.Origin,FRotator::ZeroRotator);
    constexpr float Fall=RainFlightTime;
    constexpr float Planted=.42f;
    MoteTransforms.Reset();
    const bool bEmitting=Age<State.Duration;
    if (HasAuthority())
    {

        if (bEmitting && RainTarget.IsValid())
        {
            const FVector Goal=RainTarget->GetNavAgentLocation();
            const FVector Offset=Goal-FVector(RainCenter);
            FVector Next=RainCenter;
            if (bRainApproaching)
            {
                // Let the first volley land in front of the boss before the footprint sweeps out.
                const float Step=Settings->RainApproachSpeed*FMath::Clamp(Age-.18f,0.f,Dt);
                const float Distance=Offset.Size2D();
                Next+=Offset.GetSafeNormal2D()*FMath::Min(Step,Distance);
                bRainApproaching=Distance>Step+2.f;
            }
            else
            {
                const FVector Desired=Offset.GetSafeNormal2D()*Settings->RainSpeed;
                RainVelocity=FMath::VInterpTo(RainVelocity,Desired,Dt,4.f);
                Next+=RainVelocity*Dt;
            }
            // Object queries can land on nonblocking room volumes. Trace the visible stone
            // from just above the target's feet so overhead decorations stay out of the path.
            FCollisionQueryParams FloorQuery(SCENE_QUERY_STAT(LichRainFloor),true,GetOwner());
            FloorQuery.AddIgnoredActor(this);
            for (auto It=GetWorld()->GetPlayerControllerIterator();It;++It)
                if (const APlayerController* PC=It->Get()) FloorQuery.AddIgnoredActor(PC->GetPawn());
            const FVector Probe(Next.X,Next.Y,FMath::Min(Next.Z+140.,Goal.Z+70.));
            FHitResult Floor;
            if (GetWorld()->LineTraceSingleByChannel(Floor,Probe,Probe-FVector::UpVector*600.,
                ECC_Visibility,FloorQuery) && Floor.ImpactNormal.Z>.45f)
                Next.Z=Floor.ImpactPoint.Z;
            RainCenter=Next;
        }
        LandingHistory.Emplace(Age,FVector(RainCenter));
        const float ReleaseAge=Age-Fall;
        while (LandingHistory.Num()>1 && LandingHistory[1].Key<=ReleaseAge)
            LandingHistory.RemoveAt(0,1,EAllowShrinking::No);
        if (bEmitting && Clock()>=NextImpact)
        {
            const FVector ImpactCenter=LandingHistory[0].Value;
            NextImpact=Clock()+FMath::Max(.1f,Settings->RainHitInterval);
            for (auto It=GetWorld()->GetPlayerControllerIterator();It;++It)
            {
                ACharacter* P=It->Get()?It->Get()->GetCharacter():nullptr;
                if (!P || FVector::DistSquared2D(P->GetActorLocation(),ImpactCenter)>FMath::Square(Settings->RainRadius)
                    || FMath::Abs(P->GetNavAgentLocation().Z-ImpactCenter.Z)>150.f) continue;
                Strike(FHitResult(P,P->GetCapsuleComponent(),P->GetActorLocation(),FVector::UpVector),Settings->RainDamageId);
            }
        }
    }
    if (!bEmitting)
    {
        const float Elapsed=Age-State.Duration;
        TickFinalSpear(Elapsed);
        if (HasAuthority() && Elapsed>=FMath::Max(.05f,Settings->FinalFlightTime)+FinalHold)
        {
            Destroy();
            return;
        }
    }
    if (GetNetMode()==NM_DedicatedServer) return;
    UpdateWater(Age+SubmergeTime,FMath::Clamp((Age-State.Duration)/WaterAfterglow,0.f,1.f));
    if (!Needles->GetStaticMesh())
    {
        Needles->SetStaticMesh(Settings->SpearMesh);
        Needles->SetMaterial(0,UnweaveMaterial);
        if (Settings->TipMaterial)
        {
            RainTrails->SetStaticMesh(FlightTrail->GetStaticMesh());
            auto* Wake=RainTrails->CreateDynamicMaterialInstance(0,Settings->TipMaterial);
            Wake->SetScalarParameterValue(TEXT("FlightTrail"),1.f);
        }
    }
    // Recycle instance slots. Each drop retains its landing point while the pursuit turns.
    constexpr int32 Rate=220;
    constexpr int32 Slots=164;
    const int32 Due=FMath::FloorToInt(FMath::Min(Age,State.Duration-Fall)*Rate);
    SpawnedDrops=FMath::Max(SpawnedDrops,Due-Slots);
    const FVector SourceCenter=State.WaterCenter;
    while (SpawnedDrops<Due)
    {
        const int32 Index=SpawnedDrops++;
        FRandomStream R(Index*127+Slot);
        const float Angle=R.FRandRange(0.f,2.f*PI);
        const FVector Ground=FVector(RainCenter)+Settings->RainRadius*FMath::Sqrt(R.FRand())*FVector(FMath::Cos(Angle),FMath::Sin(Angle),0);
        const float PortAngle=2.f*PI*(Index%5)/5.f;
        const FVector Port(68.f*FMath::Cos(PortAngle)+R.FRandRange(-15.f,15.f),
            68.f*FMath::Sin(PortAngle)+R.FRandRange(-15.f,15.f),-2.f);
        const FVector Source=SourceCenter+WaterTilt.RotateVector(Port);
        FDrop Drop{Source,Ground,double(Index+1)/Rate,R.FRandRange(.24f,.38f)};
        const int32 I=Index%Slots;
        if (!Drops.IsValidIndex(I)) { Drops.SetNum(I+1); DropTransforms.SetNum(I+1); }
        Drops[I]=Drop;
    }
    while (Needles->GetInstanceCount()<Drops.Num()) Needles->AddInstance(FTransform::Identity);
    TrailTransforms.Reset();
    for (int32 I=0;I<Drops.Num();++I)
    {
        const FDrop& Drop=Drops[I];
        const float Life=Age-Drop.Born;
        const float Unweave=FMath::Clamp((Life-Fall-.06f)/(Planted-.06f),0.f,1.f);
        const FVector Path=Drop.Ground-FVector::UpVector*5.f-Drop.Source;
        const float Progress=FMath::Clamp(Life/Fall,0.f,1.f);
        const FVector Tip=Drop.Source+Path*Progress;
        const FVector Forward=Path.GetSafeNormal();
        if (Life>=0.f && Life<Fall && Settings->TipMaterial)
        {
            const float Length=FMath::Min(Path.Size()*Progress,Drop.Size*250.f);
            const float Width=Drop.Size*12.f;
            const FVector Center=Tip-FVector(State.Origin)-Forward*(Length*.5f);
            TrailTransforms.Emplace(FQuat::FindBetweenNormals(FVector::UpVector,-Forward),Center,FVector(Width,Width,Length)/100.f);
        }
        // Four reusable wisps cover this 164-slot pool. Each starts at its own planted tip.
        constexpr int32 DustStride=41;
        if (I%DustStride==0)
        {
            const int32 DustIndex=I/DustStride;
            const float T=FMath::Clamp((Life-Fall)/.32f,0.f,1.f);
            const FVector Drift=Path.GetSafeNormal2D()*6.f+FVector::UpVector*9.f;
            const FVector Center=Drop.Ground-FVector(State.Origin)+FVector::UpVector*2.f+Drift*T;
            const float Width=(Life>Fall && T<1.f)?(.16f+.25f*T):0.f;
            const FTransform Puff(FRotator(28.f,Slot*41.f+I*17.f,0.f),Center,FVector(Width,Width*.75f,1.f));
            if (FineDust->GetInstanceCount()<=DustIndex) FineDust->AddInstance(Puff);
            else FineDust->UpdateInstanceTransform(DustIndex,Puff,false,false,true);
            FineDust->SetCustomDataValue(DustIndex,0,T,true);
        }
        Needles->SetCustomDataValue(I,0,FMath::Min(Unweave*1.35f,1.f),false);
        if (Unweave>0.f && Unweave<1.f && I%3==0)
            AddManaMotes(Tip,Forward,155.f*Drop.Size,Unweave,I,false);
        DropTransforms[I]=FTransform(Forward.Rotation(),Tip-FVector(State.Origin),FVector(Drop.Size));
    }
    // Reuse peak airborne slots; collapse the spare streaks as drops land.
    while (RainTrails->GetInstanceCount()<TrailTransforms.Num()) RainTrails->AddInstance(FTransform::Identity);
    while (TrailTransforms.Num()<RainTrails->GetInstanceCount())
        TrailTransforms.Emplace(FQuat::Identity,FVector::ZeroVector,FVector::ZeroVector);
    if (!TrailTransforms.IsEmpty()) RainTrails->BatchUpdateInstancesTransforms(0,TrailTransforms,false,true,true);
    while (ManaMotes->GetInstanceCount()<MoteTransforms.Num()) ManaMotes->AddInstance(FTransform::Identity);
    while (MoteTransforms.Num()<ManaMotes->GetInstanceCount())
        MoteTransforms.Emplace(FQuat::Identity,FVector::ZeroVector,FVector::ZeroVector);
    if (!MoteTransforms.IsEmpty()) ManaMotes->BatchUpdateInstancesTransforms(0,MoteTransforms,false,true,true);
    if (!DropTransforms.IsEmpty()) Needles->BatchUpdateInstancesTransforms(0,DropTransforms,false,true,true);
}
void AWHLichSpear::TickFinalSpear(float Elapsed)
{
    const FVector Start=State.WaterCenter;
    // RainCenter stops tracking at release, so sidestepping the last spear is possible.
    const FVector Path=FVector(RainCenter)-Start;
    const float Flight=FMath::Max(.05f,Settings->FinalFlightTime);
    const float Progress=FMath::Square(FMath::Clamp(Elapsed/Flight,0.f,1.f));
    const FVector Tip=Start+Path*Progress;
    const float Scale=FMath::Max(1.f,Settings->FinalSpearScale);
    if (HasAuthority() && Progress>FinalSweepProgress)
    {
        TArray<FHitResult> Hits;
        FCollisionQueryParams Query(SCENE_QUERY_STAT(LichRainFinisher),false,GetOwner());
        GetWorld()->SweepMultiByObjectType(Hits,Start+Path*FinalSweepProgress,Tip,FQuat::Identity,
            FCollisionObjectQueryParams(ECC_Pawn),FCollisionShape::MakeSphere(10.f*Scale),Query);
        FinalSweepProgress=Progress;
        for (const FHitResult& Hit:Hits)
        {
            ACharacter* Player=Cast<ACharacter>(Hit.GetActor());
            if (!Player || !Player->IsPlayerControlled() || FinalSpearHits.Contains(Player)) continue;
            FinalSpearHits.Add(Player);
            Strike(Hit,Settings->FinalSpearDamageId);
        }
    }
    if (Elapsed>=Flight) TickGroundImpact(Elapsed-Flight);
    if (GetNetMode()==NM_DedicatedServer) return;
    if (!FinalSpear->IsVisible())
    {
        FinalSpear->SetStaticMesh(Settings->SpearMesh);
        FinalInk=FinalSpear->CreateDynamicMaterialInstance(0,UnweaveMaterial);
        FinalSpear->SetVisibility(true);
    }
    const float LengthScale=FMath::Min(Scale,Path.Size()*Progress/155.f);
    FVector RenderTip=Tip;
    FRotator RenderRotation=Path.Rotation();
    if (Elapsed>Flight)
    {
        const float ImpactAge=Elapsed-Flight;
        const float Drive=FMath::Clamp(ImpactAge/.14f,0.f,1.f);
        // The surface contact stays pinned as the blade drives in and the exposed shaft settles.
        const float EmbeddedLength=155.f*LengthScale*.28f*(1.f-FMath::Pow(1.f-Drive,2.5f));
        const float Settle=FMath::Clamp(ImpactAge/.38f,0.f,1.f);
        const float Flex=FMath::Sin(3.f*PI*Settle)*FMath::Square(1.f-Settle);
        RenderRotation.Pitch+=3.8f*Flex;
        RenderRotation.Yaw+=1.4f*Flex;
        RenderTip=FVector(RainCenter)+RenderRotation.Vector()*EmbeddedLength;
    }
    FinalSpear->SetWorldTransform(FTransform(RenderRotation,RenderTip,FVector(LengthScale,Scale,Scale)));
    if (Elapsed>Flight+.18f)
    {
        const float T=FMath::Clamp((Elapsed-Flight-.18f)/(FinalHold-.18f),0.f,1.f);
        if (FinalInk) FinalInk->SetScalarParameterValue(TEXT("Dissolve"),FMath::Min(T*1.4f,1.f));
        AddManaMotes(RenderTip,RenderRotation.Vector(),155.f*LengthScale,T,Slot+821,true);
    }
}
void AWHLichSpear::TickGroundImpact(float ImpactAge)
{
    const FVector Ground=RainCenter;
    const float Radius=FMath::Max(0.f,Settings->FinalImpactRadius);
    if (!bImpactStarted)
    {
        bImpactStarted=true;
        if (HasAuthority() && Radius>0.f)
        {
            for (auto It=GetWorld()->GetPlayerControllerIterator();It;++It)
            {
                ACharacter* Player=It->Get() ? It->Get()->GetCharacter() : nullptr;
                if (!Player || FinalSpearHits.Contains(Player)) continue;
                const FVector Feet=Player->GetNavAgentLocation();
                if (FVector::DistSquared2D(Feet,Ground)>FMath::Square(Radius) || FMath::Abs(Feet.Z-Ground.Z)>140.f) continue;
                Strike(FHitResult(Player,Player->GetCapsuleComponent(),Feet,FVector::UpVector),Settings->FinalSpearDamageId);
            }
        }
        if (GetNetMode()!=NM_DedicatedServer && ImpactAge<WaveTime)
        {
            UGameplayStatics::PlaySoundAtLocation(this,GroundImpactSound,Ground,.75f,.9f);
            if (StoneFractureMaterial && Radius>0.f)
            {
                const float Extent=Radius*.82f;
                const float Yaw=(Ground-FVector(State.WaterCenter)).Rotation().Yaw+Slot*37.f;
                // World-owned decal continues fading after the spear and its chips disappear.
                if (UDecalComponent* Mark=UGameplayStatics::SpawnDecalAtLocation(this,StoneFractureMaterial,
                    FVector(12.f,Extent,Extent),Ground,FRotator(-90.f,Yaw,0.f),4.5f))
                {
                    Mark->SetFadeScreenSize(0.f);
                    if (auto* Ink=Mark->CreateDynamicMaterialInstance())
                        Ink->SetScalarParameterValue(TEXT("Birth"),GetWorld()->GetTimeSeconds()-ImpactAge);
                }
            }
            ImpactMaterial=ImpactSurface->CreateDynamicMaterialInstance(0);
            ImpactSurface->SetWorldLocation(Ground+FVector::UpVector);
            ImpactSurface->SetWorldScale3D(FVector(Radius/50.f,Radius/50.f,1.f));
            ImpactSurface->SetVisibility(Radius>0.f);
        }
    }
    if (ImpactMaterial)
    {
        ImpactMaterial->SetScalarParameterValue(TEXT("ImpactAge"),FMath::Clamp(ImpactAge/WaveTime,0.f,1.f));
        if (ImpactAge>=WaveTime) ImpactSurface->SetVisibility(false);
    }
}

void AWHLichSpear::AddManaMotes(const FVector& Tip,const FVector& Forward,float Length,float Time,int32 Seed,bool bLarge)
{
    FRandomStream Stream(Seed+7867);
    const int32 Count=bLarge?40:3;
    for (int32 I=0; I<Count; ++I)
    {
        const float Along=Stream.FRandRange(bLarge?.30f:.12f,.99f);
        const float Delay=.12f+.30f*(1.f-Along)+Stream.FRandRange(0.f,.13f);
        const FVector Drift=Stream.VRand()*(bLarge?36.f:9.f)+FVector::UpVector*(bLarge?72.f:19.f);
        const float Size=Stream.FRandRange(.65f,1.35f)*(bLarge?3.3f:1.45f);
        const float Age=FMath::Clamp((Time-Delay)/(1.f-Delay),0.f,1.f);
        if (Age<=0.f || Age>=1.f) continue;
        const float Diameter=Size*FMath::SmoothStep(0.f,.12f,Age)*(1.f-FMath::SmoothStep(.45f,1.f,Age));
        const FVector Pos=Tip-Forward*(Along*Length)+Drift*Age;
        MoteTransforms.Emplace(FQuat::Identity,Pos-FVector(State.Origin),FVector(.8f,1.f,1.45f)*(Diameter/100.f));
    }
}
void UWHLichSpearRack::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(UWHLichSpearRack,WingFrame);
    DOREPLIFETIME(UWHLichSpearRack,WingStart);
    DOREPLIFETIME(UWHLichSpearRack,LaserCue);
}

void UWHLichSpearRack::OnRep_WingStart()
{
    bWingsFullyOpen=false;
    if (WingStart<0.) ClearWingSeals();
    SetComponentTickEnabled(GetOwner()->HasAuthority() || WingStart>=0.);
}

void UWHLichSpearRack::ClearWingSeals()
{
    for (UStaticMeshComponent* Seal : WingSeals)
        if (Seal) Seal->DestroyComponent();
    WingSeals.Reset();
    for (UStaticMeshComponent* Beam : LaserVisuals)
        Beam->DestroyComponent();
    LaserVisuals.Reset();
    for (UDecalComponent* Mark : LaserWarnings) Mark->DestroyComponent();
    LaserWarnings.Reset();
    for (UInstancedStaticMeshComponent* Puff : WingImpacts) Puff->DestroyComponent();
    WingImpacts.Reset();
    for (double& Start : ImpactStarts) Start=-1.;
}

void UWHLichSpearRack::DrawWingSeals()
{
    if (bWingsFullyOpen || !SealPlane || !SealMaterial) return;
    if (WingSeals.IsEmpty())
    {
        for (int32 Index=0; Index<6; ++Index)
        {
            auto* Seal=NewObject<UStaticMeshComponent>(GetOwner());
            Seal->SetAbsolute(true,true,true);
            Seal->SetStaticMesh(SealPlane);
            Seal->SetMaterial(0,SealMaterial);
            Seal->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Seal->SetGenerateOverlapEvents(false);
            Seal->SetCanEverAffectNavigation(false);
            Seal->SetCastShadow(false);
            Seal->ComponentTags.Add(TEXT("ReaperSpearSeal"));
            Seal->RegisterComponent();
            WingSeals.Add(Seal);
        }
    }
    const auto* GS=GetWorld()->GetGameState();
    const float Age=(GS ? GS->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds())-WingStart;
    const FVector Up=FVector::UpVector;
    const FVector Right=WingFrame.GetUnitAxis(EAxis::Y);
    const FVector Forward=WingFrame.GetUnitAxis(EAxis::X);
    bWingsFullyOpen=Age>=FMath::Max(.1f,WingOpenTime);
    // Upper, outer and lower lobes. Distances and diameters are in world centimeters.
    static constexpr float Spread[]={135.f,200.f,112.f};
    static constexpr float Lift[]={140.f,28.f,-67.f};
    static constexpr float Diameter[]={139.f,103.f,83.f};
    for (int32 Index=0; Index<WingSeals.Num(); ++Index)
    {
        const int32 Pair=Index/2;
        const float Side=(Index%2) ? 1.f : -1.f;
        const float Alpha=FMath::SmoothStep(0.f,.78f,Age/FMath::Max(.1f,WingOpenTime)-Pair*.11f);
        const FVector Out=Right*Side;
        const FVector Center=WingFrame.GetLocation()+Out*FMath::Lerp(22.f,Spread[Pair],Alpha)+Up*FMath::Lerp(8.f,Lift[Pair],Alpha);
        const FVector Normal=(Forward+Out*FMath::Lerp(.95f,.25f,Alpha)).GetSafeNormal();
        const float Size=FMath::Max(.001f,Alpha)*Diameter[Pair]/100.f;
        WingSeals[Index]->SetWorldTransform(FTransform(FRotationMatrix::MakeFromZX(Normal,Up).ToQuat(),Center,FVector(Size)));
    }
}

void UWHLichSpearRack::EndVolley()
{
    WingStart=-1.;
    LaserCue=FWHWingLaserCue();
    bShotArmed=false;
    LaserTarget.Reset();
    NextSummon=GetWorld()->GetTimeSeconds()+SummonCooldown;
    OnRep_WingStart();
    GetOwner()->ForceNetUpdate();
}

void UWHLichSpearRack::AdvanceVolley(double Now)
{
    const float Interval=FMath::Max(.4f,LaserInterval);
    if (ShotsFired>=LaserCount)
    {
        if (Now>=WingStart+ShotsFired*Interval+WingImpactLife) EndVolley();
        return;
    }
    const double RoundStart=WingStart+ShotsFired*Interval;
    if (!bShotArmed && Now>=RoundStart)
    {
        APawn* Target=LaserTarget.Get();
        auto* ASC=UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Target);
        if (!ASC || ASC->HasMatchingGameplayTag(FGameplayTag::RequestGameplayTag(TEXT("State.Debuff.Dead"))))
        {
            EndVolley();
            return;
        }
        const FVector Pos=Target->GetActorLocation();
        FCollisionQueryParams Query(SCENE_QUERY_STAT(WingLaserGround),false,GetOwner());
        for (auto It=GetWorld()->GetPlayerControllerIterator(); It; ++It)
            if (It->IsValid()) Query.AddIgnoredActor(It->Get()->GetPawn());
        FHitResult Hit;
        if (!GetWorld()->LineTraceSingleByChannel(Hit,Pos,Pos-FVector(0,0,2200),ECC_Visibility,Query))
        {
            EndVolley();
            return;
        }
        LaserCue.Ground=Hit.ImpactPoint;
        LaserCue.FireAt=RoundStart;
        // Shuffle six jittered time slots. Every seal fires once and has a distinct onset.
        LaserCue.FireOffsets.SetNum(6);
        const float Lead=ShotsFired==0 ? .46f : .23f;
        const float SlotWidth=(.90f-Lead)/6.f;
        for (int32 Slot=0; Slot<6; ++Slot)
            LaserCue.FireOffsets[Slot]=Interval*(Lead+(Slot+FMath::FRandRange(.08f,.92f))*SlotWidth);
        for (int32 Slot=5; Slot>0; --Slot)
            LaserCue.FireOffsets.Swap(Slot,FMath::RandRange(0,Slot));
        FiredSealMask=0;
        HitThisBarrage.Reset();
        LaserCue.Impacts.Reset(6);
        for (int32 Seal=0; Seal<6; ++Seal)
        {
            FVector Impact=LaserCue.Ground;
            for (int32 Attempt=0; Attempt<8; ++Attempt)
            {
                const FVector2D Offset=FMath::RandPointInCircle(LaserRadius);
                const FVector Probe=FVector(LaserCue.Ground)+FVector(Offset.X,Offset.Y,90.f);
                FHitResult Floor;
                if (GetWorld()->LineTraceSingleByChannel(Floor,Probe,Probe-FVector(0,0,180),ECC_Visibility,Query)
                    && Floor.ImpactNormal.Z>.5f)
                {
                    Impact=Floor.ImpactPoint;
                    break;
                }
            }
            LaserCue.Impacts.Add(Impact);
        }
        bShotArmed=true;
        GetOwner()->ForceNetUpdate();
    }
    if (!bShotArmed) return;
    for (int32 Seal=0; Seal<LaserCue.FireOffsets.Num(); ++Seal)
    {
        const uint8 Bit=1u<<Seal;
        if ((FiredSealMask & Bit) || Now<LaserCue.FireAt+LaserCue.FireOffsets[Seal]) continue;
        FiredSealMask|=Bit;
        ApplyWingLaserImpact(LaserCue.Impacts[Seal]);
    }
    if (FiredSealMask==0x3f)
    {
        bShotArmed=false;
        ++ShotsFired;
    }
}

void UWHLichSpearRack::ApplyWingLaserImpact(const FVector& Impact)
{
    for (auto It=GetWorld()->GetPlayerControllerIterator(); It; ++It)
    {
        ACharacter* Victim=It->IsValid() ? It->Get()->GetCharacter() : nullptr;
        if (!Victim) continue;
        const FVector Feet=Victim->GetActorLocation()-FVector::UpVector*Victim->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
        if (FVector::DistSquared2D(Feet,LaserCue.Ground)>FMath::Square(LaserRadius)) continue;
        if (HitThisBarrage.Contains(Victim) || FVector::DistSquared2D(Feet,Impact)>FMath::Square(LaserHitRadius)
            || FMath::Abs(Feet.Z-Impact.Z)>100.f) continue;
        auto* ASC=UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Victim);
        if (!ASC || LaserDamage<=0.f || FWHCombatStatics::IsInvulnerable(ASC)
            || ASC->HasMatchingGameplayTag(FGameplayTag::RequestGameplayTag(TEXT("State.Dodging")))
            || ASC->HasMatchingGameplayTag(FGameplayTag::RequestGameplayTag(TEXT("State.Debuff.Dead")))) continue;
        auto Context=ASC->MakeEffectContext();
        Context.AddInstigator(GetOwner(),GetOwner());
        FGameplayEffectSpec Spec(GetDefault<UWHTrapDamageEffect>(),Context,1.f);
        Spec.SetSetByCallerMagnitude(FGameplayTag::RequestGameplayTag(TEXT("Data.Trap.Damage")),LaserDamage);
        HitThisBarrage.Add(Victim);
        ASC->ApplyGameplayEffectSpecToSelf(Spec);
    }
}

void UWHLichSpearRack::DrawWingLaser(double Now)
{
    if (LaserCue.FireAt<WingStart || WingSeals.Num()!=6 || LaserCue.Impacts.Num()!=6 || LaserCue.FireOffsets.Num()!=6) return;
    const float Age=Now-LaserCue.FireAt;
    const float Interval=FMath::Max(.4f,LaserInterval);
    const float BeamLife=FMath::Min(.12f,Interval*.10f);
    for (int32 Index=0; Index<WingSeals.Num(); ++Index)
    {
        const float BeamAge=Age-LaserCue.FireOffsets[Index];
        const FVector End=LaserCue.Impacts[Index];
        if (!LaserWarnings.IsValidIndex(Index))
        {
            auto* Mark=NewObject<UDecalComponent>(GetOwner());
            Mark->ComponentTags.Add(TEXT("ReaperLaserMark"));
            Mark->SetDecalMaterial(LaserWarningMaterial);
            const float WarningRadius=LaserHitRadius*WingWarningRadiusMultiplier;
            Mark->DecalSize=FVector(16.f,WarningRadius,WarningRadius);
            Mark->FadeScreenSize=0.f;
            Mark->RegisterComponent();
            LaserWarnings.Add(Mark);
        }
        LaserWarnings[Index]->SetWorldLocationAndRotation(End,FRotator(-90,0,0));
        LaserWarnings[Index]->SetVisibility(BeamAge<0.f);
        DrawWingContact(Index,Now,LaserCue.FireAt+LaserCue.FireOffsets[Index],End);
        if (!LaserVisuals.IsValidIndex(Index))
        {
            auto* Beam=NewObject<UStaticMeshComponent>(GetOwner());
            Beam->ComponentTags.Add(TEXT("ReaperSealLaser"));
            Beam->SetStaticMesh(LaserCylinder);
            Beam->SetMaterial(0,LaserMaterial);
            Beam->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Beam->SetCanEverAffectNavigation(false);
            Beam->SetCastShadow(false);
            Beam->RegisterComponent();
            LaserVisuals.Add(Beam);
        }
        if (BeamAge<0.f || BeamAge>=BeamLife)
        {
            LaserVisuals[Index]->SetVisibility(false);
            continue;
        }
        const float Width=(2.f*LaserHitRadius/100.f)*(1.f-FMath::SmoothStep(.4f,1.f,BeamAge/BeamLife));
        const FVector Start=WingSeals[Index]->GetComponentLocation();
        const FVector Delta=End-Start;
        UStaticMeshComponent* Beam=LaserVisuals[Index];
        Beam->SetWorldTransform(FTransform(FRotationMatrix::MakeFromZ(Delta).ToQuat(),(Start+End)*.5f,FVector(Width,Width,Delta.Size()/100.f)));
        Beam->SetVisibility(true);
    }
}

void UWHLichSpearRack::DrawWingContact(int32 Slot,double Now,double FireTime,const FVector& Ground)
{
    if (!ImpactSphere || !ImpactMaterial) return;
    if (!WingImpacts.IsValidIndex(Slot))
    {
        auto* Puff=NewObject<UInstancedStaticMeshComponent>(GetOwner());
        Puff->ComponentTags.Add(TEXT("ReaperLaserImpact"));
        Puff->SetStaticMesh(ImpactSphere);
        Puff->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Puff->SetGenerateOverlapEvents(false);
        Puff->SetCanEverAffectNavigation(false);
        Puff->SetCastShadow(false);
        Puff->SetMaterial(0,ImpactMaterial);
        Puff->RegisterComponent();
        Puff->CreateDynamicMaterialInstance(0);
        for (int32 I=0; I<7; ++I) Puff->AddInstance(FTransform::Identity);
        Puff->SetVisibility(false);
        WingImpacts.Add(Puff);
        ImpactStarts[Slot]=-1.;
    }
    UInstancedStaticMeshComponent* Puff=WingImpacts[Slot];
    if (Now>=FireTime && FireTime!=ImpactStarts[Slot])
    {
        ImpactStarts[Slot]=FireTime;
        Puff->SetWorldLocation(Ground+FVector(0,0,1));
    }
    const float Life=float(Now-ImpactStarts[Slot])/WingImpactLife;
    const bool Active=ImpactStarts[Slot]>=0. && Life>=0.f && Life<1.f;
    Puff->SetVisibility(Active);
    if (!Active) return;
    const float Expansion=1.f-FMath::Square(1.f-Life);
    CastChecked<UMaterialInstanceDynamic>(Puff->GetMaterial(0))->SetScalarParameterValue(TEXT("Life"),Life);
    const float Size=FMath::Lerp(.12f,.40f,Expansion);
    Puff->UpdateInstanceTransform(0,FTransform(FQuat::Identity,FVector(0,0,4.f+7.f*Expansion),FVector(Size,Size,Size*.85f)),false,false,true);
    for (int32 I=0; I<6; ++I)
    {
        const float Angle=Slot*.81f+I*2.39996f;
        const FVector Dir=FVector(FMath::Cos(Angle),FMath::Sin(Angle),.36f+.15f*(I%3)).GetSafeNormal();
        const FVector Offset=Dir*(5.f+Expansion*(15.f+3.f*(I%3)));
        const float Width=.024f*(1.f-Life);
        Puff->UpdateInstanceTransform(I+1,FTransform(FRotationMatrix::MakeFromZ(Dir).ToQuat(),Offset,
            FVector(Width,Width,.135f*(1.f-Life))),false,I==5,true);
    }
}

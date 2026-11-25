#include "WHLichSpear.h"
#include "WH/Monster/Boss/Lich/Movement/WHLichFacing.h"
#include "WHLichRoyalSeal.h"
#include "WHLichOrb.h"
#include "WH/Monster/WHMonsterCharacterBase.h"
#include "WH/Combat/WHCombatStatics.h"
#include "WH/PCG/RoomTraps/WHTrapDamageEffect.h"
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

UWHLichSpearRack::UWHLichSpearRack()
{
    PrimaryComponentTick.bCanEverTick=true;
    Range=1100.f;
    Cost=.65f;
    PairOffsets={FVector(24,81,154),FVector(16,102,103),FVector(8,137,40)};
    AimBones={TEXT("UpperChest"),TEXT("J_Bip_C_UpperChest"),TEXT("Chest"),TEXT("J_Bip_C_Chest"),TEXT("spine_04"),TEXT("spine_03"),TEXT("mixamorig:Spine2")};
}
void UWHLichSpearRack::BeginPlay()
{
    Super::BeginPlay();
    Spells=GetOwner()->FindComponentByClass<UWHLichOrbCast>();
    SetComponentTickEnabled(GetOwner()->HasAuthority());
}
UAnimSequence* UWHLichSpearRack::GetSummonAnimation() const
{
    return SummonAnimation ? SummonAnimation.Get() : (Spells ? Spells->RainAnimation.Get() : nullptr);
}
bool UWHLichSpearRack::CanPlanFor_Implementation(APawn* Target) const
{
    return IsValid(Target) && Spells && GetSummonAnimation() && !PairOffsets.IsEmpty() && SpearMesh && SpearMaterial
        && Stock.IsEmpty() && SummonEnds==0. && GetWorld()->GetTimeSeconds()>=NextSummon;
}
bool UWHLichSpearRack::StartSkill_Implementation(APawn* Target)
{
    if (!GetOwner()->HasAuthority() || !CanPlanFor(Target) || !Spells->CanChooseSpell()) return false;
    SummonEnds=GetWorld()->GetTimeSeconds()+GetSummonAnimation()->GetPlayLength();
    bStockCreated=false;
    Spells->PlayCast(GetSummonAnimation(),1.f);
    return true;
}
void UWHLichSpearRack::CancelSkill_Implementation()
{
    if (SummonEnds>0.)
    {
        const auto* Boss=Cast<AWHMonsterCharacterBase>(GetOwner());
        if (Spells && Boss && !Boss->IsDead() && !Spells->bHeavyStaggerActive) Spells->FinishCast();
        SummonEnds=0.;
    }
}
void UWHLichSpearRack::ClearStock()
{
    for (AWHLichSpear* Spear:Stock) if (IsValid(Spear)) Spear->Destroy();
    Stock.Reset();
    Pending.Reset();
}
void UWHLichSpearRack::EndPlay(const EEndPlayReason::Type Reason)
{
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
    if (!Boss || !Spells || Boss->IsDead()) {ClearStock();SummonEnds=0.;SetComponentTickEnabled(false);return;}
    const double Now=GetWorld()->GetTimeSeconds();
    if (Spells->bHeavyStaggerActive)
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
        Stock.Remove(Spear);Pending.Reset();
        NextShot=Now+FMath::Max(.1f,ShotInterval);
        if (Stock.IsEmpty()) NextSummon=Now+SummonCooldown;
        return;
    }
    if (Stock.IsEmpty() || Now<NextScan) return;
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
    State.Start=Clock();State.Duration=Duration;ForceNetUpdate();
}
void AWHLichSpear::CancelWarning(){State.Phase=EWHLichSpearPhase::Stored;ForceNetUpdate();}
void AWHLichSpear::Fire()
{
    const FVector LaunchTip=State.Origin+FVector(State.Direction)*Settings->PivotDistance;
    SetActorLocationAndRotation(LaunchTip,State.Direction.Rotation());
    State.Origin=LaunchTip;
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
                {Strike(Hit);Destroy();return;}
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
void AWHLichSpear::Strike(const FHitResult& Hit)
{
    auto* C=Cast<ACharacter>(Hit.GetActor());
    auto* ASC=UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(C);
    auto* Rack=GetOwner()->FindComponentByClass<UWHLichSpearRack>();
    if (!C || !C->IsPlayerControlled() || !ASC || !Rack || Rack->Damage<=0.f || FWHCombatStatics::IsInvulnerable(ASC)
        || ASC->HasMatchingGameplayTag(FGameplayTag::RequestGameplayTag(TEXT("State.Dodging")))
        || ASC->HasMatchingGameplayTag(FGameplayTag::RequestGameplayTag(TEXT("State.Debuff.Dead")))) return;
    auto Context=ASC->MakeEffectContext();Context.AddInstigator(GetOwner(),this);Context.AddHitResult(Hit);
    FGameplayEffectSpec Spec(GetDefault<UWHTrapDamageEffect>(),Context,1.f);
    Spec.SetSetByCallerMagnitude(FGameplayTag::RequestGameplayTag(TEXT("Data.Trap.Damage")),Rack->Damage);
    ASC->ApplyGameplayEffectSpecToSelf(Spec);
}
void AWHLichSpear::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(AWHLichSpear,Slot);
    DOREPLIFETIME(AWHLichSpear,State);
}

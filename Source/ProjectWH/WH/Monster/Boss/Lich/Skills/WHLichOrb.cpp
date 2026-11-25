#include "WHLichOrb.h"
#include "WH/Monster/Boss/Lich/AI/WHLichCombatAI.h"
#include "WH/Monster/Banshee/WHBansheeCursedRain.h"
#include "WH/Monster/Boss/Lich/Movement/WHLichPhaseOneWalk.h"
#include "WH/Monster/WHMonsterCharacterBase.h"
#include "WH/Combat/WHDamageTypes.h"
#include "Net/UnrealNetwork.h"
#include "Animation/AnimSequence.h"
#include "AbilitySystemGlobals.h"
#include "AbilitySystemComponent.h"
#include "GameFramework/Character.h"
#include "Components/CapsuleComponent.h"
#include "WH/Combat/WHCombatStatics.h"
#include "WH/PCG/RoomTraps/WHTrapDamageEffect.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SphereComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
    UE_DEFINE_GAMEPLAY_TAG_STATIC(LichSpecies, "Monster.Species.Boss.Lich");
    constexpr float ReleaseRadius=26.f;
    constexpr int32 SurfaceArcCount=4;
    constexpr int32 TailCount=2;

    constexpr int32 AccentCount=3;
    const FName AnchorParams[]={TEXT("Hips"),TEXT("Chest"),TEXT("LS"),TEXT("LE"),TEXT("LW"),TEXT("RS"),TEXT("RE"),TEXT("RW")};
    const FName ManukaBones[]={TEXT("Hips"),TEXT("Chest"),TEXT("UpperArm_L"),TEXT("LowerArm_L"),TEXT("Hand_L"),TEXT("UpperArm_R"),TEXT("LowerArm_R"),TEXT("Hand_R")};
    const FName MannyBones[]={TEXT("pelvis"),TEXT("spine_03"),TEXT("upperarm_l"),TEXT("lowerarm_l"),TEXT("hand_l"),TEXT("upperarm_r"),TEXT("lowerarm_r"),TEXT("hand_r")};
}

AWHLichOrb::AWHLichOrb()
{
    PrimaryActorTick.bCanEverTick=true;
    bReplicates=true;
    SetReplicateMovement(true);
    Collision=CreateDefaultSubobject<USphereComponent>(TEXT("Collision"));
    SetRootComponent(Collision);
    Collision->InitSphereRadius(ReleaseRadius);
    Collision->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Collision->SetCollisionResponseToAllChannels(ECR_Ignore);
    for(auto Channel:{ECC_WorldStatic,ECC_WorldDynamic,ECC_Pawn}) Collision->SetCollisionResponseToChannel(Channel,ECR_Block);
    Visual=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("DarkCore"));
    Visual->SetupAttachment(Collision);
    Visual->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Orb(TEXT("/Game/WH/Monster/VFX/Banshee/M_BansheeBlackOrb"));
    Visual->SetStaticMesh(Sphere.Object);
    Visual->SetMaterial(0,Orb.Object);
    Visual->SetRelativeScale3D(FVector(ReleaseRadius/50.f));
    ChargeSparks=CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("ChargeSparks"));
    ChargeSparks->SetupAttachment(Collision);
    ChargeSparks->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    ChargeSparks->SetCastShadow(false);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Arc(TEXT("/Game/WH/Monster/VFX/Lich/SM_LichArc"));
    ChargeSparks->SetStaticMesh(Arc.Object);
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Spark(TEXT("/Game/WH/Monster/VFX/Lich/M_LichOrbSpark"));
    ChargeSparks->SetMaterial(0,Spark.Object);
    ChargeSparks->SetVisibility(false);
    SurfaceArcs=CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("SurfaceArcs"));
    SurfaceArcs->SetupAttachment(Collision);
    SurfaceArcs->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    SurfaceArcs->SetCastShadow(false);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> ShellArc(TEXT("/Game/WH/Monster/VFX/Lich/SM_LichOrbSurfaceArc"));
    SurfaceArcs->SetStaticMesh(ShellArc.Object);
    SurfaceArcs->SetMaterial(0,Spark.Object);
    SurfaceArcs->SetVisibility(false);
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Conduction(TEXT("/Game/WH/Monster/VFX/Lich/M_LichImpactConduction"));
    ConductionMaterial=Conduction.Object;
    static ConstructorHelpers::FObjectFinder<USkeletalMesh> UpperBody(
        TEXT("/Game/WH/Monster/VFX/Lich/SK_LichConductionUpperBody"));
    ConductionUpperBody = UpperBody.Object;
    Flight=CreateDefaultSubobject<UProjectileMovementComponent>(TEXT("Flight"));
    Flight->ProjectileGravityScale=0;
    Flight->bAutoActivate=false;
    Flight->OnProjectileStop.AddDynamic(this,&AWHLichOrb::Impact);
}
void AWHLichOrb::UpdateCharge(USkeletalMeshComponent& HandMesh,const FVector& AimPoint,float Progress)
{
    // Preserve the original charge size, then swell rapidly in the release pose.
    const float BaseRadius=FMath::Lerp(1.f,13.f,FMath::SmoothStep(0.f,.75f,Progress));
    const float Radius=ReleaseScale*(BaseRadius+13.f*FMath::SmoothStep(.75f,.98f,Progress));
    const FVector Wrist=HandMesh.GetSocketLocation(TEXT("hand_r"));
    const FVector Palm=FMath::Lerp(Wrist,HandMesh.GetSocketLocation(TEXT("middle_01_r")),.82);
    const FVector Finger=HandMesh.GetSocketLocation(TEXT("middle_03_r"))-Wrist;
    const FVector Across=HandMesh.GetSocketLocation(TEXT("index_01_r"))-HandMesh.GetSocketLocation(TEXT("pinky_01_r"));
    FVector Normal=FVector::CrossProduct(Finger,Across).GetSafeNormal();
    const FVector Forward=(AimPoint-Palm).GetSafeNormal();
    if(FVector::DotProduct(Normal,Forward)<0)Normal=-Normal;
    const FVector Out=FMath::Lerp(Normal,Forward,.65+.35*FMath::SmoothStep(.68f,1.f,Progress)).GetSafeNormal();
    SetActorLocation(Palm+Out*(Radius+3.f));
    SetActorScale3D(FVector(Radius/ReleaseRadius));
}

void AWHLichOrb::Tick(float Dt)
{
    Super::Tick(Dt);
    if(BurstAge>=0.f){DrawImpact(Dt);return;}
    if (HasAuthority() && bInFlight && GuidedTarget.IsValid() && !ImpactConsumed)
    {
        const FVector Heading = Flight->Velocity.GetSafeNormal();
        const FVector Desired = (GuidedTarget->GetActorLocation()-GetActorLocation()).GetSafeNormal();
        const double Angle = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(Heading | Desired, -1., 1.)));
        if (Angle > BreakAngleDegrees || Desired.IsNearlyZero())
            GuidedTarget.Reset();
        else if (Angle > UE_KINDA_SMALL_NUMBER)
        {
            const FVector Axis = FVector::CrossProduct(Heading, Desired).GetSafeNormal();
            const FVector NewHeading = Heading.RotateAngleAxis(FMath::Min<double>(Angle, TurnDegreesPerSecond*Dt), Axis);
            Flight->Velocity = NewHeading*Flight->Velocity.Size();
            SetActorRotation(NewHeading.Rotation());
        }
    }
    if(GetNetMode()!=NM_DedicatedServer && (bInFlight || GetAttachParentActor()))DrawOrbSurface(Dt);
}
void AWHLichOrb::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(AWHLichOrb,bInFlight);
    DOREPLIFETIME(AWHLichOrb,ReleaseScale);
}
void AWHLichOrb::DrawOrbSurface(float Dt)
{
    SparkTime+=Dt;
    if(!SurfaceArcs->GetInstanceCount()){
        for(int I=0;I<SurfaceArcCount;++I)SurfaceArcs->AddInstance(FTransform::Identity);
    }
    if(!ChargeSparks->GetInstanceCount()){
        for(int I=0;I<TailCount+AccentCount;++I)ChargeSparks->AddInstance(FTransform(FQuat::Identity,FVector::ZeroVector,FVector::ZeroVector));
    }
    SurfaceArcs->SetVisibility(true);
    ChargeSparks->SetVisibility(true);
    // The imported fork ends near -Y. Point each end toward the rear hemisphere.
    const FVector Tip=FVector(.05,-.99,-.1).GetSafeNormal();
    const FVector Rear=FVector(-.83,.54,.14).GetSafeNormal();
    const FQuat Align=FQuat::FindBetweenNormals(Tip,Rear);
    for(int I=0;I<SurfaceArcCount;++I){
        const float T=SparkTime*(1.8f+I*.29f)+I*1.58f;
        const float Flick=FMath::Sin(FMath::FloorToFloat(SparkTime*16.f+I)*4.2f+I);
        const FQuat Spin(FVector::ForwardVector,T+.075f*Flick);
        const FQuat Twist(Tip,I*1.7f+.55f*FMath::Sin(T));
        const FQuat Orientation=Spin*Align*Twist;
        const bool Lit=Flick>-.79f || I==0;
        SurfaceArcs->UpdateInstanceTransform(I,FTransform(Orientation,FVector::ZeroVector,FVector(Lit?1.f:0.f)),false,I==SurfaceArcCount-1,true);
        if(bInFlight && I<TailCount){
            const FVector Start=Orientation.RotateVector(Tip)*ReleaseRadius;
            const float Length=(18.f+4.f*FMath::Sin(2.f*T))*(I==0?1.f:.66f);
            const FVector Axis=(FVector::BackwardVector+.16f*Start.GetSafeNormal()).GetSafeNormal();
            const FQuat Roll=FRotationMatrix::MakeFromZ(Axis).ToQuat()*FQuat(FVector::UpVector,T+Flick*.22f);
            const FTransform Tail(Roll,Start+Axis*(Length*.5f),FVector(.12,.12,Length*.01f)*(Lit?1.f:0.f));
            ChargeSparks->UpdateInstanceTransform(I,Tail,false,false,true);
        }
    }
    for(int I=0;I<AccentCount;++I){
        const float Time=SparkTime*(2.f+.31f*I)+I*.37f;
        const float Phase=FMath::Frac(Time);
        const float Pulse=Phase<.52f?FMath::Sin(PI*Phase/.52f):0.f;
        FRandomStream Seed(I*793+FMath::FloorToInt(Time)*121);
        const FVector Bias=I==0?FVector::UpVector:(I==1?FVector::DownVector:FVector::RightVector);
        const FVector Ray=(Bias+.34f*Seed.VRand()).GetSafeNormal();
        const FVector Local=GetActorQuat().UnrotateVector(Ray);
        const float Length=Seed.FRandRange(9.f,17.f)*Pulse;
        const FQuat Rot=FRotationMatrix::MakeFromZ(Local).ToQuat()*FQuat(FVector::UpVector,Seed.FRandRange(-PI,PI));
        const FTransform Accent(Rot,Local*(ReleaseRadius+.5f*Length),FVector(.11f*Pulse,.11f*Pulse,.01f*Length));
        ChargeSparks->UpdateInstanceTransform(TailCount+I,Accent,false,I==AccentCount-1,true);
    }
}
void AWHLichOrb::SetGuidance(APawn* Target, float Scale, float TurnRate, float BreakAngle)
{
    GuidedTarget = Target;
    ReleaseScale = Scale;
    TurnDegreesPerSecond = TurnRate;
    BreakAngleDegrees = BreakAngle;
}
void AWHLichOrb::OnRep_FlightAppearance()
{
    if (bInFlight) SetActorScale3D(FVector(ReleaseScale));
}
void AWHLichOrb::Launch(const FVector& Velocity)
{
    ChargeSparks->SetVisibility(false);
    DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
    SetActorScale3D(FVector(ReleaseScale));
    bInFlight=true;
    SetActorRotation(Velocity.Rotation());
    DrawOrbSurface(0.f);
    Collision->IgnoreActorWhenMoving(GetOwner(),true);
    Collision->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    Flight->SetUpdatedComponent(Collision);
    Flight->Velocity=Velocity;
    Flight->Activate();
    SetLifeSpan(3.f);
    ForceNetUpdate();
}
void AWHLichOrb::Impact(const FHitResult& Hit)
{
    if(!HasAuthority() || ImpactConsumed)return;
    ImpactConsumed=true;
    Collision->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    ACharacter* Victim=Cast<ACharacter>(Hit.GetActor());
    auto* ASC=UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Victim);
    const FGameplayTag Dodge=FGameplayTag::RequestGameplayTag(TEXT("State.Dodging"),false);
    if(!Victim || !Victim->IsPlayerControlled() || !ASC || FWHCombatStatics::IsInvulnerable(ASC)
       || (Dodge.IsValid() && ASC->HasMatchingGameplayTag(Dodge))
       || ASC->HasMatchingGameplayTag(FGameplayTag::RequestGameplayTag(TEXT("State.Debuff.Dead")))){
        Destroy();return;
    }
    if(DamageOnImpact>0.f){
        FGameplayEffectContextHandle Context(UAbilitySystemGlobals::Get().AllocGameplayEffectContext());
        Context.AddInstigator(GetOwner(),this);
        Context.AddHitResult(Hit);
        FGameplayEffectSpec Spec(GetDefault<UWHTrapDamageEffect>(),Context,1.f);
        Spec.SetSetByCallerMagnitude(FGameplayTag::RequestGameplayTag(TEXT("Data.Trap.Damage")),DamageOnImpact);
        ASC->ApplyGameplayEffectSpecToSelf(Spec);
    }
    ShowImpact(Victim,Hit.ImpactPoint);
    SetLifeSpan(.65f);
}
void AWHLichOrb::ShowImpact_Implementation(ACharacter* Victim,FVector_NetQuantize Point)
{
    SurfaceArcs->SetVisibility(false);
    Visual->SetVisibility(false);
    ChargeSparks->SetVisibility(false);
    BurstAge=0.f;
    if(!Victim || !ConductionMaterial || GetNetMode()==NM_DedicatedServer)return;
    ImpactMesh=Victim->GetMesh();
    if(!ImpactMesh.IsValid() || !ImpactMesh->GetSkeletalMeshAsset())return;
    for(int I=0;I<UE_ARRAY_COUNT(AnchorParams);++I){
        const FName Bone=ImpactMesh->DoesSocketExist(ManukaBones[I])?ManukaBones[I]:MannyBones[I];
        if(!ImpactMesh->DoesSocketExist(Bone))return;
        AnchorBones.Add(Bone);
    }
    ConductionOverlay=NewObject<USkeletalMeshComponent>(this);
    ConductionOverlay->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    ConductionOverlay->SetGenerateOverlapEvents(false);
    ConductionOverlay->SetCastShadow(false);
    ConductionOverlay->SetCanEverAffectNavigation(false);
    ConductionOverlay->SetupAttachment(ImpactMesh.Get());
    USkeletalMesh* SourceMesh = ImpactMesh->GetSkeletalMeshAsset();
    static const FSoftObjectPath ProxySource(
        TEXT("/Game/WH/Characters/Heroes/BattleMage/VRM/SK_MANUKA_Custom.SK_MANUKA_Custom"));
    const bool bUseUpperBody = ConductionUpperBody && FSoftObjectPath(SourceMesh) == ProxySource;
    ConductionOverlay->SetSkeletalMeshAsset(bUseUpperBody ? ConductionUpperBody.Get() : SourceMesh);
    if (bUseUpperBody)
    {
        ConductionOverlay->SetVisibleInRayTracing(false);
        ConductionOverlay->SetRenderInDepthPass(false);
        ConductionOverlay->bUseAttachParentBound = true;
    }
    ConductionOverlay->SetLeaderPoseComponent(ImpactMesh.Get());
    ConductionMID=UMaterialInstanceDynamic::Create(ConductionMaterial,this);
    ConductionMID->SetVectorParameterValue(TEXT("Hit"),FLinearColor(FVector(Point)));
    for(int I=0;I<ConductionOverlay->GetNumMaterials();++I)ConductionOverlay->SetMaterial(I,ConductionMID);
    ConductionOverlay->RegisterComponent();
    AddInstanceComponent(ConductionOverlay);
    DrawImpact(0.f);
}
void AWHLichOrb::DrawImpact(float Dt)
{
    BurstAge+=Dt;
    if(!ConductionOverlay)return;
    if(!ImpactMesh.IsValid() || BurstAge>=.57f){
        ConductionOverlay->DestroyComponent();
        ConductionOverlay=nullptr;
        return;
    }
    for(int I=0;I<AnchorBones.Num();++I){
        ConductionMID->SetVectorParameterValue(AnchorParams[I],FLinearColor(ImpactMesh->GetSocketLocation(AnchorBones[I])));
    }
    ConductionMID->SetScalarParameterValue(TEXT("Age"),BurstAge);
}
UWHLichOrbCast::UWHLichOrbCast()
{
    PrimaryComponentTick.bCanEverTick=true;
    PrimaryComponentTick.TickGroup=TG_PostPhysics;
    SetIsReplicatedByDefault(true);
    static ConstructorHelpers::FObjectFinder<UAnimSequence> Reaction(TEXT("/Game/WH/Monster/BP/Anima/Lich/Manny/A_Lich_HeartClutch"));
    HeavyStaggerAnimation = Reaction.Object;
}
void UWHLichOrbCast::BeginPlay()
{
    Super::BeginPlay();
    Body=GetOwner()->FindComponentByClass<USkeletalMeshComponent>();
    if(!Body || !Body->DoesSocketExist(TEXT("hand_r"))){SetComponentTickEnabled(false);return;}
    Rain = GetOwner()->FindComponentByClass<UWHBansheeCursedRainComponent>();
    Walk = GetOwner()->FindComponentByClass<UWHLichPhaseOneWalk>();
    if (auto* Monster = Cast<AWHMonsterCharacterBase>(GetOwner()))
    {
        if (Monster->GetSpeciesTag() == LichSpecies && Monster->HasAuthority())
            Monster->GetAbilitySystemComponent()->AddLooseGameplayTag(WHDamageTags::Grade_Boss);
    }
    AddTickPrerequisiteComponent(Body);
    Body->VisibilityBasedAnimTickOption=EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
}
bool UWHLichOrbCast::CastAt(APawn* Target)
{
    if(!GetOwner()->HasAuthority() || Casting || bHeavyStaggerActive || !IsValid(Target) || !Body || !CastAnimation || !IdleAnimation || GetWorld()->GetTimeSeconds()<NextSearch)return false;
    if (const auto* Monster = Cast<AWHMonsterCharacterBase>(GetOwner()); Monster && Monster->IsDead()) return false;
    FActorSpawnParameters Params;
    Params.Owner=GetOwner();
    Params.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    auto* Orb=GetWorld()->SpawnActor<AWHLichOrb>(Body->GetSocketLocation(TEXT("hand_r")),FRotator::ZeroRotator,Params);
    if(!Orb)return false;
    CastProjectileSpeed = ProjectileSpeed;
    const auto* Combat = GetOwner()->FindComponentByClass<UWHLichCombatAI>();
    if (Combat && Combat->UsesEmpoweredOrb())
    {
        Orb->SetGuidance(Target, EmpoweredScale, GuidanceTurnRate, GuidanceBreakAngle);
        CastProjectileSpeed *= EmpoweredSpeedScale;
    }
    Orb->DamageOnImpact=FMath::Max(0.f,HitDamage);
    if (Walk) Walk->RequestWalkVelocity(FVector::ZeroVector);
    Aim=Target;Held=Orb;Casting=true;
    Orb->AttachToComponent(Body,FAttachmentTransformRules::SnapToTargetNotIncludingScale,TEXT("hand_r"));
    Orb->GetRootComponent()->SetAbsolute(false,false,true);
    Orb->UpdateCharge(*Body,Target->GetActorLocation(),0.f);
    bRainCast = false;
    PlayCast(CastAnimation, 1.f);
    return true;
}
bool UWHLichOrbCast::TryCastRain(APawn* Target, float Now)
{
    if (!CanChooseSpell() || !CanUseRain() || !Rain->CanTargetForCast(Cast<AWHMonsterCharacterBase>(GetOwner()), Target)) return false;
    Aim = Target;
    Casting = true;
    bRainCast = true;
    bRainReleased = false;
    Rain->NextCastTime = Now + FMath::Max(.1f, Rain->Cooldown);
    PlayCast(RainAnimation, FMath::Max(.1f, Rain->CastPlayRate));
    return true;
}

void UWHLichOrbCast::PlayCast_Implementation(UAnimSequence* Sequence, float Rate)
{
    if (!Body || !Sequence) return;
    LocomotionBeforeCast = Body->GetAnimationMode() == EAnimationMode::AnimationBlueprint
        ? Body->GetAnimClass() : nullptr;
    Body->PlayAnimation(Sequence, false);
    Body->SetPlayRate(Rate);
}
void UWHLichOrbCast::FinishCast_Implementation()
{
    if (!Body) return;
    if (LocomotionBeforeCast) Body->SetAnimInstanceClass(LocomotionBeforeCast);
    else if (IdleAnimation) Body->PlayAnimation(IdleAnimation, true);
    LocomotionBeforeCast = nullptr;
}
void UWHLichOrbCast::SetHeavyStagger_Implementation(bool bActive, float Duration)
{
    const auto* Monster = Cast<AWHMonsterCharacterBase>(GetOwner());
    if (!Body || !Monster || !HeavyStaggerAnimation) return;

    if (!bActive)
    {
        if (!bHeavyStaggerActive) return;
        bHeavyStaggerActive = false;
        if (!Monster->IsDead() && GetNetMode() != NM_DedicatedServer)
        {
            if (auto* Instance = Body->GetSingleNodeInstance();
                Instance && Instance->GetCurrentAsset() == HeavyStaggerAnimation)
                FinishCast_Implementation();
        }
        return;
    }
    if (Monster->IsDead()) return;
    if (GetOwner()->HasAuthority())
    {
        if (Held.IsValid()) Held->Destroy();
        Held.Reset();
        Aim.Reset();
        if (Casting) NextSearch = GetWorld()->GetTimeSeconds() + Cooldown;
        Casting = false;
        if (Walk) Walk->RequestWalkVelocity(FVector::ZeroVector);
    }
    bHeavyStaggerActive = true;
    if (GetNetMode() == NM_DedicatedServer) return;
    if (Body->GetAnimationMode() == EAnimationMode::AnimationBlueprint)
        LocomotionBeforeCast = Body->GetAnimClass();
    Body->PlayAnimation(HeavyStaggerAnimation, false);
    Body->SetPlayRate(HeavyStaggerAnimation->GetPlayLength() / FMath::Max(.1f, Duration));
}

void UWHLichOrbCast::TickComponent(float Dt,ELevelTick Tick,FActorComponentTickFunction* Fn)
{
    Super::TickComponent(Dt,Tick,Fn);
    if(!GetOwner()->HasAuthority() || !Body)return;
    const float Now=GetWorld()->GetTimeSeconds();
    if (const auto* Monster = Cast<AWHMonsterCharacterBase>(GetOwner()); Monster && Monster->IsDead())
    {
        if (Held.IsValid()) Held->Destroy();
        Held.Reset();
        Aim.Reset();
        Casting = false;
        if (Walk) Walk->RequestWalkVelocity(FVector::ZeroVector);
        if (Rain && Rain->ActiveRain.IsValid()) Rain->ActiveRain->Destroy();
        SetComponentTickEnabled(false);
        return;
    }
    if (bHeavyStaggerActive) return;
    if (!Casting) return;
    auto* Instance=Body->GetSingleNodeInstance();
    UAnimSequence* Sequence = bRainCast ? RainAnimation.Get() : CastAnimation.Get();
    const bool PlayingCast=Instance && Instance->GetCurrentAsset()==Sequence;
    const float T=PlayingCast?Instance->GetCurrentTime():0.f;
    constexpr float Release=1.067f;
    if(PlayingCast && Aim.IsValid()){
        if (bRainCast && !bRainReleased && T >= FMath::Clamp(Rain->ReleaseTime, 0.f, FMath::Max(0.f, Sequence->GetPlayLength()-.05f)))
        {
            bRainReleased = true;
            Rain->SpawnAtTarget(Cast<AWHMonsterCharacterBase>(GetOwner()), Aim.Get(), RainHandPullSpeed);
        }
        if(auto* Orb=Held.Get()){
            float Alpha=FMath::Clamp(T/Release,0.f,1.f);
            Orb->UpdateCharge(*Body,Aim->GetActorLocation(),Alpha);
            if(T>=Release){Orb->Launch((Aim->GetActorLocation()-Orb->GetActorLocation()).GetSafeNormal()*CastProjectileSpeed);Held.Reset();}
        }
        if(T<Sequence->GetPlayLength()-KINDA_SMALL_NUMBER)return;
    }
    if(Held.IsValid())Held->Destroy();
    Held.Reset();Casting=false;NextSearch=Now+Cooldown;
    if(PlayingCast)FinishCast();
}
bool UWHLichOrbCast::CanChooseSpell() const
{
    return GetOwner()->HasAuthority() && Body && !Casting && !bHeavyStaggerActive && GetWorld()->GetTimeSeconds() >= NextSearch;
}
bool UWHLichOrbCast::CanUseRain() const
{
    return Rain && RainAnimation && Rain->bEnabled && Rain->RainClass && !Rain->ActiveRain.IsValid()
        && GetWorld()->GetTimeSeconds() >= Rain->NextCastTime;
}
void UWHLichOrbCast::EndPlay(const EEndPlayReason::Type Reason)
{
    if(Held.IsValid())Held->Destroy();
    if (GetOwner()->HasAuthority() && Rain && Rain->ActiveRain.IsValid()) Rain->ActiveRain->Destroy();
    Super::EndPlay(Reason);
}









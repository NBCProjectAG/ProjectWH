#include "WHLichOrb.h"
#include "EngineUtils.h"
#include "WHLichRainFinale.h"
#include "ProceduralMeshComponent.h"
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
#include "GameFramework/CharacterMovementComponent.h"
#include "Components/CapsuleComponent.h"
#include "WH/Combat/WHCombatStatics.h"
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
    Wind = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("InwardWind"));
    Wind->SetupAttachment(Collision);
    Wind->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Wind->SetGenerateOverlapEvents(false);
    Wind->SetCanEverAffectNavigation(false);
    Wind->SetCastShadow(false);
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> WindMaterial(TEXT("/Game/WH/Monster/VFX/Lich/M_LichOrbWind"));
    Wind->SetMaterial(0, WindMaterial.Object);
    Horizon = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Horizon"));
    Horizon->SetupAttachment(Visual);
    Horizon->SetStaticMesh(Sphere.Object);
    Horizon->SetRelativeScale3D(FVector(1.035f));
    Horizon->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Horizon->SetGenerateOverlapEvents(false);
    Horizon->SetCanEverAffectNavigation(false);
    Horizon->SetCastShadow(false);
    Horizon->SetVisibility(false);
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> HorizonMaterial(TEXT("/Game/WH/Monster/VFX/Lich/M_LichOrbHorizon"));
    Horizon->SetMaterial(0,HorizonMaterial.Object);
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
    if (bInFlight && !ImpactConsumed && AttractionRadius > 0.f && AttractionSpeed > 0.f) PullNearbyPlayers(Dt);
    if(GetNetMode()!=NM_DedicatedServer && (bInFlight || GetAttachParentActor()))DrawOrbSurface(Dt);
}
void AWHLichOrb::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(AWHLichOrb,bInFlight);
    DOREPLIFETIME(AWHLichOrb,ReleaseScale);
    DOREPLIFETIME(AWHLichOrb,AttractionRadius);
    DOREPLIFETIME(AWHLichOrb,AttractionSpeed);
}
void AWHLichOrb::PullNearbyPlayers(float Dt)
{
    static const FGameplayTag Dodge = FGameplayTag::RequestGameplayTag(TEXT("State.Dodging"),false);
    static const FGameplayTag Dead = FGameplayTag::RequestGameplayTag(TEXT("State.Debuff.Dead"),false);
    for (auto It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
    {
        const auto* PC = It->Get();
        auto* Player = PC ? PC->GetCharacter() : nullptr;
        if (!Player || (!HasAuthority() && !Player->IsLocallyControlled())) continue;
        const FVector Toward = GetActorLocation() - Player->GetActorLocation();
        const double Distance = Toward.Size();
        if (Distance >= AttractionRadius || Player->GetCharacterMovement()->MovementMode == MOVE_None) continue;
        auto* ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Player);
        if (!ASC || ASC->HasMatchingGameplayTag(Dodge) || ASC->HasMatchingGameplayTag(Dead)
            || FWHCombatStatics::IsInvulnerable(ASC)) continue;
        const double CoreRadius = Collision->GetScaledSphereRadius();
        const double Falloff = FMath::Clamp((AttractionRadius - Distance) / FMath::Max(1., AttractionRadius - CoreRadius), 0., 1.);
        const FVector Offset(Toward.X,Toward.Y,0.);
        Player->AddActorWorldOffset(Offset.GetClampedToMaxSize(AttractionSpeed * Falloff * Dt), true);
    }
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
    if (AttractionRadius > 0.f && GetNetMode() != NM_DedicatedServer) DrawWind();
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
void AWHLichOrb::DrawWind()
{
    Horizon->SetVisibility(true);
    constexpr int32 Strands = 12, Segments = 22, Rows = 3;
    constexpr float GoldenAngle = 2.399963f;
    const float OuterRadius = FMath::Max(ReleaseRadius, AttractionRadius / FMath::Max(1.f, ReleaseScale));
    const bool First = Wind->GetNumSections() == 0;
    TArray<int32> Triangles;
    WindVertices.SetNumUninitialized(Strands*(Segments+1)*Rows);
    WindColors.SetNumUninitialized(WindVertices.Num());
    for (int32 I=0; I<Strands; ++I)
    {
        // Distribute the spiral axes over a sphere so opposite views reveal different streams.
        const float Z = 1.f - 2.f*(I+.5f)/Strands;
        const float XY = FMath::Sqrt(1.f-Z*Z);
        const FVector Axis(XY*FMath::Cos(I*GoldenAngle),XY*FMath::Sin(I*GoldenAngle),Z);
        FVector U,V;
        Axis.FindBestAxisVectors(U,V);
        const float Age = FMath::Frac(SparkTime*(.57f+.045f*(I%5)) + I*.618034f);
        const float Span = .40f+.045f*(I%3);
        for (int32 J=0; J<=Segments; ++J)
        {
            const float S = float(J)/Segments;
            const float Raw = Age*(1.f+Span) - (1.f-S)*Span;
            const float P = FMath::Clamp(Raw,0.f,1.f);
            const float Bend = FMath::SmoothStep(.77f,.97f,P);
            const float Angle = I*1.37f + 1.65f*P + 5.f*P*P + .85f*Bend;
            const FVector Around = U*FMath::Cos(Angle) + V*FMath::Sin(Angle);
            const float Latitude = .55f + .45f*FMath::Sin(PI*P+.53f*I);
            const FVector Radial = (Axis*Latitude+Around).GetSafeNormal();
            // Bend along the shell before the last part of the ribbon slips under it.
            const float Radius = FMath::Lerp(OuterRadius,ReleaseRadius*1.015f,FMath::Min(1.f,P/.79f))
                - ReleaseRadius*.09f*FMath::SmoothStep(.93f,1.f,P);
            const FVector Center = Radial*Radius;
            const float Taper = FMath::Sin(PI*S);
            const float Inner = FMath::SmoothStep(.42f,.90f,P);
            const FLinearColor Violet = FMath::Lerp(FLinearColor(.84f,.46f,1.10f), FLinearColor(.40f,.075f,.92f), FMath::SmoothStep(0.f,.58f,P));
            const float Contact = FMath::SmoothStep(.77f,.84f,P)*(1.f-FMath::SmoothStep(.89f,.96f,P));
            const FLinearColor Tint = FMath::Lerp(FMath::Lerp(Violet,FLinearColor(.15f,.008f,.41f),Inner),
                FLinearColor(.95f,.29f,1.f),Contact);
            const float Envelope = FMath::SmoothStep(0.f,.13f,P)*(1.f-FMath::SmoothStep(.88f,1.f,P));
            const FVector WidthAxis = (Axis - Radial*(Axis|Radial)).GetSafeNormal();
            const int32 K = (I*(Segments+1)+J)*Rows;
            for (int32 Row=0; Row<Rows; ++Row)
            {
                WindVertices[K+Row] = Center + WidthAxis*((Row-1)*FMath::Lerp(3.8f,1.1f,P)*Taper);
                WindColors[K+Row] = Tint.CopyWithNewOpacity(Row==1 ? (.69f+.23f*Inner)*Envelope*Taper : 0.f);
                if (First && J<Segments && Row<Rows-1)
                {
                    const int32 A = K+Row;
                    Triangles.Append({A,A+Rows,A+1,A+1,A+Rows,A+Rows+1});
                }
            }
        }
    }
    if (First) Wind->CreateMeshSection_LinearColor(0,WindVertices,Triangles,{},{},WindColors,{},false);
    else Wind->UpdateMeshSection_LinearColor(0,WindVertices,{},{},WindColors,{});
}
void AWHLichOrb::SetGuidance(APawn* Target, float Scale, float TurnRate, float BreakAngle, float Radius, float PullSpeed)
{
    AttractionRadius = Radius;
    AttractionSpeed = PullSpeed;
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
    FWHCombatStatics::ApplyRowDamage(GetOwner(),this,ASC,DamageIdOnImpact,&Hit);
    ShowImpact(Victim,Hit.ImpactPoint);
    SetLifeSpan(.65f);
}
void AWHLichOrb::ShowImpact_Implementation(ACharacter* Victim,FVector_NetQuantize Point)
{
    SurfaceArcs->SetVisibility(false);
    Visual->SetVisibility(false);
    ChargeSparks->SetVisibility(false);
    Horizon->SetVisibility(false);
    Wind->SetVisibility(false);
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
    if(!CanUsePreTransformMagic() || !CanChooseSpell() || !IsValid(Target) || !CastAnimation || !IdleAnimation) return false;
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
        Orb->SetGuidance(Target, EmpoweredScale, GuidanceTurnRate, GuidanceBreakAngle, OrbPullRadius, OrbPullSpeed);
        CastProjectileSpeed *= EmpoweredSpeedScale;
    }
    Orb->DamageIdOnImpact=HitDamageId;
    if (Walk) Walk->RequestWalkVelocity(FVector::ZeroVector);
    Aim=Target;Held=Orb;Casting=true;
    Orb->AttachToComponent(Body,FAttachmentTransformRules::SnapToTargetNotIncludingScale,TEXT("hand_r"));
    Orb->GetRootComponent()->SetAbsolute(false,false,true);
    Orb->UpdateCharge(*Body,Target->GetActorLocation(),0.f);
    bRainCast = false;
    PlayCast(CastAnimation, 1.f);
    return true;
}
bool UWHLichOrbCast::CastBlackRain(APawn* Target)
{
    return TryCastRain(Target,GetWorld()->GetTimeSeconds());
}
bool UWHLichOrbCast::TryCastRain(APawn* Target, float Now)
{
    if (!GetOwner()->HasAuthority() || !CanChooseSpell() || !CanUseRain() || !Rain->CanTargetForCast(Cast<AWHMonsterCharacterBase>(GetOwner()), Target)) return false;
    auto* Combat = GetOwner()->FindComponentByClass<UWHLichCombatAI>();
    if (Combat && Combat->IsTransformedReaper())
    {
        FVector Floor;
        if (!Combat->GetArenaGroundCenter(Floor)) return false;
        FActorSpawnParameters Params;
        Params.Owner = GetOwner();
        auto* Field = GetWorld()->SpawnActor<AWHLichRainFinale>(Floor, FRotator::ZeroRotator, Params);
        if (!Field) return false;
        if (!Field->Start(this, Target, false)) { Field->Destroy(); return false; }
        Finale = Field;
        Casting = true;
        Aim = Target;
        Rain->NextCastTime = Now + FMath::Max(Rain->Cooldown, ReaperRainCooldown);
        return true;
    }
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
    if (Body->GetAnimationMode() == EAnimationMode::AnimationBlueprint) LocomotionBeforeCast = Body->GetAnimClass();
    // Keep the original locomotion class through the second animation of a chained cast.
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
    if (IsValid(Finale) || bHeavyStaggerActive) return;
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
            auto* AI=GetOwner()->FindComponentByClass<UWHLichCombatAI>();
            FVector Floor;
            if (AI && AI->UsesEmpoweredOrb() && AI->GetArenaGroundCenter(Floor))
            {
                FActorSpawnParameters Params;
                Params.Owner=GetOwner();
                Finale=GetWorld()->SpawnActor<AWHLichRainFinale>(Floor,FRotator::ZeroRotator,Params);
                if (Finale && Finale->Start(this,Aim.Get())) return;
                if (Finale) Finale->Destroy();
            }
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
void UWHLichOrbCast::CancelForPhaseChange()
{
    if (IsValid(Finale)) Finale->Destroy(); // Releases its hands, curse and beam.
    if (Rain && Rain->ActiveRain.IsValid()) Rain->ActiveRain->Destroy();
    // Released orbs are independent of the cast pose and can outlive Held.
    for (TActorIterator<AWHLichOrb> It(GetWorld()); It; ++It)
        if (It->GetOwner()==GetOwner()) It->Destroy();
    Held.Reset();
    Aim.Reset();
    if (Casting && !bHeavyStaggerActive) FinishCast();
    Casting=false;
    bRainCast=false;
    bRainReleased=false;
}
bool UWHLichOrbCast::CanChooseSpell() const
{
    const auto* Combat=GetOwner()->FindComponentByClass<UWHLichCombatAI>();
    return GetOwner()->HasAuthority() && Body && CanBeginPhaseBlink() && (!Combat || !Combat->IsChangingPhase()) && GetWorld()->GetTimeSeconds() >= NextSearch;
}
bool UWHLichOrbCast::CanUsePreTransformMagic() const
{
    const auto* AI=GetOwner()->FindComponentByClass<UWHLichCombatAI>();
    return !AI || !AI->IsTransformedReaper();
}

bool UWHLichOrbCast::StartLastStand(APawn* Target, const FVector& Floor, bool bEmergency)
{
    auto* AI = GetOwner()->FindComponentByClass<UWHLichCombatAI>();
    if (!AI || AI->bSpentLastStand || AI->bFinalDefeat) return false;
    if (bEmergency) NextSearch = GetWorld()->GetTimeSeconds();
    if (!CanChooseSpell() || IsValid(Finale) || !Rain || !IsValid(Target)) return false;
    FActorSpawnParameters Params;
    Params.Owner = GetOwner();
    AI->bSpentLastStand = true;
    auto* Field = GetWorld()->SpawnActor<AWHLichRainFinale>(Floor, FRotator::ZeroRotator, Params);
    if (!Field || !Field->Start(this, Target, true))
    {
        if (Field) Field->Destroy();
        AI->bSpentLastStand = false;
        return false;
    }
    Finale = Field;
    Casting = true;
    Aim = Target;
    return true;
}

bool UWHLichOrbCast::CanUseRain() const
{
    return !IsValid(Finale) && Rain && RainAnimation && Rain->bEnabled && Rain->RainClass && !Rain->ActiveRain.IsValid()
        && GetWorld()->GetTimeSeconds() >= Rain->NextCastTime;
}
void UWHLichOrbCast::EndPlay(const EEndPlayReason::Type Reason)
{
    if(Held.IsValid())Held->Destroy();
    if (GetOwner()->HasAuthority() && Rain && Rain->ActiveRain.IsValid()) Rain->ActiveRain->Destroy();
    Super::EndPlay(Reason);
}









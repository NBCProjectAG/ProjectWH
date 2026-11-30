#include "WHLichDeadWave.h"
#include "ProceduralMeshComponent.h"
#include "WHLichOrb.h"
#include "WH/Monster/WHMonsterCharacterBase.h"
#include "WH/Combat/WHCombatStatics.h"
#include "WH/PCG/RoomTraps/WHTrapDamageEffect.h"
#include "AbilitySystemGlobals.h"
#include "AbilitySystemComponent.h"
#include "Animation/AnimSequence.h"
#include "Components/CapsuleComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"

namespace
{
    constexpr int32 WaveLanes=23;
    constexpr float WallFadeTime=.35f;

    // Pawns and overlap-only triggers must not consume a wave lane.
    bool FindBarrier(UWorld* World,const FVector& From,const FVector& To,const FCollisionQueryParams& Query,FHitResult& Barrier)
    {
        FCollisionObjectQueryParams Types(ECC_WorldStatic);
        Types.AddObjectTypesToQuery(ECC_WorldDynamic);
        TArray<FHitResult> Hits;
        World->LineTraceMultiByObjectType(Hits,From,To,Types,Query);
        for (const FHitResult& Hit:Hits)
        {
            auto* Part=Hit.GetComponent();
            auto* Actor=Hit.GetActor();
            if (!Part || !Actor || Actor->IsA<APawn>() || Part->GetCollisionResponseToChannel(ECC_Pawn)!=ECR_Block) continue;
            Barrier=Hit;
            return true;
        }
        return false;
    }
}
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerController.h"
#include "Net/UnrealNetwork.h"
#include "UObject/ConstructorHelpers.h"

UWHLichDeadWave::UWHLichDeadWave()
{
    PrimaryComponentTick.bCanEverTick=true;
    PrimaryComponentTick.bStartWithTickEnabled=false;
    SetIsReplicatedByDefault(true);
    Range=820.f;
    Cost=1.2f;
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Orb(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Card(TEXT("/Engine/BasicShapes/Plane.Plane"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Sea(TEXT("/Game/WH/Monster/VFX/Lich/DeadWave/M_LichUndertow"));
    TideMaterial=Sea.Object;
    Sphere=Orb.Object;
    Plane=Card.Object;
}
void UWHLichDeadWave::BeginPlay()
{
    Super::BeginPlay();
    Spells=GetOwner()->FindComponentByClass<UWHLichOrbCast>();
    OnRep_Cast();
}
double UWHLichDeadWave::Clock() const
{
    const auto* GS=GetWorld()->GetGameState();
    return GS ? GS->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
}
bool UWHLichDeadWave::CanPlanFor_Implementation(APawn* Target) const
{
    return IsValid(Target) && Spells && StrikeAnimation && CastState.Start<0 && Clock()>=ReadyAt;
}
bool UWHLichDeadWave::CoversGroup(APawn* Target) const
{
    if (!Target) return false;
    const FVector Origin=GetOwner()->GetActorLocation();
    const FVector Aim=(Target->GetActorLocation()-Origin).GetSafeNormal2D();
    for (auto It=GetWorld()->GetPlayerControllerIterator();It;++It)
    {
        APawn* Other=It->Get()?It->Get()->GetPawn():nullptr;
        if (!IsValid(Other) || Other==Target) continue;
        const auto* ASC=UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Other);
        if (!ASC || ASC->HasMatchingGameplayTag(FGameplayTag::RequestGameplayTag(TEXT("State.Debuff.Dead")))) continue;
        const FVector Delta=Other->GetActorLocation()-Origin;
        if (FMath::Abs(Delta.Z)<Height && Delta.SizeSquared2D()<=FMath::Square(Range)
            && FVector::DotProduct(Aim,Delta.GetSafeNormal2D())>=FMath::Cos(FMath::DegreesToRadians(Spread*.5f))) return true;
    }
    return false;
}
bool UWHLichDeadWave::StartSkill_Implementation(APawn* Target)
{
    auto* Boss=Cast<ACharacter>(GetOwner());
    if (!Boss || !Boss->HasAuthority() || !CanPlanFor(Target) || !Spells->CanChooseSpell()) return false;
    const FVector Origin=Boss->GetActorLocation();
    CastState.Ground=Origin-FVector::UpVector*Boss->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
    CastState.Yaw=(Target->GetActorLocation()-Origin).Rotation().Yaw;
    CastState.Start=Clock();
    const auto* Combat=Boss->FindComponentByClass<UWHLichCombatAI>();
    CastState.bTide=Combat && Combat->UsesEmpoweredOrb();
    if (CastState.bTide)
    {
        FHitResult Floor;
        if (FindBarrier(GetWorld(),Origin,Origin-FVector::UpVector*2400,
            FCollisionQueryParams(SCENE_QUERY_STAT(LichTideFloor),false,Boss),Floor))
            CastState.Ground=Floor.ImpactPoint;
    }
    CastState.StopDistances.Init(-1.f,WaveLanes*(CastState.bTide?3:1));
    ReadyAt=CastState.Start+Cooldown;
    for (auto& HitList:Passed) HitList.Reset();
    for (float& Prev:LastRadius) Prev=0;
    bPlayingPose=true;
    Spells->PlayCast(StrikeAnimation,StrikeAnimation->GetPlayLength()*(2.f/3.f)/Warning);
    OnRep_Cast();
    Boss->ForceNetUpdate();
    return true;
}
void UWHLichDeadWave::FinishPose()
{
    if (!bPlayingPose) return;
    bPlayingPose=false;
    const auto* Boss=Cast<AWHMonsterCharacterBase>(GetOwner());
    if (Spells && Boss && !Boss->IsDead() && !Spells->bHeavyStaggerActive) Spells->FinishCast();
}
void UWHLichDeadWave::CancelSkill_Implementation()
{
    if (!GetOwner()->HasAuthority() || CastState.Start<0) return;
    FinishPose();
    CastState.Start=-1;
    for (auto& HitList:Passed) HitList.Reset();
    OnRep_Cast();
    GetOwner()->ForceNetUpdate();
}
void UWHLichDeadWave::OnRep_Cast()
{
    const bool Running=CastState.Start>=0;
    SetComponentTickEnabled(Running);
    if (TideSurface) TideSurface->SetVisibility(Running && CastState.bTide);
    if (!Running || CastState.bTide)
        for (auto* Part : {Banks.Get(),Faces.Get(),Hands.Get()})
            if (Part) Part->SetVisibility(false);
}
void UWHLichDeadWave::EndPlay(const EEndPlayReason::Type Reason)
{
    for (auto* Part : {Banks.Get(),Faces.Get(),Hands.Get()})
        if (Part) Part->DestroyComponent();
    if (TideSurface) TideSurface->DestroyComponent();
    Super::EndPlay(Reason);
}
void UWHLichDeadWave::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(UWHLichDeadWave,CastState);
}
bool UWHLichDeadWave::IsSkillRunning_Implementation() const
{
    return CastState.Start>=0 && Clock()-CastState.Start<Warning*1.5f;
}
bool UWHLichDeadWave::AdvanceLanes(int32 Stage,float Radius)
{
    FCollisionQueryParams Query(SCENE_QUERY_STAT(DeadWaveBarrier),false,GetOwner());
    const FVector Origin=CastState.Ground;
    bool Finished=true;
    bool Changed=false;
    for (int32 I=0;I<WaveLanes;++I)
    {
        float& Stop=CastState.StopDistances[Stage*WaveLanes+I];
        if (Stop<0.f)
        {
            const float Yaw=CastState.Yaw+(float(I)/(WaveLanes-1)-.5f)*Spread;
            const FVector Out=FRotator(0,Yaw,0).Vector();
            const FVector Probe=Origin+FVector::UpVector*FMath::Min(Height*.45f,40.f);
            const float Lead=Width*.5f;
            const float Start=LastRadius[Stage]>0 ? LastRadius[Stage]+Lead : 0.f;
            FHitResult Hit;
            if (FindBarrier(GetWorld(),Probe+Out*Start,Probe+Out*(Radius+Lead),Query,Hit))
                Stop=FMath::Max(0.f,Start+Hit.Distance-Lead);
            else if (FMath::FloorToInt(Radius/100.f)!=FMath::FloorToInt(LastRadius[Stage]/100.f))
            {
                // The ground-bound wave dissipates at the edge of a playable floor.
                const FVector Foot=Origin+Out*Radius;
                if (!FindBarrier(GetWorld(),Foot+FVector::UpVector*50,Foot-FVector::UpVector*120,Query,Hit))
                    Stop=Radius;
            }
            Changed|=Stop>=0.f;
        }
        if (Stop<0.f || Radius<Stop+Speed*WallFadeTime) Finished=false;
    }
    if (Changed) GetOwner()->ForceNetUpdate();
    return Finished;
}
void UWHLichDeadWave::ApplyFront(int32 Stage,float Radius)
{
    const FVector Aim=FRotator(0,CastState.Yaw,0).Vector();
    for (auto It=GetWorld()->GetPlayerControllerIterator();It;++It)
    {
        auto* Player=It->Get()?Cast<ACharacter>(It->Get()->GetPawn()):nullptr;
        if (!Player || Passed[Stage].Contains(Player)) continue;
        const auto* Capsule=Player->GetCapsuleComponent();
        const FVector Delta=Capsule->GetComponentLocation()-CastState.Ground;
        const float R=Delta.Size2D();
        const float Margin=Capsule->GetScaledCapsuleRadius();
        const float Half=Capsule->GetScaledCapsuleHalfHeight();
        if (R+Margin<LastRadius[Stage]-Width*.5f || R-Margin>Radius+Width*.5f
            || Delta.Z-Half>(CastState.bTide?TideHeights[Stage]:Height) || Delta.Z+Half<0) continue;
        const FVector Radial=Delta.GetSafeNormal2D();
        const float Angle=FMath::DegreesToRadians(Spread*.5f)+FMath::Asin(FMath::Min(1.f,Margin/FMath::Max(R,1.f)));
        if (R>Margin && FVector::DotProduct(Aim,Radial)<FMath::Cos(Angle)) continue;
        const float OffsetYaw=FMath::FindDeltaAngleDegrees(CastState.Yaw,Radial.Rotation().Yaw);
        const int32 Lane=FMath::Clamp(FMath::RoundToInt((OffsetYaw/Spread+.5f)*(WaveLanes-1)),0,WaveLanes-1);
        const float Stop=CastState.StopDistances[Stage*WaveLanes+Lane];
        if (Stop>=0.f && (LastRadius[Stage]>Stop+Width*.5f || R-Margin>Stop+Width*.5f)) continue;
        auto* ASC=UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Player);
        if (!ASC) continue;
        Passed[Stage].Add(Player);
        if (FWHCombatStatics::IsInvulnerable(ASC) || ASC->HasMatchingGameplayTag(FGameplayTag::RequestGameplayTag(TEXT("State.Dodging")))
            || ASC->HasMatchingGameplayTag(FGameplayTag::RequestGameplayTag(TEXT("State.Debuff.Dead")))) continue;
        FCollisionQueryParams Query(SCENE_QUERY_STAT(DeadWaveWall),false,GetOwner());
        Query.AddIgnoredActor(Player);
        FHitResult Barrier;
        if (FindBarrier(GetWorld(),FVector(CastState.Ground)+FVector::UpVector*40,Player->GetActorLocation(),Query,Barrier)) continue;
        if (Damage>0)
        {
            auto Context=ASC->MakeEffectContext();
            Context.AddInstigator(GetOwner(),GetOwner());
            FGameplayEffectSpec Spec(GetDefault<UWHTrapDamageEffect>(),Context,1.f);
            Spec.SetSetByCallerMagnitude(FGameplayTag::RequestGameplayTag(TEXT("Data.Trap.Damage")),Damage);
            ASC->ApplyGameplayEffectSpecToSelf(Spec);
        }
        if (Push>0) Player->LaunchCharacter((Radial.IsNearlyZero()?Aim:Radial)*Push,true,false);
    }
}
void UWHLichDeadWave::TickComponent(float Dt,ELevelTick Tick,FActorComponentTickFunction* Fn)
{
    Super::TickComponent(Dt,Tick,Fn);
    if (CastState.Start<0) return;
    const float Age=FMath::Max(0.f,float(Clock()-CastState.Start));
    const bool Server=GetOwner()->HasAuthority();
    if (Server)
    {
        const auto* Boss=Cast<AWHMonsterCharacterBase>(GetOwner());
        if (!Boss || Boss->IsDead() || (Age<Warning && Spells->bHeavyStaggerActive)) {CancelSkill_Implementation();return;}
        if (Age>=Warning*1.5f) FinishPose();
    }
    const int32 Count=CastState.bTide?3:1;
    const float Delays[]={0.f,SecondDelay,SecondDelay+ThirdDelay};
    bool AllDone=true;
    for (int32 Stage=0;Stage<Count;++Stage)
    {
        const float TravelAge=Age-Warning-Delays[Stage];
        const float Radius=FMath::Max(0.f,TravelAge*Speed);
        if (Server && TravelAge>=0)
        {
            AllDone=AdvanceLanes(Stage,Radius) && AllDone;
            ApplyFront(Stage,Radius);
            LastRadius[Stage]=Radius;
        }
        else AllDone=false;
        if (GetNetMode()!=NM_DedicatedServer)
        {
            if (CastState.bTide) DrawTide(Stage,TravelAge,Radius);
            else UpdateVisuals(Age,Radius);
        }
    }
    if (Server && AllDone && !bPlayingPose) CancelSkill_Implementation();
}
void UWHLichDeadWave::UpdateVisuals(float Age,float Radius)
{
    constexpr int32 Count=WaveLanes;
    if (!Banks)
    {
        auto Layer=[&](UStaticMesh* Mesh,UMaterialInterface* Material,int32 Num)
        {
            auto* Part=NewObject<UInstancedStaticMeshComponent>(GetOwner());
            Part->SetMobility(EComponentMobility::Movable);
            Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Part->SetCanEverAffectNavigation(false);
            Part->SetCastShadow(false);
            Part->SetStaticMesh(Mesh);
            if (Material) Part->SetMaterial(0,Material);
            Part->RegisterComponent();
            for (int32 I=0;I<Num;++I) Part->AddInstance(FTransform::Identity);
            return Part;
        };
        Banks=Layer(Sphere,Mist,Count*3);
        Faces=Layer(Plane,Face,(Count+1)/2);
        Hands=Layer(Hand,Mist,Count);
    }
    const bool Released=Age>=Warning;
    const float Lift=Released ? FMath::SmoothStep(0.f,.17f,Age-Warning) : 0.f;
    const float Telegraph=FMath::Min(Range*.2f,145.f);
    const float FreeFront=Released ? FMath::Max(30.f,Radius) : FMath::Lerp(Telegraph*.7f,Telegraph,FMath::Clamp(Age/Warning,0.f,1.f));
    Banks->SetVisibility(true);
    Faces->SetVisibility(Released);
    Hands->SetVisibility(Released);
    const FVector Center=CastState.Ground;
    for (int32 I=0;I<Count;++I)
    {
        const float Stop=CastState.StopDistances.IsValidIndex(I)?CastState.StopDistances[I]:-1.f;
        const float Front=Stop<0.f?FreeFront:FMath::Min(FreeFront,Stop);
        const float Fade=Stop<0.f?1.f:1.f-FMath::SmoothStep(0.f,Speed*WallFadeTime,Radius-Stop);
        const float Envelope=FMath::SmoothStep(0.f,.22f,Age)*Fade;
        const float U=float(I)/(Count-1);
        const float Yaw=CastState.Yaw+(U-.5f)*Spread;
        const FVector Out=FRotator(0,Yaw,0).Vector();
        const float Ripple=Age*5.f+I*1.73f;
        const float Curl=.5f+.5f*FMath::Sin(Ripple);
        const float H=Envelope*(13.f+Lift*Height*(.56f+.40f*Curl));
        const float R=Front+Lift*(Curl-.5f)*Width*.4f;
        const float Side=FMath::Max(12.f,Front*FMath::DegreesToRadians(Spread)/(Count-1)*1.7f);
        const FVector Foot=Center+Out*R;
        const FRotator Rot(0,Yaw,0);
        auto Bank=[&](int Index,FVector Pos,FVector Dims){
            Banks->UpdateInstanceTransform(Index,FTransform(Rot,Pos,Dims/100.f),true,Index==Count*3-1,true);
        };
        Bank(3*I,Foot-Out*(Width*.32f)+FVector::UpVector*(H*.27f),FVector(Width,Side,H*.82f)*Envelope);
        Bank(3*I+1,Foot+Out*(Width*.10f)+FVector::UpVector*(H*.67f),FVector(Width*.63f,Side*.94f,H*.69f)*Envelope);
        // Low mist stays behind the damaging crest and dissolves as the front passes.
        const float WakeLength=Released ? FMath::Min(Front,Width*2.4f) : 0.f;
        Bank(3*I+2,Foot-Out*(WakeLength*.5f)+FVector::UpVector*(H*.12f),
            FVector(WakeLength,Side*.92f,H*.24f)*Envelope);
        const FVector Crest=Foot+Out*(Width*.32f)+FVector::UpVector*(H*.78f);
        if (I%2==0)
        {
            const FQuat FaceRotation=FRotationMatrix::MakeFromXY(FVector::CrossProduct(FVector::UpVector,Out),FVector::UpVector).ToQuat();
            Faces->UpdateInstanceTransform(I/2,FTransform(FaceRotation,Crest-Out*(10.f*(1.f-Curl))-FVector::UpVector*(12.f*(1.f-Curl)),FVector(.33f,.48f,1)*Lift*Envelope*(.65f+.4f*Curl)),true,I==Count-1,true);
        }
        const float Roll=30.f*FMath::Sin(Ripple);
        Hands->UpdateInstanceTransform(I,FTransform(FRotator(-18.f+45.f*Curl,Yaw+20.f,Roll),
            Crest-Out*12.f-FVector::UpVector*12.f,FVector(.73f+.12f*Curl)*Lift*Envelope),true,I==Count-1,true);
    }
}
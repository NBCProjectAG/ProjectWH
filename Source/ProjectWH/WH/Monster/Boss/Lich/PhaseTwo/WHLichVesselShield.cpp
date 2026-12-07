#include "WH/Monster/Boss/Lich/AI/WHLichCombatAI.h"
#include "WH/Monster/WHMonsterCharacterBase.h"
#include "AbilitySystemComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "TimerManager.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/SkeletalMesh.h"
#include "PhysicsEngine/BodyInstance.h"
#include "Components/SkeletalMeshComponent.h"
#include "Animation/AnimSequence.h"
#include "NativeGameplayTags.h"
#include "WHLichCocoon.h"
#include "WH/Monster/Boss/Lich/PhaseThree/WHReaperGazeMesh.h"
#include "WH/Combat/WHLockOnComponent.h"
#include "GameFramework/GameStateBase.h"
#include "Net/UnrealNetwork.h"

UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_LichVesselShield, "State.Buff.Invulnerable.LichVessel");

void UWHLichCombatAI::SetVesselShield(bool Active)
{
    if (!GetOwner()->HasAuthority() || bVesselShield == Active) return;
    bVesselShield = Active;
    if (auto* ASC = CastChecked<AWHMonsterCharacterBase>(GetOwner())->GetAbilitySystemComponent())
    {
        if (Active) ASC->AddLooseGameplayTag(TAG_LichVesselShield, 1, EGameplayTagReplicationState::TagAndCountToAll);
        else ASC->RemoveLooseGameplayTag(TAG_LichVesselShield, 1, EGameplayTagReplicationState::TagAndCountToAll);
    }
    OnRep_VesselShield();
    GetOwner()->ForceNetUpdate();
}

void UWHLichCombatAI::OnRep_VesselShield()
{
    if (!bVesselShield)
    {
        if (ShieldVisual) ShieldVisual->DestroyComponent();
        ShieldVisual = nullptr;
        return;
    }
    if (GetNetMode() == NM_DedicatedServer || ShieldVisual || !ShieldMesh || !ShieldMaterial) return;
    auto* Boss = CastChecked<AWHMonsterCharacterBase>(GetOwner());
    const auto* Capsule = Boss->GetCapsuleComponent();
    const float HalfHeight = Capsule->GetUnscaledCapsuleHalfHeight();
    ShieldVisual = NewObject<UStaticMeshComponent>(Boss);
    ShieldVisual->ComponentTags.Add(TEXT("LichVesselShield"));
    ShieldVisual->SetupAttachment(Boss->GetRootComponent());
    ShieldVisual->SetStaticMesh(ShieldMesh);
    ShieldVisual->SetMaterial(0, ShieldMaterial);
    ShieldVisual->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    ShieldVisual->SetGenerateOverlapEvents(false);
    ShieldVisual->SetCanEverAffectNavigation(false);
    ShieldVisual->SetCastShadow(false);
    ShieldVisual->SetRelativeScale3D(FVector(HalfHeight*.95f, HalfHeight*.95f, HalfHeight*1.24f) / 50.f);
    ShieldVisual->RegisterComponent();
}

void UWHLichCombatAI::OnRep_CocoonStart()
{
    if (!CocoonStart || GetNetMode() == NM_DedicatedServer) return;
    const auto* State = GetWorld()->GetGameState();
    const double Now = State ? State->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
    const float Age = FMath::Max(0., Now - CocoonStart);
    if (Age >= AWHLichCocoon::Duration) return;
    FActorSpawnParameters Params;
    Params.Owner = GetOwner();
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    if (auto* Cocoon = GetWorld()->SpawnActor<AWHLichCocoon>(GetOwner()->GetActorLocation(), GetOwner()->GetActorRotation(), Params))
        Cocoon->Start(*GetOwner(), ReaperHeight, Age);
}

void UWHLichCombatAI::OnRep_ReaperForm()
{
    if (!bReaperForm || ReaperVisual || !ReaperMesh || !ReaperIdle || GetNetMode() == NM_DedicatedServer) return;
    auto* Boss = CastChecked<AWHMonsterCharacterBase>(GetOwner());
    auto* Body = Boss->GetMesh();
    const auto Bounds = ReaperMesh->GetBounds();
    const float Scale = ReaperHeight / FMath::Max(1.f, 2.f * float(Bounds.BoxExtent.Z));
    auto* GazeMesh = NewObject<UWHReaperGazeMesh>(Boss);
    GazeMesh->Combat = this;
    ReaperVisual = GazeMesh;
    ReaperVisual->SetupAttachment(Boss->GetRootComponent());
    ReaperVisual->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    ReaperVisual->SetGenerateOverlapEvents(false);
    ReaperVisual->SetCanEverAffectNavigation(false);
    ReaperVisual->SetSkeletalMesh(ReaperMesh);
    ReaperVisual->SetRelativeScale3D(FVector(Scale));
    ReaperVisual->SetRelativeRotation(Body->GetRelativeRotation());
    const FVector CenterOffset = ReaperVisual->GetRelativeRotation().RotateVector(-Bounds.Origin * Scale);
    ReaperVisual->SetRelativeLocation(CenterOffset + FVector::UpVector *
        (ReaperHeight * .5f - Boss->GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight()));
    ReaperVisual->RegisterComponent();
    static const FName ChestBone(TEXT("Bip001-Spine2"));
    if (ReaperVisual->DoesSocketExist(ChestBone))
    {
        auto* Anchor = NewObject<USceneComponent>(Boss, TEXT("ReaperChestLockAnchor"));
        Anchor->SetupAttachment(ReaperVisual, ChestBone);
        Anchor->ComponentTags.Add(UWHLockOnComponent::TargetAnchorTag);
        Anchor->RegisterComponent();
    }
    ReaperVisual->PlayAnimation(ReaperIdle, true);
    if (SweepStart >= 0.) OnRep_SweepStart();
    Body->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
    Body->SetHiddenInGame(true);
    if (bFinalRestPose) OnRep_FinalRestPose();
    for (USceneComponent* Child : Body->GetAttachChildren())
        if (Cast<UStaticMeshComponent>(Child)) Child->SetHiddenInGame(true);
}

void UWHLichCombatAI::SetFinalRestPose()
{
    FinalRestTime = GetWorld()->GetTimeSeconds();
    bFinalRestPose=true;
    OnRep_FinalRestPose();
    GetOwner()->ForceNetUpdate();
}
void UWHLichCombatAI::OnRep_FinalRestPose()
{
    if (!bFinalRestPose || !ReaperVisual || ReaperVisual->ComponentHasTag(TEXT("FinalRest"))) return;
    ReaperVisual->ComponentTags.Add(TEXT("FinalRest"));
    FinalBodyMID = ReaperVisual->CreateDynamicMaterialInstance(0, FinalBodyMaterial);
    if (FinalBodyMID) FinalBodyMID->SetScalarParameterValue(TEXT("DissolveAmount"), 0.f);
    GetWorld()->GetTimerManager().SetTimer(FinalDissolveTimer, this, &ThisClass::UpdateFinalDissolve, 1.f / 30.f, true);
    ReaperVisual->bPauseAnims=true;
    const FVector Floor=GetOwner()->GetActorLocation()-FVector::UpVector*
        CastChecked<ACharacter>(GetOwner())->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
    ReaperVisual->AddLocalRotation(FRotator(0.f,0.f,85.f));
    const FVector Chest=ReaperVisual->GetSocketLocation(TEXT("Bip001-Spine2"));
    if (!ReaperVisual->GetPhysicsAsset())
    {
        ReaperVisual->AddWorldOffset(Floor+FVector::UpVector*24.f-Chest);
        return;
    }
    // Release above the stone to leave room for the wing joints to settle under gravity.
    ReaperVisual->AddWorldOffset(Floor+FVector::UpVector*30.f-Chest);
    ReaperVisual->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
    ReaperVisual->SetCollisionProfileName(TEXT("Ragdoll"));
    ReaperVisual->SetCollisionResponseToAllChannels(ECR_Ignore);
    ReaperVisual->SetCollisionResponseToChannel(ECC_WorldStatic,ECR_Block);
    ReaperVisual->SetCollisionResponseToChannel(ECC_WorldDynamic,ECR_Block);
    ReaperVisual->SetAllBodiesSimulatePhysics(true);
    ReaperVisual->SetSimulatePhysics(true);
    ReaperVisual->SetAllBodiesPhysicsBlendWeight(1.f);
    for (FBodyInstance* Body : ReaperVisual->Bodies)
    {
        if (!Body) continue;
        Body->LinearDamping=2.5f;
        Body->AngularDamping=4.f;
        Body->UpdateDampingProperties();
        Body->SetMaxDepenetrationVelocity(90.f);
    }
    ReaperVisual->SetAllPhysicsLinearVelocity(FVector::ZeroVector);
    ReaperVisual->SetAllPhysicsAngularVelocityInDegrees(FVector::ZeroVector);
    // Retain the defeated torso pose; the unsupported arms, robe and wing bodies fall around it.
    for (const FName Support : { FName(TEXT("Bip001-Spine")), FName(TEXT("Bip001-Spine1")) })
    {
        if (FBodyInstance* Body=ReaperVisual->GetBodyInstance(Support))
            Body->SetInstanceSimulatePhysics(false);
    }
    const FName ScytheBone(TEXT("Bip001-Prop1"));
    ReaperVisual->BreakConstraint(FVector::ZeroVector, ReaperVisual->GetSocketLocation(ScytheBone), ScytheBone);
    ReaperVisual->WakeAllRigidBodies();
}

void UWHLichCombatAI::UpdateFinalDissolve()
{
    const auto* State = GetWorld()->GetGameState();
    const float Age = (State ? State->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds()) - FinalRestTime - 3.;
    if (Age < 0.f) return;
    const float Fraction = FMath::Clamp(Age / 6.f, 0.f, 1.f);
    if (FinalBodyMID) FinalBodyMID->SetScalarParameterValue(TEXT("DissolveAmount"), Fraction);
    if (Fraction >= 1.f) ReaperVisual->SetVisibility(false, true);
    if (Age >= 7.6f)
    {
        if (FinalMotes) FinalMotes->DestroyComponent();
        FinalMotes = nullptr;
        GetWorld()->GetTimerManager().ClearTimer(FinalDissolveTimer);
        return;
    }
    if (!FinalMotes)
    {
        FinalMotes = NewObject<UInstancedStaticMeshComponent>(GetOwner());
        FinalMotes->SetStaticMesh(ShieldMesh);
        FinalMotes->SetMaterial(0, MoteMaterial);
        FinalMotes->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        FinalMotes->SetCanEverAffectNavigation(false);
        FinalMotes->SetCastShadow(false);
        FinalMotes->RegisterComponent();
        FinalMotes->SetWorldLocation(ReaperVisual->GetSocketLocation(TEXT("Bip001-Spine2")));
        for (int32 Index = 0; Index < 52; ++Index)
            FinalMotes->AddInstance(FTransform(FQuat::Identity, FVector::ZeroVector, FVector::ZeroVector));
    }
    for (int32 Index = 0; Index < FinalMotes->GetInstanceCount(); ++Index)
    {
        FRandomStream Seed(91 + Index * 997);
        const float Spawn = Seed.FRandRange(0.f, 5.7f);
        const float Life = Seed.FRandRange(1.15f, 1.9f);
        const float T = FMath::Clamp((Age - Spawn) / Life, 0.f, 1.f);
        const float Phase = Seed.FRandRange(0.f, 2.f * PI);
        const float X = Seed.FRandRange(-70.f, 70.f);
        const float Y = Seed.FRandRange(-95.f, 95.f);
        const FVector Offset(X + 14.f * FMath::Sin(Phase + 4.f*T), Y + 10.f * FMath::Cos(Phase + 5.f*T), 7.f + T*78.f);
        const float Size = FMath::Max(0.f, FMath::Sin(PI*T)) * (.035f + .016f * FMath::Sin(Phase + T*12.f));
        FinalMotes->UpdateInstanceTransform(Index, FTransform(FQuat::Identity, Offset, FVector(Size)), false, Index + 1 == FinalMotes->GetInstanceCount(), true);
    }
}

void UWHLichCombatAI::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(UWHLichCombatAI, bVesselShield);
    DOREPLIFETIME(UWHLichCombatAI, CocoonStart);
    DOREPLIFETIME(UWHLichCombatAI, bReaperForm);
    DOREPLIFETIME(UWHLichCombatAI,FinalRestTime);
    DOREPLIFETIME(UWHLichCombatAI,bFinalRestPose);
    DOREPLIFETIME(UWHLichCombatAI, SweepStart);
    DOREPLIFETIME(UWHLichCombatAI, FollowCue);
    DOREPLIFETIME(UWHLichCombatAI, FallingCue);
    DOREPLIFETIME(UWHLichCombatAI, ChargeCue);
    DOREPLIFETIME(UWHLichCombatAI, CloseGazeTarget);
}

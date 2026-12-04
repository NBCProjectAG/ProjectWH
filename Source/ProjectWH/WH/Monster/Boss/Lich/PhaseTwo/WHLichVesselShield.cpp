#include "WH/Monster/Boss/Lich/AI/WHLichCombatAI.h"
#include "WH/Monster/WHMonsterCharacterBase.h"
#include "AbilitySystemComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/SkeletalMesh.h"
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
    for (USceneComponent* Child : Body->GetAttachChildren())
        if (Cast<UStaticMeshComponent>(Child)) Child->SetHiddenInGame(true);
}

void UWHLichCombatAI::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(UWHLichCombatAI, bVesselShield);
    DOREPLIFETIME(UWHLichCombatAI, CocoonStart);
    DOREPLIFETIME(UWHLichCombatAI, bReaperForm);
    DOREPLIFETIME(UWHLichCombatAI, SweepStart);
    DOREPLIFETIME(UWHLichCombatAI, FollowCue);
    DOREPLIFETIME(UWHLichCombatAI, FallingCue);
    DOREPLIFETIME(UWHLichCombatAI, ChargeCue);
    DOREPLIFETIME(UWHLichCombatAI, CloseGazeTarget);
}

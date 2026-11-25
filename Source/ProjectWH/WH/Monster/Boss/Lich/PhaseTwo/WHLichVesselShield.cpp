#include "WH/Monster/Boss/Lich/AI/WHLichCombatAI.h"
#include "WH/Monster/WHMonsterCharacterBase.h"
#include "AbilitySystemComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "NativeGameplayTags.h"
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

void UWHLichCombatAI::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(UWHLichCombatAI, bVesselShield);
}

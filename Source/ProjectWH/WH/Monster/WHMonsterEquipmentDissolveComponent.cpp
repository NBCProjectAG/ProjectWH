#include "WHMonsterEquipmentDissolveComponent.h"
#include "WHMonsterCharacterBase.h"

#include "Components/MeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Character.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
    const FName DissolveParameter(TEXT("DissolveAmount"));
}

UWHMonsterEquipmentDissolveComponent::UWHMonsterEquipmentDissolveComponent()
{
    PrimaryComponentTick.bCanEverTick = true;
    PrimaryComponentTick.bStartWithTickEnabled = false;
    // BP 타임라인이 몸체 값을 갱신한 뒤 장비에 같은 값을 전달한다.
    PrimaryComponentTick.TickGroup = TG_PostUpdateWork;
}

UWHMonsterEquipmentDissolveComponent* UWHMonsterEquipmentDissolveComponent::StartForMonster(
    ACharacter* Monster, float Duration)
{
    if (!IsValid(Monster) || Monster->GetNetMode() == NM_DedicatedServer)
    {
        return nullptr;
    }

    // 같은 알림을 다시 받아도 MID나 컴포넌트를 중복 생성하지 않는다.
    if (auto* Existing = Monster->FindComponentByClass<UWHMonsterEquipmentDissolveComponent>())
    {
        return Existing;
    }

    auto* Component = NewObject<UWHMonsterEquipmentDissolveComponent>(Monster);
    Monster->AddInstanceComponent(Component);
    Component->RegisterComponent();
    Component->DissolveDuration = FMath::IsFinite(Duration) ? FMath::Max(0.1f, Duration) : 1.f;
    Component->InitializeEquipment(Monster);
    Component->SynchronizeAmount();
    Component->SetComponentTickEnabled(!Component->EquipmentMaterials.IsEmpty());
    return Component;
}

void UWHMonsterEquipmentDissolveComponent::InitializeEquipment(ACharacter* Monster)
{
    // 기존 고블린 BP 타임라인은 그대로 사용. 별도 이벤트가 없는 챔피언·좀비만 몸체까지 처리한다.
    bDriveBodyDissolve = Monster->IsA<AWHMonsterCharacterBase>()
        && !Monster->GetClass()->IsFunctionImplementedInScript(TEXT("OnCorpseDissolveStarted"));
    TInlineComponentArray<UMeshComponent*> Meshes(Monster);
    for (UMeshComponent* Mesh : Meshes)
    {
        // BP가 몸체를 처리하는 경우에만 건너뛴다. 발사되어 분리된 투사체는 대상이 아니다.
        if (!IsValid(Mesh) || (!bDriveBodyDissolve && Mesh == Monster->GetMesh())) continue;
        for (int32 Slot = 0; Slot < Mesh->GetNumMaterials(); ++Slot)
        {
            UMaterialInterface* Material = Mesh->GetMaterial(Slot);
            float Amount = 0.f;
            if (!Material || !Material->GetScalarParameterValue(
                FMaterialParameterInfo(DissolveParameter), Amount)) continue;

            if (UMaterialInstanceDynamic* MID = Mesh->CreateDynamicMaterialInstance(Slot))
            {
                EquipmentMaterials.Add(MID);
            }
        }
    }
}

void UWHMonsterEquipmentDissolveComponent::SynchronizeAmount()
{
    float Amount = FMath::Clamp(Elapsed / DissolveDuration, 0.f, 1.f);
    const ACharacter* Monster = Cast<ACharacter>(GetOwner());
    if (!bDriveBodyDissolve && Monster && Monster->GetMesh())
    {
        // 타임라인의 곡선/재생 속도를 복제하지 않고 실제 몸체 값을 읽는다.
        if (const UMaterialInterface* Body = Monster->GetMesh()->GetMaterial(0))
        {
            Body->GetScalarParameterValue(FMaterialParameterInfo(DissolveParameter), Amount);
        }
    }

    for (UMaterialInstanceDynamic* MID : EquipmentMaterials)
    {
        if (IsValid(MID)) MID->SetScalarParameterValue(DissolveParameter, Amount);
    }
}

void UWHMonsterEquipmentDissolveComponent::TickComponent(float DeltaTime,
    ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
    Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
    Elapsed += DeltaTime;
    SynchronizeAmount();
    // 끝 프레임까지 반영하고 틱을 중지한다. 시체 수명은 기존 서버 로직이 관리한다.
    if (Elapsed >= DissolveDuration + 0.1f) SetComponentTickEnabled(false);
}

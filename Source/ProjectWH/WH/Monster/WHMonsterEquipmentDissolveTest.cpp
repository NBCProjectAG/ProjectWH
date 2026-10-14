#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "WHMonsterEquipmentDissolveComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/ScopeExit.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWHMonsterEquipmentDissolveTest,
    "ProjectWH.Monster.Equipment.Dissolve",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWHMonsterEquipmentDissolveTest::RunTest(const FString& Parameters)
{
    auto* Material = LoadObject<UMaterialInterface>(nullptr,
        TEXT("/Game/WH/Monster/Materials/Dissolve/M_ShamanStaff_Dissolve.M_ShamanStaff_Dissolve"));
    if (!TestNotNull(TEXT("Equipment dissolve material exists"), Material)) return false;

    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
    ON_SCOPE_EXIT { World->DestroyWorld(false); };
    auto* Monster = World->SpawnActor<ACharacter>();
    auto* Body = UMaterialInstanceDynamic::Create(Material, Monster);
    Monster->GetMesh()->SetMaterial(0, Body);

    auto* Equipment = NewObject<UStaticMeshComponent>(Monster);
    Monster->AddInstanceComponent(Equipment);
    // 엔진 큐브 원본은 슬롯이 하나이므로 테스트 전용 복사본에 두 번째 슬롯을 만든다.
    auto* TestMesh = DuplicateObject<UStaticMesh>(
        LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")), GetTransientPackage());
    TestMesh->GetStaticMaterials().Add(FStaticMaterial(Material));
    Equipment->SetStaticMesh(TestMesh);
    Equipment->SetMaterial(0, Material);
    Equipment->SetMaterial(1, Material);
    Equipment->RegisterComponent();
    // 숨겨진 화살도 같은 경로로 등록되어 나중에 표시될 때 잔상이 남지 않아야 한다.
    Equipment->SetVisibility(false);

    const FName Parameter(TEXT("DissolveAmount"));
    Body->SetScalarParameterValue(Parameter, .25f);
    auto* Sync = UWHMonsterEquipmentDissolveComponent::StartForMonster(Monster, 1.5f);
    if (!TestNotNull(TEXT("Equipment synchronizer created"), Sync)) return false;
    TestEqual(TEXT("Repeated start reuses component"),
        UWHMonsterEquipmentDissolveComponent::StartForMonster(Monster, 1.5f), Sync);
    TestEqual(TEXT("Existing body MID preserved"), Monster->GetMesh()->GetMaterial(0), static_cast<UMaterialInterface*>(Body));

    for (int32 Slot = 0; Slot < 2; ++Slot)
    {
        auto* MID = Cast<UMaterialInstanceDynamic>(Equipment->GetMaterial(Slot));
        if (!TestNotNull(FString::Printf(TEXT("Equipment slot %d uses a MID"), Slot), MID)) return false;
        float Value = 0.f;
        MID->GetScalarParameterValue(FMaterialParameterInfo(Parameter), Value);
        TestEqual(TEXT("Initial amount matches body"), Value, .25f);
    }
    TestTrue(TEXT("Slots have independent instances"), Equipment->GetMaterial(0) != Equipment->GetMaterial(1));
    Body->SetScalarParameterValue(Parameter, .73f);
    Sync->TickComponent(.1f, LEVELTICK_All, nullptr);
    for (int32 Slot = 0; Slot < 2; ++Slot)
    {
        float Value = 0.f;
        Equipment->GetMaterial(Slot)->GetScalarParameterValue(FMaterialParameterInfo(Parameter), Value);
        TestEqual(TEXT("Nonlinear body value copied exactly"), Value, .73f);
    }
    float Original = -1.f;
    Material->GetScalarParameterValue(FMaterialParameterInfo(Parameter), Original);
    TestEqual(TEXT("Shared asset is unchanged"), Original, 0.f);
    Body->SetScalarParameterValue(Parameter, 1.f);
    Sync->TickComponent(2.f, LEVELTICK_All, nullptr);
    TestFalse(TEXT("Tick stops after dissolve"), Sync->IsComponentTickEnabled());
    TestNull(TEXT("Null owner ignored"), UWHMonsterEquipmentDissolveComponent::StartForMonster(nullptr, 1.f));
    return true;
}
#endif

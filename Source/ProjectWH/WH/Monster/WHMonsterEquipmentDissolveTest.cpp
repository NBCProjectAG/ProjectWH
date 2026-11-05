#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "WHMonsterEquipmentDissolveComponent.h"
#include "WHMonsterCharacterBase.h"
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWHMonsterBodyDissolveTest,
    "ProjectWH.Monster.Equipment.BodyDissolve",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FWHMonsterBodyDissolveTest::RunTest(const FString& Parameters)
{
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
    ON_SCOPE_EXIT { World->DestroyWorld(false); };
    const TCHAR* Classes[] = {
        TEXT("/Game/WH/Monster/BP/BP_Monster/BP_WHGoblin_Champion.BP_WHGoblin_Champion_C"),
        TEXT("/Game/WH/Monster/BP/BP_Monster/Zombie/BP_WHZombie.BP_WHZombie_C"),
        TEXT("/Game/WH/Monster/BP/BP_Monster/Zombie/BP_WHZombieSuicide.BP_WHZombieSuicide_C")
    };
    for (const TCHAR* Path : Classes)
    {
        UClass* Class = LoadClass<AWHMonsterCharacterBase>(nullptr, Path);
        if (!TestNotNull(TEXT("디졸브 대상 BP 로드"), Class)) continue;
        auto* Monster = World->SpawnActor<AWHMonsterCharacterBase>(Class);
        if (!TestNotNull(TEXT("검증용 몬스터 생성"), Monster)) continue;
        TestFalse(TEXT("기존 몸체 타임라인과 중복되지 않음"),
            Class->IsFunctionImplementedInScript(TEXT("OnCorpseDissolveStarted")));
        auto* Sync = UWHMonsterEquipmentDissolveComponent::StartForMonster(Monster, 1.5f);
        if (!TestNotNull(TEXT("몸체 디졸브 시작"), Sync)) continue;
        Sync->TickComponent(.75f, LEVELTICK_All, nullptr);
        TInlineComponentArray<UMeshComponent*> Meshes(Monster);
        for (UMeshComponent* Mesh : Meshes)
        {
            for (int32 Slot = 0; Slot < Mesh->GetNumMaterials(); ++Slot)
            {
                auto* MID = Cast<UMaterialInstanceDynamic>(Mesh->GetMaterial(Slot));
                if (!TestNotNull(TEXT("몸체와 장비 모든 슬롯 MID"), MID)) continue;
                float Amount = -1.f;
                MID->GetScalarParameterValue(FMaterialParameterInfo(TEXT("DissolveAmount")), Amount);
                TestEqual(TEXT("중간 시점 디졸브 동기화"), Amount, .5f);
            }
        }
        Sync->TickComponent(.85f, LEVELTICK_All, nullptr);
        float Final = -1.f;
        Monster->GetMesh()->GetMaterial(0)->GetScalarParameterValue(FMaterialParameterInfo(TEXT("DissolveAmount")), Final);
        TestEqual(TEXT("완료 시 전부 소멸"), Final, 1.f);
        TestFalse(TEXT("완료 후 틱 종료"), Sync->IsComponentTickEnabled());
        Monster->Destroy();
    }
    return true;
}

#endif

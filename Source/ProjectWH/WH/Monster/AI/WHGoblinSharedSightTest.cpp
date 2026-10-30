#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "WHMonsterAIController.h"
#include "WH/Monster/WHMonsterCharacterBase.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWHGoblinSharedSightFamilyTest,
    "ProjectWH.Monster.AI.SharedSightFamily", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWHGoblinSharedSightFamilyTest::RunTest(const FString& Parameters)
{
    // 샤먼은 기본 고블린의 자손이 아니므로 실제 BP를 읽어 누락을 검사한다.
    const TCHAR* Names[] = { TEXT("BP_WHGoblin"), TEXT("BP_WHGoblin_Sword"), TEXT("BP_WHGoblin_Shield"),
        TEXT("BP_WHGoblin_Archer"), TEXT("BP_WHGoblin_Shaman"), TEXT("BP_WHGoblin_Sword_Elite"),
        TEXT("BP_WHGoblin_Shield_Elite"), TEXT("BP_WHGoblin_Archer_Elite") };
    for (const TCHAR* Name : Names)
    {
        const FString Path = FString::Printf(TEXT("/Game/WH/Monster/BP/BP_Monster/%s.%s_C"), Name, Name);
        UClass* Class = LoadClass<AWHMonsterCharacterBase>(nullptr, *Path);
        TestNotNull(FString::Printf(TEXT("고블린 BP 로드: %s"), Name), Class);
        if (Class) TestTrue(FString::Printf(TEXT("시야 공유 포함: %s"), Name),
            AWHMonsterAIController::IsSharedSightMember(Class->GetDefaultObject<AWHMonsterCharacterBase>()));
    }
    UClass* Champion = LoadClass<AWHMonsterCharacterBase>(nullptr,
        TEXT("/Game/WH/Monster/BP/BP_Monster/BP_WHGoblin_Champion.BP_WHGoblin_Champion_C"));
    TestNotNull(TEXT("챔피언 BP 로드"), Champion);
    if (Champion) TestFalse(TEXT("챔피언은 일반 고블린의 시야 공유에서 제외"),
        AWHMonsterAIController::IsSharedSightMember(Champion->GetDefaultObject<AWHMonsterCharacterBase>()));
    TestFalse(TEXT("없는 동료는 공유하지 않음"), AWHMonsterAIController::IsSharedSightMember(nullptr));
    return true;
}
#endif

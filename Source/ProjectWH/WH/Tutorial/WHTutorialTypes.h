#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "WHTutorialTypes.generated.h"

/**
 * EWHTutorialObjectiveType
 * 튜토리얼 한 단계를 무엇으로 달성하는지. 감지는 AWHTutorialGameMode가 서버에서 한다.
 */
UENUM(BlueprintType)
enum class EWHTutorialObjectiveType : uint8
{
	None,					// 자동으로 끝나지 않는 단계 (자유 연습)
	ApproachArea,			// AWHTutorialAreaTrigger 안으로 들어감
	MeleeBasicAttackHit,	// 기본 공격이 캐릭터에서 바로 적중 (근접)
	RangedBasicAttackHit,	// 기본 공격이 투사체로 적중 (원거리)
	LockOn,					// 적을 락온
	Skill1Hit,				// 1번 스킬 적중
	Skill2Hit,				// 2번 스킬 적중
	Collapse,				// 별가루 붕괴 발생
	Dash,					// 대쉬 (연속 대쉬는 한 번씩 센다)
	PerfectDodge,			// 회피 중에 적 공격을 피함 (퍼펙트 회피)
	AugmentSelected,		// 화톳불에서 증강 선택이 실제로 적용됨
	HealingOrbUsed,		// 동굴 회복 오브젝트 상호작용
	ChestRelicAcquired,	// 상자에서 나온 유물 획득
	TutorialRelicEquipped,	// 획득한 유물 장착
	LockOnSwitchRight,	// 휠 위로 오른쪽 적에게 락온 전환
	LockOnSwitchLeft	// 휠 아래로 왼쪽 적에게 락온 전환
};

/**
 * FWHTutorialStepStruct
 * DT_WHTutorialSteps 한 줄 = 튜토리얼 한 단계. 줄 순서대로 진행한다. 마지막 줄은 자유 연습(Objective None).
 */
USTRUCT(BlueprintType)
struct FWHTutorialStepStruct : public FTableRowBase
{
	GENERATED_BODY()

	/** 패널 오른쪽 위 단계 표시 ("기본 공격 1 / 3 단계"). 비우면 안 보임 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial")
	FText StageText;

	/** 안내문. 리치 텍스트: <Hl>강조</>, <Key>Enter</> */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial", meta = (MultiLine = true))
	FText Description;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial")
	EWHTutorialObjectiveType Objective = EWHTutorialObjectiveType::None;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial", meta = (ClampMin = "1"))
	int32 RequiredCount = 1;

	/** 횟수(0 / 3) 줄을 보여 줄지 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial")
	bool bShowCount = true;

	/** "연속" 판정: 이 시간 안에 다음 적중이 없으면 횟수가 0으로 돌아간다. 0이면 돌아가지 않음 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial", meta = (ClampMin = "0.0", Units = "s"))
	float ComboResetSeconds = 0.0f;

	/** 이 단계 동안 나와 있을 연습용 적 묶음 = 레벨에 놓인 적의 액터 태그. 비우면 적이 없다. 묶음이 바뀌면 이전 적은 사라진다 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial")
	FName EnemyGroup;
};

/**
 * FWHTutorialProgressStruct
 * 서버(AWHTutorialGameMode) → Client RPC → Message.Tutorial.ProgressChanged 로 UI에 가는 진행 상황.
 */
USTRUCT(BlueprintType)
struct FWHTutorialProgressStruct
{
	GENERATED_BODY()

	/** INDEX_NONE이면 튜토리얼이 아님 */
	UPROPERTY(BlueprintReadOnly, Category = "Tutorial")
	int32 StepIndex = INDEX_NONE;

	UPROPERTY(BlueprintReadOnly, Category = "Tutorial")
	EWHTutorialObjectiveType Objective = EWHTutorialObjectiveType::None;

	UPROPERTY(BlueprintReadOnly, Category = "Tutorial")
	FText StageText;

	UPROPERTY(BlueprintReadOnly, Category = "Tutorial")
	FText Description;

	UPROPERTY(BlueprintReadOnly, Category = "Tutorial")
	int32 Count = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Tutorial")
	int32 RequiredCount = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Tutorial")
	bool bShowCount = false;

	UPROPERTY(BlueprintReadOnly, Category = "Tutorial")
	bool bCompleted = false;

	bool IsValid() const { return StepIndex != INDEX_NONE; }
};

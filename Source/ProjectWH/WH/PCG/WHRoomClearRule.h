#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "WHRoomClearRule.generated.h"

class UWHRoomComponent;
class AWHMonsterCharacterBase;

/**
 * 방 클리어 조건. 방 BP의 UWHRoomComponent → Clear Rule에서 클래스를 고르고 그 자리에서 값을 편집한다.
 * 새 기믹 = 이 클래스를 상속(C++ 또는 BP)해서 BeginRule에서 감시를 시작하고, 조건을 채우면 GetRoom()->ClearRoom().
 * 서버에서만 돈다. (PCG_DUNGEON_INTEGRATION_v2.md §4)
 */
UCLASS(Abstract, Blueprintable, EditInlineNew, DefaultToInstanced, CollapseCategories)
class PROJECTWH_API UWHRoomClearRule : public UObject
{
	GENERATED_BODY()

public:
	/** 서버: 파티가 들어와 방이 시작될 때 */
	UFUNCTION(BlueprintNativeEvent, Category = "WH|Room")
	void BeginRule();

	/** 서버: 방이 클리어됐거나 방이 사라질 때 — 타이머/바인딩 정리 */
	UFUNCTION(BlueprintNativeEvent, Category = "WH|Room")
	void EndRule();

	UFUNCTION(BlueprintPure, Category = "WH|Room")
	UWHRoomComponent* GetRoom() const;

	virtual UWorld* GetWorld() const override;
};

/** 이 방에 생성된 몬스터 전멸. 일반 방 기본값 */
UCLASS(DisplayName = "Kill All Monsters")
class PROJECTWH_API UWHRoomClearRule_KillAll : public UWHRoomClearRule
{
	GENERATED_BODY()

public:
	virtual void BeginRule_Implementation() override;
	virtual void EndRule_Implementation() override;

private:
	void CheckMonsters();

	TArray<TWeakObjectPtr<AActor>> Monsters;
	FTimerHandle CheckTimerHandle;
};

/** 방이 시작되면 보스를 등장시키고(Boss 자리, 없으면 방 가운데), 보스를 잡으면 클리어 + 보스 처치 알림 */
UCLASS(DisplayName = "Kill Boss")
class PROJECTWH_API UWHRoomClearRule_KillBoss : public UWHRoomClearRule
{
	GENERATED_BODY()

public:
	virtual void BeginRule_Implementation() override;
	virtual void EndRule_Implementation() override;

	UPROPERTY(EditAnywhere, Category = "WH|Room")
	TSubclassOf<AWHMonsterCharacterBase> BossClass;

private:
	void CheckBoss();

	TWeakObjectPtr<AWHMonsterCharacterBase> Boss;
	FTimerHandle CheckTimerHandle;
};

/** 방 BP가 직접 GetRoom → ClearRoom을 호출한다 (한 번 쓰는 퍼즐/기믹). 여러 방에서 쓰는 기믹은 규칙 클래스로 만든다. */
UCLASS(DisplayName = "Manual (Room BP calls ClearRoom)")
class PROJECTWH_API UWHRoomClearRule_Manual : public UWHRoomClearRule
{
	GENERATED_BODY()
};

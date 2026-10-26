#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "WHRunSaveSubsystem.generated.h"

class UWHRunSaveGame;

/**
 * 솔로 런 중단 저장 창구. 저장은 런 쪽(AWHGameMode, 체크포인트마다)이, 이어 하기는 허브 쪽이 이걸 부른다.
 * 저장 칸은 하나 (슬롯 WHRunSuspend).
 */
UCLASS()
class PROJECTWH_API UWHRunSaveSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	/** 이어 할 수 있는 저장이 있는지 (버전이 안 맞는 저장은 불러올 때 지워진다) */
	UFUNCTION(BlueprintPure, Category = "WH|RunSave")
	bool HasSuspendedRun() const;

	/** 저장을 읽는다. 없거나 버전이 안 맞으면 null (안 맞는 건 지운다) */
	UWHRunSaveGame* LoadSuspendedRun();

	void SaveSuspendedRun(UWHRunSaveGame* SaveGame);

	UFUNCTION(BlueprintCallable, Category = "WH|RunSave")
	void DeleteSuspendedRun();

	/** 저장한 런 맵을 이어 하기로 연다. 저장이 없으면 false */
	UFUNCTION(BlueprintCallable, Category = "WH|RunSave")
	bool ResumeSuspendedRun();

	/** 이어 하지 않고 버린다: 저장된 한 판 기록을 "이탈"로 남기고 저장을 지운다 */
	UFUNCTION(BlueprintCallable, Category = "WH|RunSave")
	void AbandonSuspendedRun();

private:
	static const FString SaveSlotName;
	static constexpr int32 UserIndex = 0;
};

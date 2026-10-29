#pragma once

#include "CoreMinimal.h"
#include "WHViewModelBase.h"
#include "GameplayTagContainer.h"
#include "TimerManager.h"
#include "WHSkillBarViewModel.generated.h"

class APawn;
class AWHPlayerState;
class UAbilitySystemComponent;
class UWHSkillSlotViewModel;

/**
 * 스킬 1·2 슬롯. (전역 이름 "SkillBar")
 * - 쿨타임: Cooldown.Skill1/2 태그 개수가 바뀔 때만 남은 시간을 한 번 읽는다 (쿨타임 GE는 본인에게 복제).
 * - 잠김: State.Element.Selected 태그가 없으면 잠김.
 * - 원형 마스크와 남은 초: 쿨타임 중일 때만 짧은 타이머로 갱신 (쿨타임이 없으면 타이머도 없음).
 * - 아이콘: 프로젝트 설정(WH UI)의 Skill1Icon/Skill2Icon이 기본. 적용된 증강 중 그 스킬 칸 노드에 아이콘이 있으면 가장 최근에 적용한 노드의 아이콘.
 * - 키 표시: 입력 매핑이 다시 만들어질 때마다 다시 조회 (HUD가 캐릭터의 매핑 등록보다 먼저 뜰 수 있고, 키 변경도 따라감).
 */
UCLASS()
class PROJECTWH_API UWHSkillBarViewModel : public UWHViewModelBase
{
	GENERATED_BODY()

public:
	UWHSkillBarViewModel();

	virtual void Bind(APlayerController* InController) override;
	virtual void Unbind() override;

protected:
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	TObjectPtr<UWHSkillSlotViewModel> Skill1;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	TObjectPtr<UWHSkillSlotViewModel> Skill2;

private:
	static constexpr int32 SlotCount = 2;

	UFUNCTION()
	void HandlePossessedPawnChanged(APawn* OldPawn, APawn* NewPawn);

	UFUNCTION()
	void HandleControlMappingsRebuilt();

	void SetPawn(APawn* InPawn);
	void UnbindAbilitySystem();
	void HandleCooldownTagChanged(const FGameplayTag Tag, int32 NewCount);
	void HandleElementTagChanged(const FGameplayTag Tag, int32 NewCount);
	void RefreshCooldown(int32 SlotIndex);
	void RefreshLocked();
	void RefreshKeyTexts();
	void RefreshIcons();
	void BindPlayerState();
	void UnbindPlayerState();
	void UpdateCooldowns();

	UWHSkillSlotViewModel* GetSlot(int32 SlotIndex) const;
	FGameplayTag GetCooldownTag(int32 SlotIndex) const;

	TWeakObjectPtr<UAbilitySystemComponent> AbilitySystem;
	FDelegateHandle CooldownTagHandles[SlotCount];
	FDelegateHandle ElementTagHandle;

	TWeakObjectPtr<AWHPlayerState> BoundPlayerState;
	FDelegateHandle PickedAugmentsHandle;

	/** 로컬 월드 시계 기준 쿨타임 끝나는 시각. 0 이하면 쿨타임 아님 */
	double CooldownEndTimes[SlotCount] = {};
	float CooldownDurations[SlotCount] = {};
	FTimerHandle CooldownTimer;
};

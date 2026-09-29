#pragma once

#include "CoreMinimal.h"
#include "WH/Monster/WHMonsterCharacterBase.h"
#include "WHBossMonsterBase.generated.h"

class UBehaviorTree;
class ATriggerBox;
class AWHCharacter;

UCLASS()
class PROJECTWH_API AWHBossMonsterBase : public AWHMonsterCharacterBase
{
	GENERATED_BODY()

public:
	UBehaviorTree* GetBehaviorTree() const { return BehaviorTree.Get(); }
	ATriggerBox* GetTargetArea() const { return TargetArea.Get(); }

	// PCG 등으로 생성하는 보스는 생성한 쪽에서 해당 방의 영역을 전달한다.
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Boss|AI")
	void SetTargetArea(ATriggerBox* InTargetArea);

	// 공격 완료 시 서버에서 호출. 다음 서비스 갱신에서 이전 타깃을 포함해 재추첨.
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Boss|AI")
	void RequestRandomTargetSelection();

	void GetTargetCandidates(TArray<AWHCharacter*>& OutCandidates);
	bool ConsumeRandomTargetSelectionRequest();

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Boss|AI")
	TObjectPtr<UBehaviorTree> BehaviorTree;
	
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "Boss|AI")
	TObjectPtr<ATriggerBox> TargetArea;

private:
	void BindTargetArea();
	void UnbindTargetArea();

	UFUNCTION()
	void HandleAreaBeginOverlap(AActor* OverlappedActor, AActor* OtherActor);
	UFUNCTION()
	void HandleAreaEndOverlap(AActor* OverlappedActor, AActor* OtherActor);

	TWeakObjectPtr<ATriggerBox> BoundTargetArea;
	// 조회 배열 순서가 아니라 서버의 실제 입장 이벤트 순서를 기록한다.
	TArray<TWeakObjectPtr<AWHCharacter>> PlayersInEntryOrder;
	bool bRandomTargetSelectionRequested = false;
};

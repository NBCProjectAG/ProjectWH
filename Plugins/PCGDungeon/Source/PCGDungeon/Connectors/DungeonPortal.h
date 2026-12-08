#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DungeonPortal.generated.h"

class UBoxComponent;

/** One-way portal. The server owns its target; the BP supplies its appearance. */
UCLASS(Blueprintable)
class PCGDUNGEON_API ADungeonPortal : public AActor
{
	GENERATED_BODY()
public:
	ADungeonPortal();
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Dungeon|Portal")
	TObjectPtr<UBoxComponent> TriggerVolume;

	UPROPERTY(Replicated, BlueprintReadOnly, Category="Dungeon|Portal")
	int32 TargetNodeId = INDEX_NONE;

	UPROPERTY(ReplicatedUsing=OnRep_Active, BlueprintReadOnly, Category="Dungeon|Portal")
	bool bActive = false;

	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Dungeon|Portal")
	void SetActive(bool bInActive);

	/**
	 * 활성화 직후 최소 이 시간(초) 동안은 플레이어를 감지하지 않는다. 시간이 지난 뒤에도 발판 위에 폰이 남아 있으면
	 * 모두 벗어날 때까지 기다린다. 클리어 순간 포탈 자리에 서 있던 플레이어가 의도치 않게 이동하는 것을 막는다.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dungeon|Portal", meta=(ClampMin="0.0", Units="s"))
	float ArmDelay = 2.f;

	/** 서버: 발판이 플레이어를 감지하는 중인지 (활성화 후 무장 조건을 통과했는지). */
	bool IsArmed() const;

	UFUNCTION(BlueprintImplementableEvent, Category="Dungeon|Portal")
	void OnActivationChanged(bool bIsActive);

private:
	void ApplyActiveState();
	/** 서버: 무장 조건(지연 경과 + 발판 위 폰 없음)을 확인해 감지를 켠다. */
	void TryArm();
	bool HasPawnOnPad() const;

	bool bArmed = false;
	double ActivatedAt = 0.0;
	FTimerHandle ArmTimer;

	UFUNCTION()
	void OnRep_Active();
};

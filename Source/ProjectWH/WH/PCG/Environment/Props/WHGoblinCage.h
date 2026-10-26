#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WHGoblinCage.generated.h"

class APawn;
class UBoxComponent;
class UStaticMeshComponent;
class UWHGoblinCageInteractableComponent;

/**
 * 고블린 나무 감옥. F 상호작용으로 문을 열고 닫는다.
 * 열림 상태는 서버가 정하고 복제하며, 문 회전은 서버/클라 각자 보간한다.
 */
UCLASS(Blueprintable)
class PROJECTWH_API AWHGoblinCage : public AActor
{
	GENERATED_BODY()

public:
	AWHGoblinCage();
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void Tick(float DeltaSeconds) override;
#if WITH_EDITOR
	virtual void PostEditChangeProperty(FPropertyChangedEvent& Event) override;
#endif

	UFUNCTION(BlueprintPure, Category = "WH|Goblin Cage")
	bool IsOpen() const { return bOpen; }

	UFUNCTION(BlueprintPure, Category = "WH|Goblin Cage")
	bool IsLocked() const { return bLocked; }

	/** 서버 전용. 문을 열거나 닫는다. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "WH|Goblin Cage")
	void SetOpen(bool bInOpen);

	/** 서버 전용. 잠그면 상호작용으로 열고 닫을 수 없다 (기믹/퀘스트에서 SetOpen으로는 가능). */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "WH|Goblin Cage")
	void SetLocked(bool bInLocked);

	void ToggleByInteraction(APawn* InteractingPawn);

protected:
	virtual void BeginPlay() override;

	UFUNCTION(BlueprintImplementableEvent, Category = "WH|Goblin Cage")
	void OnDoorStateChanged(bool bNowOpen);

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Goblin Cage")
	TObjectPtr<UStaticMeshComponent> CageMesh;

	/** 문 회전축(경첩). 문 메시는 이 아래에 붙는다. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Goblin Cage")
	TObjectPtr<USceneComponent> DoorHinge;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Goblin Cage")
	TObjectPtr<UStaticMeshComponent> DoorMesh;

	/** 상호작용 감지용. 문 앞에 둔다. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Goblin Cage")
	TObjectPtr<UBoxComponent> InteractionBounds;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Goblin Cage")
	TObjectPtr<UWHGoblinCageInteractableComponent> InteractableComponent;

	/** 열렸을 때 문 각도. 음수면 반대쪽으로 열린다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Goblin Cage", meta = (UIMin = "-170", UIMax = "170"))
	float OpenAngle = 75.f;

	/** 초당 회전 각도 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Goblin Cage", meta = (ClampMin = "10"))
	float DoorSpeed = 120.f;

	UPROPERTY(EditAnywhere, ReplicatedUsing = OnRep_Open, BlueprintReadOnly, Category = "WH|Goblin Cage")
	bool bOpen = false;

	UPROPERTY(EditAnywhere, Replicated, BlueprintReadOnly, Category = "WH|Goblin Cage")
	bool bLocked = false;

private:
	UFUNCTION()
	void OnRep_Open();

	void StartDoorMove();
	float CurrentAngle = 0.f;
};

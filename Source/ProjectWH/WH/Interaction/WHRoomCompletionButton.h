#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WH/PCG/WHRoomCompletionTypes.h"
#include "WHRoomCompletionButton.generated.h"

class APawn;
class UBoxComponent;
class UStaticMeshComponent;
class UWHRoomComponent;
class UWHRoomCompletionInteractableComponent;

/** 방 BP의 Child Actor로 배치하는 공통 완료/포기 버튼. 서버가 방 상태와 중복 입력을 검증한다. */
UCLASS()
class PROJECTWH_API AWHRoomCompletionButton : public AActor
{
	GENERATED_BODY()

public:
	AWHRoomCompletionButton();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	bool IsAvailable() const { return bAvailable; }
	void TryUse(APawn* InteractingPawn);

	/** 서버: 기믹 조건이 충족됐을 때 버튼을 활성화하거나 다시 잠근다. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "WH|Room")
	void SetButtonEnabled(bool bEnabled);

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** Child Actor가 아닌 경우에만 직접 지정. Child Actor는 부모 방을 자동으로 찾는다. */
	UPROPERTY(EditInstanceOnly, Category = "WH|Room")
	TObjectPtr<AActor> RoomActorOverride;

	/** 성공/포기 선택. 시간 종료는 일반적으로 방 타이머에서 CompleteRoom을 직접 호출한다. */
	UPROPERTY(EditAnywhere, ReplicatedUsing = OnRep_CompletionResult, BlueprintReadOnly, Category = "WH|Room")
	EWHRoomCompletionResultType CompletionResult = EWHRoomCompletionResultType::Success;

	/** 꺼두면 기믹이 SetButtonEnabled(true)를 호출할 때까지 상호작용할 수 없다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Room")
	bool bEnableWhenRoomStarts = true;

	/** 선택형 전투방: 스포너 그룹이 선택되면 이 버튼을 비활성화한다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Room")
	bool bDisableWhenSpawnerGroupSelected = false;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Room")
	TObjectPtr<UBoxComponent> InteractionBounds;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Room")
	TObjectPtr<UStaticMeshComponent> Mesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Room")
	TObjectPtr<UWHRoomCompletionInteractableComponent> InteractableComponent;

private:
	UFUNCTION()
	void OnRep_CompletionResult();

	void HandleRoomStateChanged(UWHRoomComponent* Room);
	void HandleSpawnerGroupSelected(UWHRoomComponent* Room, int32 SelectedNumber);
	void SetAvailable(bool bInAvailable);

	UPROPERTY(Replicated)
	bool bAvailable = false;

	TWeakObjectPtr<UWHRoomComponent> RoomComponent;
};

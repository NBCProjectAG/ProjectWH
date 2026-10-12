#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WHJumpPlatformBase.generated.h"

class UStaticMeshComponent;
class UWHRoomComponent;

/** Common platform placed as a Child Actor on a dungeon room BP. */
UCLASS(Blueprintable)
class PROJECTWH_API AWHJumpPlatformBase : public AActor
{
	GENERATED_BODY()

public:
	AWHJumpPlatformBase();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** Server: show/hide the platform and enable/disable its collision. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "WH|Jump Platform")
	void SetPlatformActive(bool bInActive);

	UFUNCTION(BlueprintPure, Category = "WH|Jump Platform")
	bool IsPlatformActive() const { return bActive; }

	int32 GetPlatformGroup() const { return PlatformGroup; }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** Motion/timers run only on the server while the room is active. */
	virtual void OnOperationStarted() {}
	virtual void OnOperationStopped() {}
	virtual bool ShouldShowPlatform() const { return bActive; }
	void ApplyPlatformVisibility();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Jump Platform")
	TObjectPtr<UStaticMeshComponent> PlatformMesh;

	/** Turn this off for platforms revealed by a switch. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Jump Platform")
	bool bStartActive = true;

	/** Positive group number shared with a switch. Zero means no switch group. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Jump Platform", meta = (ClampMin = "0"))
	int32 PlatformGroup = 0;

	/** In a dungeon room, pause movement and cycles until the room starts. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Jump Platform")
	bool bOperateOnlyDuringRoom = true;

private:
	UFUNCTION()
	void OnRep_Active();

	void HandleRoomStateChanged(UWHRoomComponent* Room);
	void UpdateOperation();

	UPROPERTY(ReplicatedUsing = OnRep_Active)
	bool bActive = true;

	bool bRoomAllowsOperation = true;
	bool bOperating = false;
	TWeakObjectPtr<UWHRoomComponent> RoomComponent;
};

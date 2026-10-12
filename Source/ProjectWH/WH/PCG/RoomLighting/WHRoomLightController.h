#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WH/PCG/WHRoomCompletionTypes.h"
#include "WHRoomLightController.generated.h"

class UWHRoomComponent;
class ULightComponent;

UENUM(BlueprintType)
enum class EWHRoomLightEvent : uint8
{
	RoomStarted,
	SpawnerGroupSelected,
	CombatStarted,
	RoomCompleted
};

/** A Component Tag shared by the light components controlled together. */
USTRUCT(BlueprintType)
struct FWHRoomLightGroup
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Room Lighting")
	FName GroupTag = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Room Lighting")
	bool bInitiallyOn = true;
};

/** Apply one lighting change when the selected room event occurs. */
USTRUCT(BlueprintType)
struct FWHRoomLightRule
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Room Lighting")
	EWHRoomLightEvent Event = EWHRoomLightEvent::RoomStarted;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Room Lighting")
	FName GroupTag = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Room Lighting")
	bool bTurnOn = true;

	/** For SpawnerGroupSelected only. Zero matches any selected number. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Room Lighting", meta = (ClampMin = "0"))
	int32 SpawnerNumber = 0;

	/** For RoomCompleted only. None matches every completion result. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Room Lighting")
	EWHRoomCompletionResultType CompletionResult = EWHRoomCompletionResultType::None;

	/** Seconds to blend toward the new light state. Zero switches immediately. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Room Lighting", meta = (ClampMin = "0.0", UIMin = "0.0"))
	float FadeDuration = 1.f;
};

USTRUCT()
struct FWHRoomLightState
{
	GENERATED_BODY()

	UPROPERTY()
	FName GroupTag = NAME_None;

	UPROPERTY()
	bool bOn = true;

	UPROPERTY()
	float StartAlpha = 1.f;

	UPROPERTY()
	float FadeStartServerTime = 0.f;

	UPROPERTY()
	float FadeDuration = 0.f;
};

/** Child Actor on a room BP. Applies replicated lighting rules to tagged light components in that room. */
UCLASS(Blueprintable)
class PROJECTWH_API AWHRoomLightController : public AActor
{
	GENERATED_BODY()

public:
	AWHRoomLightController();
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void Tick(float DeltaSeconds) override;

	/** Server: lets a room gimmick or trigger change a configured light group directly. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "WH|Room Lighting")
	void SetLightGroupEnabled(FName GroupTag, bool bEnabled);

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** Each light component should have one matching Component Tag. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Room Lighting")
	TArray<FWHRoomLightGroup> LightGroups;

	/** Rules are evaluated in array order; the last matching rule for a group wins. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Room Lighting")
	TArray<FWHRoomLightRule> Rules;

	/** Fade duration used by SetLightGroupEnabled. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Room Lighting", meta = (ClampMin = "0.0", UIMin = "0.0"))
	float ManualFadeDuration = 1.f;

private:
	UFUNCTION()
	void OnRep_LightStates();

	void HandleRoomStateChanged(UWHRoomComponent* Room);
	void HandleCombatStarted(UWHRoomComponent* Room);
	void HandleSpawnerGroupSelected(UWHRoomComponent* Room, int32 SpawnerNumber);
	void ApplyRules(EWHRoomLightEvent Event, int32 SpawnerNumber = 0,
		EWHRoomCompletionResultType CompletionResult = EWHRoomCompletionResultType::None);
	/** Returns true once every configured group has a matching light component. */
	bool ApplyLightStates();
	void InitializeLightStates();
	void ValidateLightGroups();
	void RetryInitialLightStates();
	void StartInitialLightRetry();
	float GetServerTime() const;
	float GetLightAlpha(const FWHRoomLightState& State, float ServerTime) const;
	bool SetGroupTarget(FName GroupTag, bool bEnabled, float FadeDuration, float ServerTime);

	UPROPERTY(ReplicatedUsing = OnRep_LightStates)
	TArray<FWHRoomLightState> LightStates;

	TWeakObjectPtr<AActor> RoomActor;
	TWeakObjectPtr<UWHRoomComponent> RoomComponent;
	TMap<TWeakObjectPtr<ULightComponent>, float> OriginalIntensities;
	FTimerHandle InitialLightRetryHandle;
	int32 InitialLightRetryCount = 0;
	bool bLoggedInitialClientState = false;
};

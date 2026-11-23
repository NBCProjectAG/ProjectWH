#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "WHCartHealthWidget.generated.h"

class UProgressBar;
class UTextBlock;

/** Small screen-facing health bar attached to the escort cart. */
UCLASS()
class PROJECTWH_API UWHCartHealthWidget : public UUserWidget
{
	GENERATED_BODY()
public:
	void SetHealth(float CurrentHealth, float MaxHealth);

protected:
	virtual void NativeOnInitialized() override;

private:
	UPROPERTY(Transient) TObjectPtr<UProgressBar> HealthBar;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> HealthText;
	float CachedHealth = 0.f;
	float CachedMaxHealth = 1.f;
};

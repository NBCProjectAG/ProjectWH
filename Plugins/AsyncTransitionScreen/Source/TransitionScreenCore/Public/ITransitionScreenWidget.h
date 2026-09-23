#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "ITransitionScreenWidget.generated.h"

UINTERFACE(BlueprintType)
class TRANSITIONSCREENCORE_API UTransitionScreenWidget : public UInterface
{
	GENERATED_BODY()
};

// Implemented by whatever UUserWidget the project uses as its transition/loading screen.
class TRANSITIONSCREENCORE_API ITransitionScreenWidget
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintNativeEvent, Category = "TransitionScreen")
	void SetProgress(float Progress);

	UFUNCTION(BlueprintNativeEvent, Category = "TransitionScreen")
	void SetLoadingText(const FText& LoadingText);
};

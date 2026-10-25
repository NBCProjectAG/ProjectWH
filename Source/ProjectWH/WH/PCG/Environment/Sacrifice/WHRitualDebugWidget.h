#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "WHRitualDebugWidget.generated.h"

class UWHRoomSacrificeComponent;
class UTextBlock;

/** Temporary local developer HUD; no inventory or gameplay decisions are made here. */
UCLASS()
class PROJECTWH_API UWHRitualDebugWidget : public UUserWidget
{
	GENERATED_BODY()
public:
	void SetRitual(UWHRoomSacrificeComponent* InRitual);
protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeConstruct() override;
	virtual void NativeTick(const FGeometry& Geometry,float DeltaTime) override;
private:
	TWeakObjectPtr<UWHRoomSacrificeComponent> Ritual;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> Label;
	FString PreviousText;
};

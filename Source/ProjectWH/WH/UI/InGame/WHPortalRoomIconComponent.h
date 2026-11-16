#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Components/WidgetComponent.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "WHPortalRoomIconComponent.generated.h"

class UImage;
class UTexture2D;
struct FWHFloorMapUpdatedMessageStruct;

/** 포탈 위에 뜨는 아이콘 하나 (UWHPortalRoomIconComponent가 만든다) */
UCLASS()
class PROJECTWH_API UWHPortalRoomIconWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void SetIcon(UTexture2D* Icon, const FLinearColor& Color, const FVector2D& Size);

protected:
	virtual void NativeOnInitialized() override;

private:
	UPROPERTY(Transient)
	TObjectPtr<UImage> IconImage;
};

/**
 * 포탈 BP에 붙여 다음 방 종류 아이콘을 포탈 위에 띄운다 (클라 전용 표시, 화면 공간).
 * 복제된 층 지도(UWHFloorMapComponent)에서 포탈의 TargetNodeId 노드를 보고 고른다. 미지로 가린 방이면 물음표,
 * 들어가서 공개되면 바뀐다. 포탈이 꺼져 있으면 포탈째 숨겨지므로 따로 숨기지 않는다.
 * 아이콘 모양은 UWHUISettings::FloorMap (RoomTypes / UnknownRoom / PortalIcon*), 높이는 BP에서 이 컴포넌트 위치로.
 */
UCLASS(ClassGroup = (WH), meta = (BlueprintSpawnableComponent))
class PROJECTWH_API UWHPortalRoomIconComponent : public UWidgetComponent
{
	GENERATED_BODY()

public:
	UWHPortalRoomIconComponent();

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	void HandleMapUpdated(FGameplayTag Channel, const FWHFloorMapUpdatedMessageStruct& Message);
	void Refresh();

	/** 설정의 소프트 참조를 올려 쥔다 */
	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> LoadedIcon;

	FGameplayMessageListenerHandle MapUpdatedListener;
};

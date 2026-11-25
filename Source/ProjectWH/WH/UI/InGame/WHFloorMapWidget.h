#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "WHFloorMapWidget.generated.h"

class UBorder;
class UCanvasPanel;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class USoundBase;
class UTextBlock;
class UWHFloorMapComponent;
struct FWHFloorMapNodeStyleStruct;
struct FWHFloorMapRoomDisplayStruct;
struct FWHFloorMapUpdatedMessageStruct;

/**
 * Tab으로 여닫는 층 지도 (UI 매니저 Menu 레이어, 떠 있는 동안 캐릭터 조작은 막는다).
 * 명세: ProjectWH-Docs/ui/MINIMAP.md. 레이아웃은 C++로 만들고 모양 값은 UWHUISettings::FloorMap.
 * 서버가 복제한 UWHFloorMapComponent(그래프 + 지나온 경로 + 현재 방 클리어 여부)만 보고 노드·선 상태를 계산한다.
 * 보기 전용: 다음 방은 실제 포탈로 고른다.
 */
UCLASS()
class PROJECTWH_API UWHFloorMapWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UWHFloorMapWidget(const FObjectInitializer& ObjectInitializer);

	/** 이 플레이어의 지도를 연다/닫는다 (로컬 전용). 이번 층 그래프가 없으면 열지 않는다 */
	static void Toggle(APlayerController* PC);

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual FReply NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;
	virtual FReply NativeOnMouseMove(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual void NativeOnMouseLeave(const FPointerEvent& InMouseEvent) override;

private:
	enum class ENodeState : uint8 { Current, Visited, Available, Locked, Skipped };
	enum class ELineState : uint8 { Traveled, Available, Locked, Broken };

	/** 노드 하나의 마우스 판정 영역 (연결도 좌표) */
	struct FNodeHit
	{
		FVector2D Center;
		float Radius = 0.f;
		int32 NodeId = INDEX_NONE;
	};

	void BuildLayout();
	void RebuildGraph();
	void Close();

	void HandleMapUpdated(FGameplayTag Channel, const FWHFloorMapUpdatedMessageStruct& Message);

	const UWHFloorMapComponent* GetFloorMap() const;
	const FWHFloorMapRoomDisplayStruct& GetRoomDisplay(int32 NodeId) const;
	const FWHFloorMapNodeStyleStruct& GetNodeStyle(ENodeState State) const;

	/** 노드 그림 머티리얼 (지름 Diameter, 빛 여백 Padding) */
	UMaterialInstanceDynamic* MakeNodeMaterial(const FWHFloorMapNodeStyleStruct& Style, float Diameter, float GlowPadding, float Scale);

	FVector2D GetNodeCenter(int32 Row, int32 Column, int32 RowCount) const;

	void ShowTooltip(int32 NodeId);
	void HideTooltip();

	FText GetToggleKeyText() const;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> TitleText;

	UPROPERTY(Transient)
	TObjectPtr<UCanvasPanel> GraphCanvas;

	UPROPERTY(Transient)
	TObjectPtr<UBorder> Tooltip;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> TooltipName;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> TooltipDescription;

	/** 설정의 소프트 참조를 열 때 올려 쥔다 */
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> NodeMaterial;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> LineMaterial;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> MarkerMaterial;

	UPROPERTY(Transient)
	TObjectPtr<USoundBase> OpenSound;

	UPROPERTY(Transient)
	TMap<FName, TObjectPtr<UTexture2D>> LoadedIcons;

	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> LoadedClearedMark;

	TArray<FNodeHit> NodeHits;
	int32 HoveredNodeId = INDEX_NONE;

	/** 노드별 상태 (툴팁·접근성 이름) */
	TArray<ENodeState> NodeStates;

	FGameplayMessageListenerHandle MapUpdatedListener;
};

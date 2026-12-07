#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "WHWindowWidget.generated.h"

class UBorder;
class UButton;
class UInputAction;

/**
 * 끌어서 옮기는 창 (I 유물 보관함, U 캐릭터 정보 공용). UI 매니저 Menu 레이어에 게임 입력을 막고 띄운다.
 * 창(Panel)의 위쪽 여백~제목줄(DragHandle)을 끌면 옮겨지고, 그 자리는 로컬 설정(GameUserSettings.ini)의 창별 섹션에 남는다.
 * 화면 전체를 덮어 창 밖 클릭도 창이 받는다: 안 그러면 키보드 포커스가 게임 화면으로 넘어가는데,
 * 게임 입력은 막혀 있으니 ESC·여닫기 키를 포함해 키보드가 아무 데도 안 간다.
 * ESC와 여닫기 입력(GetToggleAction)으로 닫는다.
 */
UCLASS(Abstract)
class PROJECTWH_API UWHWindowWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UWHWindowWidget(const FObjectInitializer& ObjectInitializer);

	UFUNCTION()
	void Close();

protected:
	/** 이 플레이어 화면에 WindowClass 창이 열려 있으면 닫고, 아니면 연다 (로컬 전용) */
	static void ToggleWindow(APlayerController* PC, TSubclassOf<UWHWindowWidget> WindowClass);

	/**
	 * 화면 전체 캔버스를 루트로 만들고 InPanel을 Anchor 자리(창도 같은 점 기준)에 DefaultOffset만큼 띄운다.
	 * 위치 저장 섹션이 비면 저장하지 않는다. BuildLayout에서 한 번 부른다
	 */
	void InitWindow(UBorder* InPanel, UWidget* InDragHandle, FVector2D Anchor, FVector2D DefaultOffset, const FString& InPositionConfigSection);

	/** 제목줄 오른쪽 닫기 버튼 */
	UButton* MakeCloseButton(UWidget* Content, const FLinearColor& AccentColor);

	/** 창이 떠 있으면 게임 입력이 막혀 여는 입력이 안 오니, 같은 키를 창이 받아 닫는다 */
	virtual const UInputAction* GetToggleAction() const { return nullptr; }

	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
	virtual FReply NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;
	virtual FReply NativeOnPreviewMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual FReply NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual FReply NativeOnMouseMove(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual FReply NativeOnMouseButtonUp(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;

	/** 창 본체 */
	UPROPERTY(Transient)
	TObjectPtr<UBorder> Panel;

private:
	/** 창 위치를 화면 안으로 맞춰 적용한다 */
	void SetPanelOffset(FVector2D Offset);

	/** 창 두 개가 같이 떠 있을 때 둘 다 누를 수 있게 화면 전체 클릭은 맨 아래 창만 받는다 */
	void RefreshScreenCatcher() const;

	/** 이 줄 아래끝까지(창 위쪽 여백 포함) 잡으면 옮긴다 */
	UPROPERTY(Transient)
	TObjectPtr<UWidget> DragHandle;

	FString PositionConfigSection;

	/** 기준점(Anchor)에서 옮겨진 만큼 */
	FVector2D PanelAnchor = FVector2D(0.5f, 0.5f);
	FVector2D PanelOffset = FVector2D::ZeroVector;

	bool bDraggingPanel = false;
	FVector2D DragGrabOffset = FVector2D::ZeroVector;
};

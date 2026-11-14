#pragma once

#include "CoreMinimal.h"
#include "MVVMViewModelBase.h"
#include "WHScreenViewModelBase.h"
#include "Components/SlateWrapperTypes.h"
#include "UObject/PrimaryAssetId.h"
#include "WHCharacterSelectViewModel.generated.h"

class AWHHeroPreviewActor;
class UMaterialInterface;
class UWHHeroData;
class UWHHeroEntryViewModel;
struct FStreamableHandle;

DECLARE_DELEGATE_OneParam(FWHOnHeroEntryEvent, UWHHeroEntryViewModel* /*Entry*/);

/** 직업 카드 한 장 (WBP_WHHeroCard). 출시 안 된 직업은 "출시 예정" 띠만 보이고 고를 수 없다 */
UCLASS()
class PROJECTWH_API UWHHeroEntryViewModel : public UMVVMViewModelBase
{
	GENERATED_BODY()

public:
	void Init(const UWHHeroData& Hero, const FPrimaryAssetId& InHeroId, float InHoverLift);
	void SetSelected(bool bInSelected);
	void SetPreviewMaterial(UMaterialInterface* InMaterial);
	const FPrimaryAssetId& GetHeroId() const { return HeroId; }
	const FText& GetDisplayName() const { return DisplayName; }
	bool IsReleased() const { return bReleased; }

	/** 마우스를 올리거나 키보드 포커스가 왔을 때 (UWHMenuItemButton.OnFocused) */
	UFUNCTION(BlueprintCallable, Category = "WH|UI")
	void Select();

	/** 클릭·Enter → 확인창 */
	UFUNCTION(BlueprintCallable, Category = "WH|UI")
	void Click();

	FWHOnHeroEntryEvent OnSelectRequested;
	FWHOnHeroEntryEvent OnClicked;

protected:
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	FText DisplayName;

	/** 끄면 카드 버튼이 꺼져 선택·클릭이 안 된다 */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	bool bReleased = true;

	/** 3D 미리보기·그늘·금색 테두리 (출시된 직업) */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	ESlateVisibility ReleasedVisibility = ESlateVisibility::HitTestInvisible;

	/** "출시 예정" 띠·흐린 이름 */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	ESlateVisibility ComingSoonVisibility = ESlateVisibility::Collapsed;

	/** 선택 표시 (UWHMenuItemButton.SetFocusWhenSelected) */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	bool bSelected = false;

	/** 호버·포커스 모양 (밝은 테두리·빛·밝은 이름) */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	ESlateVisibility HighlightVisibility = ESlateVisibility::Collapsed;

	/** 출시된 직업의 기본 이름 */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	ESlateVisibility NormalNameVisibility = ESlateVisibility::HitTestInvisible;

	/** 호버·포커스면 위로 뜬다 (WH UI 설정 Hero Card Hover Lift) */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	FVector2D CardTranslation = FVector2D::ZeroVector;

	/** 카드 그림 (미리보기 액터의 렌더 타깃을 읽는 UI 머티리얼) */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	TObjectPtr<UMaterialInterface> PreviewMaterial;

	/** 머티리얼이 아직 없으면 그림을 숨긴다 */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	ESlateVisibility PreviewVisibility = ESlateVisibility::Collapsed;

private:
	void RefreshState();

	FPrimaryAssetId HeroId;
	float HoverLift = 0.0f;
};

/**
 * 직업 선택 화면 (전역 이름 "CharacterSelect"). L_MainMenu에서 프론트엔드 단계가 CharacterSelect일 때 UI 매니저가 Open한다.
 * 카드 순서는 WH Hero 설정 Hero List. 열릴 때 영웅 데이터의 UI 번들을 비동기로 올리고, 미리보기 액터를 화면 밖에 스폰한다.
 * ESC(뒤로) = 메인 메뉴 단계로. 카드 확정 = SetSelectedHero → ConfirmCharacterSelect.
 */
UCLASS()
class PROJECTWH_API UWHCharacterSelectViewModel : public UWHScreenViewModelBase
{
	GENERATED_BODY()

public:
	virtual void Unbind() override;

	/** ESC: 화면은 프론트엔드 단계가 바뀌면서 닫힌다 (Hide) */
	virtual void Close() override;

	void Open();

	/** 단계가 바뀌어 화면을 내릴 때. 미리보기 액터도 지운다 */
	void Hide();

protected:
	/** 카드 (패널 Set Items) */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	TArray<TObjectPtr<UWHHeroEntryViewModel>> Entries;

private:
	void HandleHeroDataLoaded();
	void HandleSelectRequested(UWHHeroEntryViewModel* Entry);
	void HandleEntryClicked(UWHHeroEntryViewModel* Entry);
	void ConfirmHero(FPrimaryAssetId HeroId);
	void DestroyPreviews();

	TSharedPtr<FStreamableHandle> LoadHandle;

	UPROPERTY(Transient)
	TArray<TObjectPtr<AWHHeroPreviewActor>> PreviewActors;
};

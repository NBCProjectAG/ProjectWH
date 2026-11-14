#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WHHeroPreviewActor.generated.h"

class UMaterialInterface;
class USceneCaptureComponent2D;
class USkeletalMeshComponent;

/**
 * 직업 선택 카드의 3D 미리보기. 직업 선택 화면이 열릴 때 L_MainMenu의 화면 밖에 스폰되고 닫힐 때 사라진다 (클라 로컬, 복제 없음).
 * 자기 컴포넌트만 찍는 씬 캡처가 렌더 타깃을 채우고, 카드는 그 렌더 타깃을 쓰는 UI 머티리얼(CardMaterial)을 그린다.
 * 메시·애님·조명·렌더 타깃·카메라 구도는 영웅별 BP(BP_WHHeroPreview_*)에서 정한다.
 */
UCLASS(Abstract)
class PROJECTWH_API AWHHeroPreviewActor : public AActor
{
	GENERATED_BODY()

public:
	AWHHeroPreviewActor();

	UMaterialInterface* GetCardMaterial() const { return CardMaterial; }

protected:
	virtual void BeginPlay() override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Preview")
	TObjectPtr<USkeletalMeshComponent> PreviewMesh;

	/** 자기 액터만 찍는다 (Show Only). 알파에 불투명도가 들어가 카드 바탕이 비친다 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Preview")
	TObjectPtr<USceneCaptureComponent2D> Capture;

	/** 카드 Image에 넣을 UI 머티리얼 (Capture의 렌더 타깃을 읽는다) */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Preview")
	TObjectPtr<UMaterialInterface> CardMaterial;
};

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "WH/AbilitySystem/Component/WHAugmentTypes.h"
#include "WHHeroData.generated.h"

class AWHCharacter;
class AWHHeroPreviewActor;
class UTexture2D;
class UWHMotionData;

/**
 * 영웅 하나의 정의. 캐릭터 BP가 이 에셋을 가리키지 않고, 서버가 스폰할 때 폰에 넣어 준다 (AWHGameMode).
 * 무거운 에셋은 소프트 참조 + 번들: "Game" 번들은 게임에 들어갈 때 로딩화면에서 프리로드된다 (UWHLoadingSubsystem).
 */
UCLASS(BlueprintType, Const)
class PROJECTWH_API UWHHeroData : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	// DefaultGame.ini [/Script/Engine.AssetManagerSettings] PrimaryAssetTypesToScan과 이름이 일치해야 한다.
	static const FPrimaryAssetType PrimaryAssetType;
	static const FName GameBundle;
	/** 직업 선택 화면이 열릴 때 비동기로 올리는 번들 */
	static const FName UIBundle;

	virtual FPrimaryAssetId GetPrimaryAssetId() const override;

	/**
	 * URL 옵션(?Hero=, ?PartyHeroes=)의 에셋 이름을 ID로. 등록된 영웅이 아니면 기본 영웅 (WH Hero 설정).
	 * 클라가 보낸 값이라 서버는 항상 이걸로 거른다.
	 */
	static FPrimaryAssetId MakeValidHeroId(const FString& HeroName);

	/** 등록된 영웅이고 출시된 직업인지 (출시 안 된 직업은 게임에 들고 갈 수 없다) */
	static bool IsReleasedHero(const FPrimaryAssetId& HeroId);

	/** 화면에 보이는 영웅 이름 (대기실 카드 등). 에셋 안의 글이라 번들 없이 이 에셋만 로드하면 읽힌다 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Hero")
	FText DisplayName;

	/** 직업 아이콘 (U 캐릭터 정보 창의 직업 이름 옆) */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Hero")
	TSoftObjectPtr<UTexture2D> Icon;

	/** 이 영웅으로 스폰할 캐릭터 BP */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Hero", meta = (AssetBundles = "Game"))
	TSoftClassPtr<AWHCharacter> PawnClass;

	/** 영웅 능력치 표(DT_WHHeroStats, WH Combat 설정)의 줄 이름 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Hero")
	FName StatRowName;

	/** 회피·대쉬 동작과 연출 값 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Hero", meta = (AssetBundles = "Game"))
	TSoftObjectPtr<UWHMotionData> MotionData;

	/** 끄면 아직 출시 안 된 직업: 직업 선택 화면에 "출시 예정" 카드로만 보이고 고를 수 없다 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Hero")
	bool bReleased = true;

	/** 원소 스킬을 쓰는 직업. 원소 선택은 봉인돼 있어 스폰할 때 서버가 FixedElement로 바로 정한다 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Hero|Element")
	bool bUsesElement = false;

	/** 이 직업의 고정 원소 (마법사 = 별마법) */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Hero|Element", meta = (EditCondition = "bUsesElement"))
	EWHElementType FixedElement = EWHElementType::Cosmic;

	/** 직업 선택 카드에 3D로 보일 미리보기 액터 (화면 밖에 스폰해 렌더 타깃으로 찍는다). 출시 안 된 직업은 비움 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Hero", meta = (AssetBundles = "UI"))
	TSoftClassPtr<AWHHeroPreviewActor> PreviewActorClass;
};

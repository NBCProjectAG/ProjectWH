#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "WHHeroData.generated.h"

class AWHCharacter;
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

	virtual FPrimaryAssetId GetPrimaryAssetId() const override;

	/**
	 * URL 옵션(?Hero=, ?PartyHeroes=)의 에셋 이름을 ID로. 등록된 영웅이 아니면 기본 영웅 (WH Hero 설정).
	 * 클라가 보낸 값이라 서버는 항상 이걸로 거른다.
	 */
	static FPrimaryAssetId MakeValidHeroId(const FString& HeroName);

	/** 화면에 보이는 영웅 이름 (대기실 카드 등). 에셋 안의 글이라 번들 없이 이 에셋만 로드하면 읽힌다 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Hero")
	FText DisplayName;

	/** 이 영웅으로 스폰할 캐릭터 BP */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Hero", meta = (AssetBundles = "Game"))
	TSoftClassPtr<AWHCharacter> PawnClass;

	/** 영웅 능력치 표(DT_WHHeroStats, WH Combat 설정)의 줄 이름 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Hero")
	FName StatRowName;

	/** 회피·대쉬 동작과 연출 값 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Hero", meta = (AssetBundles = "Game"))
	TSoftObjectPtr<UWHMotionData> MotionData;
};

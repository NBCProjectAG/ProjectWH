#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "WHMusicTypes.generated.h"

class UReverbEffect;
class USoundBase;

/** 런 중 지역 곡 중 무엇을 틀지. 서버가 방 전투 상태로 정해 AWHGameState로 복제한다 */
UENUM(BlueprintType)
enum class EWHMusicStateType : uint8
{
	Explore,
	Combat,
	Boss,
	BossTransformed,
	BossTransformIntro,
	BossVesselPrelude,
	BossVesselChoir
};

/** 지역 하나의 곡 묶음 + 잔향 (DA_WHMusic_<지역>). 비어 있는 칸은 한 단계 위 곡을 쓴다 (보스 → 전투 → 평상시) */
UCLASS(BlueprintType)
class PROJECTWH_API UWHMusicSetData : public UDataAsset
{
	GENERATED_BODY()

public:
	/** 상태에 맞는 곡. 비어 있으면 한 단계 위 곡, 그것도 없으면 빈 값 */
	TSoftObjectPtr<USoundBase> GetTrack(EWHMusicStateType State) const
	{
		if (State == EWHMusicStateType::BossVesselChoir)
		{
			if (!VesselChoir.IsNull()) return VesselChoir;
			State = EWHMusicStateType::Boss;
		}
		if (State == EWHMusicStateType::BossVesselPrelude)
		{
			if (!VesselPrelude.IsNull()) return VesselPrelude;
			State = EWHMusicStateType::Boss;
		}
		if (State == EWHMusicStateType::BossTransformIntro)
		{
			if (!TransformIntro.IsNull()) return TransformIntro;
			State = EWHMusicStateType::BossTransformed;
		}
		if (State == EWHMusicStateType::BossTransformed && !TransformedBoss.IsNull())
		{
			return TransformedBoss;
		}
		if ((State == EWHMusicStateType::Boss || State == EWHMusicStateType::BossTransformed) && !Boss.IsNull())
		{
			return Boss;
		}
		if (State != EWHMusicStateType::Explore && !Combat.IsNull())
		{
			return Combat;
		}
		return Explore;
	}

	/** 전투가 아닐 때 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Music")
	TSoftObjectPtr<USoundBase> Explore;

	/** 방 전투 중 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Music")
	TSoftObjectPtr<USoundBase> Combat;

	/** 보스방 전투 중 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Music")
	TSoftObjectPtr<USoundBase> Boss;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Music")
	TSoftObjectPtr<USoundBase> TransformedBoss;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Music")
	TSoftObjectPtr<USoundBase> TransformIntro;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Music")
	TSoftObjectPtr<USoundBase> VesselPrelude;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Music")
	TSoftObjectPtr<USoundBase> VesselChoir;

	/** 이 지역에 있는 동안 월드 소리(발소리·스킬)에 거는 잔향. 비우면 잔향 없음. 곡(2D)에는 안 걸린다 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Reverb")
	TObjectPtr<UReverbEffect> Reverb;
};

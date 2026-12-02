#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "GameplayTagContainer.h"
#include "NativeGameplayTags.h"
#include "WHDamageTypes.generated.h"

namespace WHDamageTags
{
	/** 타격 표 계수·고정 피해를 피해 계산에 넘기는 SetByCaller */
	PROJECTWH_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(SetByCaller_Coefficient);
	PROJECTWH_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(SetByCaller_Flat);

	/** 피해 GE에 붙는 타격 성질 (타격 표에서 옮겨 붙임) */
	PROJECTWH_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Property_CanCrit);
	PROJECTWH_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Property_IgnoreDefense);

	/** 맞는 소리 종류의 부모. 자식(Damage.HitSound.*)은 태그 설정에서 더하고 소리는 WH Combat 설정에서 고른다 */
	PROJECTWH_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(HitSound);

	/** 몬스터 등급. 스폰 때 몬스터에게 붙고, 정예·보스 대상 피해 증가가 이걸로 고른다 */
	PROJECTWH_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Grade_Normal);
	PROJECTWH_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Grade_Elite);
	PROJECTWH_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Grade_Boss);
}

/**
 * 타격 표 한 줄 (DT_WHDamage). 한 번 맞히는 피해 하나 = 한 줄. RowName = DamageId (원소_칸_스킬_타격).
 * 스킬 칸 피해는 그 칸 티어에 맞는 "<DamageId>_T<티어>" 줄이 있으면 그 줄을 먼저 쓴다.
 * 설계: ProjectWH-Docs/gameplay/COMBAT_DAMAGE_BALANCE_DESIGN.md
 */
USTRUCT(BlueprintType)
struct PROJECTWH_API FWHDamageRowStruct : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Damage")
	FText DisplayName;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Damage", meta = (Categories = "Damage.Element"))
	FGameplayTag ElementTag;

	/** 공격력 계수. 3.0 = 공격력의 300% */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Damage", meta = (ClampMin = "0.0"))
	float Coefficient = 1.f;

	/** 공격력과 무관하게 더하는 피해 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Damage", meta = (ClampMin = "0.0"))
	float FlatDamage = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Damage")
	bool bCanCrit = true;

	/** 방어력·받는 피해 감소를 무시하는 고정 피해 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Damage")
	bool bIgnoreDefense = false;

	/** Hit / DoT / Area / Reflect. 유물 효과의 피해 종류 필터용 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Damage", meta = (Categories = "Damage.Type"))
	FGameplayTagContainer DamageTypeTags;

	/** 맞혔을 때 나는 소리 종류 (예: 스태프로 때림 = Damage.HitSound.Blunt). 비우면 WH Combat 설정의 기본 소리 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Damage", meta = (Categories = "Damage.HitSound"))
	FGameplayTag HitSoundTag;

	/** 기획 메모 (게임에 안 나옴) */
	UPROPERTY(EditAnywhere, Category = "WH|Damage")
	FString Notes;
};

/** 머리 위에 뜨는 전투 숫자 종류. 색은 WH UI 설정에서 정한다 */
UENUM(BlueprintType)
enum class EWHCombatTextType : uint8
{
	DamageDealt,	// 내가 입힌 피해
	CriticalDealt,	// 내가 입힌 치명타 피해
	DamageTaken,	// 내가 받은 피해
	Heal			// 내 체력 회복 (+n)
};

/** GMR payload: Message.Combat.TextShown (서버 Client RPC를 받은 로컬 클라이언트에서만 발행) */
USTRUCT(BlueprintType)
struct PROJECTWH_API FWHCombatTextMessageStruct
{
	GENERATED_BODY()

	/** 맞은 쪽 캡슐 꼭대기 */
	UPROPERTY(BlueprintReadOnly, Category = "WH|Damage")
	FVector Location = FVector::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category = "WH|Damage")
	int32 Amount = 0;

	UPROPERTY(BlueprintReadOnly, Category = "WH|Damage")
	EWHCombatTextType Type = EWHCombatTextType::DamageDealt;
};

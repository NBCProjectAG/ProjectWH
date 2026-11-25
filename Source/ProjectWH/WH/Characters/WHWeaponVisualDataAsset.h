#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "WHWeaponVisualDataAsset.generated.h"

class UStaticMesh;
class UNiagaraSystem;
class USoundAttenuation;
class USoundBase;

/** 속성별 무기 연출 */
USTRUCT(BlueprintType)
struct FWHWeaponElementVisualStruct
{
	GENERATED_BODY()

	/** 소환 때 대가리에서 터지는 이펙트 */
	UPROPERTY(EditAnywhere, Category = "WH|Weapon")
	TObjectPtr<UNiagaraSystem> SummonSystem;

	/** 거둘 때 대가리에서 흩어지는 이펙트 */
	UPROPERTY(EditAnywhere, Category = "WH|Weapon")
	TObjectPtr<UNiagaraSystem> DismissSystem;

	/** 거둘 때 무기가 비워지는 경계선을 따라 끝 → 대가리로 옮겨 가며 반짝이를 흩뿌리는 이펙트 (움직인 거리만큼 뿌리는 NS) */
	UPROPERTY(EditAnywhere, Category = "WH|Weapon")
	TObjectPtr<UNiagaraSystem> DissolveSparkleSystem;

	/** 무기가 차오르고 비워지는 경계선 빛 색 (HDR 가능) */
	UPROPERTY(EditAnywhere, Category = "WH|Weapon")
	FLinearColor GlowColor = FLinearColor::White;
};

/**
 * 무기 하나의 겉모습. 캐릭터는 지금 든 무기의 이 에셋을 읽어 메시·소환 연출·대가리 오라를 맞춘다.
 * 무기 메시에는 HeadSocket(대가리, 오라 궤도 중심 · Z축 = 궤도 축)과 TailSocket(끝)이 있어야 한다.
 */
UCLASS(BlueprintType)
class PROJECTWH_API UWHWeaponVisualDataAsset : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditDefaultsOnly, Category = "WH|Weapon")
	TObjectPtr<UStaticMesh> Mesh;

	/** 캐릭터 메시에서 무기가 붙는 본/소켓과 그 기준 위치 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Weapon")
	FName HandSocket = TEXT("weapon_r");

	UPROPERTY(EditDefaultsOnly, Category = "WH|Weapon")
	FTransform HandTransform;

	UPROPERTY(EditDefaultsOnly, Category = "WH|Weapon")
	FName HeadSocket = TEXT("Head");

	UPROPERTY(EditDefaultsOnly, Category = "WH|Weapon")
	FName TailSocket = TEXT("Tail");

	/** 대가리부터 차오르는(소환) / 끝부터 비워지는(해제) 시간(초). 오라도 이 동안 몸 ↔ 대가리로 옮겨 간다 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Weapon", meta = (ClampMin = "0.05"))
	float SummonDuration = 0.4f;

	/** 소환을 시작할 때 무기에서 나는 소리 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Weapon|Sound")
	TObjectPtr<USoundBase> SummonSound;

	/** 거두기를 시작할 때 무기에서 나는 소리 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Weapon|Sound")
	TObjectPtr<USoundBase> DismissSound;

	UPROPERTY(EditDefaultsOnly, Category = "WH|Weapon|Sound")
	TObjectPtr<USoundAttenuation> SoundAttenuation;

	/**
	 * 대가리에 감겼을 때 오라 User float 파라미터(User. 없이) 배율. 몸 오라 값에 곱하고, 날아가는 동안 1 → 이 값으로 바뀐다.
	 * 궤도 반지름, 리본 폭·길이(수명), 별 크기 등
	 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Weapon")
	TMap<FName, float> HeadAuraParameterScales;

	/** 속성(Fire, Ice, Cosmic ...)별 연출 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Weapon")
	TMap<FName, FWHWeaponElementVisualStruct> ElementVisuals;
};

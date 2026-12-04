#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WH/Item/Components/WHRelicComponent.h"
#include "WHRelicOrb.generated.h"

class USphereComponent;
class UStaticMeshComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UTexture2D;
class UWHRelicOrbInteractableComponent;
class UNiagaraSystem;
class UNiagaraComponent;
class USoundAttenuation;
class USoundBase;

/**
 * 필드에 떨어진 유물 한 개. 유리 오브 안에 유물 아이콘을 넣어 보여 주므로 유물마다 메시가 필요 없다.
 * 루팅 몫은 주인(PlayerController)에게만 복제되고, 주인이 F로 주우면 그때부터 모두에게 복제돼
 * 다른 플레이어 화면에서도 캐릭터 오브로 빨려 들어가는 연출이 보인다. 직접 버린 유물은 처음부터 모두가 보고 주울 수 있다.
 */
UCLASS()
class PROJECTWH_API AWHRelicOrb : public AActor
{
	GENERATED_BODY()

public:
	AWHRelicOrb();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void Tick(float DeltaSeconds) override;

	/**
	 * 서버: 유물 오브를 Origin에서 Looter 쪽(Origin이 Looter 자신이면 Looter 앞)으로 튀어나오게 스폰한다.
	 * Index는 여러 개일 때 좌우로 번갈아 벌리는 순번.
	 * bPersonal이면 Looter만 보고 주울 수 있다 (루팅 몫). 아니면 누구나 (직접 버린 유물 — 팀원에게 넘겨줄 수 있게).
	 * DroppedState가 있으면 주울 때 그 상태(남은 발동 횟수 등)로 되돌린다.
	 */
	static AWHRelicOrb* SpawnForLooter(TSubclassOf<AWHRelicOrb> OrbClass, APawn* Looter, const FVector& Origin,
		FName InRelicId, const TSoftObjectPtr<UTexture2D>& InIcon, int32 Index,
		bool bPersonal = true, const FWHRelicEntry* DroppedState = nullptr);

	/** 주울 수 있는 플레이어이고 아직 안 주웠는지 (클라 안내 표시 + 서버 검증) */
	bool CanAbsorb(const APawn* Pawn) const;

	/** 서버: 유물을 넣고 흡수 연출을 시작한다 */
	void TryAbsorb(APawn* Pawn);

protected:
	virtual void BeginPlay() override;

	UPROPERTY(VisibleAnywhere, Category = "WH|RelicOrb")
	TObjectPtr<USphereComponent> Collision;

	UPROPERTY(VisibleAnywhere, Category = "WH|RelicOrb")
	TObjectPtr<UStaticMeshComponent> Mesh;

	UPROPERTY(VisibleAnywhere, Category = "WH|RelicOrb")
	TObjectPtr<UWHRelicOrbInteractableComponent> Interactable;

	/** 오브 머티리얼 (IconTexture·Flash 파라미터가 있어야 한다) */
	UPROPERTY(EditDefaultsOnly, Category = "WH|RelicOrb")
	TSoftObjectPtr<UMaterialInterface> OrbMaterial;

	/** 아이콘을 넣는 머티리얼 텍스처 파라미터 이름 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|RelicOrb")
	FName IconParameterName = TEXT("IconTexture");

	/** 상자에서 바닥 자리까지 튀어나오는 시간 (초) / 포물선 높이 (cm) */
	UPROPERTY(EditDefaultsOnly, Category = "WH|RelicOrb", meta = (ClampMin = "0.01"))
	float PopDuration = 0.6f;

	UPROPERTY(EditDefaultsOnly, Category = "WH|RelicOrb")
	float PopHeight = 90.f;

	/** 흡수: 떠오르며 달아오르는 시간 + 캐릭터 오브로 날아가는 시간 (초) */
	UPROPERTY(EditDefaultsOnly, Category = "WH|RelicOrb", meta = (ClampMin = "0.01"))
	float AbsorbWindup = 0.2f;

	UPROPERTY(EditDefaultsOnly, Category = "WH|RelicOrb", meta = (ClampMin = "0.01"))
	float AbsorbDuration = 0.5f;

	/** 날아가는 동안 오브에 붙는 꼬리 / 캐릭터 오브에 닿을 때 터지는 이펙트 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|RelicOrb")
	TObjectPtr<UNiagaraSystem> AbsorbTrailFX;

	UPROPERTY(EditDefaultsOnly, Category = "WH|RelicOrb")
	TObjectPtr<UNiagaraSystem> AbsorbBurstFX;

	/** 흡수가 시작될 때 오브에 붙어 재생 (떠오름 + 날아감 길이에 맞춘 소리) / 캐릭터 오브에 닿을 때 재생 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|RelicOrb|Sound")
	TObjectPtr<USoundBase> AbsorbFlySound;

	UPROPERTY(EditDefaultsOnly, Category = "WH|RelicOrb|Sound")
	TObjectPtr<USoundBase> AbsorbHitSound;

	UPROPERTY(EditDefaultsOnly, Category = "WH|RelicOrb|Sound")
	TObjectPtr<USoundAttenuation> AbsorbSoundAttenuation;

	/** 흡수 때 오브를 하얗게 달아오르게 하는 머티리얼 스칼라 파라미터 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|RelicOrb")
	FName FlashParameterName = TEXT("Flash");

	/** 떠 있을 때 위아래 폭 (cm) / 주기 (초) */
	UPROPERTY(EditDefaultsOnly, Category = "WH|RelicOrb")
	float BobHeight = 6.f;

	UPROPERTY(EditDefaultsOnly, Category = "WH|RelicOrb", meta = (ClampMin = "0.1"))
	float BobPeriod = 2.2f;

private:
	UFUNCTION()
	void OnRep_Icon();

	UFUNCTION()
	void OnRep_AbsorbTarget();

	UPROPERTY(Replicated)
	FName RelicId;

	/** 누구나 주울 수 있는지 (직접 버린 유물). 아니면 주인(Owner PlayerController)만 */
	UPROPERTY(Replicated)
	bool bShared = false;

	/** 서버: 버린 유물의 원래 상태. 있으면 주울 때 이 상태로 되돌린다 */
	UPROPERTY(Transient)
	FWHRelicEntry DroppedRelic;

	bool bHasDroppedRelic = false;

	UPROPERTY(ReplicatedUsing = OnRep_Icon)
	TSoftObjectPtr<UTexture2D> Icon;

	/** 튀어나오기 시작한 곳 (상자 위치) */
	UPROPERTY(Replicated)
	FVector_NetQuantize LaunchOrigin;

	/** 주운 캐릭터. 정해지면 흡수 연출을 한다 */
	UPROPERTY(ReplicatedUsing = OnRep_AbsorbTarget)
	TObjectPtr<APawn> AbsorbTarget;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> IconMaterial;

	UPROPERTY(Transient)
	TObjectPtr<UNiagaraComponent> TrailComponent;

	/** 흡수 한 프레임: 떠오르기 → 날아가기 → 도착 */
	void TickAbsorb(float DeltaSeconds);
	void SetFlash(float Value);

	/** 연출 시작 후 지난 시간 */
	float PopTime = 0.f;
	float AbsorbTime = -1.f;
	FVector AbsorbStart = FVector::ZeroVector;
	FVector BaseScale = FVector::OneVector;
	bool bAbsorbFinished = false;
};

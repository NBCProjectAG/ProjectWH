#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "GameFramework/Actor.h"
#include "WHTreasureChest.generated.h"

class USoundAttenuation;
class USoundBase;
class UStaticMeshComponent;
class UStaticMesh;
class USceneComponent;
class UWHLootComponent;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class UPointLightComponent;
class UWHChestGlowComponent;

/**
 * AWHTreasureChest — PCG 던전에 스폰하는 보물상자.
 * 시체 루팅과 같은 UWHLootComponent를 쓴다: 처음부터 루팅 가능, 사람마다 따로(개인 몫), F로 열기, 자동 루팅 없음.
 * 메시와 드롭 테이블(Loot Component)은 BP 자식에서 채운다.
 */
UCLASS()
class PROJECTWH_API AWHTreasureChest : public AActor
{
	GENERATED_BODY()

public:
	AWHTreasureChest();
	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	/** Keep an escort reward visible but unlootable until the wagon arrives. Server only. */
	void SetEscortRewardLocked(bool bLocked);
	/** Override this escort chest's BP fallback loot with a validated data-table row. */
	bool ConfigureEscortLootProfile(const FDataTableRowHandle& Profile);
	/** Called by the loot component on the first successful F interaction; replicated for lid VFX. */
	void NotifyLootInteracted();
	bool IsOpened() const { return bOpened; }
	UStaticMesh* GetBaseMeshAsset() const;
	UStaticMesh* GetLidMeshAsset() const;
	void ConfigureHingedVisuals(UStaticMesh* BaseMeshAsset, UStaticMesh* LidMeshAsset);

protected:
	/** 상자가 처음 열릴 때 근처 모두에게 나는 소리 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Chest|Sound")
	TObjectPtr<USoundBase> OpenSound;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Chest|Sound")
	TObjectPtr<USoundAttenuation> OpenSoundAttenuation;

	UPROPERTY(EditDefaultsOnly, Category = "WH|Chest|Effects")
	TObjectPtr<UMaterialInterface> OpenGlowMaterial;

	/** 열기 전 평소 발광(테두리 빛 + 약한 조명). 열리면 꺼진다. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Chest|Effects")
	TObjectPtr<UWHChestGlowComponent> GlowComponent;

	virtual void BeginPlay() override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Chest")
	TObjectPtr<UStaticMeshComponent> Mesh;

	/** Optional separate lid. Chests without a lid mesh keep their existing visuals. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Chest")
	TObjectPtr<USceneComponent> LidHinge;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Chest")
	TObjectPtr<UStaticMeshComponent> LidMesh;

	UPROPERTY(EditDefaultsOnly, Category = "WH|Chest|Animation")
	float LidOpenAngle = -75.f;

	UPROPERTY(EditDefaultsOnly, Category = "WH|Chest|Animation", meta = (ClampMin = "1.0"))
	float LidOpenSpeed = 130.f;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Chest")
	TObjectPtr<UWHLootComponent> LootComponent;

	/** Implement in the chest BP to animate a separate lid mesh. Runs on server and clients. */
	UFUNCTION(BlueprintImplementableEvent, Category = "WH|Chest")
	void OnChestOpened();

private:
	void PlayOpenGlow();
	void UpdateOpenGlow(float DeltaSeconds);
	void ApplyIdleGlow();
	UFUNCTION() void OnRep_EscortRewardLocked();
	UFUNCTION() void OnRep_Opened();
	UFUNCTION() void OnRep_HingedVisuals();
	UPROPERTY(ReplicatedUsing=OnRep_EscortRewardLocked) bool bEscortRewardLocked = false;
	UPROPERTY(ReplicatedUsing=OnRep_Opened) bool bOpened = false;
	UPROPERTY(ReplicatedUsing=OnRep_HingedVisuals) TObjectPtr<UStaticMesh> ReplicatedBaseMesh;
	UPROPERTY(ReplicatedUsing=OnRep_HingedVisuals) TObjectPtr<UStaticMesh> ReplicatedLidMesh;
	float CurrentLidAngle = 0.f;
	UPROPERTY() TObjectPtr<UStaticMesh> OpenGlowPlane;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> OpenGlowInstance;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> OpenGlowCards;
	UPROPERTY(Transient) TObjectPtr<UPointLightComponent> OpenGlowLight;
	float OpenGlowAge = 0.f;
};

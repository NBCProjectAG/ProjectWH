#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "WHCaveCorridorLayout.h"
#if WITH_EDITOR
#include "Containers/Ticker.h"
#endif
#include "WHCaveCorridorComponent.generated.h"

class UStaticMesh;

// BP_Cave_Cross 복제본에 붙이는 내부 전용 생성기. 방의 외벽/바닥/천장/문은 건드리지 않는다.
UCLASS(ClassGroup = (WH), meta = (BlueprintSpawnableComponent))
class PROJECTWH_API UWHCaveCorridorComponent : public USceneComponent
{
    GENERATED_BODY()
public:
    UWHCaveCorridorComponent();
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
    UFUNCTION(CallInEditor, BlueprintCallable, Category = "WH|Cave Corridor|Preview")
    void RebuildPreview();
    UFUNCTION(CallInEditor, Category = "WH|Cave Corridor|Preview")
    void NewPreview();
    UFUNCTION(BlueprintPure, Category = "WH|Cave Corridor")
    TArray<FVector> GetMainRouteWorldPoints() const;
    UFUNCTION(BlueprintPure, Category = "WH|Cave Corridor")
    int32 GetLayoutSeed() const { return State.Seed; }
    UFUNCTION(BlueprintPure, Category = "WH|Cave Corridor")
    int32 GetGeneratedRockCount() const { return State.Rocks.Num(); }
    const FWHCaveCorridorStateStruct& GetLayoutState() const { return State; }

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Cave Corridor|Layout", meta = (ClampMin = "-1"))
    int32 Seed = -1;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Cave Corridor|Preview")
    int32 PreviewSeed = 1337;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Cave Corridor|Layout")
    EWHCaveCorridorStyleType LayoutStyle = EWHCaveCorridorStyleType::Random;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Cave Corridor|Layout", meta = (ClampMin = "300"))
    float PassageWidth = 500.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Cave Corridor|Layout", meta = (ClampMin = "0"))
    float BendAmount = 1500.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Cave Corridor|Layout", meta = (ClampMin = "300"))
    float DoorClearance = 500.f;
    // 1에 가까울수록 배치 목표 개수가 줄어 열린 바닥이 많아진다. 통로 폭은 별도로 확보한다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Cave Corridor|Layout", meta = (ClampMin = "0", ClampMax = "1"))
    float Openness = 0.5f;
    // 신규 내부 메시 수의 상한. 부모 방의 기존 외벽 메시는 포함하지 않는다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Cave Corridor|Rocks", meta = (ClampMin = "4", ClampMax = "32"))
    int32 MaxRockCount = 20;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Cave Corridor|Rocks", meta = (ClampMin = "500", ClampMax = "2400"))
    float MinimumRockDiameter = 500.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Cave Corridor|Rocks", meta = (ClampMin = "500", ClampMax = "2400"))
    float MaximumRockDiameter = 1500.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Cave Corridor|Heights")
    float FloorZ = -100.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Cave Corridor|Heights")
    float CeilingZ = 2250.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Cave Corridor|Appearance") TArray<TObjectPtr<UStaticMesh>> RockMeshes;
    // 긴 암벽 덩어리에 사용할 큰 입체 바위. 모든 축의 배율은 동일하다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Cave Corridor|Appearance")
    TArray<TObjectPtr<UStaticMesh>> WallMeshes;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="WH|Cave Corridor|Appearance", meta=(TitleProperty="Mesh", DisplayName="Mesh Visual Overrides"))
    TArray<FWHCaveCorridorMeshScaleStruct> MeshScaleOverrides;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="WH|Cave Corridor|Rocks")
    bool bAllowAutomaticRockShrink = true;
    
    // 부모 BP는 수정하지 않는다. 이 컴포넌트가 붙은 자식 인스턴스에서만 숨기고 충돌을 끈다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Cave Corridor|Inherited Decor")
    TArray<FName> HideInheritedComponents;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Cave Corridor|Lighting", meta = (ClampMin = "0"))
    float FillLightIntensity = 1800.f;

protected:
    virtual void OnRegister() override;
    virtual void OnUnregister() override;
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
#if WITH_EDITOR
    virtual void PostEditChangeProperty(FPropertyChangedEvent& Event) override;

    virtual void PostEditUndo() override;
#endif
private:
    UPROPERTY(Transient, ReplicatedUsing = OnRep_State) FWHCaveCorridorStateStruct State;
    UFUNCTION() void OnRep_State();
    struct FInheritedState
    {
        bool bVisible = true;
        bool bHiddenInGame = false;
        ECollisionEnabled::Type Collision = ECollisionEnabled::NoCollision;
    };
    TMap<TWeakObjectPtr<UPrimitiveComponent>, FInheritedState> InheritedStates;
    bool bBuilding = false;
    void GenerateState(int32 LayoutSeed);
    void Build();
    void UpdateInheritedDecor();
    void RestoreInheritedDecor();
#if WITH_EDITOR
    FTSTicker::FDelegateHandle PreviewRefreshHandle;
    void QueuePreviewRefresh();
#endif
};

#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "WHMazeGrid.h"
#if WITH_EDITOR
#include "Containers/Ticker.h"
#endif
#include "WHRockMazeComponent.generated.h"

class UStaticMesh;
class UStaticMeshComponent;

UENUM(BlueprintType)
enum class EWHMazeRockSizingType : uint8
{
    FitWall UMETA(DisplayName="Fit Wall"),
    KeepProportions UMETA(DisplayName="Keep Proportions (Fit Inside)"),
    OriginalMeshSize UMETA(DisplayName="Original Mesh Size")
};

USTRUCT(BlueprintType)
struct PROJECTWH_API FWHMazeRockVisualSettingsStruct
{
    GENERATED_BODY()

    // Fit Wall은 기존 방식. Keep Proportions는 비율을 유지해 벽 치수 안에 넣는다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Visual")
    EWHMazeRockSizingType Sizing = EWHMazeRockSizingType::FitWall;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Visual", meta=(ToolTip="외형에만 적용. 메시 로컬 X/Y/Z 배율이며 각 값은 0보다 커야 합니다."))
    FVector ScaleMultiplier = FVector::OneVector;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Visual", meta=(ToolTip="벽 방향을 기준으로 외형만 추가 회전합니다. 크기 맞춤 이후에 적용합니다."))
    FRotator RotationOffset = FRotator::ZeroRotator;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Visual", meta=(ToolTip="cm 단위. 벽 방향 기준 X=길이, Y=두께, Z=높이. 충돌은 이동하지 않습니다."))
    FVector Offset = FVector::ZeroVector;
};

USTRUCT(BlueprintType)
struct PROJECTWH_API FWHMazeRockMeshOverrideStruct
{
    GENERATED_BODY()

    // Wall/Joint Rock Meshes에서 이 메시가 선택될 때 추가로 적용한다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Visual") TObjectPtr<UStaticMesh> Mesh = nullptr;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Visual") FVector ScaleMultiplier = FVector::OneVector;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Visual") FRotator RotationOffset = FRotator::ZeroRotator;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Visual", meta=(ToolTip="벽 방향 기준 추가 위치(cm). 충돌에는 영향을 주지 않습니다."))
    FVector Offset = FVector::ZeroVector;
};

USTRUCT()
struct PROJECTWH_API FWHCaveMazeRockStruct
{
    GENERATED_BODY()
    UPROPERTY() TObjectPtr<UStaticMesh> Mesh;
    UPROPERTY() FTransform Transform;
};

USTRUCT()
struct PROJECTWH_API FWHCaveMazeStateStruct
{
    GENERATED_BODY()
    UPROPERTY() bool bReady = false;
    UPROPERTY() int32 Seed = 0;
    UPROPERTY() float Depth = 4500.f;
    UPROPERTY() float Width = 4500.f;
    UPROPERTY() float FloorZ = -100.f;
    UPROPERTY() bool bOverrideCeiling = false;
    UPROPERTY() float CeilingHeight = 1400.f;
    UPROPERTY() float LightIntensity = 800.f;
    UPROPERTY() float LightRadius = 1100.f;
    UPROPERTY() float LightHeight = 350.f;
    UPROPERTY() FWHMazeGridStruct Grid;
    UPROPERTY() TArray<FVector> CellCenters;
    UPROPERTY() TArray<FWHCaveMazeRockStruct> Rocks;
    // 배율에는 상자의 실제 전체 치수(cm)를 저장한다. 충돌은 바위 외형 안쪽에 둔다.
    UPROPERTY() TArray<FTransform> Solids;
};

// Cross 복제본의 외곽을 유지하고 미로 내부의 바위와 조명만 생성한다.
UCLASS(ClassGroup=(WH), meta=(BlueprintSpawnableComponent))
class PROJECTWH_API UWHRockMazeComponent : public USceneComponent
{
    GENERATED_BODY()
public:
    UWHRockMazeComponent();
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
    UFUNCTION(CallInEditor, BlueprintCallable, Category="WH|Cave Maze|Preview") void RebuildPreview();
    UFUNCTION(CallInEditor, Category="WH|Cave Maze|Preview") void NewPreview();
    UFUNCTION(BlueprintPure, Category="WH|Cave Maze") int32 GetGeneratedRockCount() const { return State.Rocks.Num(); }
    UFUNCTION(BlueprintPure, Category="WH|Cave Maze") TArray<FVector> GetMainRouteWorldPoints() const;
    const FWHCaveMazeStateStruct& GetLayoutState() const { return State; }

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="WH|Cave Maze|Layout", meta=(ClampMin="-1")) int32 Seed = -1;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="WH|Cave Maze|Preview") int32 PreviewSeed = 1337;
    // 방 중앙의 출입구와 맞추기 위해 홀수만 사용한다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="WH|Cave Maze|Layout", meta=(ClampMin="3", ClampMax="7")) int32 GridColumns = 5;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="WH|Cave Maze|Layout", meta=(ClampMin="3", ClampMax="7")) int32 GridRows = 5;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="WH|Cave Maze|Layout", meta=(ClampMin="0", ClampMax="49")) int32 MinimumSolutionCells = 13;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="WH|Cave Maze|Layout", meta=(ClampMin="0", ClampMax="1")) float LoopChance = 0.04f;
    // 연결점에 변화를 주되 통로 여유를 침범하는 설정은 오류로 알린다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="WH|Cave Maze|Geometry", meta=(ClampMin="0", ClampMax="200")) float NodeJitter = 30.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="WH|Cave Maze|Geometry", meta=(ClampMin="100")) float WallThickness = 350.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="WH|Cave Maze|Geometry", meta=(ClampMin="300")) float MinimumPassageWidth = 400.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="WH|Cave Maze|Geometry", meta=(ClampMin="500")) float WallHeight = 1800.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="WH|Cave Maze|Geometry") float FloorZ = -100.f;
    // 아래쪽 굴곡이 떠 보이지 않도록 바위만 바닥에 묻는다. 지상 벽 높이는 유지한다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="WH|Cave Maze|Geometry", meta=(ClampMin="0", ClampMax="500")) float RockGroundEmbed = 180.f;
    // 벽 구간 전체를 입체 바위 메시로 만든다. 원본 메시/머티리얼은 변경하지 않는다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="WH|Cave Maze|Appearance") TArray<TObjectPtr<UStaticMesh>> WallRockMeshes;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="WH|Cave Maze|Appearance") TArray<TObjectPtr<UStaticMesh>> JointRockMeshes;

    // 생성된 컴포넌트의 Transform을 직접 바꾸지 않고 이 설정으로 외형을 조절한다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="WH|Cave Maze|Appearance", meta=(ToolTip="직선 벽 바위의 크기·회전·위치. 충돌과 미로 연결은 Geometry 설정을 사용합니다."))
    FWHMazeRockVisualSettingsStruct WallVisualSettings;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="WH|Cave Maze|Appearance", meta=(ToolTip="벽 끝과 모서리를 연결하는 바위의 외형 설정입니다."))
    FWHMazeRockVisualSettingsStruct JointVisualSettings;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="WH|Cave Maze|Appearance", meta=(TitleProperty="Mesh", ToolTip="메시별 추가 보정. 같은 메시가 Wall/Joint에서 사용되면 양쪽에 적용됩니다. 메시 하나당 항목 하나만 지정하세요."))
    TArray<FWHMazeRockMeshOverrideStruct> MeshVisualOverrides;

    // 켜면 실제 천장 컴포넌트들을 함께 이동한다. 기본값은 Cross 천장을 그대로 유지한다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="WH|Cave Maze|Ceiling") bool bOverrideCeilingHeight = false;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="WH|Cave Maze|Ceiling", meta=(ClampMin="700", EditCondition="bOverrideCeilingHeight")) float CeilingHeight = 1400.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="WH|Cave Maze|Ceiling") TArray<FName> CeilingComponentNames;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="WH|Cave Maze|Preview") bool bShowCeilingInEditor = false;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="WH|Cave Maze|Lighting", meta=(ClampMin="0")) float CellLightIntensity = 800.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="WH|Cave Maze|Lighting", meta=(ClampMin="300", ClampMax="1800")) float CellLightRadius = 1100.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="WH|Cave Maze|Lighting", meta=(ClampMin="100")) float CellLightHeight = 350.f;

protected:
    virtual void OnRegister() override;
    virtual void OnUnregister() override;
    virtual void BeginPlay() override;
#if WITH_EDITOR
    virtual void PostEditChangeProperty(FPropertyChangedEvent& Event) override;
    virtual void PostEditUndo() override;
#endif
private:
    UPROPERTY(Transient, ReplicatedUsing=OnRep_State) FWHCaveMazeStateStruct State;
    UFUNCTION() void OnRep_State();
    bool bBuilding = false;
    struct FCeilingOriginal
    {
        FTransform Transform;
        bool bVisible = true;
        bool bHidden = false;
    };
    TMap<TWeakObjectPtr<UStaticMeshComponent>, FCeilingOriginal> OriginalCeilings;
    void GenerateState(int32 LayoutSeed);
    void Build();
    void UpdateCeiling();
    void RestoreCeiling();
#if WITH_EDITOR
    FTSTicker::FDelegateHandle PreviewRefreshHandle;
    void QueuePreviewRefresh();
#endif
};

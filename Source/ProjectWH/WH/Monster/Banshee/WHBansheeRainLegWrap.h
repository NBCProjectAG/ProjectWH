#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WHBansheeRainLegWrap.generated.h"
class ACharacter;
class AWHBansheeCursedRain;
class USplineMeshComponent;
class UStaticMeshComponent;
class UMaterialInstanceDynamic;
class USkeletalMeshComponent;
class UStaticMesh;
class UMaterialInterface;
class UInstancedStaticMeshComponent;

// 저주 비 안의 플레이어 다리를 감싸는 클라이언트 전용 연출이다.
// 충돌·이동 속도·입력·상태 태그는 건드리지 않는다. 실제 디버프와는 별개다.
UCLASS(NotBlueprintable,Transient)
class PROJECTWH_API AWHBansheeRainLegWrap : public AActor
{
    GENERATED_BODY()
public:
    AWHBansheeRainLegWrap();
    bool Initialize(AWHBansheeCursedRain* Rain,ACharacter* Character);
    bool IsReleasing() const { return bReleasing; }
    virtual void Tick(float DeltaSeconds) override;
private:
    // 원본 장판이 없어지거나 범위를 벗어나면 잠깐 풀린 후 제거한다.
    TWeakObjectPtr<AWHBansheeCursedRain> Source;
    TWeakObjectPtr<ACharacter> Target;
    TWeakObjectPtr<USkeletalMeshComponent> TargetMesh;
    FName FootBones[2], KneeBones[2];
    FName WristBones[2], ElbowBones[2], WaistBone, ChestBone;
    // 0은 기존 다리, 1은 허리, 2·3은 왼팔·오른팔이다. 다리 개수와 따로 추가한다.
    TArray<int32> BodyRegions;
    TArray<int32> LegOrdinals;
    int32 LegCount=0;
    int32 BodyAttempts=0;
    int32 BodyLimit=4;
    UPROPERTY() TArray<TObjectPtr<USplineMeshComponent>> Arms;
    UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Hands;
    UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> Material;
    // 시작점은 생성 당시의 바닥 좌표다. 플레이어가 움직여도 갱신하지 않는다.
    TArray<FVector> GroundAnchors;
    TArray<float> ArmAges;
    UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> ArmMaterials;
    UPROPERTY() TObjectPtr<UStaticMesh> TubeMesh;
    UPROPERTY() TObjectPtr<UStaticMesh> HandMesh;
    UPROPERTY() TObjectPtr<UMaterialInterface> WrapMaterial;
    int32 ArmLimit=10;
    float AddInterval=.8f;
    float InsideTime=0.f;
    float ReleaseBlend=1.f;
    bool bReleasing=false;
    float VisualAge=0.f;
    // 팔 본체가 사라진 뒤에는 재만 잠깐 남긴다. 충돌이나 물리 힘은 사용하지 않는다.
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Ash;
    UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> AshMaterial;
    TSet<int32> CrumbledSegments;
    TArray<FVector> AshOrigins, AshVelocities;
    TArray<FQuat> AshRotations;
    TArray<float> AshBirthTimes, AshSizes;
    float AshTailTime=0.f;
    void EmitAsh();
    void UpdateAsh(float DeltaSeconds);
    void AddArm(int32 Region=0);
    void UpdateArm(int32 Index);
};

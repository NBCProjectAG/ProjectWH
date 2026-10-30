#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Components/ActorComponent.h"
#include "Animation/AnimInstance.h"
#include "WHShamanPoisonRain.generated.h"

struct FStreamableHandle;
class UNiagaraComponent;
class UNiagaraSystem;
class UDecalComponent;
class UMaterialInterface;
class UBrainComponent;
class AWHMonsterCharacterBase;

UENUM()
enum class EWHShamanRainPhaseType : uint8 { Warning, Falling, Cloud };

USTRUCT(BlueprintType)
struct FWHShamanRainSettingsStruct
{
    GENERATED_BODY()
    // 착탄/버프 판정 반경. 단위는 cm.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Shaman", meta=(ClampMin="50")) float Radius = 400.f;
    // 경고 지점에서 구슬이 생성되는 높이.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Shaman", meta=(ClampMin="100")) float DropHeight = 900.f;
    // 발사 노티파이 이후 착탄까지 걸리는 시간.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Shaman", meta=(ClampMin="0.1")) float FallDuration = .8f;
    // 착탄 후 아군에게 버프를 주는 독구름의 유지 시간.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Shaman", meta=(ClampMin="0.1")) float CloudDuration = 6.f;
    // 버프 판정 종료 후 시각 효과만 서서히 사라지는 시간.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Shaman", meta=(ClampMin="0")) float CloudFadeDuration = 2.5f;
    // 마지막으로 구름에 닿은 시점부터 버프가 유지되는 시간.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Shaman", meta=(ClampMin="0.1")) float BuffDuration = 5.f;
};

// 착탄 위치를 고정한 뒤 경고 → 낙하 → 독구름 순서로 진행하는 서버 소유 액터.
UCLASS()
class PROJECTWH_API AWHShamanPoisonRain : public AActor
{
    GENERATED_BODY()
public:
    AWHShamanPoisonRain();
    UPROPERTY(Replicated, EditAnywhere, Category="Shaman") FWHShamanRainSettingsStruct Settings;
    UPROPERTY(EditDefaultsOnly, Category="Shaman|VFX") TSoftObjectPtr<UNiagaraSystem> OrbEffect;
    UPROPERTY(EditDefaultsOnly, Category="Shaman|VFX") TSoftObjectPtr<UNiagaraSystem> ImpactEffect;
    UPROPERTY(EditDefaultsOnly, Category="Shaman|VFX") TSoftObjectPtr<UNiagaraSystem> ShockwaveEffect;
    UPROPERTY(EditDefaultsOnly, Category="Shaman|VFX") TSoftObjectPtr<UNiagaraSystem> CloudEffect;
    UPROPERTY(EditDefaultsOnly, Category="Shaman|VFX") TSoftObjectPtr<UMaterialInterface> CircleMaterial;
    // 서버에서 한 번만 낙하 시작. 이후 중복 노티파이는 무시한다.
    // BP에서 바꾼 이펙트까지 미리 읽을 수 있도록 실제 사용 경로를 모은다.
    void GatherVisualAssets(TArray<FSoftObjectPath>& Paths) const;
    void PrepareVisualAssets() const;
    bool AreVisualAssetsReady() const;
    void ReleaseOrb();
    bool HasReleased() const { return Phase != EWHShamanRainPhaseType::Warning; }
    virtual void Tick(float DeltaSeconds) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
private:
    friend class FWHShamanRainGameplayTest;
    void InitializeVisuals();
    // 늦게 접속한 클라이언트도 동기 로딩 없이 현재 단계부터 표시한다.
    TSharedPtr<FStreamableHandle> VisualLoadHandle;
    bool bVisualsReady = false;
    UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> Scene;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UNiagaraComponent> Orb;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UNiagaraComponent> Cloud;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UDecalComponent> Warning;
    UPROPERTY(ReplicatedUsing=OnRep_Phase) EWHShamanRainPhaseType Phase = EWHShamanRainPhaseType::Warning;
    UPROPERTY(Replicated) double PhaseStartedAt = 0.;
    UFUNCTION() void OnRep_Phase();
    UFUNCTION() void OnCloudFinished(UNiagaraComponent* Component);
    void ApplyImpact();
    void RefreshAllies();
    void UpdateCloudOpacity();
    float GetCloudOpacity() const;
    TArray<AActor*> FindTargets() const;
    double NextAllyScan = 0.;
    double CreatedAt = 0.;
};

UENUM()
enum class EWHShamanCastPhaseType : uint8 { Idle, Start, Hold, Release };

// 기존 원거리 BT/전투 코드를 바꾸지 않고 공격 사이에 2번 스킬을 시전한다.
UCLASS(Blueprintable, ClassGroup=(Monster), meta=(BlueprintSpawnableComponent))
class PROJECTWH_API UWHShamanPoisonRainComponent : public UActorComponent
{
    GENERATED_BODY()
public:
    UWHShamanPoisonRainComponent();
    // 블랙보드의 TargetActor를 사용하여 기존 공격 사이에 자동 시전.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Shaman|Skill2") bool bAutoCast = true;
    // 하늘을 바라보는 자세를 유지하는 시간. 애니메이션 가속과 별도로 계산한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Shaman|Skill2", meta=(ClampMin="0.1")) float HoldDuration = 2.f;
    // 시전 시작 시점 기준 재사용 대기 시간.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Shaman|Skill2", meta=(ClampMin="1")) float Cooldown = 12.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Shaman|Skill2", meta=(ClampMin="0")) float InitialDelay = 4.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Shaman|Skill2", meta=(ClampMin="0")) float MinCastRange = 180.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Shaman|Skill2", meta=(ClampMin="1")) float MaxCastRange = 1500.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Shaman|Skill2") FWHShamanRainSettingsStruct RainSettings;
    UPROPERTY(EditAnywhere, Category="Shaman|Skill2") TSoftObjectPtr<UAnimMontage> CastMontage;
    UPROPERTY(EditAnywhere, Category="Shaman|Skill2") TSubclassOf<AWHShamanPoisonRain> RainClass;
    // 대상/거리/상태를 검사하고 착탄 위치를 고정한다. 서버에서만 실행.
    UFUNCTION(BlueprintCallable, Category="Monster|Shaman") bool StartPoisonRain(AActor* Target);
    // 낙하 전에는 경고도 제거하고, 이미 낙하한 구슬/구름은 그대로 유지한다.
    UFUNCTION(BlueprintCallable, Category="Monster|Shaman") void CancelPoisonRain();
    // 시전 때문에 멈췄던 AI의 재개 책임을 경직 GA로 넘긴다
    UBrainComponent* CancelForStagger();
    UFUNCTION(BlueprintPure, Category="Monster|Shaman") bool IsCasting() const { return Phase != EWHShamanCastPhaseType::Idle; }
    virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
private:
    friend class FWHMonsterCombatInterruptionTest;
    void OnAssetsLoaded();
    // 샤먼이 살아 있는 동안 핸들을 유지해 다음 시전 때 다시 읽지 않는다.
    TSharedPtr<FStreamableHandle> PreloadHandle;
    bool bAssetsReady = false;
    bool bVisualPreparationFinished = false;
    UPROPERTY(Transient) TObjectPtr<UMaterialInterface> LoadedCircleMaterial;
    UPROPERTY(ReplicatedUsing=OnRep_Phase) EWHShamanCastPhaseType Phase = EWHShamanCastPhaseType::Idle;
    UPROPERTY(Transient) TObjectPtr<UAnimMontage> LoadedMontage;
    UPROPERTY(Transient) TObjectPtr<UDecalComponent> CasterCircle;
    UPROPERTY(Transient) TObjectPtr<AWHShamanPoisonRain> ActiveRain;
    // 이 스킬이 일시 정지한 AI만 재개하기 위한 참조.
    TWeakObjectPtr<UBrainComponent> PausedBrain;
    UFUNCTION() void OnRep_Phase();
    UFUNCTION() void OnMontageNotify(FName NotifyName, const FBranchingPointNotifyPayload& Payload);
    void OnMontageEnded(UAnimMontage* Montage, bool bInterrupted);
    void FinishCast();
    void SetPhase(EWHShamanCastPhaseType NewPhase);
    UAnimInstance* GetAnim() const;
    bool IsBlocked() const;
    double NextCastAt = 0.;
    double HoldEndsAt = 0.;
    double TimeoutAt = 0.;
    float HoldPosition = 1.f;
    bool bFinishing = false;
};

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "WHSpitterAcidCast.h"
#include "WHSpitterAnimationComponent.generated.h"

class UAnimInstance;
class UAnimMontage;
class USkeletalMeshComponent;

// The face has baked facial bones and its own skeleton; the dress follows the body.
UCLASS(ClassGroup=(Monster), meta=(BlueprintSpawnableComponent))
class PROJECTWH_API UWHSpitterAnimationComponent : public UActorComponent
{
    GENERATED_BODY()
public:
    UWHSpitterAnimationComponent();
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Monster|Spitter|Animation", meta=(DisplayName="구토 몸체 몽타주", ToolTip="액체를 뱉을 때 재생하는 몸체 공격 모션입니다."))
    TObjectPtr<UAnimMontage> SpitMontage;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Monster|Spitter|Animation", meta=(DisplayName="구토 얼굴 몽타주", ToolTip="몸체 공격 모션과 맞춰 재생하는 얼굴 모션입니다."))
    TObjectPtr<UAnimMontage> FaceSpitMontage;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Monster|Spitter|Animation", meta=(DisplayName="얼굴 컴포넌트 태그", ToolTip="연결할 얼굴 메시를 찾는 컴포넌트 태그입니다. 메시의 태그와 일치해야 합니다."))
    FName FaceComponentTag = TEXT("SpitterFace");
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Monster|Spitter|Animation", meta=(DisplayName="의상 컴포넌트 태그", ToolTip="몸체 자세를 따라갈 의상 메시를 찾는 컴포넌트 태그입니다."))
    FName ClothingComponentTag = TEXT("SpitterClothing");

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Monster|Spitter|Acid", meta=(DisplayName="산성 액체 발사 사용", ToolTip="구토 모션 중 곡사 액체를 생성할지 설정합니다.")) bool bEnableAcid = true;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Monster|Spitter|Acid", meta=(DisplayName="산성 액체 설정", ToolTip="사거리, 포물선, 직접 피해와 산성독 수치를 설정합니다.")) FWHSpitterAcidSettings Acid;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Monster|Spitter|Acid", meta=(DisplayName="액체 발사 시작 시점", ToolTip="몸체 공격 몽타주 재생 시간 기준으로 액체 발사를 시작하는 시점입니다.", ClampMin="0", Units="s")) float AcidStartTime = 1.2f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Monster|Spitter|Acid", meta=(DisplayName="액체 발사 종료 시점", ToolTip="몸체 공격 몽타주 재생 시간 기준으로 새 액체 생성을 끝내는 시점입니다. 이미 날아간 액체는 계속 진행합니다.", ClampMin="0", Units="s")) float AcidEndTime = 2.7f;

    // Animation-only entry point. Projectile and damage are connected separately.
    UFUNCTION(BlueprintCallable, Category="Monster|Spitter|Animation")
    bool PlaySpitAnimation();

    UFUNCTION(BlueprintCallable, Category="Monster|Spitter|Editor")
    static bool RemapImportedAssets(const TArray<UObject*>& Assets,
        const TArray<UObject*>& From, const TArray<UObject*>& To);

    UFUNCTION(BlueprintCallable, Category="Monster|Spitter|Editor")
    static bool ConfigureFacePoseGraph(UObject* FaceBlueprint);

protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    virtual void TickComponent(float DeltaTime, ELevelTick TickType,
        FActorComponentTickFunction* TickFunction) override;
private:
    UFUNCTION(NetMulticast, Reliable)
    void Multicast_PlaySpit();
    UFUNCTION()
    void OnBodyMontageStarted(UAnimMontage* Montage);
    UFUNCTION()
    void OnBodyMontageBlendingOut(UAnimMontage* Montage, bool bInterrupted);
    void BindMeshes();
    void UpdateAcid();
    float NextAcidEmission = 0.f;
    bool bAcidCancelled = true;
    TWeakObjectPtr<AWHSpitterAcidCast> ActiveAcidCast;
    TWeakObjectPtr<USkeletalMeshComponent> Body;
    TWeakObjectPtr<USkeletalMeshComponent> Face;
    TWeakObjectPtr<UAnimInstance> BoundAnim;
};

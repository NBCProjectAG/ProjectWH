#include "WHBansheeScream.h"
#include "WH/Monster/Boss/WHChampionPushComponent.h"
#include "WH/Combat/WHCombatStatics.h"
#include "WHBansheeCursedRain.h"
#include "Components/CapsuleComponent.h"
#include "EngineUtils.h"
#include "WH/Monster/WHMonsterCharacterBase.h"
#include "AbilitySystemGlobals.h"
#include "AbilitySystemComponent.h"
#include "Abilities/Tasks/AbilityTask_PlayMontageAndWait.h"
#include "AIController.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Animation/AnimMontage.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "Components/SkeletalMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/GameStateBase.h"
#include "Net/UnrealNetwork.h"
#include "UObject/ConstructorHelpers.h"

bool UWHBansheeScreamComponent::CanScream(const AWHMonsterCharacterBase* M, const AActor* T) const
{
    if (!M || M->IsDead() || !IsValid(T) || !Montage || M->GetWorld()->GetTimeSeconds() < NextScreamTime) return false;
    const auto* ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(T);
    if (!ASC || ASC->HasMatchingGameplayTag(FGameplayTag::RequestGameplayTag(TEXT("State.Debuff.Dead")))) return false;
    if (FVector::Dist2D(M->GetActorLocation(), T->GetActorLocation()) > FMath::Min(TriggerDistance, Radius)
        || FMath::Abs(M->GetActorLocation().Z - T->GetActorLocation().Z) > 250.f) return false;
    FCollisionQueryParams Q(SCENE_QUERY_STAT(BansheeScream), false, M); Q.AddIgnoredActor(T);
    return !M->GetWorld()->LineTraceTestByChannel(M->GetActorLocation(), T->GetActorLocation(), ECC_Visibility, Q);
}

AWHBansheeScreamPulse::AWHBansheeScreamPulse()
{
    bReplicates = true; bAlwaysRelevant = true; PrimaryActorTick.bCanEverTick = true;
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("ScreamRoot")));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Bell(TEXT("/Game/WH/Monster/VFX/Banshee/SM_BansheeScreamBell.SM_BansheeScreamBell"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Color(TEXT("/Game/WH/Monster/VFX/Banshee/M_BansheeScreamBell.M_BansheeScreamBell"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Air(TEXT("/Game/WH/Monster/VFX/Banshee/M_BansheeScreamRefraction.M_BansheeScreamRefraction"));
    for (int32 Index = 0; Index < 2; ++Index)
    {
        auto* Shell = CreateDefaultSubobject<UStaticMeshComponent>(*FString::Printf(TEXT("SoundBell%d"), Index));
        Shell->SetupAttachment(GetRootComponent()); Shell->SetAbsolute(true, true, true);
        Shell->SetStaticMesh(Bell.Object); Shell->SetMaterial(0, Index == 0 ? Color.Object : Air.Object);
        Shell->SetCollisionEnabled(ECollisionEnabled::NoCollision); Shell->SetGenerateOverlapEvents(false);
        Shell->SetCanEverAffectNavigation(false); Shell->SetCastShadow(false); Shell->SetVisibility(false);
        SoundRings.Add(Shell);
    }
}
void AWHBansheeScreamPulse::Initialize(const UWHBansheeScreamComponent* S)
{
    Reach = FMath::Max(1.f,S->Radius); HalfAngle = FMath::Clamp(S->HalfAngle,5.f,70.f);
    Frequency = FMath::Clamp(S->VibrationFrequency,1.f,30.f); TravelTime = FMath::Max(.1f,S->WaveTravelTime);
    PushDistance = FMath::Max(0.f,S->PushDistance); PushDuration = FMath::Max(.05f,S->PushDuration);
    WaveDirection = GetOwner()->GetActorForwardVector().GetSafeNormal2D();
    const auto* GS = GetWorld()->GetGameState();
    ScreamStartedAt = GS ? GS->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
    SetLifeSpan(2.7f);
}
void AWHBansheeScreamPulse::BeginPlay()
{
    Super::BeginPlay();
    for (const auto& Shell : SoundRings) SoundRingMaterials.Add(GetNetMode() != NM_DedicatedServer ? Shell->CreateDynamicMaterialInstance(0) : nullptr);
}
void AWHBansheeScreamPulse::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    auto* M = Cast<AWHMonsterCharacterBase>(GetOwner());
    if (!M || M->IsDead()) { if (HasAuthority()) Destroy(); return; }
    if (ScreamStartedAt <= 0.) return;
    const auto* GS = GetWorld()->GetGameState();
    const double Now = GS ? GS->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
    const float Age = FMath::Max(0.f,float(Now-ScreamStartedAt));
    const float Front = Reach * FMath::Clamp(Age/TravelTime,0.f,1.f);
    const FVector Mouth = M->GetMesh()->GetSocketLocation(TEXT("jaw_x"));
    // 입에서 앞으로 넓어지는 형태. 발동한 방향을 유지해서 뒤로 피한 상대까지 따라가지 않는다.
    const float Width = Reach * FMath::Tan(FMath::DegreesToRadians(HalfAngle));
    const float Fade = FMath::SmoothStep(0.f,.08f,Age)*(1.f-FMath::SmoothStep(1.9f,2.6f,Age));
    for (int32 Index=0; Index<SoundRings.Num(); ++Index)
    {
        auto* Shell = SoundRings[Index].Get(); Shell->SetVisibility(Fade>0.f);
        Shell->SetWorldLocation(Mouth); Shell->SetWorldRotation(WaveDirection.Rotation());
        Shell->SetWorldScale3D(FVector(Reach/100.f,Width/100.f,Width/100.f));
        if (auto* MID=SoundRingMaterials[Index].Get())
        {
            MID->SetScalarParameterValue(TEXT("WaveAge"),Age);
            MID->SetScalarParameterValue(TEXT("WaveFade"),Fade);
            MID->SetScalarParameterValue(TEXT("WaveFrequency"),Frequency);
            MID->SetScalarParameterValue(TEXT("WaveFront"),Front/Reach);
        }
    }
    // 비명이 유지되는 동안 새로 들어온 대상도 검사한다. 같은 대상은 Processed로 한 번만 민다.
    if (!HasAuthority() || Age > 1.9f) return;
    for (TActorIterator<ACharacter> It(GetWorld());It;++It)
    {
        auto* V=*It; if (!V->IsPlayerControlled() || Processed.Contains(V)) continue;
        const FVector Offset=V->GetActorLocation()-Mouth;
        const float Along=FVector::DotProduct(Offset,WaveDirection);
        const float BodyRadius=V->GetCapsuleComponent()->GetScaledCapsuleRadius();
        if (Along < 0.f || Along-BodyRadius>Front) continue;
        const FVector Side=Offset-WaveDirection*Along;
        const float BellWidth=Width*(.025f+.975f*FMath::Pow(FMath::Clamp(Along/Reach,0.f,1.f),1.35f));
        // 가까이서는 입이 머리 위에 있어도 몸을 밀 수 있도록 수평 범위와 높이를 나눠 본다.
        // 가로 폭은 음파를 따라가고, 높이는 몸 중심 기준으로 제한해서 다른 층까지 밀지 않는다.
        if (Side.SizeSquared2D() > FMath::Square(BellWidth+BodyRadius)
            || FMath::Abs(V->GetActorLocation().Z-M->GetActorLocation().Z)>250.f) continue;
        Processed.Add(V); // 회피한 파동도 처리 완료. 뒤따르는 잔상으로 재타격하지 않는다.
        auto* ASC=UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(V);
        if (!ASC || FWHCombatStatics::IsInvulnerable(ASC) || ASC->HasMatchingGameplayTag(FGameplayTag::RequestGameplayTag(TEXT("State.Debuff.Dead")))) continue;
        FCollisionQueryParams Q(SCENE_QUERY_STAT(BansheeSound),false,M);Q.AddIgnoredActor(V);Q.AddIgnoredActor(this);
        if (GetWorld()->LineTraceTestByChannel(Mouth,V->GetActorLocation(),ECC_Visibility,Q)) continue;
        const float Distance=FVector::Dist2D(V->GetActorLocation(),M->GetActorLocation());
        const float Goal=FMath::Min(Reach,Distance+PushDistance);
        auto* Existing=V->FindComponentByClass<UWHChampionPushComponent>();
        if (Goal>Distance && (!Existing || !Existing->IsPushing()))
            UWHChampionPushComponent::PushToChargeRange(V,M,Goal,(Goal-Distance)/PushDuration);
    }

}
void AWHBansheeScreamPulse::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(AWHBansheeScreamPulse,ScreamStartedAt); DOREPLIFETIME(AWHBansheeScreamPulse,WaveDirection);
    DOREPLIFETIME(AWHBansheeScreamPulse,Reach); DOREPLIFETIME(AWHBansheeScreamPulse,HalfAngle);
    DOREPLIFETIME(AWHBansheeScreamPulse,Frequency); DOREPLIFETIME(AWHBansheeScreamPulse,TravelTime);
}

bool UWHBansheeCombatAbility::CanStartMeleeAttack(const AWHMonsterCharacterBase* M, const AActor* T) const
{
    const auto* S = M ? M->FindComponentByClass<UWHBansheeScreamComponent>() : nullptr;
    const auto* Rain = M ? M->FindComponentByClass<UWHBansheeCursedRainComponent>() : nullptr;
    return (S && S->CanScream(M, T)) || (Rain && Rain->CanCast(M,T)) || Super::CanStartMeleeAttack(M, T);
}
void UWHBansheeCombatAbility::ActivateAbility(const FGameplayAbilitySpecHandle H, const FGameplayAbilityActorInfo* I,
    const FGameplayAbilityActivationInfo A, const FGameplayEventData* E)
{
    auto* M = Cast<AWHMonsterCharacterBase>(GetAvatarActorFromActorInfo());
    auto* S = M ? M->FindComponentByClass<UWHBansheeScreamComponent>() : nullptr;
    auto* AI = M ? Cast<AAIController>(M->GetController()) : nullptr;
    auto* T = AI && AI->GetBlackboardComponent() ? Cast<AActor>(AI->GetBlackboardComponent()->GetValueAsObject(TEXT("TargetActor"))) : nullptr;
    if (!S || !S->CanScream(M, T))
    {
        auto* Rain = M ? M->FindComponentByClass<UWHBansheeCursedRainComponent>() : nullptr;
        if (!Rain || !Rain->CanCast(M,T)) { Super::ActivateAbility(H, I, A, E); return; }
        UGameplayAbility::ActivateAbility(H,I,A,E);
        RainTarget=T; SpawnedRain.Reset();
        if (!M->HasAuthority() || !CommitAbility(H,I,A)) { RainCancelled(); return; }
        AI->StopMovement(); M->GetCharacterMovement()->StopMovementImmediately(); AI->SetFocus(T);
        Rain->NextCastTime=GetWorld()->GetTimeSeconds()+FMath::Max(.1f,Rain->Cooldown);
        const float Rate=FMath::Max(.1f,Rain->CastPlayRate);
        auto* Task=UAbilityTask_PlayMontageAndWait::CreatePlayMontageAndWaitProxy(this,NAME_None,Rain->CastMontage,Rate);
        Task->OnCompleted.AddDynamic(this,&ThisClass::RainFinished);
        Task->OnInterrupted.AddDynamic(this,&ThisClass::RainCancelled);
        Task->OnCancelled.AddDynamic(this,&ThisClass::RainCancelled);
        Task->ReadyForActivation();
        const float At=FMath::Clamp(Rain->ReleaseTime,.01f,FMath::Max(.01f,Rain->CastMontage->GetPlayLength()-.05f))/Rate;
        if (IsActive()) GetWorld()->GetTimerManager().SetTimer(RainTimer,this,&ThisClass::ReleaseRain,At,false);
        return;
    }
    UGameplayAbility::ActivateAbility(H, I, A, E);
    if (!M->HasAuthority() || !CommitAbility(H, I, A)) { ScreamCancelled(); return; }
    AI->StopMovement(); M->GetCharacterMovement()->StopMovementImmediately(); AI->SetFocus(T);
    S->NextScreamTime = GetWorld()->GetTimeSeconds() + FMath::Max(.1f, S->Cooldown);
    const float Rate = FMath::Max(.1f, S->PlayRate);
    auto* Task = UAbilityTask_PlayMontageAndWait::CreatePlayMontageAndWaitProxy(this, NAME_None, S->Montage, Rate);
    Task->OnCompleted.AddDynamic(this, &ThisClass::ScreamFinished);
    Task->OnInterrupted.AddDynamic(this, &ThisClass::ScreamCancelled);
    Task->OnCancelled.AddDynamic(this, &ThisClass::ScreamCancelled);
    Task->ReadyForActivation();
    // 설정 실수로 파동이 모션 종료 후에 나오지 않도록 마지막 프레임 안으로 제한한다.
    const float At = FMath::Clamp(S->ReleaseTime, .01f, FMath::Max(.01f, S->Montage->GetPlayLength() - .05f)) / Rate;
    if (IsActive()) GetWorld()->GetTimerManager().SetTimer(ScreamTimer, this, &ThisClass::ReleaseScream, At, false);
    // 밀기 판정이 끝난 뒤 남은 복귀 모션만 압축한다. 비명 준비·발동 시점은 그대로다.
    const float RecoveryAt = FMath::Max(At + 1.9f, (S->Montage->GetPlayLength() - FMath::Max(0.f, S->RecoveryTailDuration)) / Rate);
    if (IsActive() && RecoveryAt < S->Montage->GetPlayLength() / Rate)
        GetWorld()->GetTimerManager().SetTimer(ScreamRecoveryTimer, this, &ThisClass::BeginScreamRecovery, RecoveryAt, false);
}
void UWHBansheeCombatAbility::BeginScreamRecovery()
{
    auto* M = Cast<AWHMonsterCharacterBase>(GetAvatarActorFromActorInfo());
    auto* S = M ? M->FindComponentByClass<UWHBansheeScreamComponent>() : nullptr;
    auto* ASC = GetAbilitySystemComponentFromActorInfo();
    if (!IsActive() || !M || M->IsDead() || !S || !ASC || ASC->GetCurrentMontage() != S->Montage) return;
    // ASC로 변경해야 소유 클라이언트와 다른 클라이언트에도 같은 재생속도가 전달된다.
    ASC->CurrentMontageSetPlayRate(FMath::Max(.1f,S->PlayRate) * FMath::Clamp(S->RecoveryPlayRateMultiplier,1.f,4.f));
}
void UWHBansheeCombatAbility::ReleaseScream()
{
    auto* M = Cast<AWHMonsterCharacterBase>(GetAvatarActorFromActorInfo());
    auto* S = M ? M->FindComponentByClass<UWHBansheeScreamComponent>() : nullptr;
    if (!IsActive() || !S || M->IsDead() || !M->HasAuthority()) return;
    const FTransform X(FRotator::ZeroRotator, M->GetActorLocation());
    auto* Pulse = GetWorld()->SpawnActorDeferred<AWHBansheeScreamPulse>(AWHBansheeScreamPulse::StaticClass(), X, M, M, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
    if (!Pulse) return;
    Pulse->Initialize(S);
    UGameplayStatics::FinishSpawningActor(Pulse, X); ActivePulse = Pulse;
}
void UWHBansheeCombatAbility::ScreamFinished() { EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false); }
void UWHBansheeCombatAbility::ReleaseRain()
{
    auto* M=Cast<AWHMonsterCharacterBase>(GetAvatarActorFromActorInfo());
    auto* S=M?M->FindComponentByClass<UWHBansheeCursedRainComponent>():nullptr;
    auto* T=RainTarget.Get();
    auto* ASC=UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(T);
    if (!IsActive() || !S || !IsValid(T) || M->IsDead() || !M->HasAuthority() || !ASC
        || ASC->HasMatchingGameplayTag(FGameplayTag::RequestGameplayTag(TEXT("State.Debuff.Dead")))) return;
    // 발동 순간의 발밑을 정하고 이후 고정한다. 캐릭터 위를 바닥으로 잘못 잡지 않도록 제외한다.
    FCollisionQueryParams Q(SCENE_QUERY_STAT(BansheeRainFloor),false,M);
    for (TActorIterator<ACharacter> It(GetWorld());It;++It) Q.AddIgnoredActor(*It);
    FHitResult Hit; const FVector L=T->GetActorLocation();
    if (!GetWorld()->LineTraceSingleByChannel(Hit,L,L-FVector(0,0,2500),ECC_Visibility,Q) || Hit.ImpactNormal.Z<.5f) return;
    const FTransform X(FRotator::ZeroRotator,Hit.ImpactPoint);
    auto* Rain=GetWorld()->SpawnActorDeferred<AWHBansheeCursedRain>(S->RainClass,X,M,M,ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
    if (!Rain) return;
    Rain->Initialize(S); UGameplayStatics::FinishSpawningActor(Rain,X);
    SpawnedRain=Rain; S->ActiveRain=Rain;
}
void UWHBansheeCombatAbility::RainFinished() { EndAbility(CurrentSpecHandle,CurrentActorInfo,CurrentActivationInfo,true,false); }
void UWHBansheeCombatAbility::RainCancelled() { EndAbility(CurrentSpecHandle,CurrentActorInfo,CurrentActivationInfo,true,true); }
void UWHBansheeCombatAbility::ScreamCancelled() { EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true); }
void UWHBansheeCombatAbility::EndAbility(const FGameplayAbilitySpecHandle H, const FGameplayAbilityActorInfo* I,
    const FGameplayAbilityActivationInfo A, bool R, bool Cancel)
{
    if (GetWorld()) GetWorld()->GetTimerManager().ClearTimer(RainTimer);
    if (Cancel && SpawnedRain.IsValid()) SpawnedRain->Destroy();
    SpawnedRain.Reset(); RainTarget.Reset();
    if (GetWorld()) GetWorld()->GetTimerManager().ClearTimer(ScreamTimer);
    if (GetWorld()) GetWorld()->GetTimerManager().ClearTimer(ScreamRecoveryTimer);
    if (Cancel && ActivePulse.IsValid()) ActivePulse->Destroy();
    ActivePulse.Reset();
    // 기존 구체의 타이머·중단 정리도 유지한다. 비명 중에는 해당 참조가 비어 있다.
    Super::EndAbility(H, I, A, R, Cancel);
}





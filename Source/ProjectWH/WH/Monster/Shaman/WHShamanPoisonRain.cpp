#include "WHShamanPoisonRain.h"
#include "WHGoblinCloudBuffComponent.h"
#include "WH/Monster/Poison/WHMonsterPoisonComponent.h"
#include "WH/Monster/WHMonsterCharacterBase.h"
#include "WH/AbilitySystem/Attribute/WHCharacterAttributeSet.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemBlueprintLibrary.h"
#include "AIController.h"
#include "BrainComponent.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "Animation/AnimMontage.h"
#include "Components/CapsuleComponent.h"
#include "Components/DecalComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/GameStateBase.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"

namespace
{
    double ServerTime(const UWorld* World)
    {
        const auto* GS = World->GetGameState();
        return GS ? GS->GetServerWorldTimeSeconds() : World->GetTimeSeconds();
    }
    bool HasState(AActor* Actor, const TCHAR* Name)
    {
        const auto* ASC = UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(Actor);
        const auto Tag = FGameplayTag::RequestGameplayTag(FName(Name), false);
        return ASC && Tag.IsValid() && ASC->HasMatchingGameplayTag(Tag);
    }
    FVector Feet(const AActor* Actor)
    {
        FVector Position = Actor->GetActorLocation();
        if (const auto* Character = Cast<ACharacter>(Actor))
            Position.Z -= Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
        return Position;
    }
    const TCHAR* CirclePath = TEXT("/Game/WH/Monster/VFX/Shaman/M_ShamanPoisonCircle.M_ShamanPoisonCircle");
}

AWHShamanPoisonRain::AWHShamanPoisonRain()
{
    bReplicates = true;
    bAlwaysRelevant = true;
    PrimaryActorTick.bCanEverTick = true;
    Scene = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
    SetRootComponent(Scene);
    Orb = CreateDefaultSubobject<UNiagaraComponent>(TEXT("PoisonOrb"));
    Orb->SetupAttachment(Scene);
    Orb->SetAutoActivate(false);
    Orb->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Cloud = CreateDefaultSubobject<UNiagaraComponent>(TEXT("PoisonCloud"));
    Cloud->SetupAttachment(Scene);
    Cloud->SetAutoActivate(false);
    Cloud->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Warning = CreateDefaultSubobject<UDecalComponent>(TEXT("LandingCircle"));
    Warning->SetupAttachment(Scene);
    Warning->SetRelativeRotation(FRotator(-90.f, 0.f, 0.f));
    // 원본 팩이 없는 PC에서도 표시되도록 샤먼 폴더에 정리한 이펙트를 기본값으로 사용한다.
    OrbEffect = TSoftObjectPtr<UNiagaraSystem>(FSoftObjectPath(TEXT("/Game/WH/Monster/VFX/Shaman/NS_ShamanRainOrb.NS_ShamanRainOrb")));
    ImpactEffect = TSoftObjectPtr<UNiagaraSystem>(FSoftObjectPath(TEXT("/Game/WH/Monster/VFX/Shaman/NS_ShamanRainImpactBurst.NS_ShamanRainImpactBurst")));
    CloudEffect = TSoftObjectPtr<UNiagaraSystem>(FSoftObjectPath(TEXT("/Game/WH/Monster/VFX/Shaman/NS_ShamanRainCloud.NS_ShamanRainCloud")));
    CircleMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(CirclePath));
    ShockwaveEffect = TSoftObjectPtr<UNiagaraSystem>(FSoftObjectPath(TEXT("/Game/WH/Monster/VFX/Shaman/NS_ShamanRainShockwave.NS_ShamanRainShockwave")));
}

void AWHShamanPoisonRain::GatherVisualAssets(TArray<FSoftObjectPath>& Paths) const
{
    for (const FSoftObjectPath& Path : { OrbEffect.ToSoftObjectPath(), ImpactEffect.ToSoftObjectPath(),
        ShockwaveEffect.ToSoftObjectPath(), CloudEffect.ToSoftObjectPath(), CircleMaterial.ToSoftObjectPath() })
        if (Path.IsValid()) Paths.AddUnique(Path);
}

void AWHShamanPoisonRain::PrepareVisualAssets() const
{
    // 에디터는 파일을 읽은 뒤에도 첫 재생 때 Niagara를 컴파일할 수 있다.
    // 시전 전에 비동기 컴파일/렌더 상태 준비를 요청하고 완료를 강제로 기다리지는 않는다.
    for (UNiagaraSystem* System : { OrbEffect.Get(), ImpactEffect.Get(), ShockwaveEffect.Get(), CloudEffect.Get() })
    {
        if (!System) continue;
        System->EnsureFullyLoaded();
#if WITH_EDITORONLY_DATA
        if (System->NeedsRequestCompile() && !System->HasOutstandingCompilationRequests())
            System->RequestCompile(false);
#endif
        System->PrecachePSOs();
    }
}

bool AWHShamanPoisonRain::AreVisualAssetsReady() const
{
    bool bReady = CircleMaterial.IsNull() || CircleMaterial.IsValid();
    for (const TSoftObjectPtr<UNiagaraSystem>& Effect : { OrbEffect, ImpactEffect, ShockwaveEffect, CloudEffect })
    {
        if (Effect.IsNull()) continue;
        UNiagaraSystem* System = Effect.Get();
        if (!System) { bReady = false; continue; }
#if WITH_EDITORONLY_DATA
        // 활성 컴포넌트가 아직 없어도 완료된 컴파일 결과를 반영해야 준비 상태가 풀린다.
        // QueryCompileComplete(false)를 사용하므로 컴파일 종료까지 기다리며 멈추지 않는다.
        // 첫 이펙트가 미완료여도 나머지 이펙트의 완료 처리까지 모두 진행한다.
        if (!System->PollForCompilationComplete()) bReady = false;
        if (System->NeedsRequestCompile() || System->HasOutstandingCompilationRequests(true)) bReady = false;
#endif
        // 개별 렌더러가 실행 불가여도 게임플레이를 막지 않는다. 컴파일 완료만 확인한다.
    }
    return bReady;
}

void AWHShamanPoisonRain::BeginPlay()
{
    Super::BeginPlay();
    CreatedAt = GetWorld()->GetTimeSeconds();
    if (GetNetMode() == NM_DedicatedServer) return;
    Warning->SetVisibility(false);
    TArray<FSoftObjectPath> Paths;
    GatherVisualAssets(Paths);
    // 일반 시전에서는 샤먼이 미리 읽어 둔다. 단독 생성/늦은 접속만 비동기로 보충한다.
    const bool bAlreadyLoaded = Paths.ContainsByPredicate([](const FSoftObjectPath& Path) { return !Path.ResolveObject(); }) == false;
    if (bAlreadyLoaded) InitializeVisuals();
    // 시전자 사망 후에도 남아 있는 독구름/착탄 에셋의 참조는 이 액터가 유지한다.
    VisualLoadHandle = UAssetManager::GetStreamableManager().RequestAsyncLoad(Paths,
        FStreamableDelegate::CreateUObject(this, &ThisClass::InitializeVisuals));
}

void AWHShamanPoisonRain::InitializeVisuals()
{
    if (IsActorBeingDestroyed() || bVisualsReady) return;
    Warning->SetDecalMaterial(CircleMaterial.Get());
    Warning->DecalSize = FVector(150.f, Settings.Radius, Settings.Radius);
    Orb->SetAsset(OrbEffect.Get());
    Orb->SetRelativeScale3D(FVector(5.f));
    // 로딩 도중 이미 낙하했다면 구슬을 다시 꼭대기로 올리지 않는다.
    if (Phase == EWHShamanRainPhaseType::Warning)
        Orb->SetRelativeLocation(FVector(0.f, 0.f, Settings.DropHeight));
    Cloud->SetAsset(CloudEffect.Get());
    Cloud->OnSystemFinished.AddUniqueDynamic(this, &ThisClass::OnCloudFinished);
    Cloud->SetRelativeScale3D(FVector(Settings.Radius / 100.f, Settings.Radius / 100.f, 1.5f));
    bVisualsReady = true;
    OnRep_Phase();
}

void AWHShamanPoisonRain::EndPlay(const EEndPlayReason::Type Reason)
{
    if (VisualLoadHandle) { VisualLoadHandle->CancelHandle(); VisualLoadHandle.Reset(); }
    Super::EndPlay(Reason);
}

void AWHShamanPoisonRain::ReleaseOrb()
{
    if (!HasAuthority() || Phase != EWHShamanRainPhaseType::Warning) return;
    PhaseStartedAt = ServerTime(GetWorld());
    Phase = EWHShamanRainPhaseType::Falling;
    OnRep_Phase();
    ForceNetUpdate();
}

void AWHShamanPoisonRain::OnCloudFinished(UNiagaraComponent* Component)
{
    // 단발형 이펙트도 시각적 잔상 구간까지 유지하되, 재시작 시 현재 투명도를 적용한다.
    if (Phase == EWHShamanRainPhaseType::Cloud && !IsActorBeingDestroyed()
        && ServerTime(GetWorld()) - PhaseStartedAt < Settings.CloudDuration + FMath::Max(0.f, Settings.CloudFadeDuration))
    {
        Component->Activate(true);
        UpdateCloudOpacity();
    }
}

float AWHShamanPoisonRain::GetCloudOpacity() const
{
    const double FadeElapsed = ServerTime(GetWorld()) - PhaseStartedAt - Settings.CloudDuration;
    if (FadeElapsed < 0.) return 1.f;
    if (Settings.CloudFadeDuration <= 0.f) return 0.f;
    const float Alpha = FMath::Clamp(float(FadeElapsed / Settings.CloudFadeDuration), 0.f, 1.f);
    // 시작과 끝의 변화율을 낮춰 구름이 갑자기 끊기는 느낌을 줄인다.
    return 1.f - Alpha * Alpha * (3.f - 2.f * Alpha);
}

void AWHShamanPoisonRain::UpdateCloudOpacity()
{
    if (GetNetMode() == NM_DedicatedServer) return;
    // 렌더러별 MID만 변경하므로 서로 다른 착탄 지점의 구름에 영향을 주지 않는다.
    TArray<UMaterialInterface*> Materials;
    Cloud->GetUsedMaterials(Materials);
    for (auto* Material : Materials)
        if (auto* Dynamic = Cast<UMaterialInstanceDynamic>(Material))
            Dynamic->SetScalarParameterValue(TEXT("ShamanCloudOpacity"), GetCloudOpacity());
}

void AWHShamanPoisonRain::OnRep_Phase()
{
    if (GetNetMode() == NM_DedicatedServer || !bVisualsReady) return;
    Warning->SetVisibility(Phase != EWHShamanRainPhaseType::Cloud);
    if (Phase == EWHShamanRainPhaseType::Cloud)
    {
        Orb->DeactivateImmediate();
        Cloud->Activate(true);
        UpdateCloudOpacity();
        // 늦게 접속한 클라이언트에서 지나간 폭발을 다시 보여주지 않는다.
        if (ServerTime(GetWorld()) - PhaseStartedAt < .5)
        {
            UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, ImpactEffect.Get(), GetActorLocation(), FRotator::ZeroRotator, FVector(Settings.Radius / 200.f));
            // 바닥을 따라 퍼지는 링은 폭발 연기와 분리하여 납작하게 재생한다.
            if (auto* Shockwave = UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, ShockwaveEffect.Get(), GetActorLocation() + FVector(0.f, 0.f, 8.f), FRotator::ZeroRotator,
                FVector(Settings.Radius / 200.f, Settings.Radius / 200.f, .25f), true, false))
            {
                // 팩의 불꽃/광원은 제외하고 바닥 링과 후광만 사용한다.
                Shockwave->Activate(true);
                for (const auto& Emitter : Shockwave->GetAsset()->GetEmitterHandles())
                {
                    const FString Name = Emitter.GetName().ToString();
                    Shockwave->SetEmitterEnable(Emitter.GetName(), Name.Contains(TEXT("Shockwave")) || Name.Contains(TEXT("Halo")));
                }
            }
        }
    }
    else if (!Orb->IsActive()) Orb->Activate(true);
}

TArray<AActor*> AWHShamanPoisonRain::FindTargets() const
{
    TArray<FOverlapResult> Hits;
    FCollisionObjectQueryParams Objects;
    Objects.AddObjectTypesToQuery(ECC_Pawn);
    GetWorld()->OverlapMultiByObjectType(Hits, GetActorLocation() + FVector(0.f, 0.f, 75.f), FQuat::Identity,
        Objects, FCollisionShape::MakeSphere(Settings.Radius + 100.f));
    TArray<AActor*> Targets;
    for (const auto& Hit : Hits)
    {
        AActor* Target = Hit.GetActor();
        if (IsValid(Target) && FMath::Abs(Feet(Target).Z - GetActorLocation().Z) <= 150.f
            && FVector::DistSquared2D(Feet(Target), GetActorLocation()) <= FMath::Square(Settings.Radius))
            Targets.AddUnique(Target);
    }
    return Targets;
}

void AWHShamanPoisonRain::ApplyImpact()
{
    if (!HasAuthority()) return;
    // 충돌로 캐릭터를 밀지 않고, 착탄 순간 범위 안의 플레이어에게만 독 3중첩을 한 번 부여한다.
    // 현재 2번 스킬의 독 설정 위치. MakeSettings는 기본 고블린 독, 마지막 인수 3은 추가 중첩 수
    // 독 종류를 바꾸려면 여기의 설정을 교체. 강화형 컴포넌트 기본값을 바꿔도 이 호출에는 반영되지 않음
    if (auto* Poison = GetWorld()->GetSubsystem<UWHMonsterPoisonSubsystem>())
        for (auto* Target : FindTargets())
            Poison->ApplyPoison(GetOwner(), Target, UWHGoblinShamanPoisonComponent::MakeSettings(), 3);
    RefreshAllies();
}

void AWHShamanPoisonRain::RefreshAllies()
{
    // 착탄 독과 별개인 아군 버프. 남은 구름이 플레이어에게 독을 반복 적용하지는 않음
    if (!HasAuthority()) return;
    for (auto* Target : FindTargets())
        UWHGoblinCloudBuffComponent::Apply(Cast<AWHMonsterCharacterBase>(Target), Settings.BuffDuration);
}

void AWHShamanPoisonRain::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    const double Now = ServerTime(GetWorld());
    if (Phase == EWHShamanRainPhaseType::Falling)
    {
        const float Alpha = FMath::Clamp(float((Now - PhaseStartedAt) / FMath::Max(.1f, Settings.FallDuration)), 0.f, 1.f);
        Orb->SetRelativeLocation(FVector(0.f, 0.f, Settings.DropHeight * (1.f - Alpha * Alpha)));
        if (HasAuthority() && Alpha >= 1.f)
        {
            Phase = EWHShamanRainPhaseType::Cloud;
            PhaseStartedAt = Now;
            OnRep_Phase();
            ApplyImpact();
            ForceNetUpdate();
        }
    }
    if (Phase == EWHShamanRainPhaseType::Cloud) UpdateCloudOpacity();
    if (!HasAuthority()) return;
    if (Phase == EWHShamanRainPhaseType::Cloud)
    {
        const double Elapsed = Now - PhaseStartedAt;
        if (Elapsed >= Settings.CloudDuration + FMath::Max(0.f, Settings.CloudFadeDuration)) { Destroy(); return; }
        // 잔상은 연출 전용이다. 사라지는 구름이 버프 시간을 계속 갱신하지 않게 한다.
        if (Elapsed >= Settings.CloudDuration) return;
        if (Now >= NextAllyScan)
        {
            NextAllyScan = Now + .1;
            RefreshAllies();
        }
    }
    // 시전자가 사라지거나 발동 신호를 못 받아도 경고 액터가 영구히 남지 않게 한다.
    else if (Phase == EWHShamanRainPhaseType::Warning && (!IsValid(GetOwner()) || GetWorld()->GetTimeSeconds() - CreatedAt > 30.)) Destroy();
}

void AWHShamanPoisonRain::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(AWHShamanPoisonRain, Settings);
    DOREPLIFETIME(AWHShamanPoisonRain, PhaseStartedAt);
    DOREPLIFETIME(AWHShamanPoisonRain, Phase);
}

UWHShamanPoisonRainComponent::UWHShamanPoisonRainComponent()
{
    PrimaryComponentTick.bCanEverTick = true;
    SetIsReplicatedByDefault(true);
    CastMontage = TSoftObjectPtr<UAnimMontage>(FSoftObjectPath(TEXT("/Game/WH/Monster/BP/Anima/Goblin/montage/AM_Goblin_Shaman_LongCast.AM_Goblin_Shaman_LongCast")));
    RainClass = AWHShamanPoisonRain::StaticClass();
}

UAnimInstance* UWHShamanPoisonRainComponent::GetAnim() const
{
    const auto* Monster = Cast<ACharacter>(GetOwner());
    return Monster && Monster->GetMesh() ? Monster->GetMesh()->GetAnimInstance() : nullptr;
}

void UWHShamanPoisonRainComponent::BeginPlay()
{
    Super::BeginPlay();
    // 첫 시전/착탄 프레임에 파일을 읽지 않도록 등장할 때 준비한다.
    TArray<FSoftObjectPath> Paths;
    if (!CastMontage.IsNull()) Paths.AddUnique(CastMontage.ToSoftObjectPath());
    if (GetNetMode() != NM_DedicatedServer)
    {
        Paths.AddUnique(FSoftObjectPath(CirclePath));
        if (RainClass) RainClass.GetDefaultObject()->GatherVisualAssets(Paths);
    }
    PreloadHandle = UAssetManager::GetStreamableManager().RequestAsyncLoad(Paths,
        FStreamableDelegate::CreateUObject(this, &ThisClass::OnAssetsLoaded));
    NextCastAt = GetWorld()->GetTimeSeconds() + InitialDelay;
    if (auto* Monster = Cast<ACharacter>(GetOwner()))
    {
        // 전용 서버에서도 몽타주 노티파이를 계산해야 실제 낙하 신호가 발생한다.
        Monster->GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
        AddTickPrerequisiteComponent(Monster->GetMesh());
    }
    OnRep_Phase();
}

void UWHShamanPoisonRainComponent::OnAssetsLoaded()
{
    LoadedMontage = CastMontage.Get();
    LoadedCircleMaterial = Cast<UMaterialInterface>(FSoftObjectPath(CirclePath).ResolveObject());
    if (GetNetMode() != NM_DedicatedServer && RainClass)
        RainClass.GetDefaultObject()->PrepareVisualAssets();
    bAssetsReady = LoadedMontage != nullptr;
    bVisualPreparationFinished = GetNetMode() == NM_DedicatedServer || !RainClass;
    // 복제된 단계가 먼저 도착했어도 로딩 완료 후 현재 단계로 이어간다.
    OnRep_Phase();
}

bool UWHShamanPoisonRainComponent::IsBlocked() const
{
    auto* Monster = Cast<AWHMonsterCharacterBase>(GetOwner());
    return !Monster || Monster->IsDead() || HasState(Monster, TEXT("State.Debuff.Staggered"))
        || HasState(Monster, TEXT("State.Debuff.Stunned"));
}

bool UWHShamanPoisonRainComponent::StartPoisonRain(AActor* Target)
{
    // 준비 전에는 AI를 멈추거나 쿨타임을 소모하지 않고 다음 검사에서 다시 시도한다.
    if (!bAssetsReady) return false;
    auto* Monster = Cast<AWHMonsterCharacterBase>(GetOwner());
    auto* Anim = GetAnim();
    auto* AI = Monster ? Cast<AAIController>(Monster->GetController()) : nullptr;
    auto* Brain = AI ? AI->GetBrainComponent() : nullptr;
    const auto* PawnTarget = Cast<APawn>(Target);
    const auto* TargetASC = UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(Target);
    if (!Monster || !Monster->HasAuthority() || IsBlocked() || IsCasting() || !Anim || !LoadedMontage || !RainClass
        || !PawnTarget || !PawnTarget->IsPlayerControlled() || !TargetASC
        || TargetASC->GetNumericAttribute(UWHCharacterAttributeSet::GetHealthAttribute()) <= 0.f
        || Anim->IsAnyMontagePlaying() || HasState(Monster, TEXT("State.Attacking"))
        || GetWorld()->GetTimeSeconds() < NextCastAt || (Brain && (!Brain->IsRunning() || Brain->IsPaused()))) return false;
    const float Distance = FVector::Dist2D(Monster->GetActorLocation(), Target->GetActorLocation());
    if (Distance < MinCastRange || Distance > MaxCastRange || (AI && !AI->LineOfSightTo(Target))) return false;
    const int32 HoldIndex = LoadedMontage->GetSectionIndex(TEXT("CastHold"));
    if (HoldIndex == INDEX_NONE || !LoadedMontage->IsValidSectionName(TEXT("CastRelease"))) return false;
    float End = 0.f;
    LoadedMontage->GetSectionStartAndEndTime(HoldIndex, HoldPosition, End);
    FVector Landing = Feet(Target);
    FHitResult Ground;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(ShamanRainGround), false);
    Query.AddIgnoredActor(Target);
    Query.AddIgnoredActor(Monster);
    if (!GetWorld()->LineTraceSingleByChannel(Ground, Landing + FVector(0.f,0.f,100.f), Landing - FVector(0.f,0.f,500.f), ECC_WorldStatic, Query)) return false;
    Landing = Ground.ImpactPoint + FVector(0.f,0.f,3.f);
    const FTransform Transform(FRotator::ZeroRotator, Landing);
    ActiveRain = GetWorld()->SpawnActorDeferred<AWHShamanPoisonRain>(RainClass, Transform, Monster, Monster, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
    if (!ActiveRain) return false;
    ActiveRain->Settings = RainSettings;
    ActiveRain->FinishSpawning(Transform);
    // 기존 공격을 끊지 않고 공격 사이에 시작한다. 이 컴포넌트가 멈춘 AI만 완료 때 재개한다.
    if (Brain) { PausedBrain = Brain; Brain->PauseLogic(TEXT("Shaman poison rain")); }
    if (AI) AI->StopMovement();
    Monster->GetCharacterMovement()->StopMovementImmediately();
    FRotator Facing = (Target->GetActorLocation() - Monster->GetActorLocation()).Rotation();
    Facing.Pitch = Facing.Roll = 0.f;
    Monster->SetActorRotation(Facing);
    NextCastAt = GetWorld()->GetTimeSeconds() + FMath::Max(1.f, Cooldown);
    TimeoutAt = GetWorld()->GetTimeSeconds() + FMath::Max(.1f, HoldDuration) + 10.;
    Anim->OnPlayMontageNotifyBegin.AddUniqueDynamic(this, &ThisClass::OnMontageNotify);
    SetPhase(EWHShamanCastPhaseType::Start);
    FOnMontageEnded EndDelegate;
    EndDelegate.BindUObject(this, &ThisClass::OnMontageEnded);
    Anim->Montage_SetEndDelegate(EndDelegate, LoadedMontage);
    return true;
}

void UWHShamanPoisonRainComponent::SetPhase(EWHShamanCastPhaseType NewPhase)
{
    Phase = NewPhase;
    OnRep_Phase();
    GetOwner()->ForceNetUpdate();
}

void UWHShamanPoisonRainComponent::OnRep_Phase()
{
    auto* Anim = GetAnim();
    if (!bAssetsReady) return;
    if (!Anim || !LoadedMontage) return;
    if (Phase == EWHShamanCastPhaseType::Idle)
    {
        Anim->Montage_Stop(.15f, LoadedMontage);
        if (CasterCircle) { CasterCircle->DestroyComponent(); CasterCircle = nullptr; }
        return;
    }
    // 중간에 관련성이 생긴 클라이언트도 현재 단계부터 표시한다.
    if (!Anim->Montage_IsActive(LoadedMontage)) Anim->Montage_Play(LoadedMontage, 1.f);
    if (!CasterCircle && GetNetMode() != NM_DedicatedServer)
    {
        CasterCircle = NewObject<UDecalComponent>(GetOwner());
        CasterCircle->SetDecalMaterial(LoadedCircleMaterial);
        CasterCircle->DecalSize = FVector(120.f, 140.f, 140.f);
        CasterCircle->RegisterComponent();
        CasterCircle->SetWorldLocation(Feet(GetOwner()) + FVector(0.f,0.f,3.f));
        CasterCircle->SetWorldRotation(FRotator(-90.f,0.f,0.f));
    }
    if (Phase == EWHShamanCastPhaseType::Hold)
    {
        Anim->Montage_JumpToSection(TEXT("CastHold"), LoadedMontage);
        Anim->Montage_Pause(LoadedMontage);
    }
    else if (Phase == EWHShamanCastPhaseType::Release)
    {
        Anim->Montage_Resume(LoadedMontage);
        Anim->Montage_JumpToSection(TEXT("CastRelease"), LoadedMontage);
    }
}

void UWHShamanPoisonRainComponent::OnMontageNotify(FName NotifyName, const FBranchingPointNotifyPayload& Payload)
{
    if (!GetOwner()->HasAuthority() || Phase != EWHShamanCastPhaseType::Release || NotifyName != TEXT("ShamanDropPoisonOrb")) return;
    auto* Anim = GetAnim();
    const auto* Instance = Anim ? Anim->GetActiveInstanceForMontage(LoadedMontage) : nullptr;
    // 다른 몽타주/이전 시전의 콜백으로 낙하가 중복 실행되지 않게 한다.
    if (Instance && Instance->GetInstanceID() == Payload.MontageInstanceID && IsValid(ActiveRain)) ActiveRain->ReleaseOrb();
}

void UWHShamanPoisonRainComponent::OnMontageEnded(UAnimMontage* Montage, bool bInterrupted)
{
    if (GetOwner()->HasAuthority() && Montage == LoadedMontage && IsCasting()) FinishCast();
}

void UWHShamanPoisonRainComponent::FinishCast()
{
    if (bFinishing) return;
    TGuardValue<bool> Guard(bFinishing, true);
    if (auto* Anim = GetAnim()) Anim->OnPlayMontageNotifyBegin.RemoveDynamic(this, &ThisClass::OnMontageNotify);
    // 이미 떨어진 구슬/구름은 독립적으로 유지하고, 아직 시전 중인 경고만 취소한다.
    if (IsValid(ActiveRain) && !ActiveRain->HasReleased()) ActiveRain->Destroy();
    ActiveRain = nullptr;
    SetPhase(EWHShamanCastPhaseType::Idle);
    if (PausedBrain.IsValid() && PausedBrain->IsPaused() && !IsBlocked()) PausedBrain->ResumeLogic(TEXT("Shaman poison rain ended"));
    PausedBrain.Reset();
}

void UWHShamanPoisonRainComponent::CancelPoisonRain()
{
    if (GetOwner()->HasAuthority() && IsCasting()) FinishCast();
}

UBrainComponent* UWHShamanPoisonRainComponent::CancelForStagger()
{
    if (!GetOwner()->HasAuthority() || !IsCasting()) return nullptr;
    // 시전이 멈춘 AI는 경직이 끝날 때 다시 켜도록 경직 쪽에 넘김
    UBrainComponent* Brain = PausedBrain.Get();
    PausedBrain.Reset();
    FinishCast();
    return Brain;
}

void UWHShamanPoisonRainComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
    Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
    // 시각 효과 컴파일은 미리 진행하되, 렌더러 준비 여부로 공격 자체를 막지는 않는다.
    // 피해/시전 가능 여부와 화면 준비를 분리해 누락된 VFX가 AI를 멈추지 않도록 한다.
    if (bAssetsReady && !bVisualPreparationFinished && RainClass)
        bVisualPreparationFinished = RainClass.GetDefaultObject()->AreVisualAssetsReady();
    if (!GetOwner()->HasAuthority()) return;
    const double Now = GetWorld()->GetTimeSeconds();
    if (IsCasting())
    {
        auto* Anim = GetAnim();
        if (IsBlocked() || !Anim || !Anim->Montage_IsActive(LoadedMontage) || Now > TimeoutAt)
        { FinishCast(); return; }
        if (Phase == EWHShamanCastPhaseType::Start && Anim->Montage_GetPosition(LoadedMontage) >= HoldPosition)
        {
            HoldEndsAt = Now + FMath::Max(.1f, HoldDuration);
            SetPhase(EWHShamanCastPhaseType::Hold);
        }
        else if (Phase == EWHShamanCastPhaseType::Hold && Now >= HoldEndsAt) SetPhase(EWHShamanCastPhaseType::Release);
        return;
    }
    if (!bAutoCast || Now < NextCastAt || IsBlocked()) return;
    const auto* Monster = Cast<APawn>(GetOwner());
    const auto* AI = Monster ? Cast<AAIController>(Monster->GetController()) : nullptr;
    const auto* BB = AI ? AI->GetBlackboardComponent() : nullptr;
    if (BB) StartPoisonRain(Cast<AActor>(BB->GetValueAsObject(TEXT("TargetActor"))));
}

void UWHShamanPoisonRainComponent::EndPlay(const EEndPlayReason::Type Reason)
{
    if (PreloadHandle) { PreloadHandle->CancelHandle(); PreloadHandle.Reset(); }
    if (GetOwner()->HasAuthority() && IsCasting())
    {
        PausedBrain.Reset();
        FinishCast();
    }
    if (CasterCircle) { CasterCircle->DestroyComponent(); CasterCircle = nullptr; }
    Super::EndPlay(Reason);
}

void UWHShamanPoisonRainComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(UWHShamanPoisonRainComponent, Phase);
}

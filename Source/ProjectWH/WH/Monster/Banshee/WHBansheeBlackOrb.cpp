#include "WHBansheeBlackOrb.h"
#include "WHBansheePullComponent.h"
#include "WHBansheeScream.h"
#include "NavigationSystem.h"
#include "NavigationPath.h"
#include "Components/MaterialBillboardComponent.h"
#include "Components/DecalComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#if WITH_EDITOR
#include "NiagaraEmitter.h"
#include "NiagaraScript.h"
#include "NiagaraDataInterfaceCurve.h"
#endif
#include "WH/Monster/WHMonsterCharacterBase.h"
#include "WH/Combat/WHCombatStatics.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "Abilities/Tasks/AbilityTask_PlayMontageAndWait.h"
#include "AIController.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Animation/AnimMontage.h"
#include "Engine/World.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/GameStateBase.h"
#include "GameplayEffect.h"
#include "Kismet/GameplayStatics.h"
#include "Net/UnrealNetwork.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
    double OrbTime(const UWorld* W) { return W->GetGameState() ? W->GetGameState()->GetServerWorldTimeSeconds() : W->GetTimeSeconds(); }
    bool Alive(AActor* A)
    {
        auto* ASC=UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(A);
        return IsValid(A) && ASC && !ASC->HasMatchingGameplayTag(FGameplayTag::RequestGameplayTag(TEXT("State.Debuff.Dead")));
    }
}
// 공용 접근 태스크에서 밴시 컴포넌트가 있는 경우에만 호출한다.
// 벽 뒤의 타깃은 기존 경로 탐색에 맡기고, 보이는 타깃과의 거리만 유지한다.
bool UWHBansheeBlackOrbComponent::UpdateCombatSpacing(AAIController* AI, AActor* Target)
{
    auto* Monster = AI ? Cast<AWHMonsterCharacterBase>(AI->GetPawn()) : nullptr;
    if (!bMaintainCombatDistance || !Monster || !Monster->HasAuthority() || Monster->IsDead() || !Alive(Target))
    { bRetreating = false; return false; }
    FCollisionQueryParams Query(SCENE_QUERY_STAT(BansheeSpacing), false, Monster);
    Query.AddIgnoredActor(Target);
    if (GetWorld()->LineTraceTestByChannel(Monster->GetActorLocation(), Target->GetActorLocation(), ECC_Visibility, Query))
    { bRetreating = false; return false; }
    if (const auto* Scream = Monster->FindComponentByClass<UWHBansheeScreamComponent>(); Scream && Scream->CanScream(Monster, Target))
    { bRetreating = false; return false; }
    const float Distance = FVector::Dist2D(Monster->GetActorLocation(), Target->GetActorLocation());
    const float Near = FMath::Max(100.f, RetreatStartDistance);
    const float GoalDistance = FMath::Max(Near + 50.f, PreferredCombatDistance);
    const float Far = FMath::Max(GoalDistance, HoldCombatDistance);
    if (Distance < Near) bRetreating = true;
    if (bRetreating && Distance >= GoalDistance - 30.f)
    { bRetreating = false; AI->StopMovement(); }
    if (bRetreating)
    {
        AI->SetFocus(Target);
        const double Now = GetWorld()->GetTimeSeconds();
        if (Now < NextSpacingPathTime) return true;
        NextSpacingPathTime = Now + .3;
        auto* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
        FVector Away = (Monster->GetActorLocation() - Target->GetActorLocation()).GetSafeNormal2D();
        if (Away.IsNearlyZero()) Away = -Monster->GetActorForwardVector();
        // 정면 후퇴가 벽에 막히면 좌우 대각선까지 검사한다. 순간이동이나 충돌 무시는 하지 않는다.
        const float Angles[] = {0.f, 35.f, -35.f, 65.f, -65.f};
        for (const float Angle : Angles)
        {
            const FVector Direction = Away.RotateAngleAxis(Angle, FVector::UpVector);
            const FVector Desired = Monster->GetActorLocation() + Direction * FMath::Clamp(GoalDistance - Distance, 120.f, 500.f);
            FNavLocation Projected;
            if (!Nav || !Nav->ProjectPointToNavigation(Desired, Projected, FVector(70.f,70.f,200.f))) continue;
            if (FVector::Dist2D(Projected.Location, Target->GetActorLocation()) <= Distance + 50.f) continue;
            const auto* Path = UNavigationSystemV1::FindPathToLocationSynchronously(GetWorld(), Monster->GetActorLocation(), Projected.Location, Monster);
            if (!Path || !Path->IsValid() || Path->IsPartial()) continue;
            // 멀리 돌아가는 경로는 상대 쪽으로 들어갈 수 있으므로 짧은 후퇴 경로만 사용한다.
            if (Path->GetPathLength() > FVector::Dist2D(Monster->GetActorLocation(), Projected.Location) * 1.5f + 50.f) continue;
            AI->MoveToLocation(Projected.Location, 25.f, false, true, false, false, nullptr, false);
            return true;
        }
        // 후퇴할 공간이 없으면 계속 길만 찾지 않고 가능한 마법으로 대응한다.
        bRetreating = false; AI->StopMovement();
    }
    const auto* Ability = Monster->GetMeleeAbilityClass().GetDefaultObject();
    if (Ability && Ability->CanStartMeleeAttack(Monster, Target)) return false;
    if (Distance <= Far)
    {
        AI->StopMovement(); Monster->GetCharacterMovement()->StopMovementImmediately(); AI->SetFocus(Target);
        return true;
    }
    return false;
}

AWHBansheeBlackOrb::AWHBansheeBlackOrb()
{
    bReplicates=true; PrimaryActorTick.bCanEverTick=true; SetReplicateMovement(false);
    RootComponent=CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere"));
    auto MakeMesh=[&](FName Name)
    {
        auto* C=CreateDefaultSubobject<UStaticMeshComponent>(Name);C->SetupAttachment(RootComponent);
        C->SetStaticMesh(Sphere.Object);C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        C->SetGenerateOverlapEvents(false);C->SetCastShadow(false);return C;
    };
    Core=MakeMesh(TEXT("Core"));Wave=MakeMesh(TEXT("Wave"));
    GroundWarning=CreateDefaultSubobject<UDecalComponent>(TEXT("GroundWarning"));
    GroundWarning->SetupAttachment(RootComponent);
    GroundWarning->SetRelativeRotation(FRotator(-90.f,0.f,0.f));
    GroundWarning->FadeScreenSize=0.f;
    GroundWarning->SetVisibility(false);
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> WarningMat(TEXT("/Game/WH/Monster/VFX/Banshee/M_BansheeOrbWarning"));
    GroundWarning->SetDecalMaterial(WarningMat.Object);
    // 구체 확대 대신 여러 연기 덩어리가 바깥으로 터져 나오는 폭발을 사용한다.
    BurstSmoke=CreateDefaultSubobject<UNiagaraComponent>(TEXT("BurstSmoke"));
    BurstSmoke->SetupAttachment(RootComponent);
    BurstSmoke->SetAutoActivate(false);
    BurstSmoke->SetAutoDestroy(false);
    BurstSmoke->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    static ConstructorHelpers::FObjectFinder<UNiagaraSystem> Smoke(TEXT("/Game/WH/Monster/VFX/Banshee/NS_BansheeBlackOrbExplosion"));
    BurstSmoke->SetAsset(Smoke.Object);
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Billow(TEXT("/Game/WH/Monster/VFX/Banshee/M_BansheeSmokeFlipbook"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Flash(TEXT("/Game/WH/Monster/VFX/Banshee/M_BansheeBurstFlash"));
    BillowMaterial=Billow.Object;FlashMaterial=Flash.Object;
    for(int32 I=0;I<44;++I)
    {
        auto* Layer=CreateDefaultSubobject<UMaterialBillboardComponent>(*FString::Printf(TEXT("BurstLayer%d"),I));
        Layer->SetupAttachment(RootComponent);
        Layer->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Layer->SetCastShadow(false);Layer->SetVisibility(true);
        if(I==0) Layer->SetTranslucentSortPriority(1);
        Layer->AddElement(I==0 ? FlashMaterial : BillowMaterial,nullptr,false,100.f,100.f,nullptr);
        BurstLayers.Add(Layer);
    }
    for(int32 I=0;I<16;++I) Wisps.Add(MakeMesh(*FString::Printf(TEXT("Wisp%d"),I)));
}
void AWHBansheeBlackOrb::BeginPlay()
{
    Super::BeginPlay();
    if(HasAuthority()) { StartedAt=OrbTime(GetWorld());SetLifeSpan(FMath::Max(.1f,Settings.CompressionDuration)+4.f); }
    if(OrbMaterial) { Core->SetMaterial(0,OrbMaterial);for(auto W:Wisps) W->SetMaterial(0,OrbMaterial); }
    if(WaveMaterial) Wave->SetMaterial(0,WaveMaterial);
    Wave->SetVisibility(false);
    if(GetNetMode()!=NM_DedicatedServer)
    {
        for(int32 I=0;I<BurstLayers.Num();++I)
        {
            auto* MID=UMaterialInstanceDynamic::Create(I==0 ? FlashMaterial : BillowMaterial,this);
            BurstLayerMaterials.Add(MID);BurstLayers[I]->SetMaterial(0,MID);
            if(MID) { MID->SetScalarParameterValue(TEXT("Roll"),I*2.399963f); MID->SetScalarParameterValue(TEXT("Opacity"),0.f); MID->SetScalarParameterValue(TEXT("Size"),.01f); }
        }
    }
}
void AWHBansheeBlackOrb::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(AWHBansheeBlackOrb,Settings);DOREPLIFETIME(AWHBansheeBlackOrb,StartedAt);
    DOREPLIFETIME(AWHBansheeBlackOrb,OrbMaterial);DOREPLIFETIME(AWHBansheeBlackOrb,WaveMaterial);
}
bool AWHBansheeBlackOrb::CanAffect(ACharacter* P,float Radius) const
{
    if(!P || !P->IsPlayerControlled() || !Alive(P)) return false;
    const FVector L=P->GetActorLocation();
    if(FVector::DistSquared2D(L,GetActorLocation())>FMath::Square(FMath::Max(0.f,Radius))) return false;
    const float Foot=L.Z-P->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
    if(FMath::Abs(Foot-GetActorLocation().Z)>Settings.MaxGroundHeightDifference) return false;
    auto* ASC=UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(P);
    if(FWHCombatStatics::IsInvulnerable(ASC)) return false;
    FCollisionQueryParams Q(SCENE_QUERY_STAT(BansheeOrbWall),false,this);Q.AddIgnoredActor(GetOwner());Q.AddIgnoredActor(P);
    return !GetWorld()->LineTraceTestByChannel(GetActorLocation()+FVector(0,0,50),L,ECC_Visibility,Q);
}
FVector AWHBansheeBlackOrb::CalculatePullOffset(ACharacter* P, float Dt) const
{
    // 회피를 시작한 프레임부터 흡입을 제외한다. 폭발/삭제 알림이 늦어도 시간으로 먼저 멈춘다.
    if (bExploded || !Alive(GetOwner()) || Settings.PullSpeed <= 0.f || Dt <= 0.f
        || OrbTime(GetWorld()) - StartedAt >= FMath::Max(.1f, Settings.CompressionDuration)
        || !CanAffect(P, Settings.PullRadius)) return FVector::ZeroVector;
    // 현재 플레이어 회피는 일반 무적 태그와 별도로 State.Dodging을 쓴다.
    // 회피 동작 중에는 당기지 않고, 회피가 끝나도 범위 안이면 다시 흡입한다.
    const auto* TargetASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(P);
    const auto Dodging = FGameplayTag::RequestGameplayTag(TEXT("State.Dodging"), false);
    if (TargetASC && Dodging.IsValid() && TargetASC->HasMatchingGameplayTag(Dodging)) return FVector::ZeroVector;
    FVector Direction = GetActorLocation() - P->GetActorLocation();
    Direction.Z = 0.f;
    const float Distance = Direction.Size();
    if (Distance <= 10.f) return FVector::ZeroVector;
    return Direction / Distance * FMath::Min(Settings.PullSpeed * Dt, Distance - 10.f);
}
void AWHBansheeBlackOrb::ClearPulls()
{
    for (const auto& Entry : PullSources)
        if (auto* P = Entry.Get()) UWHBansheePullComponent::RemoveSource(P, this);
    PullSources.Reset();
}
void AWHBansheeBlackOrb::UpdatePull()
{
    for (auto It = PullSources.CreateIterator(); It; ++It)
    {
        auto* P = It->Get();
        if (!P || Settings.PullSpeed <= 0.f || !CanAffect(P, Settings.PullRadius))
        {
            if (P) UWHBansheePullComponent::RemoveSource(P, this);
            It.RemoveCurrent();
        }
    }
    if (Settings.PullSpeed <= 0.f) return;
    for (TActorIterator<ACharacter> It(GetWorld()); It; ++It)
    {
        auto* P = *It;
        if (!CanAffect(P, Settings.PullRadius) || PullSources.Contains(P)) continue;
        UWHBansheePullComponent::AddSource(P, this);
        PullSources.Add(P);
    }
}
void AWHBansheeBlackOrb::Explode()
{
    if(bExploded) return;bExploded=true;ClearPulls();
    auto* Source=UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(GetOwner());
    if(!Source || !DamageEffect || Settings.DamageMultiplier<=0.f) return;
    for(TActorIterator<ACharacter> It(GetWorld());It;++It)
    {
        auto* P=*It;if(!CanAffect(P,Settings.ExplosionRadius)) continue;
        auto* ASC=UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(P);
        auto Context=Source->MakeEffectContext();Context.AddSourceObject(this);
        Context.AddHitResult(FHitResult(P,P->GetCapsuleComponent(),P->GetActorLocation(),FVector::UpVector),true);
        auto Spec=Source->MakeOutgoingSpec(DamageEffect,1.f,Context);if(!Spec.IsValid()) continue;
        Spec.Data->SetSetByCallerMagnitude(FGameplayTag::RequestGameplayTag(TEXT("Data.Damage.Coefficient")),Settings.DamageMultiplier);
        Spec.Data->SetSetByCallerMagnitude(FGameplayTag::RequestGameplayTag(TEXT("Data.Damage.Flat")),0.f);
        ASC->ApplyGameplayEffectSpecToSelf(*Spec.Data.Get());
    }
}
void AWHBansheeBlackOrb::Tick(float Dt)
{
    Super::Tick(Dt);
    const float Age=FMath::Max(0.,OrbTime(GetWorld())-StartedAt);
    const float Duration=FMath::Max(.1f,Settings.CompressionDuration);
    if(HasAuthority())
    {
        if(!Alive(GetOwner())) { Destroy();return; }
        if(Age>=Duration) Explode();
        else if(OrbTime(GetWorld())>=NextPullUpdate) { UpdatePull();NextPullUpdate=OrbTime(GetWorld())+.05; }
    }
    if(GetNetMode()==NM_DedicatedServer) return;
    const bool Burst=Age>=Duration;const float Alpha=FMath::Clamp(Age/Duration,0.f,1.f);
    // 피해 판정과 같은 지면 중심·반경. 흡입 반경을 바꿔도 폭발 범위는 정확히 표시한다.
    const float WarningRadius=FMath::Max(1.f,Settings.ExplosionRadius);
    GroundWarning->DecalSize=FVector(30.f,WarningRadius,WarningRadius);
    GroundWarning->MarkRenderStateDirty();
    GroundWarning->SetVisibility(!Burst);
    const float Diameter=FMath::Lerp(Settings.InitialDiameter,Settings.CompressedDiameter,Alpha);
    Core->SetVisibility(!Burst);Core->SetRelativeLocation(FVector(0,0,Settings.OrbHeight));
    Core->SetRelativeScale3D(FVector(Diameter/100.f*(1.f+.04f*FMath::Sin(Age*24.f))));
    for(int32 I=0;I<Wisps.Num();++I)
    {
        auto* W=Wisps[I].Get();W->SetVisibility(!Burst);
        // 절반은 구체 표면에서 부풀고, 나머지는 바깥에서 중심으로 말려 들어온다.
        const float Cycle=FMath::Frac(Age*1.7f+I*.173f), Angle=I*2.39996f+Age*2.f;
        const float R=I<8 ? Diameter*.46f : FMath::Lerp(Settings.PullRadius,Diameter*.25f,Cycle);
        W->SetRelativeLocation(FVector(FMath::Cos(Angle)*R,FMath::Sin(Angle)*R,Settings.OrbHeight+FMath::Sin(I*1.7f+Age*5.f)*Diameter*.25f));
        W->SetRelativeScale3D(FVector(I<8 ? Diameter/100.f*(.17f+.06f*FMath::Sin(Age*19.f+I)) : .09f*(1-Cycle)));
    }
    // 기존 매끈한 구체 파동은 표시하지 않는다. 피해는 위에서 한 번만 처리한다.
    Wave->SetVisibility(false);
    // 이전 Niagara 연기를 겹치지 않는다. 새 덩어리들은 같은 폭발 시각을 기준으로 퍼진다.
    if(Burst) UpdateBurstLayers(Age-Duration);

}
void AWHBansheeBlackOrb::UpdateBurstLayers(float Age)
{
    if(BurstLayerMaterials.Num()!=BurstLayers.Num()) return;
    const float RadiusScale=Settings.ExplosionRadius/300.f;
    const FVector Center(0,0,Settings.OrbHeight);
    for(int32 I=0;I<BurstLayers.Num();++I)
    {
        auto* MID=BurstLayerMaterials[I].Get();if(!MID) continue;
        FVector Offset=FVector::ZeroVector;float Size=1.f,Opacity=0.f;
        float FlowAge=Age,Disperse=0.f;
        FLinearColor Tint(.5f,.48f,.53f,1.f);
        if(I==0)
        {
            // 보랏빛 섬광은 중심에만 짧게 남긴다. 연기 전체를 보라색으로 물들이지 않는다.
            Size=FMath::Lerp(.25f,2.1f,FMath::Clamp(Age/.08f,0.f,1.f));
            Opacity=FMath::Pow(FMath::Clamp(1.f-Age/.24f,0.f,1.f),1.2f);
            Tint=FLinearColor(24.f,2.f,55.f,1.f);
        }
        else if(I<4)
        {
            float Angle=I*2.0944f;
            Offset=FVector(FMath::Cos(Angle),FMath::Sin(Angle),.15f)*35.f*(1.f-FMath::Exp(-Age*9.f));
            Size=FMath::Lerp(.12f,.85f,FMath::Clamp(Age/.2f,0.f,1.f));
            Opacity=FMath::Clamp(1.f-Age/.65f,0.f,1.f);
            Tint=FLinearColor(3.f,.025f,9.f,1.f)*FMath::Clamp(1.f-Age/.7f,0.f,1.f);
        }
        else if(I<13)
        {
            // 실제 연기 시퀀스를 재생한다. 중심에서 분출한 뒤 잔연으로 풀어지게 한다.
            const int32 J=I-4;
            const float T=FMath::Max(0.f,Age-.008f*J);
            const float Life=2.0f+.07f*J;
            const float A=J*2.399963f;
            const float Z=.75f-1.5f*(J+.5f)/9.f;
            const float R=FMath::Sqrt(1.f-Z*Z);
            const FVector Dir(R*FMath::Cos(A),R*FMath::Sin(A),Z);
            Offset=Dir*(165.f*(1.f-FMath::Exp(-T*13.f))+T*18.f);
            Offset.Z+=T*T*24.f;
            Size=(1.45f+.2f*FMath::Sin(J*2.7f))*(1.f+T*.16f);
            Opacity=.9f*FMath::Clamp(1.f-(T-Life+.4f)/.4f,0.f,1.f);
            // 처음 0.2초에 빠르게 피어나고, 이후 잔연은 기존 속도로 흐르게 한다.
            FlowAge=FMath::Min(2.4f,(T+.16f*(1.f-FMath::Exp(-T*12.f)))/Life*2.4f);
            Tint=FLinearColor(.14f,.12f,.18f,1.f);
        }
        else
        {
            // 같은 그림을 줄지어 늘어놓던 꼬리는 사용하지 않는다.
            Opacity=0.f;
        }
        BurstLayers[I]->SetVisibility(Opacity>.001f);
        BurstLayers[I]->SetRelativeLocation(Center+Offset*RadiusScale);
        MID->SetScalarParameterValue(TEXT("FlowAge"),FlowAge);
        MID->SetScalarParameterValue(TEXT("Disperse"),Disperse);
        MID->SetScalarParameterValue(TEXT("Roll"),I*2.399963f);
        MID->SetScalarParameterValue(TEXT("Size"),Size*RadiusScale);
        MID->SetScalarParameterValue(TEXT("Opacity"),Opacity);
        MID->SetVectorParameterValue(TEXT("Tint"),Tint);
    }
}
void AWHBansheeBlackOrb::EndPlay(const EEndPlayReason::Type R) { ClearPulls();Super::EndPlay(R); }

bool UWHBansheeBlackOrbAbility::CanStartMeleeAttack(const AWHMonsterCharacterBase* M,const AActor* T) const
{
    auto* S=M ? M->FindComponentByClass<UWHBansheeBlackOrbComponent>() : nullptr;
    if(!S || !S->CastMontage || !Alive(const_cast<AActor*>(T)) || M->IsDead()) return false;
    if(M->GetWorld()->GetTimeSeconds()<S->NextCastTime || FVector::Dist2D(M->GetActorLocation(),T->GetActorLocation())>S->CastRange) return false;
    FCollisionQueryParams Q(SCENE_QUERY_STAT(BansheeCastWall),false,M);Q.AddIgnoredActor(T);
    return !M->GetWorld()->LineTraceTestByChannel(M->GetActorLocation(),T->GetActorLocation(),ECC_Visibility,Q);
}
void UWHBansheeBlackOrbAbility::ActivateAbility(const FGameplayAbilitySpecHandle H,const FGameplayAbilityActorInfo* Info,const FGameplayAbilityActivationInfo A,const FGameplayEventData* E)
{
    UGameplayAbility::ActivateAbility(H,Info,A,E);
    auto* M=Cast<AWHMonsterCharacterBase>(GetAvatarActorFromActorInfo());
    auto* S=M ? M->FindComponentByClass<UWHBansheeBlackOrbComponent>() : nullptr;
    auto* AI=M ? Cast<AAIController>(M->GetController()) : nullptr;
    Target=AI && AI->GetBlackboardComponent() ? Cast<AActor>(AI->GetBlackboardComponent()->GetValueAsObject(TEXT("TargetActor"))) : nullptr;
    SpawnedOrb.Reset();
    if(!M || !M->HasAuthority() || !S || !CanStartMeleeAttack(M,Target.Get()) || !CommitAbility(H,Info,A)) { CastCancelled();return; }
    AI->StopMovement();M->GetCharacterMovement()->StopMovementImmediately();AI->SetFocus(Target.Get());
    S->NextCastTime=GetWorld()->GetTimeSeconds()+FMath::Max(.1f,S->Cooldown);
    const float Rate=FMath::Max(.1f,S->CastPlayRate);
    auto* Task=UAbilityTask_PlayMontageAndWait::CreatePlayMontageAndWaitProxy(this,NAME_None,S->CastMontage,Rate);
    Task->OnCompleted.AddDynamic(this,&ThisClass::CastFinished);Task->OnInterrupted.AddDynamic(this,&ThisClass::CastCancelled);Task->OnCancelled.AddDynamic(this,&ThisClass::CastCancelled);
    Task->ReadyForActivation();
    if(IsActive()) GetWorld()->GetTimerManager().SetTimer(ReleaseTimer,this,&ThisClass::ReleaseOrb,FMath::Max(.01f,S->ReleaseTime/Rate),false);
}
void UWHBansheeBlackOrbAbility::ReleaseOrb()
{
    auto* M=Cast<AWHMonsterCharacterBase>(GetAvatarActorFromActorInfo());auto* S=M ? M->FindComponentByClass<UWHBansheeBlackOrbComponent>() : nullptr;
    auto* P=Cast<ACharacter>(Target.Get());if(!IsActive() || !S || !Alive(P) || M->IsDead()) return;
    FCollisionQueryParams Q(SCENE_QUERY_STAT(BansheeOrbFloor),false,M);Q.AddIgnoredActor(P);
    FHitResult Floor;const FVector L=P->GetActorLocation();
    if(!GetWorld()->LineTraceSingleByChannel(Floor,L,L-FVector(0,0,2500),ECC_Visibility,Q)) return;
    const FTransform Transform(FRotator::ZeroRotator,Floor.ImpactPoint);
    auto* Orb=GetWorld()->SpawnActorDeferred<AWHBansheeBlackOrb>(AWHBansheeBlackOrb::StaticClass(),Transform,M,M,ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
    if(!Orb) return;
    Orb->Settings=S->Orb;Orb->DamageEffect=S->DamageEffect;Orb->OrbMaterial=S->OrbMaterial;Orb->WaveMaterial=S->WaveMaterial;
    UGameplayStatics::FinishSpawningActor(Orb,Transform);SpawnedOrb=Orb;
}
void UWHBansheeBlackOrbAbility::CastFinished() { EndAbility(CurrentSpecHandle,CurrentActorInfo,CurrentActivationInfo,true,false); }
void UWHBansheeBlackOrbAbility::CastCancelled() { EndAbility(CurrentSpecHandle,CurrentActorInfo,CurrentActivationInfo,true,true); }
void UWHBansheeBlackOrbAbility::EndAbility(const FGameplayAbilitySpecHandle H,const FGameplayAbilityActorInfo* I,const FGameplayAbilityActivationInfo A,bool R,bool Cancel)
{
    if(GetWorld()) GetWorld()->GetTimerManager().ClearTimer(ReleaseTimer);
    if(Cancel && SpawnedOrb.IsValid()) SpawnedOrb->Destroy();
    SpawnedOrb.Reset();Target.Reset();
    UGameplayAbility::EndAbility(H,I,A,R,Cancel);
}



// 월드 좌표로 퍼지는 원본은 컴포넌트 크기를 줄여도 확산 거리가 그대로 남는다.
// 밴시 복제본만 로컬 좌표로 바꿔 BP의 폭발 반경에 맞춰 크기를 조절한다.
bool AWHBansheeBlackOrb::PrepareExplosionAsset(UNiagaraSystem* System)
{
#if WITH_EDITOR
    if (!System || !System->GetPathName().StartsWith(TEXT("/Game/WH/Monster/VFX/Banshee/"))) return false;
    System->Modify();
    TArray<UObject*> Objects;
    GetObjectsWithOuter(System, Objects, true);
    for (UObject* Object : Objects)
    {
        if (auto* Emitter = Cast<UNiagaraEmitter>(Object))
        {
            Emitter->Modify();
            Emitter->ForEachVersionData([](FVersionedNiagaraEmitterData& Data)
            {
                Data.RemoveParent();
                Data.bLocalSpace = true;
            });
        }
    }
    // 큰 연기를 미리 재생해 놓지 않고, 중심에서 한 번에 생성한 뒤 감속하며 퍼뜨린다.
    System->SetWarmupTime(0.f);
    for (UObject* Object : Objects)
    {
        auto* Script = Cast<UNiagaraScript>(Object);
        if (!Script || !Script->GetPathName().Contains(TEXT("Smoke"))) continue;
        Script->Modify();
        TArray<FNiagaraVariable> Parameters;
        Script->RapidIterationParameters.GetParameters(Parameters);
        for (const FNiagaraVariable& Param : Parameters)
        {
            const FString Name = Param.GetName().ToString();
            if (Param.GetType() == FNiagaraTypeDefinition::GetFloatDef())
            {
                TOptional<float> Value;
                if (Name.EndsWith(TEXT("EmitterState.Loop Delay")) || Name.EndsWith(TEXT("SpawnBurst_Instantaneous.Spawn Time")) || Name.EndsWith(TEXT("SpawnRate.SpawnRate"))) Value = 0.f;
                else if (Name.EndsWith(TEXT("EmitterState.Loop Duration"))) Value = .15f;
                else if (Name.EndsWith(TEXT("Drag.Drag"))) Value = 3.5f;
                else if (Name.EndsWith(TEXT("RandomRangeFloat.Minimum"))) Value = 1500.f;
                else if (Name.EndsWith(TEXT("RandomRangeFloat.Maximum"))) Value = 2000.f;
                else if (Name.EndsWith(TEXT("InitializeParticle.Lifetime Min"))) Value = 1.4f;
                else if (Name.EndsWith(TEXT("InitializeParticle.Lifetime Max"))) Value = 1.8f;
                if (Value.IsSet()) Script->RapidIterationParameters.SetParameterValue(Value.GetValue(), Param);
            }
            else if (Param.GetType() == FNiagaraTypeDefinition::GetIntDef())
            {
                if (Name.EndsWith(TEXT("EmitterState.Loop Count"))) Script->RapidIterationParameters.SetParameterValue(int32(1), Param);
                else if (Name.EndsWith(TEXT("SpawnBurst_Instantaneous.Spawn Count"))) Script->RapidIterationParameters.SetParameterValue(int32(12), Param);
            }
        }
    }
    // 크기 곡선을 바꾼 뒤 실제 재생에서 읽는 LUT도 갱신한다.
    for(UObject* Object : Objects)
    {
        auto* Curve=Cast<UNiagaraDataInterfaceCurve>(Object);
        if(!Curve || !Curve->GetPathName().Contains(TEXT("Smoke")) || !Curve->GetName().Contains(TEXT("ScaleSpriteSize_Uniform_Curve_Sprite_Scale"))) continue;
        Curve->Modify();
        Curve->Curve.Reset();
        Curve->Curve.AddKey(0.f,.02f);
        Curve->Curve.AddKey(.08f,.2f);
        Curve->Curve.AddKey(.2f,.7f);
        Curve->Curve.AddKey(.4f,1.f);
        Curve->Curve.AddKey(1.f,1.1f);
        Curve->UpdateLUT();
    }
    System->RequestCompile(true);
    System->MarkPackageDirty();
    return true;
#else
    return false;
#endif
}

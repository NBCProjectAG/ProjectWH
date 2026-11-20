#include "WHBansheeCursedRain.h"
#include "WHBansheeRainDebuff.h"
#include "WHBansheePullComponent.h"
#include "WHBansheeRainLegWrap.h"
#include "GameFramework/Character.h"
#include "WH/Monster/WHMonsterCharacterBase.h"
#include "AbilitySystemGlobals.h"
#include "AbilitySystemComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "GameFramework/GameStateBase.h"
#include "Net/UnrealNetwork.h"
#include "UObject/ConstructorHelpers.h"

UWHBansheeCursedRainComponent::UWHBansheeCursedRainComponent()
{
    RainClass = AWHBansheeCursedRain::StaticClass();
}
bool UWHBansheeCursedRainComponent::CanCast(const AWHMonsterCharacterBase* M, const AActor* T) const
{
    return CastMontage && CanTargetForCast(M,T);
}

bool UWHBansheeCursedRainComponent::CanTargetForCast(const AWHMonsterCharacterBase* M, const AActor* T) const
{
    if (!bEnabled || !M || M->IsDead() || !IsValid(T) || !RainClass
        || ActiveRain.IsValid() || M->GetWorld()->GetTimeSeconds() < NextCastTime) return false;
    const auto* ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(T);
    if (!ASC || ASC->HasMatchingGameplayTag(FGameplayTag::RequestGameplayTag(TEXT("State.Debuff.Dead")))) return false;
    if (FVector::Dist2D(M->GetActorLocation(), T->GetActorLocation()) > CastRange) return false;
    FCollisionQueryParams Q(SCENE_QUERY_STAT(BansheeRainCast), false, M); Q.AddIgnoredActor(T);
    return !M->GetWorld()->LineTraceTestByChannel(M->GetActorLocation(), T->GetActorLocation(), ECC_Visibility, Q);
}

AWHBansheeCursedRain* UWHBansheeCursedRainComponent::SpawnAtTarget(AWHMonsterCharacterBase* M, AActor* T, float HandPullSpeed)
{
    auto* ASC=UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(T);
    if (!IsValid(M) || !RainClass || ActiveRain.IsValid() || !IsValid(T) || M->IsDead() || !M->HasAuthority() || !ASC
        || ASC->HasMatchingGameplayTag(FGameplayTag::RequestGameplayTag(TEXT("State.Debuff.Dead")))) return nullptr;
    // 발동 순간의 발밑을 정하고 이후 고정한다. 캐릭터 위를 바닥으로 잘못 잡지 않도록 제외한다.
    FCollisionQueryParams Q(SCENE_QUERY_STAT(BansheeRainFloor),false,M);
    for (TActorIterator<ACharacter> It(GetWorld());It;++It) Q.AddIgnoredActor(*It);
    FHitResult Hit; const FVector L=T->GetActorLocation();
    if (!GetWorld()->LineTraceSingleByChannel(Hit,L,L-FVector(0,0,2500),ECC_Visibility,Q) || Hit.ImpactNormal.Z<.5f) return nullptr;
    const FTransform X(FRotator::ZeroRotator,Hit.ImpactPoint);
    auto* Rain=GetWorld()->SpawnActorDeferred<AWHBansheeCursedRain>(RainClass,X,M,M,ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
    if (!Rain) return nullptr;
    Rain->Initialize(this, HandPullSpeed); UGameplayStatics::FinishSpawningActor(Rain,X);
    ActiveRain=Rain;
    return Rain;
}

AWHBansheeCursedRain::AWHBansheeCursedRain()
{
    bReplicates = true; bAlwaysRelevant = true; PrimaryActorTick.bCanEverTick = true;
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("RainRoot")));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Plane(TEXT("/Engine/BasicShapes/Plane.Plane"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Ground(TEXT("/Game/WH/Monster/VFX/Banshee/CursedRain/M_CursedRain_Ground.M_CursedRain_Ground"));
    auto Add = [&](const FString& Name, UMaterialInterface* Material, FVector Location, FRotator Rotation, FVector Scale)
    {
        auto* C = CreateDefaultSubobject<UStaticMeshComponent>(*Name);
        C->SetupAttachment(GetRootComponent()); C->SetStaticMesh(Plane.Object); C->SetMaterial(0, Material);
        C->SetRelativeLocation(Location); C->SetRelativeRotation(Rotation); C->SetRelativeScale3D(Scale);
        C->SetCollisionEnabled(ECollisionEnabled::NoCollision); C->SetGenerateOverlapEvents(false);
        C->SetCanEverAffectNavigation(false); C->SetCastShadow(false); C->SetVisibility(false);
        Visuals.Add(C);
    };
    Add(TEXT("Ground"), Ground.Object, FVector(0,0,2), FRotator::ZeroRotator, FVector(8,8,1));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> HandMesh(TEXT("/Game/WH/Monster/VFX/Banshee/CursedRain/SM_CursedRain_Hand3D.SM_CursedRain_Hand3D"));
    FRandomStream VisualRandom(71291);
    for (int32 I=0; I<16; ++I)
    {
        const FString N = FString::Printf(TEXT("MI_CursedRain_Hand_%02d"),I);
        ConstructorHelpers::FObjectFinder<UMaterialInterface> Mat(*(TEXT("/Game/WH/Monster/VFX/Banshee/CursedRain/")+N+TEXT(".")+N));
        // 평면 실루엣 대신 작은 입체 손을 쓴다. 각 팔의 크기·방향을 다르게 하고 재질에서 유연하게 휘게 한다.
        const float Angle=I*2.399963f+VisualRandom.FRandRange(-.22f,.22f);
        const float R=65.f+270.f*FMath::Sqrt((I+.5f)/16.f);
        const float Size=VisualRandom.FRandRange(.78f,1.08f);
        Add(FString::Printf(TEXT("Hand_%02d"),I),Mat.Object,FVector(R*FMath::Cos(Angle),R*FMath::Sin(Angle),2),FRotator(0,VisualRandom.FRandRange(0,360),0),FVector(Size));
        Visuals.Last()->SetStaticMesh(HandMesh.Object);
        Visuals.Last()->SetBoundsScale(3.f);
    }
    for (int32 I=0; I<9; ++I)
    {
        const FString N = FString::Printf(TEXT("MI_CursedRain_Drops_%02d"),I);
        ConstructorHelpers::FObjectFinder<UMaterialInterface> Mat(*(TEXT("/Game/WH/Monster/VFX/Banshee/CursedRain/")+N+TEXT(".")+N));
        const float Y=(I-4)*78.f, Width=2*FMath::Sqrt(390.f*390.f-Y*Y);
        Add(FString::Printf(TEXT("Rain_%02d"),I),Mat.Object,FVector(0,Y,215),FRotator(0,VisualRandom.FRandRange(-24.f,24.f),90),FVector(Width/100,4.2f,1));
    }
}
void AWHBansheeCursedRain::Initialize(const UWHBansheeCursedRainComponent* S, float HandPullSpeed)
{
    FirstHandPullSpeed = FMath::Max(0.f, HandPullSpeed);
    Radius=FMath::Max(50.f,S->Radius); Duration=FMath::Max(1.f,S->Duration);
    MaxGraspArms=FMath::Clamp(S->MaxGraspArms,2,16); GraspArmInterval=FMath::Max(.2f,S->GraspArmInterval);
    ExtraBodyGraspArms=FMath::Clamp(S->ExtraBodyGraspArms,0,4);
    HandprintStyle=S->HandprintStyle.Clamped();
    HandprintCounts=FIntVector(FMath::Clamp(S->OuterHandprintCount,0,16),FMath::Clamp(S->MiddleHandprintCount,0,16),FMath::Clamp(S->InnerHandprintCount,0,16));
    bBlockJump=S->bBlockJump;VisionDarkness=S->VisionDarkness;
    SlowPerAdditionalArm=S->SlowPerAdditionalArm;MaxMoveSlowPercent=S->MaxMoveSlowPercent;
    MoveSlowPercent=S->MoveSlowPercent;DamageTakenIncreasePercent=S->DamageTakenIncreasePercent;DebuffLingerDuration=S->DebuffLingerDuration;
    MaxGroundHeightDifference=FMath::Max(0.f,S->MaxGroundHeightDifference); CheckInterval=FMath::Max(.05f,S->TargetCheckInterval);
    const auto* GS=GetWorld()->GetGameState(); StartedAt=GS?GS->GetServerWorldTimeSeconds():GetWorld()->GetTimeSeconds();
}
void AWHBansheeCursedRain::BeginPlay()
{
    Super::BeginPlay();
    if (GetNetMode()!=NM_DedicatedServer)
        for (const auto& C : Visuals) Materials.Add(C->CreateDynamicMaterialInstance(0));
}
void AWHBansheeCursedRain::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (StartedAt<0.) return;
    auto* M=Cast<AWHMonsterCharacterBase>(GetOwner());
    const auto* GS=GetWorld()->GetGameState();
    const double Now=GS?GS->GetServerWorldTimeSeconds():GetWorld()->GetTimeSeconds();
    const float Age=FMath::Max(0.f,float(Now-StartedAt));
    if (HasAuthority() && (!M || M->IsDead() || Age>=Duration)) { Destroy(); return; }
    // 수평 반경만 변경하고 비 높이·손 높이는 유지한다. 바닥 원도 같은 배율을 사용한다.
    SetActorScale3D(FVector(Radius/400.f,Radius/400.f,1.f));
    for (const auto& C : Visuals) C->SetVisibility(Age<Duration);
    for (const auto& MID : Materials) if (MID)
    {
        MID->SetScalarParameterValue(TEXT("EffectAge"),Age);
        MID->SetScalarParameterValue(TEXT("CycleDuration"),Duration);
        MID->SetScalarParameterValue(TEXT("Loop"),0.f);
    }
    if (GetNetMode()!=NM_DedicatedServer && Now>=NextVisualCheck) { NextVisualCheck=Now+.1; UpdateLegWraps(); }
    if (HasAuthority() && Now>=NextCheck) { NextCheck=Now+CheckInterval; UpdateTargets(); }
}
bool AWHBansheeCursedRain::IsTargetInRange(ACharacter* T) const
{
    if (!IsValid(T) || T==GetOwner()) return false;
    auto* ASC=UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(T);
    if (!ASC || ASC->HasMatchingGameplayTag(FGameplayTag::RequestGameplayTag(TEXT("State.Debuff.Dead")))) return false;
    const FVector Foot=T->GetActorLocation()-FVector(0,0,T->GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
    if (FVector::DistSquared2D(Foot,GetActorLocation())>FMath::Square(Radius)
        || FMath::Abs(Foot.Z-GetActorLocation().Z)>MaxGroundHeightDifference) return false;
    FCollisionQueryParams Q(SCENE_QUERY_STAT(BansheeRainTarget),false,this); Q.AddIgnoredActor(T); Q.AddIgnoredActor(GetOwner());
    return !GetWorld()->LineTraceTestByChannel(GetActorLocation()+FVector(0,0,60),Foot+FVector(0,0,60),ECC_Visibility,Q);
}
float UWHBansheeCursedRainComponent::CalculateArmSlow(float Seconds,float Interval,int32 LegLimit,int32 BodyLimit,float Base,float PerArm,float Maximum)
{
    const int32 Steps=FMath::FloorToInt(FMath::Max(0.f,Seconds)/FMath::Max(.2f,Interval));
    // 다리 팔은 한 개, 상체 팔은 첫 두 묶음에서 두 개씩 늘어나는 기존 연출과 맞춘다.
    const int32 Added=FMath::Min(FMath::Max(0,LegLimit-2),Steps)+FMath::Min(FMath::Clamp(BodyLimit,0,4),2*Steps);
    return FMath::Clamp(Base+Added*FMath::Max(0.f,PerArm),0.f,FMath::Clamp(Maximum,0.f,95.f));
}
void AWHBansheeCursedRain::UpdateTargets()
{
    TSet<TWeakObjectPtr<ACharacter>> Current;
    for (TActorIterator<ACharacter> It(GetWorld());It;++It) if (IsTargetInRange(*It)) Current.Add(*It);
    for (const auto& T : Targets) if (!Current.Contains(T) && T.IsValid()) { if (FirstHandPullSpeed > 0.f) UWHBansheePullComponent::ReleaseHand(T.Get(), this); UWHBansheeRainDebuffComponent::Leave(T.Get(),this); OnTargetExited.Broadcast(T.Get()); }
    for(auto It=TargetEnteredAt.CreateIterator();It;++It) if(!Current.Contains(It.Key())) It.RemoveCurrent();
    for (const auto& T : Current)
    {
        if (!Targets.Contains(T))
        {
            const double Entered = GetWorld()->GetTimeSeconds();
            TargetEnteredAt.Add(T, Entered);
            if (FirstHandPullSpeed > 0.f && T->IsPlayerControlled())
                UWHBansheePullComponent::RegisterHand(T.Get(), this, Entered + GraspArmInterval);
            OnTargetEntered.Broadcast(T.Get());
        }
        const float Slow=UWHBansheeCursedRainComponent::CalculateArmSlow(GetWorld()->GetTimeSeconds()-TargetEnteredAt.FindChecked(T),GraspArmInterval,MaxGraspArms,ExtraBodyGraspArms,MoveSlowPercent,SlowPerAdditionalArm,MaxMoveSlowPercent);
        // 감속이 강해지는 팔 추가 주기와 손자국 단계를 함께 올린다. BP 주기를 바꿔도 같은 시점에 적용된다.
        const int32 Stage=FMath::Clamp(1+FMath::FloorToInt((GetWorld()->GetTimeSeconds()-TargetEnteredAt.FindChecked(T))/FMath::Max(.2f,GraspArmInterval)),1,3);
        UWHBansheeRainDebuffComponent::Apply(T.Get(),this,Slow,DamageTakenIncreasePercent,DebuffLingerDuration,bBlockJump,VisionDarkness,Stage,HandprintCounts,HandprintStyle);
        OnTargetPulse.Broadcast(T.Get());
    }
    Targets=MoveTemp(Current);
}
void AWHBansheeCursedRain::EndPlay(const EEndPlayReason::Type Reason)
{
    // 시간 종료·시전자 사망·시전 취소 때 남은 효과를 회수할 수 있도록 이탈 알림을 보낸다.
    if (HasAuthority()) for (const auto& T : Targets) if (T.IsValid()) { if (FirstHandPullSpeed > 0.f) UWHBansheePullComponent::ReleaseHand(T.Get(), this); UWHBansheeRainDebuffComponent::Leave(T.Get(),this); OnTargetExited.Broadcast(T.Get()); }
    Targets.Empty();TargetEnteredAt.Empty(); Super::EndPlay(Reason);
}
void AWHBansheeCursedRain::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(AWHBansheeCursedRain,FirstHandPullSpeed);
    DOREPLIFETIME(AWHBansheeCursedRain,Radius); DOREPLIFETIME(AWHBansheeCursedRain,Duration); DOREPLIFETIME(AWHBansheeCursedRain,StartedAt);
    DOREPLIFETIME(AWHBansheeCursedRain,MaxGraspArms); DOREPLIFETIME(AWHBansheeCursedRain,GraspArmInterval); DOREPLIFETIME(AWHBansheeCursedRain,ExtraBodyGraspArms);
}

// 각 화면에서 본 위치를 따라가는 연출만 만든다. 전용 서버에는 메시를 만들지 않는다.
bool AWHBansheeCursedRain::IsWrapLifetimeActive() const
{
    if (IsActorBeingDestroyed()||StartedAt<0.) return false;
    const auto* GS=GetWorld()->GetGameState();
    const double Now=GS?GS->GetServerWorldTimeSeconds():GetWorld()->GetTimeSeconds();
    return Now-StartedAt<Duration;
}
bool AWHBansheeCursedRain::IsLegWrapActiveFor(ACharacter* T) const
{
    return IsWrapLifetimeActive()&&IsValid(T)&&T->IsPlayerControlled()&&IsTargetInRange(T);
}
void AWHBansheeCursedRain::UpdateLegWraps()
{
    for(auto It=LegWraps.CreateIterator();It;++It) if (!It.Key().IsValid()||!It.Value().IsValid()||It.Value()->IsReleasing()) It.RemoveCurrent();
    for(TActorIterator<ACharacter> It(GetWorld());It;++It)
    {
        ACharacter* Character=*It;
        if (!IsLegWrapActiveFor(Character)||LegWraps.Contains(Character)) continue;
        if (FirstHandPullSpeed > 0.f && !UWHBansheePullComponent::FindHand(Character, this)) continue;
        FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        P.ObjectFlags|=RF_Transient;
        auto* Wrap=GetWorld()->SpawnActor<AWHBansheeRainLegWrap>(P);
        if (Wrap && Wrap->Initialize(this,Character)) LegWraps.Add(Character,Wrap);
        else if (Wrap) Wrap->Destroy();
    }
}

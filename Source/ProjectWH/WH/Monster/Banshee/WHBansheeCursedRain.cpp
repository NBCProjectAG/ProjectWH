#include "WHBansheeCursedRain.h"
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
#include "GameFramework/GameStateBase.h"
#include "Net/UnrealNetwork.h"
#include "UObject/ConstructorHelpers.h"

UWHBansheeCursedRainComponent::UWHBansheeCursedRainComponent()
{
    RainClass = AWHBansheeCursedRain::StaticClass();
}
bool UWHBansheeCursedRainComponent::CanCast(const AWHMonsterCharacterBase* M, const AActor* T) const
{
    if (!bEnabled || !M || M->IsDead() || !IsValid(T) || !CastMontage || !RainClass
        || ActiveRain.IsValid() || M->GetWorld()->GetTimeSeconds() < NextCastTime) return false;
    const auto* ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(T);
    if (!ASC || ASC->HasMatchingGameplayTag(FGameplayTag::RequestGameplayTag(TEXT("State.Debuff.Dead")))) return false;
    if (FVector::Dist2D(M->GetActorLocation(), T->GetActorLocation()) > CastRange) return false;
    FCollisionQueryParams Q(SCENE_QUERY_STAT(BansheeRainCast), false, M); Q.AddIgnoredActor(T);
    return !M->GetWorld()->LineTraceTestByChannel(M->GetActorLocation(), T->GetActorLocation(), ECC_Visibility, Q);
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
    for (int32 I=0; I<16; ++I)
    {
        const FString N = FString::Printf(TEXT("MI_CursedRain_Hand_%02d"),I);
        ConstructorHelpers::FObjectFinder<UMaterialInterface> Mat(*(TEXT("/Game/WH/Monster/VFX/Banshee/CursedRain/")+N+TEXT(".")+N));
        const float Angle=I*2.399963f, R=65.f+270.f*FMath::Sqrt((I+.5f)/16.f), H=130.f+(I%4)*15.f;
        Add(FString::Printf(TEXT("Hand_%02d"),I),Mat.Object,FVector(R*FMath::Cos(Angle),R*FMath::Sin(Angle),H/2+2),FRotator(0,I*137.5f,90),FVector(H*.71f/100,H/100,1));
    }
    for (int32 I=0; I<9; ++I)
    {
        const FString N = FString::Printf(TEXT("MI_CursedRain_Drops_%02d"),I);
        ConstructorHelpers::FObjectFinder<UMaterialInterface> Mat(*(TEXT("/Game/WH/Monster/VFX/Banshee/CursedRain/")+N+TEXT(".")+N));
        const float Y=(I-4)*78.f, Width=2*FMath::Sqrt(390.f*390.f-Y*Y);
        Add(FString::Printf(TEXT("Rain_%02d"),I),Mat.Object,FVector(0,Y,215),FRotator(0,0,90),FVector(Width/100,4.2f,1));
    }
}
void AWHBansheeCursedRain::Initialize(const UWHBansheeCursedRainComponent* S)
{
    Radius=FMath::Max(50.f,S->Radius); Duration=FMath::Max(1.f,S->Duration);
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
void AWHBansheeCursedRain::UpdateTargets()
{
    TSet<TWeakObjectPtr<ACharacter>> Current;
    for (TActorIterator<ACharacter> It(GetWorld());It;++It) if (IsTargetInRange(*It)) Current.Add(*It);
    for (const auto& T : Targets) if (!Current.Contains(T) && T.IsValid()) OnTargetExited.Broadcast(T.Get());
    for (const auto& T : Current)
    {
        if (!Targets.Contains(T)) OnTargetEntered.Broadcast(T.Get());
        OnTargetPulse.Broadcast(T.Get());
    }
    Targets=MoveTemp(Current);
}
void AWHBansheeCursedRain::EndPlay(const EEndPlayReason::Type Reason)
{
    // 시간 종료·시전자 사망·시전 취소 때 남은 효과를 회수할 수 있도록 이탈 알림을 보낸다.
    if (HasAuthority()) for (const auto& T : Targets) if (T.IsValid()) OnTargetExited.Broadcast(T.Get());
    Targets.Empty(); Super::EndPlay(Reason);
}
void AWHBansheeCursedRain::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(AWHBansheeCursedRain,Radius); DOREPLIFETIME(AWHBansheeCursedRain,Duration); DOREPLIFETIME(AWHBansheeCursedRain,StartedAt);
}

#include "WHChampionLandingShockwave.h"
#include "Components/DecalComponent.h"
#include "Components/CapsuleComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "GameFramework/Character.h"
#include "GameFramework/GameStateBase.h"
#include "AbilitySystemGlobals.h"
#include "AbilitySystemComponent.h"
#include "WH/Combat/WHCombatStatics.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Net/UnrealNetwork.h"
#include "UObject/ConstructorHelpers.h"
AWHChampionLandingShockwave::AWHChampionLandingShockwave()
{
    bReplicates=true; bAlwaysRelevant=true; PrimaryActorTick.bCanEverTick=true;
    Ring=CreateDefaultSubobject<UDecalComponent>(TEXT("LandingShockwave"));SetRootComponent(Ring);Ring->FadeScreenSize=0.f;
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Mat(TEXT("/Game/WH/Monster/VFX/Champion/M_ChampionLandingShockwave.M_ChampionLandingShockwave"));
    WaveMaterial=Mat.Object;
}
void AWHChampionLandingShockwave::InitializeWave(float InRadius,float InTravelTime,float InStaggerTime)
{
    Radius=FMath::Max(0.f,InRadius);TravelTime=FMath::Max(.05f,InTravelTime);StaggerTime=FMath::Max(0.f,InStaggerTime);
    const auto* GS=GetWorld()->GetGameState();StartedAt=GS ? GS->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
    SetLifeSpan(TravelTime+.25f);
}
void AWHChampionLandingShockwave::BeginPlay()
{
    Super::BeginPlay();
    if(GetNetMode()!=NM_DedicatedServer && WaveMaterial)
    { Material=UMaterialInstanceDynamic::Create(WaveMaterial,this);Ring->SetDecalMaterial(Material); }
    Ring->DecalSize=FVector(30,1,1);
}
void AWHChampionLandingShockwave::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    const auto* GS=GetWorld()->GetGameState();const double Now=GS ? GS->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
    if(StartedAt<=0.)return;
    const float Age=FMath::Max(0.f,float(Now-StartedAt));const float CurrentRadius=Radius*FMath::Clamp(Age/TravelTime,0.f,1.f);
    Ring->DecalSize=FVector(30,FMath::Max(1.f,CurrentRadius),FMath::Max(1.f,CurrentRadius));Ring->MarkRenderStateDirty();
    if(Material)Material->SetScalarParameterValue(TEXT("WaveOpacity"),FMath::Clamp((TravelTime+.15f-Age)/.15f,0.f,1.f));
    if(!HasAuthority() || PreviousRadius>=Radius)return;
    for(TActorIterator<ACharacter> It(GetWorld());It;++It)
    {
        ACharacter* V=*It;if(!V->IsPlayerControlled() || Processed.Contains(V))continue;
        const FVector P=V->GetActorLocation();const float R=V->GetCapsuleComponent()->GetScaledCapsuleRadius();
        const float D=FVector::Dist2D(P,GetActorLocation());
        if(D-R>CurrentRadius || D+R<PreviousRadius)continue;
        Processed.Add(V);
        // 지상 충격파이므로 높은 공중의 상대·벽 뒤의 상대는 통과. 피해 효과는 생성하지 않음
        if(FMath::Abs(P.Z-V->GetCapsuleComponent()->GetScaledCapsuleHalfHeight()-GetActorLocation().Z)>80.f)continue;
        auto* ASC=UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(V);
        if(!ASC || FWHCombatStatics::IsInvulnerable(ASC) || ASC->HasMatchingGameplayTag(FGameplayTag::RequestGameplayTag(TEXT("State.Debuff.Dead"))))continue;
        FCollisionQueryParams Q(SCENE_QUERY_STAT(ChampionShockwave),false,GetOwner());Q.AddIgnoredActor(V);Q.AddIgnoredActor(this);
        if(GetWorld()->LineTraceTestByChannel(GetActorLocation()+FVector(0,0,20),P,ECC_Visibility,Q))continue;
        if(StaggerTime>0.f && FWHCombatStatics::ApplyStagger(GetOwner(),ASC,StaggerTime,1))
        {
            // 플레이어가 이미 보유한 피격 능력으로 반응. 플레이어 코드나 BP는 수정하지 않음
            const auto Event=FGameplayTag::RequestGameplayTag(TEXT("Event.HitReact"));
            FGameplayEventData Data;Data.EventTag=Event;Data.Instigator=GetOwner();Data.Target=V;Data.EventMagnitude=0.f;
            ASC->HandleGameplayEvent(Event,&Data);
            UE_LOG(LogTemp,Log,TEXT("[ChampionShockwave] Stagger only: %s"),*V->GetName());
        }
    }
    PreviousRadius=CurrentRadius;
}
void AWHChampionLandingShockwave::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps)const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(AWHChampionLandingShockwave,Radius);DOREPLIFETIME(AWHChampionLandingShockwave,TravelTime);DOREPLIFETIME(AWHChampionLandingShockwave,StartedAt);
}

#include "WHChampionLandingShockwave.h"
#include "WH/Monster/Boss/Shared/WHBossFallingRock.h"
#include "WH/Monster/Boss/Shared/WHChampionArena.h"
#include "WH/Monster/WHMonsterCharacterBase.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameplayEffect.h"
#include "Components/DecalComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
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
    WaveMesh=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("GroundWave"));
    DustMesh=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("GroundDust"));
    Debris=CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("GroundDebris"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Mesh(TEXT("/Game/WH/Monster/VFX/Champion/SM_ChampionGroundWave.SM_ChampionGroundWave"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Red(TEXT("/Game/WH/Monster/VFX/Champion/M_ChampionGroundWave.M_ChampionGroundWave"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Dust(TEXT("/Game/WH/Monster/VFX/Champion/M_ChampionGroundWaveDust.M_ChampionGroundWaveDust"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> DustShape(TEXT("/Game/WH/Monster/VFX/Champion/SM_ChampionGroundDust.SM_ChampionGroundDust"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Rock(TEXT("/Game/WH/Monster/VFX/Champion/SM_ChampionGroundRock.SM_ChampionGroundRock"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> RockMat(TEXT("/Game/WH/Monster/VFX/Champion/M_ChampionGroundDebris.M_ChampionGroundDebris"));
    for(UStaticMeshComponent* Part : { WaveMesh.Get(), DustMesh.Get(), static_cast<UStaticMeshComponent*>(Debris.Get()) })
    {
        Part->SetupAttachment(Ring);
        // 경고 데칼 생성 방향(-90도)을 상속하면 파도가 세워지므로 회전·스케일은 월드 기준으로 유지
        Part->SetAbsolute(false,true,true);
        Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Part->SetGenerateOverlapEvents(false);
        Part->SetCanEverAffectNavigation(false);
        Part->SetCastShadow(false);
    }
    WaveMesh->SetStaticMesh(Mesh.Object);WaveMesh->SetMaterial(0,Red.Object);
    DustMesh->SetStaticMesh(DustShape.Object);DustMesh->SetMaterial(0,Dust.Object);
    Debris->SetStaticMesh(Rock.Object);Debris->SetMaterial(0,RockMat.Object);
    WaveMesh->SetBoundsScale(2.f);DustMesh->SetBoundsScale(2.f);
}
void AWHChampionLandingShockwave::InitializeWave(float InRadius,float InTravelTime,float InStaggerTime)
{
    Radius=FMath::Max(0.f,InRadius);TravelTime=FMath::Max(.05f,InTravelTime);StaggerTime=FMath::Max(0.f,InStaggerTime);
    const auto* GS=GetWorld()->GetGameState();StartedAt=GS ? GS->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
    SetLifeSpan(TravelTime+1.2f);
}
void AWHChampionLandingShockwave::BeginPlay()
{
    Super::BeginPlay();
    if(GetNetMode()!=NM_DedicatedServer && WaveMaterial)
    { Material=UMaterialInstanceDynamic::Create(WaveMaterial,this);Ring->SetDecalMaterial(Material); }
    Ring->SetVisibility(false);
    if(GetNetMode()!=NM_DedicatedServer)
    {
        WaveMID=WaveMesh->CreateDynamicMaterialInstance(0);
        DustMID=DustMesh->CreateDynamicMaterialInstance(0);
        for(int32 I=0;I<DebrisCount;++I)Debris->AddInstance(FTransform(FQuat::Identity,FVector::ZeroVector,FVector::ZeroVector));
    }
    UpdateWaveVisuals(0.f,0.f);
    Ring->DecalSize=FVector(30,1,1);
}
void AWHChampionLandingShockwave::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (HasAuthority() && DamageSpec.IsValid())
    {
        const auto* OwnerMonster=Cast<AWHMonsterCharacterBase>(GetOwner());
        if (!OwnerMonster || OwnerMonster->IsDead() || !DamageArena.IsValid()) { Destroy(); return; }
    }
    const auto* GS=GetWorld()->GetGameState();const double Now=GS ? GS->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
    if(StartedAt<=0.)return;
    const float Age=FMath::Max(0.f,float(Now-StartedAt));const float CurrentRadius=Radius*FMath::Clamp(Age/TravelTime,0.f,1.f);
    Ring->DecalSize=FVector(30,FMath::Max(1.f,CurrentRadius),FMath::Max(1.f,CurrentRadius));Ring->MarkRenderStateDirty();
    if(Material)Material->SetScalarParameterValue(TEXT("WaveOpacity"),FMath::Clamp((TravelTime+.15f-Age)/.15f,0.f,1.f));
    UpdateWaveVisuals(Age,CurrentRadius);
    if(!HasAuthority() || PreviousRadius>=Radius)return;
    if (DamageSpec.IsValid()) AWHBossFallingRock::BreakInWave(GetOwner(),GetActorLocation(),PreviousRadius,CurrentRadius);
    for(TActorIterator<ACharacter> It(GetWorld());It;++It)
    {
        ACharacter* V=*It;if(!V->IsPlayerControlled() || Processed.Contains(V))continue;
        const FVector P=V->GetActorLocation();const float R=V->GetCapsuleComponent()->GetScaledCapsuleRadius();
        const float D=FVector::Dist2D(P,GetActorLocation());
        if(!CrossesFront(D,R,PreviousRadius,CurrentRadius))continue;
        Processed.Add(V);
        if(DamageSpec.IsValid())
        {
            if(!DamageArena->ContainsLocation(P))continue;
            // 점프 판정은 파동 중심의 높이가 아니라 상대 발밑 지면 기준. 경사면에서도 동일하게 동작.
            FCollisionQueryParams GroundQuery(SCENE_QUERY_STAT(TripleStompGround),false,V);
            for(TActorIterator<ACharacter> Other(GetWorld());Other;++Other)GroundQuery.AddIgnoredActor(*Other);
            FHitResult Ground;
            const float FootZ=P.Z-V->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
            if(GetWorld()->LineTraceSingleByChannel(Ground,P,P-FVector(0,0,2000),ECC_Visibility,GroundQuery)
                && FootZ-Ground.ImpactPoint.Z>=JumpClearance)continue;
        }
        // 지상 충격파이므로 높은 공중의 상대·벽 뒤의 상대는 통과. 피해 효과는 생성하지 않음
        if(!DamageSpec.IsValid() && FMath::Abs(P.Z-V->GetCapsuleComponent()->GetScaledCapsuleHalfHeight()-GetActorLocation().Z)>80.f)continue;
        auto* ASC=UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(V);
        if(!ASC || FWHCombatStatics::IsInvulnerable(ASC) || ASC->HasMatchingGameplayTag(FGameplayTag::RequestGameplayTag(TEXT("State.Debuff.Dead"))))continue;
        FCollisionQueryParams Q(SCENE_QUERY_STAT(ChampionShockwave),false,GetOwner());Q.AddIgnoredActor(V);Q.AddIgnoredActor(this);
        if(!DamageSpec.IsValid() && GetWorld()->LineTraceTestByChannel(GetActorLocation()+FVector(0,0,20),P,ECC_Visibility,Q))continue;
        if(DamageSpec.IsValid())
        {
            // 방 안 지면 전체를 타고 오는 기술. 엄폐물로 막지 않고 점프·회피 무적으로 통과.
            FGameplayEffectSpec HitSpec(*DamageSpec.Data.Get());
            HitSpec.SetContext(DamageSpec.Data->GetContext().Duplicate());
            HitSpec.GetContext().AddHitResult(FHitResult(V,V->GetCapsuleComponent(),P,FVector::UpVector),true);
            ASC->ApplyGameplayEffectSpecToSelf(HitSpec);
            UE_LOG(LogTemp,Log,TEXT("[ChampionTripleStomp] Wave hit: %s"),*V->GetName());
        }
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
    DOREPLIFETIME(AWHChampionLandingShockwave,VisualStrength);
    DOREPLIFETIME(AWHChampionLandingShockwave,Radius);DOREPLIFETIME(AWHChampionLandingShockwave,TravelTime);DOREPLIFETIME(AWHChampionLandingShockwave,StartedAt);
}

void AWHChampionLandingShockwave::UpdateWaveVisuals(float Age,float CurrentRadius)
{
    if(GetNetMode()==NM_DedicatedServer)return;
    // 바깥 경계가 판정 위치. 옅은 압력 파도 뒤에서 높이 약 120~200cm의 먼지 덩어리가 솟음
    const float Fade=FMath::Clamp((TravelTime+.15f-Age)/.15f,0.f,1.f);
    const float Scale=FMath::Max(.001f,CurrentRadius/100.f);
    WaveMesh->SetWorldRotation(FRotator::ZeroRotator);
    DustMesh->SetWorldRotation(FRotator::ZeroRotator);
    Debris->SetWorldRotation(FRotator::ZeroRotator);
    WaveMesh->SetWorldScale3D(FVector(Scale,Scale,1.f));
    DustMesh->SetWorldScale3D(FVector(Scale,Scale,3.2f*VisualStrength*FMath::Clamp(CurrentRadius/200.f,.05f,1.f)));
    if(WaveMID)WaveMID->SetScalarParameterValue(TEXT("WaveOpacity"),Fade);
    if(DustMID)
    {
        DustMID->SetScalarParameterValue(TEXT("WaveOpacity"),FMath::Clamp((TravelTime+.75f-Age)/.75f,0.f,1.f));
        // 연기 카드가 시점을 향하도록 실제 확장 스케일 전달. 교차 판의 모서리가 보이지 않게 함
        DustMID->SetScalarParameterValue(TEXT("WaveScale"),Scale);
    }
    // 각 파편마다 도착 반경을 달리해 바깥으로 번지는 지면 충격을 표현
    FRandomStream Random(73421);
    for(int32 I=0;I<DebrisCount;++I)
    {
        const float Angle=Random.FRandRange(0.f,2.f*PI);
        const float Fraction=Random.FRandRange(.15f,.97f);
        const float Speed=Random.FRandRange(100.f,260.f);
        const float Up=Random.FRandRange(300.f,500.f);
        // 네 개 중 하나는 큰 돌. 나머지는 잔파편으로 섞어 원거리에서도 지면 충격이 보이게 함
        const float Size=Random.FRandRange(.08f,.16f)*(I%4==0 ? 2.2f : 1.f)*VisualStrength;
        const float T=Age-Fraction*TravelTime;
        const float Life=1.05f;
        FVector Pos=FVector::ZeroVector;FVector S=FVector::ZeroVector;
        if(T>=0.f && T<Life)
        {
            const FVector Dir(FMath::Cos(Angle),FMath::Sin(Angle),0.f);
            Pos=Dir*(Radius*Fraction+Speed*T);
            Pos.Z=FMath::Max(0.f,Up*T-490.f*T*T)+Size*25.f;
            S=FVector(Size,Size*.7f,Size*.55f)*FMath::Clamp((Life-T)/.25f,0.f,1.f);
        }
        Debris->UpdateInstanceTransform(I,FTransform(FRotator(T*180.f,I*47.f,T*90.f),Pos,S),false,I==DebrisCount-1,true);
    }
}

void AWHChampionLandingShockwave::ConfigureDamage(const FGameplayEffectSpecHandle& Spec,AWHChampionArena* Arena,float Clearance,float Strength)
{
    DamageSpec=Spec;DamageArena=Arena;JumpClearance=FMath::Max(1.f,Clearance);VisualStrength=FMath::Clamp(Strength,.5f,2.f);
}
bool AWHChampionLandingShockwave::CrossesFront(float Distance,float CapsuleRadius,float Previous,float Current)
{
    return Distance-CapsuleRadius<=Current && Distance+CapsuleRadius>=Previous;
}

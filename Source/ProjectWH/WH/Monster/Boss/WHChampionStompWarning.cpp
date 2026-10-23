#include "WHChampionStompWarning.h"
#include "Components/DecalComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "GameFramework/GameStateBase.h"
#include "Engine/World.h"
#include "Net/UnrealNetwork.h"
#include "UObject/ConstructorHelpers.h"

AWHChampionStompWarning::AWHChampionStompWarning()
{
    bReplicates = true;
    bAlwaysRelevant = true;
    PrimaryActorTick.bCanEverTick = true;
    Circle = CreateDefaultSubobject<UDecalComponent>(TEXT("StompWarningCircle"));
    SetRootComponent(Circle);
    // 루트 회전은 생성 Transform에서 한 번만 적용. 여기서 더 돌리면 바닥 대신 옆으로 투영됨
    Circle->FadeScreenSize = 0.f;
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Material(
        TEXT("/Game/WH/Monster/VFX/Champion/M_ChampionStompWarning.M_ChampionStompWarning"));
    CircleMaterial = Material.Object;
}
void AWHChampionStompWarning::InitializeWarning(float InRadius, float Delay)
{
    Radius = FMath::Max(1.f, InRadius);
    const auto* State = GetWorld()->GetGameState();
    const double Now = State ? State->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
    ImpactServerTime = Now + FMath::Max(0.f, Delay);
    // 능력이 중간에 종료되더라도 경고가 바닥에 영구히 남지 않게 하는 안전장치
    SetLifeSpan(FMath::Max(.1f, Delay + .5f));
    ForceNetUpdate();
}
void AWHChampionStompWarning::BeginPlay()
{
    Super::BeginPlay();
    if (GetNetMode() != NM_DedicatedServer)
    {
        DynamicMaterial = UMaterialInstanceDynamic::Create(CircleMaterial, this);
        Circle->SetDecalMaterial(DynamicMaterial);
    }
    RefreshWarning();
}
void AWHChampionStompWarning::RefreshWarning()
{
    // UV 원의 바깥 반경 0.5가 이 월드 반경에 정확히 대응. 크기를 키우는 연출은 사용하지 않음
    Circle->DecalSize = FVector(30.f, Radius, Radius);
    Circle->MarkRenderStateDirty();
}
void AWHChampionStompWarning::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    const auto* State = GetWorld()->GetGameState();
    const double Now = State ? State->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
    if (ImpactServerTime <= 0.) return;
    const double Remaining = ImpactServerTime - Now;
    // 파괴 복제가 늦어도 클라이언트에서 타격 시각 이후에는 경고가 남지 않음
    Circle->SetVisibility(Remaining > 0.);
    if (DynamicMaterial)
    {
        const float Flash = 1.f - FMath::Clamp(static_cast<float>(Remaining / .22), 0.f, 1.f);
        DynamicMaterial->SetScalarParameterValue(TEXT("WarningBrightness"), 1.f + Flash * 1.2f);
    }
}
void AWHChampionStompWarning::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(AWHChampionStompWarning, Radius);
    DOREPLIFETIME(AWHChampionStompWarning, ImpactServerTime);
}

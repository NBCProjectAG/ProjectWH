#include "WHReaperCrescentFan.h"
#include "WHReaperFurrow.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/GameStateBase.h"
#include "Net/UnrealNetwork.h"
#include "AbilitySystemGlobals.h"
#include "AbilitySystemComponent.h"
#include "WH/Combat/WHCombatStatics.h"
#include "WH/PCG/RoomTraps/WHTrapDamageEffect.h"
#include "UObject/ConstructorHelpers.h"

AWHReaperCrescentFan::AWHReaperCrescentFan()
{
    bReplicates = true;
    bAlwaysRelevant = true;
    PrimaryActorTick.bCanEverTick = true;
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Origin")));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Mesh(TEXT("/Game/WH/Monster/VFX/Lich/CrescentWave/SM_LichCrescentWave.SM_LichCrescentWave"));
    const FName Names[] = {TEXT("Left"), TEXT("Center"), TEXT("Right")};
    for (FName Name : Names)
    {
        auto* Blade = CreateDefaultSubobject<UStaticMeshComponent>(Name);
        Blade->SetupAttachment(RootComponent);
        Blade->SetStaticMesh(Mesh.Object);
        Blade->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Blade->SetGenerateOverlapEvents(false);
        Blade->SetCanEverAffectNavigation(false);
        Blade->SetCastShadow(false);
        Blades.Add(Blade);
    }
}

void AWHReaperCrescentFan::BeginPlay()
{
    Super::BeginPlay();
    if (HasAuthority()) LaunchTime = GetWorld()->GetTimeSeconds();
    const FVector Forward = FRotator(0.f, GetActorRotation().Yaw, 0.f).Vector();
    for (int32 Index = 0; Index < Blades.Num(); ++Index)
    {
        const FVector Dir = Forward.RotateAngleAxis((Index - 1) * SpreadAngle, FVector::UpVector);
        Directions.Add(Dir);
        // Local X spans the two horns. Local -Y is the convex cutting edge.
        Blades[Index]->SetWorldRotation(FRotationMatrix::MakeFromXY(FVector::UpVector, -Dir).Rotator());
    }
    PositionBlades();
}

void AWHReaperCrescentFan::PositionBlades()
{
    FCollisionQueryParams Params(SCENE_QUERY_STAT(ReaperCrescentGround), false, this);
    Params.AddIgnoredActor(GetOwner());
    for (int32 Index = 0; Index < Blades.Num(); ++Index)
    {
        auto* Blade = Blades[Index].Get();
        if (SpentLanes & (1 << Index)) { Blade->SetVisibility(false); continue; }
        const FVector Previous = Blade->GetComponentLocation();
        FVector Point = GetActorLocation() + Directions[Index] * Distance;
        const float PreviousZ = Blade->GetComponentLocation().Z;
        FCollisionObjectQueryParams Types(ECC_WorldStatic);
        Types.AddObjectTypesToQuery(ECC_WorldDynamic);
        TArray<FHitResult> Hits;
        GetWorld()->LineTraceMultiByObjectType(Hits, FVector(Point.X, Point.Y, PreviousZ + 180.f),
            FVector(Point.X, Point.Y, PreviousZ - 1200.f), Types, Params);
        const FHitResult* Ground = Hits.FindByPredicate([](const FHitResult& Hit)
        {
            return Hit.ImpactNormal.Z > .55f && Hit.GetComponent() && Hit.GetActor() &&
                !Hit.GetActor()->IsA<APawn>() && Hit.GetComponent()->GetCollisionResponseToChannel(ECC_Pawn) == ECR_Block;
        });
        Blade->SetVisibility(Ground != nullptr);
        Point.Z = Ground ? Ground->ImpactPoint.Z : PreviousZ;
        Blade->SetWorldLocation(Point);
        if (HasAuthority() && Damage > 0.f && Distance > 0.f && Ground)
            SweepLane(Index, Previous, Point);
        if (GetNetMode() == NM_DedicatedServer || !Blade->IsVisible()) 
        {
            if (Furrows[Index].IsValid()) Furrows[Index]->BreakStrip();
            continue;
        }
        const float Edge = Blade->GetStaticMesh() ? -Blade->GetStaticMesh()->GetBoundingBox().Min.Y : 0.f;
        const FVector Tip = Point + Directions[Index]*Edge;
        Hits.Reset();
        GetWorld()->LineTraceMultiByObjectType(Hits,Tip+FVector::UpVector*180.f,Tip-FVector::UpVector*250.f,Types,Params);
        const FHitResult* Surface = Hits.FindByPredicate([](const FHitResult& Hit)
        {
            return Hit.ImpactNormal.Z > .55f && Hit.GetActor() && !Hit.GetActor()->IsA<APawn>() &&
                Hit.GetComponent() && Hit.GetComponent()->GetCollisionResponseToChannel(ECC_Pawn)==ECR_Block;
        });
        if (!Surface)
        {
            if (Furrows[Index].IsValid()) Furrows[Index]->BreakStrip();
            continue;
        }
        if (!Furrows[Index].IsValid())
            Furrows[Index] = GetWorld()->SpawnActor<AWHReaperFurrow>(Surface->ImpactPoint,FRotator::ZeroRotator);
        if (auto* Trail = Furrows[Index].Get())
            Trail->AddContact(Surface->ImpactPoint,Surface->ImpactNormal,Directions[Index]);
    }
}
void AWHReaperCrescentFan::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    const auto* State = GetWorld()->GetGameState();
    if (!State) return;
    if (HasAuthority() && Damage > 0.f)
    {
        auto* Source = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(GetOwner());
        if (!Source || Source->HasMatchingGameplayTag(FGameplayTag::RequestGameplayTag(TEXT("State.Debuff.Dead")))) { Destroy(); return; }
    }
    Distance = FMath::Clamp(float(State->GetServerWorldTimeSeconds()-LaunchTime)*Speed, 0.f, TravelDistance);
    PositionBlades();
    if (HasAuthority() && (Distance >= TravelDistance || SpentLanes == 7))
    {
        Destroy();
    }
}


void AWHReaperCrescentFan::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(AWHReaperCrescentFan, SpentLanes);
    DOREPLIFETIME_CONDITION(AWHReaperCrescentFan, LaunchTime, COND_InitialOnly);
}

void AWHReaperCrescentFan::SweepLane(int32 Index, const FVector& From, const FVector& To)
{
    const UStaticMesh* Mesh = Blades[Index]->GetStaticMesh();
    if (!Mesh) return;
    const FBox Box = Mesh->GetBoundingBox();
    const FVector Dir = Directions[Index];
    const float HalfHeight = FMath::Max(15.f, float(Box.Max.X)*.5f);
    const FVector Offset = Dir * (-Box.Min.Y) + FVector::UpVector*(HalfHeight+3.f);
    FCollisionQueryParams Query(SCENE_QUERY_STAT(ReaperFanHit), false, GetOwner());
    FCollisionObjectQueryParams Types(ECC_Pawn);
    Types.AddObjectTypesToQuery(ECC_WorldStatic);
    Types.AddObjectTypesToQuery(ECC_WorldDynamic);
    TArray<FHitResult> Hits;
    GetWorld()->SweepMultiByObjectType(Hits, From+Offset, To+Offset, FQuat::Identity, Types,
        FCollisionShape::MakeCapsule(12.f, HalfHeight), Query);
    for (const FHitResult& Hit : Hits)
    {
        APawn* Pawn = Cast<APawn>(Hit.GetActor());
        if (Pawn && !Pawn->IsPlayerControlled()) continue;
        if (!Pawn && (!Hit.GetComponent() || Hit.GetComponent()->GetCollisionResponseToChannel(ECC_Pawn)!=ECR_Block || Hit.ImpactNormal.Z>.55f)) continue;
        if (!Pawn)
        {
            SpentLanes |= (1 << Index);
            Blades[Index]->SetVisibility(false);
            ForceNetUpdate();
            break;
        }
        auto* Target = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Pawn);
        auto* Source = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(GetOwner());
        if (Pawn && Target && Source && !HitTargets.Contains(Pawn) && !FWHCombatStatics::IsInvulnerable(Target)
            && !Target->HasMatchingGameplayTag(FGameplayTag::RequestGameplayTag(TEXT("State.Debuff.Dead")))
            && !Target->HasMatchingGameplayTag(FGameplayTag::RequestGameplayTag(TEXT("State.Dodging"))))
        {
            HitTargets.Add(Pawn);
            auto Context = Source->MakeEffectContext();
            Context.AddInstigator(GetOwner(),this);
            FGameplayEffectSpec Spec(GetDefault<UWHTrapDamageEffect>(),Context,1.f);
            Spec.SetSetByCallerMagnitude(FGameplayTag::RequestGameplayTag(TEXT("Data.Trap.Damage")),Damage);
            Target->ApplyGameplayEffectSpecToSelf(Spec);
        }
    }
}

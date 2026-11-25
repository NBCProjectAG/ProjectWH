#include "WHMonsterWeaponHitbox.h"
#include "WH/Monster/Audio/WHMonsterAudioComponent.h"
#include "Engine/Blueprint.h"
#include "Engine/SimpleConstructionScript.h"
#include "Engine/SCS_Node.h"
#include "GameFramework/Character.h"
#include "Components/SkeletalMeshComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/World.h"
#include "WH/Monster/Boss/Shared/WHBossFallingRock.h"
#include "WH/Monster/Boss/Champion/WHChampionCombatComponent.h"

UWHMonsterWeaponHitbox::UWHMonsterWeaponHitbox()
{
    PrimaryComponentTick.bCanEverTick = true;
    PrimaryComponentTick.bStartWithTickEnabled = false;
    PrimaryComponentTick.TickGroup = TG_PostPhysics;
    SetCollisionEnabled(ECollisionEnabled::NoCollision);
    SetGenerateOverlapEvents(false);
    SetCanEverAffectNavigation(false);
    InitBoxExtent(FVector(55.f, 24.f, 12.f));
}

void UWHMonsterWeaponHitbox::BeginPlay()
{
    Super::BeginPlay();
    // 본과 검 위치가 갱신된 다음 판정. 화면 밖에 있어도 서버의 검 위치는 갱신
    if (auto* Character = Cast<ACharacter>(GetOwner()))
    {
        AddTickPrerequisiteComponent(Character->GetMesh());
        if (GetOwner()->HasAuthority())
            Character->GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
    }
}

void UWHMonsterWeaponHitbox::BeginAttack()
{
    CloseWindow();
    bAttackActive = GetOwner() && GetOwner()->HasAuthority();
}

void UWHMonsterWeaponHitbox::EndAttack()
{
    CloseWindow();
    bAttackActive = false;
    RepeatHitInterval = 0.f;
}

void UWHMonsterWeaponHitbox::OpenWindow()
{
    if (!GetOwner()->HasAuthority() || !bAttackActive) return;
    HitActors.Reset();
    LastContactTimes.Reset();WindowElapsed=0.;
    // 실제 공격 구간이 열릴 때 기합. 발차기와 돌진은 제외한다.
    if (HitboxId==TEXT("Weapon")) UWHMonsterAudioComponent::Emit(GetOwner(),TEXT("AttackGrunt"),GetOwner()->GetActorLocation());
    bWindowOpen = true;
    bHasPreviousTransform = false;
    SetComponentTickEnabled(true);
}

void UWHMonsterWeaponHitbox::CloseWindow()
{
    bWindowOpen = false;
    bHasPreviousTransform = false;
    HitActors.Reset();
    LastContactTimes.Reset();WindowElapsed=0.;
    SetComponentTickEnabled(false);
}

void UWHMonsterWeaponHitbox::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
    Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
    if (!bWindowOpen || !GetOwner()->HasAuthority() || !bAttackActive)
    {
        CloseWindow();
        return;
    }
    WindowElapsed += FMath::Max(0.f,DeltaTime);
    const FTransform Current = GetComponentTransform();
    if (!bHasPreviousTransform) PreviousTransform = Current;
    const FVector Extent = GetScaledBoxExtent();
    // 빠른 횡베기도 프레임 사이를 빠뜨리지 않도록 이동과 회전을 나눠서 검사
    const float Angle = PreviousTransform.GetRotation().AngularDistance(Current.GetRotation());
    const int32 Steps = FMath::Clamp(FMath::CeilToInt(Angle / FMath::DegreesToRadians(5.f)), 1, 36);
    FCollisionQueryParams Query(SCENE_QUERY_STAT(MonsterWeapon), false, GetOwner());
    FCollisionObjectQueryParams Objects(ECC_Pawn);
    // 보스의 공격 구간에서만 새 보스방 낙석도 검사한다. 일반 몬스터의 판정 대상은 그대로다.
    const bool bBossAttack = GetOwner()->FindComponentByClass<UWHChampionCombatComponent>() != nullptr;
    if (bBossAttack)
    {
        Objects.AddObjectTypesToQuery(ECC_WorldStatic);
        Objects.AddObjectTypesToQuery(ECC_WorldDynamic);
    }
    FVector From = PreviousTransform.GetLocation();
    for (int32 Step = 1; Step <= Steps && bWindowOpen; ++Step)
    {
        const float Alpha = static_cast<float>(Step) / Steps;
        const FVector To = FMath::Lerp(PreviousTransform.GetLocation(), Current.GetLocation(), Alpha);
        const FQuat Rotation = FQuat::Slerp(PreviousTransform.GetRotation(), Current.GetRotation(), Alpha);
        TArray<FHitResult> Hits;
        GetWorld()->SweepMultiByObjectType(Hits, From, To, Rotation, Objects, FCollisionShape::MakeBox(Extent), Query);
        for (const FHitResult& Hit : Hits)
        {
            if (bBossAttack)
            {
                if (auto* Rock = Cast<AWHBossFallingRock>(Hit.GetActor()))
                {
                    if (!HitActors.Contains(Rock))
                    {
                        HitActors.Add(Rock);
                        Rock->NotifyAttackHit(GetOwner(),Hit.ImpactPoint,GetOwner()->GetActorForwardVector());
                    }
                    continue;
                }
            }
            auto* Pawn = Cast<APawn>(Hit.GetActor());
            if (!IsValid(Pawn) || (bOnlyPlayerTargets && !Pawn->IsPlayerControlled())) continue;
            if (HitActors.Contains(Pawn) && (RepeatHitInterval<=0.f || WindowElapsed-LastContactTimes.FindRef(Pawn)<FMath::Max(.1f,RepeatHitInterval))) continue;
            // 같은 타격 구간에서는 회피 무적으로 막아도 다시 판정하지 않음
            HitActors.Add(Pawn);
            LastContactTimes.Add(Pawn,WindowElapsed);
            OnWeaponContact.Broadcast(Hit);
            if (!bWindowOpen) break;
        }
        From = To;
    }
    if (bDrawHitbox) DrawDebugBox(GetWorld(), Current.GetLocation(), Extent, Current.GetRotation(), FColor::Green, false, .05f);
    PreviousTransform = Current;
    bHasPreviousTransform = true;
}

bool UWHMonsterWeaponHitbox::SetBlueprintSocket(UBlueprint* Blueprint,FName ComponentName,FName SocketName)
{
#if WITH_EDITOR
    if(!Blueprint || !Blueprint->SimpleConstructionScript)return false;
    for(auto* Node:Blueprint->SimpleConstructionScript->GetAllNodes())
        if(Node && Node->GetVariableName()==ComponentName)
        {
            Node->Modify();Node->AttachToName=SocketName;Blueprint->MarkPackageDirty();return true;
        }
#endif
    return false;
}

// WHRoomLightEffectComponent.cpp

#include "WHRoomLightEffectComponent.h"

#include "AbilitySystemBlueprintLibrary.h"
#include "AbilitySystemComponent.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerState.h"
#include "GameplayEffect.h"
#include "WH/PCG/Orb/WHRoomLightOrb.h"
#include "WH/PCG/WHRoomComponent.h"

UWHRoomLightEffectComponent::UWHRoomLightEffectComponent()
{
    PrimaryComponentTick.bCanEverTick = true;
    PrimaryComponentTick.bStartWithTickEnabled = false;
}

void UWHRoomLightEffectComponent::BeginPlay()
{
    Super::BeginPlay();

    AActor* Owner = GetOwner();

    if (Owner && Owner->HasAuthority())
    {
        // 구슬 위치가 갱신된 뒤 효과를 검사한다.
        AddTickPrerequisiteActor(Owner);
        SetComponentTickInterval(
            FMath::Max(0.05f, CheckInterval));
        SetComponentTickEnabled(true);
        UpdateEffects();
    }
}

void UWHRoomLightEffectComponent::TickComponent(
    float DeltaTime,
    ELevelTick TickType,
    FActorComponentTickFunction* ThisTickFunction)
{
    Super::TickComponent(
        DeltaTime, TickType, ThisTickFunction);

    UpdateEffects();
}

void UWHRoomLightEffectComponent::EndPlay(
    const EEndPlayReason::Type EndPlayReason)
{
    SetComponentTickEnabled(false);

    if (UWHRoomComponent* Room = CachedRoom.Get())
    {
        Room->OnRoomStateChanged.RemoveAll(this);
    }

    RemoveAllEffects();

    Super::EndPlay(EndPlayReason);
}

void UWHRoomLightEffectComponent::HandleRoomStateChanged(
    UWHRoomComponent* Room)
{
    UpdateEffects();
}

bool UWHRoomLightEffectComponent::ValidateRule(
    int32 RuleIndex)
{
    const FWHLightOrbEffectRule& Rule =
        EffectRules[RuleIndex];

    auto Fail = [&](const TCHAR* Reason)
    {
        if (!ReportedInvalidRules.Contains(RuleIndex))
        {
            ReportedInvalidRules.Add(RuleIndex);

            UE_LOG(LogTemp, Error,
                TEXT("[WHLightOrbEffects] %s Rule[%d]: %s"),
                *GetNameSafe(GetOwner()),
                RuleIndex,
                Reason);
        }

        return false;
    };

    if (!Rule.EffectClass)
    {
        return Fail(TEXT("Effect Class is not assigned."));
    }

    const UGameplayEffect* Effect =
        Rule.EffectClass->GetDefaultObject<UGameplayEffect>();

    if (Effect->DurationPolicy
        != EGameplayEffectDurationType::Infinite)
    {
        return Fail(TEXT(
            "Use an Infinite effect for range-based rules."));
    }

    // 다른 구슬이나 장비 효과와 핸들을 공유하지 않도록 한다.
    if (Effect->StackingType
        != EGameplayEffectStackingType::None)
    {
        return Fail(TEXT(
            "Use Stacking Type None for independent cleanup."));
    }

    for (const auto& Pair : Rule.SetByCallerMagnitudes)
    {
        if (!Pair.Key.IsValid()
            || !FMath::IsFinite(Pair.Value))
        {
            return Fail(TEXT(
                "SetByCaller contains an invalid tag or value."));
        }
    }

    // 필수 수치가 빠져서 의도하지 않은 0이 적용되는 것을 막는다.
    for (const FGameplayModifierInfo& Modifier :
        Effect->Modifiers)
    {
        const FGameplayEffectModifierMagnitude& Magnitude =
            Modifier.ModifierMagnitude;

        if (Magnitude.GetMagnitudeCalculationType()
            != EGameplayEffectMagnitudeCalculation::SetByCaller)
        {
            continue;
        }

        const FSetByCallerFloat& Caller =
            Magnitude.GetSetByCallerFloat();

        if (!Caller.DataTag.IsValid()
            || !Rule.SetByCallerMagnitudes.Contains(
                Caller.DataTag))
        {
            return Fail(TEXT(
                "A required SetByCaller Data Tag is missing."));
        }
    }

    return true;
}

void UWHRoomLightEffectComponent::UpdateEffects()
{
    AWHRoomLightOrb* Orb =
        Cast<AWHRoomLightOrb>(GetOwner());

    if (!Orb || !Orb->HasAuthority())
    {
        return;
    }

    AActor* ParentRoom = Orb->GetParentActor();

    UWHRoomComponent* Room = ParentRoom
        ? ParentRoom->FindComponentByClass<UWHRoomComponent>()
        : nullptr;

    if (CachedRoom.Get() != Room)
    {
        if (UWHRoomComponent* Previous = CachedRoom.Get())
        {
            Previous->OnRoomStateChanged.RemoveAll(this);
        }

        RemoveAllEffects();
        CachedRoom = Room;

        if (Room)
        {
            Room->OnRoomStateChanged.AddUObject(
                this,
                &UWHRoomLightEffectComponent::
                    HandleRoomStateChanged);
        }
    }

    if (!bEnabled || !Room
        || (bOnlyWhileRoomActive
            && Room->GetRoomState()
                != EWHRoomStateType::Active))
    {
        RemoveAllEffects();
        return;
    }

    const FVector Origin = Orb->GetOrbWorldLocation();

    TArray<FWHLightOrbAppliedEffect> DesiredEffects;
    TSet<TWeakObjectPtr<UAbilitySystemComponent>>
        CurrentTargets;

    auto CollectTarget = [&](
        AActor* TargetActor,
        EWHLightOrbEffectTarget TargetType)
    {
        if (!IsValid(TargetActor))
        {
            return;
        }

        UAbilitySystemComponent* ASC =
            UAbilitySystemBlueprintLibrary::
                GetAbilitySystemComponent(TargetActor);

        if (!IsValid(ASC))
        {
            return;
        }

        const TWeakObjectPtr<UAbilitySystemComponent>
            TargetKey(ASC);

        CurrentTargets.Add(TargetKey);

        const bool* PreviousInside =
            InsideStates.Find(TargetKey);

        const float Radius =
            FMath::Max(1.f, EffectRadius)
            + ((PreviousInside && *PreviousInside)
                ? FMath::Max(0.f, BoundaryMargin)
                : 0.f);

        const bool bInside =
            FVector::DistSquared(
                Origin, TargetActor->GetActorLocation())
            <= FMath::Square(Radius);

        InsideStates.Add(TargetKey, bInside);

        for (int32 Index = 0;
            Index < EffectRules.Num(); ++Index)
        {
            const FWHLightOrbEffectRule& Rule =
                EffectRules[Index];

            const bool bRequiresInside =
                Rule.Region
                == EWHLightOrbEffectRegion::Inside;

            if (!Rule.bEnabled
                || Rule.Target != TargetType
                || bRequiresInside != bInside
                || !ValidateRule(Index))
            {
                continue;
            }

            FWHLightOrbAppliedEffect Desired;
            Desired.RuleIndex = Index;
            Desired.Target = ASC;
            DesiredEffects.Add(Desired);
        }
    };

    for (APlayerState* Player : Room->GetPlayersInRoom())
    {
        CollectTarget(
            Player ? Player->GetPawn() : nullptr,
            EWHLightOrbEffectTarget::Player);
    }

    for (AActor* Monster : Room->GetLivingRoomMonsters())
    {
        CollectTarget(
            Monster,
            EWHLightOrbEffectTarget::Monster);
    }

    for (auto It = InsideStates.CreateIterator(); It; ++It)
    {
        if (!CurrentTargets.Contains(It.Key()))
        {
            It.RemoveCurrent();
        }
    }

    // 조건을 벗어난 대상에게서 이 컴포넌트의 효과만 제거한다.
    for (int32 Index = ActiveEffects.Num() - 1;
        Index >= 0; --Index)
    {
        const FWHLightOrbAppliedEffect& Active =
            ActiveEffects[Index];

        UAbilitySystemComponent* ASC = Active.Target.Get();

        const bool bWanted =
            DesiredEffects.ContainsByPredicate(
                [&](const FWHLightOrbAppliedEffect& Desired)
                {
                    return Desired.RuleIndex == Active.RuleIndex
                        && Desired.Target == Active.Target;
                });

        const bool bStillActive = ASC
            && ASC->GetActiveGameplayEffect(Active.Handle);

        if (!bWanted || !bStillActive)
        {
            if (ASC)
            {
                ASC->RemoveActiveGameplayEffect(Active.Handle);

                if (bLogChanges)
                {
                    UE_LOG(LogTemp, Log,
                        TEXT("[WHLightOrbEffects] Remove Rule[%d] %s"),
                        Active.RuleIndex,
                        *GetNameSafe(ASC->GetAvatarActor()));
                }
            }

            ActiveEffects.RemoveAtSwap(Index);
        }
    }

    // 새로 조건을 만족한 대상에게만 효과를 적용한다.
    for (const FWHLightOrbAppliedEffect& Desired :
        DesiredEffects)
    {
        const bool bAlreadyApplied =
            ActiveEffects.ContainsByPredicate(
                [&](const FWHLightOrbAppliedEffect& Active)
                {
                    return Active.RuleIndex == Desired.RuleIndex
                        && Active.Target == Desired.Target;
                });

        UAbilitySystemComponent* ASC = Desired.Target.Get();

        if (bAlreadyApplied || !ASC)
        {
            continue;
        }

        const FWHLightOrbEffectRule& Rule =
            EffectRules[Desired.RuleIndex];

        FGameplayEffectContextHandle Context =
            ASC->MakeEffectContext();

        Context.AddSourceObject(Orb);

        FGameplayEffectSpecHandle Spec =
            ASC->MakeOutgoingSpec(
                Rule.EffectClass,
                Rule.EffectLevel,
                Context);

        if (!Spec.IsValid())
        {
            continue;
        }

        for (const auto& Pair : Rule.SetByCallerMagnitudes)
        {
            Spec.Data->SetSetByCallerMagnitude(
                Pair.Key, Pair.Value);
        }

        const FActiveGameplayEffectHandle Handle =
            ASC->ApplyGameplayEffectSpecToSelf(
                *Spec.Data.Get());

        if (Handle.IsValid())
        {
            FWHLightOrbAppliedEffect Active = Desired;
            Active.Handle = Handle;
            ActiveEffects.Add(Active);

            if (bLogChanges)
            {
                UE_LOG(LogTemp, Log,
                    TEXT("[WHLightOrbEffects] Apply Rule[%d] %s"),
                    Desired.RuleIndex,
                    *GetNameSafe(ASC->GetAvatarActor()));
            }
        }
    }
}

void UWHRoomLightEffectComponent::RemoveAllEffects()
{
    for (const FWHLightOrbAppliedEffect& Active :
        ActiveEffects)
    {
        if (UAbilitySystemComponent* ASC = Active.Target.Get())
        {
            ASC->RemoveActiveGameplayEffect(Active.Handle);
        }
    }

    ActiveEffects.Reset();
    InsideStates.Reset();
}

#include "WHGimmickCurseComponent.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "GameplayEffect.h"
#include "EnhancedPlayerInput.h"
#include "EnhancedInputSubsystems.h"
#include "Engine/LocalPlayer.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "InputMappingContext.h"
#include "Net/UnrealNetwork.h"
#include "WH/AbilitySystem/Ability/WHTargetActor_FieldGrid.h"

DEFINE_LOG_CATEGORY_STATIC(LogWHGimmickCurse,Log,All);

FInputActionValue UWHCurseMoveInputModifier::ModifyRaw_Implementation(const UEnhancedPlayerInput* PlayerInput,FInputActionValue CurrentValue,float DeltaTime)
{
    if (!bReverseSkillTargetingMovement)
    {
        const auto* PC=PlayerInput?Cast<APlayerController>(PlayerInput->GetOuter()):nullptr;
        const auto* ASC=PC?UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(PC->GetPawn()):nullptr;
        if (ASC)
            for (const auto& Target:ASC->SpawnedTargetActors)
                if (IsValid(Target) && Target->IsA<AWHTargetActor_FieldGrid>() && Target->PrimaryPC==PC)
                    return CurrentValue;
    }
    FVector Value=CurrentValue.Get<FVector>();
    if (bReverseLeftRight) Value.X=-Value.X;
    if (bReverseForwardBack) Value.Y=-Value.Y;
    return FInputActionValue(CurrentValue.GetValueType(),Value);
}

UWHGimmickCurseComponent::UWHGimmickCurseComponent()
{
    SetIsReplicatedByDefault(true);
    PrimaryComponentTick.bCanEverTick=true;
    PrimaryComponentTick.bTickEvenWhenPaused=true;
}
void UWHGimmickCurseComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(UWHGimmickCurseComponent,ActiveCurses);
    DOREPLIFETIME(UWHGimmickCurseComponent,ReverseMoveAction);
    DOREPLIFETIME(UWHGimmickCurseComponent,ReverseMoveSourceContext);
    DOREPLIFETIME(UWHGimmickCurseComponent,ReverseMovePriority);
}
bool UWHGimmickCurseComponent::ApplyConfiguredCurse(AActor* Target,FName CurseId)
{
    const auto* Definition=CurseDefinitions.Find(CurseId);
    return Definition && ApplyCurse(Target,CurseId,*Definition);
}
bool UWHGimmickCurseComponent::HasOwnedCurse(AActor* Target,FName CurseId) const
{
    for (const auto& Entry:ActiveCurses)
        if (Entry.Target==Target && Entry.CurseId==CurseId)
        {
            if (!GetOwner()->HasAuthority()) return true;
            const auto* ASC=UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Target);
            return ASC && ASC->GetActiveGameplayEffect(Entry.Handle);
        }
    return false;
}
bool UWHGimmickCurseComponent::ApplyCurse(AActor* Target,FName CurseId,const FWHGimmickCurseEffectStruct& Curse)
{
    if (!GetOwner()->HasAuthority() || !IsValid(Target) || CurseId.IsNone() || !Curse.Effect || Curse.Duration==0.f) return false;
    if (HasOwnedCurse(Target,CurseId)) return true;
    auto* ASC=UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Target);
    if (!ASC || Curse.Effect.GetDefaultObject()->DurationPolicy==EGameplayEffectDurationType::Instant) return false;
    auto Context=ASC->MakeEffectContext();
    Context.AddSourceObject(this);
    Context.AddInstigator(GetOwner(),GetOwner());
    FGameplayEffectSpec Spec(Curse.Effect.GetDefaultObject(),Context,1.f);
    const auto MagnitudeTag=FGameplayTag::RequestGameplayTag(TEXT("Data.Room.Curse.Multiplier"),false);
    if (MagnitudeTag.IsValid()) Spec.SetSetByCallerMagnitude(MagnitudeTag,Curse.Multiplier);
    if (Curse.Duration>0.f) Spec.SetDuration(Curse.Duration,true);
    FGameplayTagContainer Granted;Spec.GetAllGrantedTags(Granted);
    const auto ForwardBackTag=FGameplayTag::RequestGameplayTag(TEXT("State.Room.Curse.Blue.ReverseForwardBack"),false);
    const auto LeftRightTag=FGameplayTag::RequestGameplayTag(TEXT("State.Room.Curse.Blue.ReverseLeftRight"),false);
    const bool bReverseForwardBack=ForwardBackTag.IsValid() && Granted.HasTag(ForwardBackTag);
    const bool bReverseLeftRight=LeftRightTag.IsValid() && Granted.HasTag(LeftRightTag);
    const bool bReverse=bReverseForwardBack || bReverseLeftRight;
    if (bReverse && (!Target->GetIsReplicated() || !ReverseMoveAction.LoadSynchronous() || !ReverseMoveSourceContext.LoadSynchronous()))
    {
        UE_LOG(LogWHGimmickCurse,Warning,TEXT("%s: reverse movement needs an input action and mapping context"),*GetNameSafe(GetOwner()));
        return false;
    }
    RemoveCurse(Target,CurseId);
    const auto Handle=ASC->ApplyGameplayEffectSpecToSelf(Spec);
    if (!Handle.IsValid()) return false;
    FWHGimmickActiveCurseStruct Entry;
    Entry.Target=Target;Entry.CurseId=CurseId;Entry.Handle=Handle;
    Entry.bReverseMovement=bReverse;Entry.bReverseSkillTargetingMovement=Curse.bReverseSkillTargetingMovement;
    if (bReverse)
    {
        auto* Receiver=Target->FindComponentByClass<UWHCurseInputReceiverComponent>();
        if (!Receiver)
        {
            Receiver=NewObject<UWHCurseInputReceiverComponent>(Target);
            Target->AddInstanceComponent(Receiver);Receiver->RegisterComponent();
        }
        FWHCurseInputRequestStruct Request;Request.Id=FGuid::NewGuid();
        Request.Action=ReverseMoveAction;Request.SourceContext=ReverseMoveSourceContext;Request.Priority=ReverseMovePriority;
        Request.bReverseForwardBack=bReverseForwardBack;Request.bReverseLeftRight=bReverseLeftRight;
        Request.bReverseSkillTargetingMovement=Curse.bReverseSkillTargetingMovement;
        Receiver->AddRequest(Request);Entry.InputRequestId=Request.Id;
    }
    ActiveCurses.Add(Entry);GetOwner()->ForceNetUpdate();
    return true;
}
void UWHGimmickCurseComponent::RemoveAt(int32 Index)
{
    if (auto* ASC=UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(ActiveCurses[Index].Target))
        ASC->RemoveActiveGameplayEffect(ActiveCurses[Index].Handle);
    if (IsValid(ActiveCurses[Index].Target))
        if (auto* Receiver=ActiveCurses[Index].Target->FindComponentByClass<UWHCurseInputReceiverComponent>()) Receiver->RemoveRequest(ActiveCurses[Index].InputRequestId);
    ActiveCurses.RemoveAtSwap(Index);GetOwner()->ForceNetUpdate();
}
void UWHGimmickCurseComponent::RemoveCurse(AActor* Target,FName CurseId)
{
    if (!GetOwner()->HasAuthority()) return;
    for (int32 I=ActiveCurses.Num()-1;I>=0;--I)
        if (ActiveCurses[I].Target==Target && ActiveCurses[I].CurseId==CurseId) RemoveAt(I);
}
void UWHGimmickCurseComponent::RemoveCurseFromAllTargets(FName CurseId)
{
    if (!GetOwner()->HasAuthority()) return;
    for (int32 I=ActiveCurses.Num()-1;I>=0;--I) if (ActiveCurses[I].CurseId==CurseId) RemoveAt(I);
}
void UWHGimmickCurseComponent::RemoveAllCurses()
{
    if (!GetOwner()->HasAuthority()) return;
    for (int32 I=ActiveCurses.Num()-1;I>=0;--I) RemoveAt(I);
}
void UWHGimmickCurseComponent::TickComponent(float Delta,ELevelTick Type,FActorComponentTickFunction* Fn)
{
    Super::TickComponent(Delta,Type,Fn);
    if (GetOwner()->HasAuthority())
    {
        const auto* OwnerASC=UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(GetOwner());
        const auto DeadTag=FGameplayTag::RequestGameplayTag(TEXT("State.Debuff.Dead"),false);
        if (bRemoveCursesOnOwnerDeath && OwnerASC && DeadTag.IsValid() && OwnerASC->HasMatchingGameplayTag(DeadTag)) RemoveAllCurses();
        for (int32 I=ActiveCurses.Num()-1;I>=0;--I)
        {
            const auto& Entry=ActiveCurses[I];
            const auto* ASC=UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Entry.Target);
            if (!IsValid(Entry.Target) || Entry.Target->IsActorBeingDestroyed() || !ASC || !ASC->GetActiveGameplayEffect(Entry.Handle)) RemoveAt(I);
        }
    }
}
void UWHGimmickCurseComponent::EndPlay(const EEndPlayReason::Type Reason)
{
    RemoveAllCurses();Super::EndPlay(Reason);
}

UWHCurseInputReceiverComponent::UWHCurseInputReceiverComponent()
{
    SetIsReplicatedByDefault(true);PrimaryComponentTick.bCanEverTick=true;PrimaryComponentTick.bTickEvenWhenPaused=true;
}
void UWHCurseInputReceiverComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(UWHCurseInputReceiverComponent,Requests);
}
void UWHCurseInputReceiverComponent::AddRequest(const FWHCurseInputRequestStruct& Request)
{
    if (!GetOwner()->HasAuthority()) return;
    Requests.Add(Request);GetOwner()->ForceNetUpdate();RefreshInput();
}
void UWHCurseInputReceiverComponent::RemoveRequest(FGuid Id)
{
    if (!GetOwner()->HasAuthority()) return;
    Requests.RemoveAll([&](const FWHCurseInputRequestStruct& R){return R.Id==Id;});GetOwner()->ForceNetUpdate();RefreshInput();
}
void UWHCurseInputReceiverComponent::OnRep_Requests() { RefreshInput(); }
void UWHCurseInputReceiverComponent::ResetInput()
{
    if (LocalContext && LocalSubsystem.IsValid()) LocalSubsystem->RemoveMappingContext(LocalContext);
    LocalContext=nullptr;LocalSubsystem.Reset();CachedAction.Reset();CachedSource.Reset();
}
void UWHCurseInputReceiverComponent::RefreshInput()
{
    if (GetNetMode()==NM_DedicatedServer) return;
    auto* Pawn=Cast<APawn>(GetOwner());auto* PC=Pawn?Cast<APlayerController>(Pawn->GetController()):nullptr;
    if (!PC || !PC->IsLocalController() || Requests.IsEmpty()) { ResetInput();return; }
    auto* Subsystem=ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PC->GetLocalPlayer());
    if (!Subsystem) { ResetInput();return; }
    const FWHCurseInputRequestStruct* Selected=&Requests[0];bool bReverseTargeting=false,bReverseForwardBack=false,bReverseLeftRight=false;
    for (const auto& Request:Requests)
    {
        if (Request.Priority>Selected->Priority) Selected=&Request;
        bReverseTargeting|=Request.bReverseSkillTargetingMovement;
        bReverseForwardBack|=Request.bReverseForwardBack;bReverseLeftRight|=Request.bReverseLeftRight;
    }
    if (LocalSubsystem.Get()!=Subsystem || CachedAction!=Selected->Action.ToSoftObjectPath() || CachedSource!=Selected->SourceContext.ToSoftObjectPath()) ResetInput();
    if (!LocalContext)
    {
        const auto* Action=Selected->Action.LoadSynchronous();const auto* Source=Selected->SourceContext.LoadSynchronous();
        if (!Action || !Source) return;
        LocalContext=NewObject<UInputMappingContext>(this);
        for (const auto& SourceMapping:Source->GetMappings())
        {
            if (SourceMapping.Action!=Action) continue;
            auto& Mapping=LocalContext->MapKey(Action,SourceMapping.Key);Mapping=SourceMapping;
            Mapping.Modifiers.Add(NewObject<UWHCurseMoveInputModifier>(LocalContext));
        }
        LocalSubsystem=Subsystem;CachedAction=Selected->Action.ToSoftObjectPath();CachedSource=Selected->SourceContext.ToSoftObjectPath();
    }
    bool bPolicyChanged=false;
    for (const auto& Mapping:LocalContext->GetMappings()) for (const auto& Modifier:Mapping.Modifiers)
        if (auto* Policy=Cast<UWHCurseMoveInputModifier>(Modifier))
        {
            bPolicyChanged|=Policy->bReverseSkillTargetingMovement!=bReverseTargeting || Policy->bReverseForwardBack!=bReverseForwardBack || Policy->bReverseLeftRight!=bReverseLeftRight;
            Policy->bReverseSkillTargetingMovement=bReverseTargeting;Policy->bReverseForwardBack=bReverseForwardBack;Policy->bReverseLeftRight=bReverseLeftRight;
        }
    if (!Subsystem->HasMappingContext(LocalContext))
    {
        FModifyContextOptions Options;Options.bIgnoreAllPressedKeysUntilRelease=false;
        Subsystem->AddMappingContext(LocalContext,Selected->Priority,Options);
    }
    else if (bPolicyChanged)
    {
        // Enhanced Input copies modifiers into player input; refresh those copies after policy changes.
        FModifyContextOptions Options;Options.bIgnoreAllPressedKeysUntilRelease=false;
        Subsystem->RequestRebuildControlMappings(Options,EInputMappingRebuildType::Rebuild);
    }
}
void UWHCurseInputReceiverComponent::TickComponent(float Delta,ELevelTick Type,FActorComponentTickFunction* Fn)
{
    Super::TickComponent(Delta,Type,Fn);RefreshInput();
}
void UWHCurseInputReceiverComponent::EndPlay(const EEndPlayReason::Type Reason)
{
    ResetInput();Super::EndPlay(Reason);
}

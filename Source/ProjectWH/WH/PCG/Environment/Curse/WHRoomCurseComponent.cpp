#include "WHRoomCurseComponent.h"
#include "WHCurseEffects.h"
#include "WH/PCG/WHRoomComponent.h"
#include "WH/PCG/WHRoomMonsterSpawnerComponent.h"
#include "Components/DungeonContentZoneComponent.h"
#include "Generation/DungeonContentSet.h"
#include "Rooms/DungeonRoomBase.h"
#include "WH/Monster/WHMonsterCharacterBase.h"
#include "WH/Monster/Shaman/WHShamanPoisonRain.h"
#include "WH/Characters/WHCharacter.h"
#include "WH/AbilitySystem/Attribute/WHCharacterAttributeSet.h"
#include "WH/AbilitySystem/Effect/WHStatusEffectUIData.h"
#include "WH/Interaction/WHLootComponent.h"
#include "AbilitySystemComponent.h"
#include "AIController.h"
#include "BrainComponent.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/WorldSettings.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/AssetManager.h"
#include "Perception/AIPerceptionComponent.h"
#include "Perception/AISense_Sight.h"
#include "Perception/AISense_Hearing.h"
#include "Net/UnrealNetwork.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/TextBlock.h"
#include "Components/Image.h"
#include "Components/SizeBox.h"
#include "Engine/Texture2D.h"
#include "EngineUtils.h"
#include "WH/Combat/WHProjectile.h"
#include "WH/Combat/WHPersistentField.h"
#include "AbilitySystemGlobals.h"
#include "InputMappingContext.h"

DEFINE_LOG_CATEGORY_STATIC(LogWHCurseRoom, Log, All);

UWHCurseMemberComponent::UWHCurseMemberComponent()
{
    SetIsReplicatedByDefault(true);
    PrimaryComponentTick.bCanEverTick = true;
}
void UWHCurseMemberComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(UWHCurseMemberComponent,Role); DOREPLIFETIME(UWHCurseMemberComponent,bFixed);
    DOREPLIFETIME(UWHCurseMemberComponent,HomeTransform); DOREPLIFETIME(UWHCurseMemberComponent,ShamanMontage);
    DOREPLIFETIME(UWHCurseMemberComponent,ShamanPoseTime); DOREPLIFETIME(UWHCurseMemberComponent,MovementBounds);
    DOREPLIFETIME(UWHCurseMemberComponent,MovementOrigin); DOREPLIFETIME(UWHCurseMemberComponent,bConstrainToBounds);
}
void UWHCurseMemberComponent::Initialize(EWHCurseRole InRole, bool bGuardPose, const FTransform& Home, const FVector& TowerCenter, UAnimMontage* Montage, float PoseTime, FVector2D Bounds, bool bFixLeader, bool bConstrainMovement)
{
    Role=InRole; bConstrainToBounds=bConstrainMovement; bFixed=(Role==EWHCurseRole::Shaman && bFixLeader) || (Role==EWHCurseRole::Escort && bGuardPose);
    HomeTransform=Home; ShamanMontage=Montage; ShamanPoseTime=PoseTime; MovementBounds=Bounds;
    MovementOrigin=Home;
    MovementOrigin.SetRotation(GetOwner()->GetOwner()?GetOwner()->GetOwner()->GetActorQuat():FQuat::Identity);
    MovementOrigin.SetLocation(FVector(TowerCenter.X,TowerCenter.Y,Home.GetLocation().Z));
    auto* Monster=Cast<AWHMonsterCharacterBase>(GetOwner());
    if (!Monster) return;
    if (bFixed) if (auto* Rain=Monster->FindComponentByClass<UWHShamanPoisonRainComponent>()) Rain->bAutoCast=false;
    if (bFixed)
    {
        if (auto* ASC=Monster->GetAbilitySystemComponent()) ASC->CancelAllAbilities();
        if (auto* AI=Cast<AAIController>(Monster->GetController()))
        {
            AI->StopMovement(); AI->ClearFocus(EAIFocusPriority::Gameplay);
            if (auto* Brain=AI->GetBrainComponent()) Brain->StopLogic(TEXT("Curse room fixed formation"));
            if (auto* Perception=AI->FindComponentByClass<UAIPerceptionComponent>())
            {
                Perception->SetSenseEnabled(UAISense_Sight::StaticClass(),false);
                Perception->SetSenseEnabled(UAISense_Hearing::StaticClass(),false);
            }
        }
        Monster->GetCharacterMovement()->DisableMovement();
        if (Role==EWHCurseRole::Escort) Monster->StartBlocking();
    }
    OnRep_Policy(); Monster->ForceNetUpdate();
}
void UWHCurseMemberComponent::OnRep_Policy() { bPoseApplied=false; }
void UWHCurseMemberComponent::TickComponent(float Delta, ELevelTick Type, FActorComponentTickFunction* Fn)
{
    Super::TickComponent(Delta,Type,Fn);
    auto* Monster=Cast<AWHMonsterCharacterBase>(GetOwner());
    if (!Monster) return;
    if (Monster->IsDead())
    {
        TInlineComponentArray<USceneComponent*> Parts(Monster);
        for (auto* Part:Parts) if (Part->ComponentHasTag(TEXT("CurseAura"))) Part->SetVisibility(false,true);
        return;
    }
    if (Monster->HasAuthority())
    {
        if (bFixed)
        {
            if (auto* AI=Cast<AAIController>(Monster->GetController()))
            {
                AI->StopMovement(); AI->ClearFocus(EAIFocusPriority::Gameplay);
                if (auto* Brain=AI->GetBrainComponent(); Brain && Brain->IsRunning()) Brain->StopLogic(TEXT("Curse room fixed formation"));
            }
            Monster->GetCharacterMovement()->StopMovementImmediately();
            Monster->GetCharacterMovement()->DisableMovement();
            if (!Monster->GetActorTransform().Equals(HomeTransform,.1f)) Monster->SetActorTransform(HomeTransform,false,nullptr,ETeleportType::TeleportPhysics);
            if (Role==EWHCurseRole::Escort && !Monster->IsBlocking()) Monster->StartBlocking();
        }
        else if (bConstrainToBounds && (Role==EWHCurseRole::Archer || Role==EWHCurseRole::Escort))
        {
            FVector Local=MovementOrigin.InverseTransformPosition(Monster->GetActorLocation());
            const FVector Before=Local;
            Local.X=FMath::Clamp(Local.X,-MovementBounds.X,MovementBounds.X);
            Local.Y=FMath::Clamp(Local.Y,-MovementBounds.Y,MovementBounds.Y);
            if (FMath::Abs(Local.Z)>45.f || !Before.Equals(Local,.1f))
            {
                Local.Z=0; Monster->GetCharacterMovement()->StopMovementImmediately();
                if (auto* AI=Cast<AAIController>(Monster->GetController())) AI->StopMovement();
                Monster->SetActorLocation(MovementOrigin.TransformPosition(Local),false,nullptr,ETeleportType::TeleportPhysics);
            }
        }
    }
    if (bFixed && Role==EWHCurseRole::Shaman && ShamanMontage && GetNetMode()!=NM_DedicatedServer)
    {
        if (auto* Anim=Monster->GetMesh()->GetAnimInstance())
        {
            if (!bPoseApplied || !Anim->Montage_IsActive(ShamanMontage))
            {
                Anim->Montage_Play(ShamanMontage);
                Anim->Montage_SetPosition(ShamanMontage,FMath::Clamp(ShamanPoseTime,0.f,FMath::Max(0.f,ShamanMontage->GetPlayLength()-.01f)));
                Anim->Montage_Pause(ShamanMontage); bPoseApplied=true;
            }
        }
    }
}


void UWHCurseIntroWidget::NativeOnInitialized()
{
    Super::NativeOnInitialized();
    auto* Background=WidgetTree->ConstructWidget<UBorder>();
    Background->SetBrushColor(FLinearColor(.015f,.02f,.035f,.94f));Background->SetPadding(FMargin(28));
    WidgetTree->RootWidget=Background;
    auto* Column=WidgetTree->ConstructWidget<UVerticalBox>();Background->SetContent(Column);
    Title=WidgetTree->ConstructWidget<UTextBlock>();Column->AddChildToVerticalBox(Title)->SetPadding(FMargin(0,0,0,14));
    Lines=WidgetTree->ConstructWidget<UVerticalBox>();Column->AddChildToVerticalBox(Lines);
    SetVisibility(ESlateVisibility::HitTestInvisible);
}
void UWHCurseIntroWidget::PresentCurses(const FText& Heading,const TArray<FWHCursePresentationStruct>& Entries)
{
    if (!Lines || !Title) return;
    Title->SetText(Heading);
    while (Texts.Num()<Entries.Num())
    {
        auto* Row=WidgetTree->ConstructWidget<UHorizontalBox>();Lines->AddChildToVerticalBox(Row)->SetPadding(FMargin(0,6));
        auto* Size=WidgetTree->ConstructWidget<USizeBox>();Size->SetWidthOverride(44);Size->SetHeightOverride(44);
        auto* Image=WidgetTree->ConstructWidget<UImage>();Size->SetContent(Image);Row->AddChildToHorizontalBox(Size)->SetPadding(FMargin(0,0,14,0));
        auto* Text=WidgetTree->ConstructWidget<UTextBlock>();Text->SetAutoWrapText(true);Row->AddChildToHorizontalBox(Text)->SetVerticalAlignment(VAlign_Center);
        Images.Add(Image);Texts.Add(Text);
    }
    for (int32 I=0;I<Texts.Num();++I)
    {
        const bool bVisible=Entries.IsValidIndex(I);
        Lines->GetChildAt(I)->SetVisibility(bVisible?ESlateVisibility::HitTestInvisible:ESlateVisibility::Collapsed);
        if (bVisible) { Texts[I]->SetText(Entries[I].Description);Texts[I]->SetColorAndOpacity(FSlateColor(Entries[I].Color));Images[I]->SetBrushFromTexture(Entries[I].Icon); }
    }
}

UWHRoomCurseComponent::UWHRoomCurseComponent()
{
    SetIsReplicatedByDefault(true);PrimaryComponentTick.bCanEverTick=true;PrimaryComponentTick.bTickEvenWhenPaused=true;
    // Group layouts, effects and orchestration are authored on a specific room BP, not on this reusable class.
}
void UWHRoomCurseComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(UWHRoomCurseComponent,State);DOREPLIFETIME(UWHRoomCurseComponent,Assignments);
    DOREPLIFETIME(UWHRoomCurseComponent,ShamanDead);DOREPLIFETIME(UWHRoomCurseComponent,LivingEscorts);
    DOREPLIFETIME(UWHRoomCurseComponent,ConfigurationError);DOREPLIFETIME(UWHRoomCurseComponent,CurseGranter);
    DOREPLIFETIME(UWHRoomCurseComponent,Groups);
}
void UWHRoomCurseComponent::BeginPlay()
{
    Super::BeginPlay();Room=GetOwner()->FindComponentByClass<UWHRoomComponent>();
    GetOwner()->PrimaryActorTick.bTickEvenWhenPaused=true;
    PreloadCurseIcons();
    if (!GetOwner()->HasAuthority()) return;
    Random.Initialize(bUseFixedRandomSeed?RandomSeed:int32(GetTypeHash(FGuid::NewGuid())));
    ShamanDead.Init(false,Groups.Num());LivingEscorts.Init(0,Groups.Num());
    if (bAutoStartOnPartyEntry && (!Room.IsValid() || !Room->ConfigureManualClearRule()))
    { State=EWHCurseRoomState::ConfigurationError;ConfigurationError=TEXT("Manual room rule unavailable");return; }
    if (bInitializeStandalonePreview && GetNetMode()==NM_Standalone && Room.IsValid()) Room->InitRoom({});
}
void UWHRoomCurseComponent::EnsureCurseGranter()
{
    if (!CurseGranter)
    {
        CurseGranter=NewObject<UWHGimmickCurseComponent>(GetOwner());
        GetOwner()->AddInstanceComponent(CurseGranter);CurseGranter->RegisterComponent();
    }
    CurseGranter->ReverseMoveAction=ReverseMoveAction;CurseGranter->ReverseMoveSourceContext=ReverseMoveSourceContext;CurseGranter->ReverseMovePriority=ReverseMovePriority;
}
bool UWHRoomCurseComponent::ValidateConfiguration(FString& Reason) const
{
    if (Groups.IsEmpty()) { Reason=TEXT("Configure at least one logical group");return false; }
    if (bEnableEntryPresentation && !IntroWidgetClass) { Reason=TEXT("Missing entry presentation widget");return false; }
    TInlineComponentArray<USceneComponent*> Components(GetOwner());
    auto HasPoint=[&](FName Name){return Components.ContainsByPredicate([&](const USceneComponent* C){return C->GetFName()==Name;});};
    TSet<FName> Names;bool bHasClearGroup=false;
    for (const auto& Group:Groups)
    {
        if (Group.GroupId.IsNone() || Names.Contains(Group.GroupId)) { Reason=TEXT("Group ids must be unique and nonempty");return false; }
        Names.Add(Group.GroupId);bHasClearGroup|=Group.bRequiredForClear;
        if (!Group.CenterComponentName.IsNone() && !HasPoint(Group.CenterComponentName)) { Reason=TEXT("Missing group center component");return false; }
        if (Group.bEscortsProtectLeader && (!ProtectionEffect || !FullProtectionEffect)) { Reason=TEXT("Missing leader protection effects");return false; }
        if (Group.bEnrageArchersOnLeaderDeath && !ArcherEnrageEffect) { Reason=TEXT("Missing archer enrage effect");return false; }
        if (Group.bApplyMemberPolicy && Group.bFixLeaderPose && !ShamanPoseMontage) { Reason=TEXT("Missing fixed leader montage");return false; }
        for (const auto Kind:Group.CursePool)
        {
            if (Kind==EWHCurseKind::PotionBlocked && !bBlockHealingPotions && !bBlockAllPotions) continue;
            if (!EffectFor(Kind)) { Reason=TEXT("A group curse has no effect configured");return false; }
            if (Kind==EWHCurseKind::Skill1Seal && !EffectFor(EWHCurseKind::Skill2Seal)) { Reason=TEXT("Skill-slot selection requires both seal effects");return false; }
            if (Kind==EWHCurseKind::ReverseMovement && (ReverseMoveAction.IsNull() || ReverseMoveSourceContext.IsNull())) { Reason=TEXT("Missing reverse movement input action/context");return false; }
        }
    }
    if (ClearPolicy==EWHCurseClearPolicy::RequiredLeadersDead && !bHasClearGroup) { Reason=TEXT("Select a group required for leader-death completion, or another clear policy");return false; }
    if (bSpawnConfiguredMembers)
    {
        if (SpawnSlots.IsEmpty()) { Reason=TEXT("Configure spawn slots, or register external members instead");return false; }
        Names.Reset();
        for (const auto& Slot:SpawnSlots)
        {
            if (!Slot.MonsterClass || !Groups.IsValidIndex(Slot.Tower) || int32(Slot.Role)>int32(EWHCurseRole::Goblin) || Slot.ComponentName.IsNone() || Names.Contains(Slot.ComponentName) || !HasPoint(Slot.ComponentName))
            { Reason=TEXT("Invalid spawn slot, group index or placement component");return false; }
            Names.Add(Slot.ComponentName);
        }
    }
    if (ClearPolicy==EWHCurseClearPolicy::RequiredLeadersDead)
        for (int32 G=0;G<Groups.Num();++G) if (Groups[G].bRequiredForClear)
        {
            const bool bConfigured=bSpawnConfiguredMembers && SpawnSlots.ContainsByPredicate([&](const FWHCurseSpawnSlot& S){return S.Tower==G && S.Role==EWHCurseRole::Shaman;});
            const bool bLeaderRegistered=Members.ContainsByPredicate([&](const FMember& M){return M.Tower==G && M.Role==EWHCurseRole::Shaman;});
            if (!bConfigured && !bLeaderRegistered) { Reason=TEXT("A required group has no configured or registered leader");return false; }
        }
    TInlineComponentArray<UWHRoomMonsterSpawnerComponent*> Spawners(GetOwner());
    TSet<FName> BoundSpawners,BoundLeaders;
    for (const auto& Binding:LeaderSummons)
    {
        auto** Found=Spawners.FindByPredicate([&](const UWHRoomMonsterSpawnerComponent* S){return S->GetFName()==Binding.SpawnerComponentName;});
        if (Binding.LeaderSlotName.IsNone() || BoundLeaders.Contains(Binding.LeaderSlotName) || !Found || BoundSpawners.Contains(Binding.SpawnerComponentName)
            || !FMath::IsFinite(Binding.Interval) || Binding.Interval<=0.f || !FMath::IsFinite(Binding.FirstDelay) || Binding.FirstDelay<0.f
            || int32(Binding.SummonRole)>int32(EWHCurseRole::Goblin))
        { Reason=FString::Printf(TEXT("Invalid leader summon binding: %s / %s"),*Binding.LeaderSlotName.ToString(),*Binding.SpawnerComponentName.ToString());return false; }
        BoundLeaders.Add(Binding.LeaderSlotName);BoundSpawners.Add(Binding.SpawnerComponentName);
        const bool bHasSource=(bSpawnConfiguredMembers && SpawnSlots.ContainsByPredicate([&](const FWHCurseSpawnSlot& S){return S.ComponentName==Binding.LeaderSlotName && S.Role==EWHCurseRole::Shaman;}))
            || Members.ContainsByPredicate([&](const FMember& M){return M.SourceSlotName==Binding.LeaderSlotName && M.Role==EWHCurseRole::Shaman && M.Monster.IsValid() && !M.Monster->IsDead();});
        if (!bHasSource) { Reason=TEXT("Summon binding requires a configured or registered leader slot: ")+Binding.LeaderSlotName.ToString();return false; }
        const auto* Spawner=*Found;
        if (Spawner->bSpawnOnRoomStart || Spawner->bStartByTimedCombatRule || Spawner->SpawnerNumber!=0 || Spawner->RepeatInterval!=0.f || Spawner->SourceActorClass)
        { Reason=TEXT("Leader-controlled spawner must disable automatic/source/repeat spawning: ")+Spawner->GetName();return false; }
        if (!Spawner->MonsterSet || Spawner->MonsterSet->Entries.IsEmpty() || Spawner->MinSpawnCount<0 || Spawner->MaxSpawnCount<Spawner->MinSpawnCount)
        { Reason=TEXT("Invalid summon monster set/count: ")+Spawner->GetName();return false; }
        for (const auto& Entry:Spawner->MonsterSet->Entries)
            if (!Entry.ContentClass || !Entry.ContentClass->IsChildOf(AWHMonsterCharacterBase::StaticClass()) || Entry.Weight<=0)
            { Reason=TEXT("Summon set must contain positively weighted monster classes: ")+Spawner->GetName();return false; }
        const auto* Dungeon=Cast<ADungeonRoomBase>(GetOwner());bool bFoundZone=false;
        if (Dungeon) for (const auto* Zone:Dungeon->GetContentZones(EDungeonContentCategoryType::Monster))
            if (IsValid(Zone) && (Spawner->ZoneTag.IsNone() || Zone->ComponentHasTag(Spawner->ZoneTag)) && (Spawner->ZoneComponentName.IsNone() || Zone->GetFName()==Spawner->ZoneComponentName))
            { bFoundZone=true;break; }
        if (!bFoundZone) { Reason=TEXT("No matching summon Monster zone: ")+Spawner->GetName();return false; }
    }
    Reason.Reset();return true;
}
FActiveGameplayEffectHandle UWHRoomCurseComponent::Apply(UAbilitySystemComponent* ASC,TSubclassOf<UGameplayEffect> Effect,float Multiplier) const
{
    if (!ASC || !Effect) return {};
    auto Context=ASC->MakeEffectContext();Context.AddSourceObject(this);
    FGameplayEffectSpec Spec(Effect.GetDefaultObject(),Context,1.f);
    Spec.SetSetByCallerMagnitude(FGameplayTag::RequestGameplayTag(TEXT("Data.Room.Curse.Multiplier")),Multiplier);
    return ASC->ApplyGameplayEffectSpecToSelf(Spec);
}
bool UWHRoomCurseComponent::RegisterEncounterMember(AWHMonsterCharacterBase* Monster,EWHCurseRole Role,int32 Group,FName SourceSlotName)
{
    if (!GetOwner()->HasAuthority() || !IsValid(Monster) || !Groups.IsValidIndex(Group) || State==EWHCurseRoomState::Cleared || State==EWHCurseRoomState::Completing) return false;
    if (Members.ContainsByPredicate([&](const FMember& M){return M.Monster==Monster;})) return false;
    Monster->Tags.AddUnique(TEXT("CurseRoomMonster"));Monster->Tags.AddUnique(Groups[Group].GroupId);
    if (!Monster->GetOwner()) Monster->SetOwner(GetOwner());
    TInlineComponentArray<UWHLootComponent*> Loots(Monster);for (auto* Loot:Loots) Loot->SetLootSuppressed(bSuppressCombatDrops);
    FMember Member;Member.Monster=Monster;Member.Role=Role;Member.Tower=Group;Member.SourceSlotName=SourceSlotName;Members.Add(Member);
    if (!Room.IsValid()) Room=GetOwner()->FindComponentByClass<UWHRoomComponent>();
    if (Room.IsValid()) Room->RegisterRoomMonster(Monster);
    const auto& Settings=Groups[Group];
    if (Settings.bApplyMemberPolicy)
    {
        TInlineComponentArray<USceneComponent*> Components(GetOwner());
        auto** Center=Components.FindByPredicate([&](const USceneComponent* C){return C->GetFName()==Settings.CenterComponentName;});
        auto* Policy=NewObject<UWHCurseMemberComponent>(Monster);Monster->AddInstanceComponent(Policy);Policy->RegisterComponent();
        Policy->Initialize(Role,bFixedEscortGuardPose,Monster->GetActorTransform(),Center?(*Center)->GetComponentLocation():Monster->GetActorLocation(),ShamanPoseMontage,ShamanPoseTime,TowerMovementBounds,Settings.bFixLeaderPose,Settings.bConstrainMembersToBounds);
    }
    return true;
}
void UWHRoomCurseComponent::StartEncounter()
{
    if (!GetOwner()->HasAuthority() || State!=EWHCurseRoomState::Waiting || UGameplayStatics::IsGamePaused(this)) return;
    FString Reason;
    if (!ValidateConfiguration(Reason)) { ConfigurationError=Reason;State=EWHCurseRoomState::ConfigurationError;return; }
    if (!Room.IsValid()) Room=GetOwner()->FindComponentByClass<UWHRoomComponent>();
    if (!Room.IsValid()) { State=EWHCurseRoomState::ConfigurationError;ConfigurationError=TEXT("Room component unavailable");return; }
    if (Room->GetRoomState()==EWHRoomStateType::Unvisited) { Room->ConfigureManualClearRule();Room->StartRoom(); }
    if (Room->GetRoomState()!=EWHRoomStateType::Active) return;
    EnsureCurseGranter();ShamanDead.Init(false,Groups.Num());LivingEscorts.Init(0,Groups.Num());
    if (bPauseWorldForEntry)
    {
        APlayerController* Participant=nullptr;
        for (auto* Player:Room->GetPlayersInRoom()) if (auto* PC=Player?Cast<APlayerController>(Player->GetOwner()):nullptr;IsValid(PC)) { Participant=PC;break; }
        auto* Mode=GetWorld()->GetAuthGameMode();
        bOwnsPause=Mode && Participant && Mode->SetPause(Participant,FCanUnpause::CreateUObject(this,&ThisClass::CanReleaseIntroPause));
        if (!bOwnsPause) { CurseGranter->RemoveAllCurses();State=EWHCurseRoomState::ConfigurationError;ConfigurationError=TEXT("World pause rejected by GameMode");return; }
        PauseGameMode=Mode;
        GetWorld()->GetWorldSettings()->ForceNetUpdate();
    }
    if (bSpawnConfiguredMembers)
    {
        // 한 프레임에 몰아서 생성하면 입장 시 프레임이 멈추므로, 이후 Tick에서 나눠 생성한다.
        NextSpawnSlot=0;State=EWHCurseRoomState::Preparing;GetOwner()->ForceNetUpdate();
        return;
    }
    CompleteEncounterStart();
}
void UWHRoomCurseComponent::SpawnPendingMembers()
{
    TInlineComponentArray<USceneComponent*> Components(GetOwner());
    for (int32 Count=0;Count<SpawnsPerTick && SpawnSlots.IsValidIndex(NextSpawnSlot);++Count,++NextSpawnSlot)
    {
        const auto& Slot=SpawnSlots[NextSpawnSlot];
        auto* Point=*Components.FindByPredicate([&](const USceneComponent* C){return C->GetFName()==Slot.ComponentName;});
        FTransform Transform=Point->GetComponentTransform();Transform.SetScale3D(FVector::OneVector);
        Transform.AddToTranslation(FVector(0,0,Slot.MonsterClass.GetDefaultObject()->GetCapsuleComponent()->GetScaledCapsuleHalfHeight()+2));
        FActorSpawnParameters Params;Params.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;Params.Owner=GetOwner();
        auto* Monster=GetWorld()->SpawnActor<AWHMonsterCharacterBase>(Slot.MonsterClass,Transform,Params);
        if (!Monster) { FailStart(TEXT("Monster spawn failed: ")+Slot.ComponentName.ToString());return; }
        if (!RegisterEncounterMember(Monster,Slot.Role,Slot.Tower,Slot.ComponentName)) { FailStart(TEXT("Member registration failed: ")+Slot.ComponentName.ToString());return; }
    }
    if (!SpawnSlots.IsValidIndex(NextSpawnSlot)) CompleteEncounterStart();
}
void UWHRoomCurseComponent::CompleteEncounterStart()
{
    FString Reason;
    if (!Room.IsValid() || Room->GetRoomState()!=EWHRoomStateType::Active) { FailStart(TEXT("Room ended while preparing members"));return; }
    if (bSpawnConfiguredMembers) for (const auto& Slot:SpawnSlots)
        if (!Members.ContainsByPredicate([&](const FMember& M){return M.SourceSlotName==Slot.ComponentName && M.Role==Slot.Role && M.Tower==Slot.Tower && M.Monster.IsValid() && !M.Monster->IsDead();}))
        { FailStart(TEXT("Missing live member: ")+Slot.ComponentName.ToString());return; }
    if (!ResolveLeaderSummons(Reason)) { FailStart(Reason);return; }
    UpdateProtection();
    for (auto* Player:Room->GetPlayersInRoom())
    {
        FWHCurseAssignment Assignment;Assignment.Player=Player;
        for (int32 G=0;G<Groups.Num();++G)
        {
            auto Pool=Groups[G].CursePool;
            if (!bBlockHealingPotions && !bBlockAllPotions) Pool.Remove(EWHCurseKind::PotionBlocked);
            if (Pool.IsEmpty()) continue;
            FWHCurseSelectionStruct Selection;Selection.Group=G;Selection.Kind=Pool[Random.RandRange(0,Pool.Num()-1)];
            if (Selection.Kind==EWHCurseKind::Skill1Seal && Random.RandRange(0,1)==1) Selection.Kind=EWHCurseKind::Skill2Seal;
            Assignment.Curses.Add(Selection);
        }
        Assignments.Add(Assignment);AssignedPawns.AddDefaulted();ApplyAssignment(Assignments.Num()-1);
    }
    PauseStartedReal=FPlatformTime::Seconds();
    if (bEnableEntryPresentation || bPauseWorldForEntry) State=EWHCurseRoomState::Intro;else BeginCombat();
    GetOwner()->ForceNetUpdate();
    UE_LOG(LogWHCurseRoom,Log,TEXT("Started configured encounter: %d members, %d groups, %d participants"),Members.Num(),Groups.Num(),Assignments.Num());
}
void UWHRoomCurseComponent::FailStart(const FString& Reason)
{
    StopLeaderSummons();ReleasePause();
    if (CurseGranter) CurseGranter->RemoveAllCurses();
    ConfigurationError=Reason;State=EWHCurseRoomState::ConfigurationError;
    UE_LOG(LogWHCurseRoom,Error,TEXT("%s: %s"),*GetNameSafe(GetOwner()),*Reason);GetOwner()->ForceNetUpdate();
}
bool UWHRoomCurseComponent::ResolveLeaderSummons(FString& Reason)
{
    ActiveSummons.Reset();TInlineComponentArray<UWHRoomMonsterSpawnerComponent*> Spawners(GetOwner());
    for (int32 I=0;I<LeaderSummons.Num();++I)
    {
        const auto& Binding=LeaderSummons[I];
        const FMember* Leader=Members.FindByPredicate([&](const FMember& M){return M.SourceSlotName==Binding.LeaderSlotName && M.Role==EWHCurseRole::Shaman && M.Monster.IsValid() && !M.Monster->IsDead();});
        auto** Spawner=Spawners.FindByPredicate([&](const UWHRoomMonsterSpawnerComponent* S){return S->GetFName()==Binding.SpawnerComponentName;});
        if (!Leader || !Spawner) { Reason=TEXT("Unresolved live leader summon binding: ")+Binding.LeaderSlotName.ToString();return false; }
        FLeaderSummon Runtime;Runtime.Leader=Leader->Monster;Runtime.Spawner=*Spawner;Runtime.Group=Leader->Tower;Runtime.SettingsIndex=I;ActiveSummons.Add(Runtime);
    }
    return true;
}
void UWHRoomCurseComponent::BeginCombat()
{
    State=EWHCurseRoomState::Combat;
    for (auto& Summon:ActiveSummons)
    { Summon.bEnabled=true;Summon.NextGameTime=GetWorld()->GetTimeSeconds()+LeaderSummons[Summon.SettingsIndex].FirstDelay; }
}
void UWHRoomCurseComponent::StopLeaderSummons()
{
    for (auto& Summon:ActiveSummons) Summon.bEnabled=false;
}
void UWHRoomCurseComponent::UpdateLeaderSummons()
{
    if (State!=EWHCurseRoomState::Combat || !Room.IsValid() || Room->GetRoomState()!=EWHRoomStateType::Active)
    { StopLeaderSummons();return; }
    const double Now=GetWorld()->GetTimeSeconds();
    for (auto& Summon:ActiveSummons)
    {
        auto* Leader=Summon.Leader.Get();auto* Spawner=Summon.Spawner.Get();
        if (!Summon.bEnabled) continue;
        if (!IsValid(Leader) || Leader->IsActorBeingDestroyed() || Leader->IsDead() || !IsValid(Spawner)) { Summon.bEnabled=false;continue; }
        if (Now<Summon.NextGameTime) continue;
        const auto Settings=LeaderSummons[Summon.SettingsIndex];
        // Blocked or missed waves are skipped rather than accumulated.
        Summon.NextGameTime=Now+Settings.Interval;
        const int32 Before=Spawner->GetSpawnedMonsterRecords().Num();
        Spawner->SpawnWave();
        TArray<TWeakObjectPtr<AWHMonsterCharacterBase>> NewMonsters;
        const auto& Records=Spawner->GetSpawnedMonsterRecords();
        for (int32 I=Before;I<Records.Num();++I) NewMonsters.Add(Records[I]);
        for (auto Weak:NewMonsters) if (auto* Monster=Weak.Get())
        {
            const bool bCanRegister=State==EWHCurseRoomState::Combat && Room.IsValid() && Room->GetRoomState()==EWHRoomStateType::Active;
            if (bCanRegister && RegisterEncounterMember(Monster,Settings.SummonRole,Summon.Group)) continue;
            TInlineComponentArray<UWHLootComponent*> Loots(Monster);for (auto* Loot:Loots) Loot->SetLootSuppressed(true);
            if (auto* ASC=Monster->GetAbilitySystemComponent()) ASC->SetNumericAttributeBase(UWHCharacterAttributeSet::GetHealthAttribute(),0.f);
        }
        if (State!=EWHCurseRoomState::Combat) { StopLeaderSummons();return; }
    }
}
void UWHRoomCurseComponent::ApplyAssignment(int32 Index)
{
    if (!CurseGranter) return;
    auto& Assignment=Assignments[Index];
    auto* Pawn=Assignment.Player?Cast<AWHCharacter>(Assignment.Player->GetPawn()):nullptr;
    if (!Pawn || Pawn->IsDead()) return;
    if (AssignedPawns[Index].Get()!=Pawn)
    {
        if (auto* Old=AssignedPawns[Index].Get()) for (const auto& Selection:Assignment.Curses) CurseGranter->RemoveCurse(Old,Groups[Selection.Group].GroupId);
        AssignedPawns[Index]=Pawn;
    }
    for (const auto& Selection:Assignment.Curses) if (Selection.bActive)
    {
        FWHGimmickCurseEffectStruct Definition;Definition.Effect=EffectFor(Selection.Kind);
        const float Reduction=Selection.Kind==EWHCurseKind::Slow?SlowReduction:Selection.Kind==EWHCurseKind::AttackDown?AttackReduction:Selection.Kind==EWHCurseKind::DefenseDown?DefenseReduction:0.f;
        Definition.Multiplier=1.f-Reduction;Definition.bReverseSkillTargetingMovement=bReverseSkillTargetingMovement;
        CurseGranter->ApplyCurse(Pawn,Groups[Selection.Group].GroupId,Definition);
    }
}
void UWHRoomCurseComponent::UpdateProtection()
{
    LivingEscorts.Init(0,Groups.Num());
    for (const auto& Member:Members) if (Member.Role==EWHCurseRole::Escort && Member.Monster.IsValid() && !Member.Monster->IsDead()) ++LivingEscorts[Member.Tower];
    for (auto& Member:Members)
    {
        if (Member.Role!=EWHCurseRole::Shaman || !Member.Monster.IsValid() || Member.Monster->IsDead()) continue;
        const auto& Settings=Groups[Member.Tower];auto* ASC=Member.Monster->GetAbilitySystemComponent();
        if (!Settings.bEscortsProtectLeader)
        { if (Member.Protection.IsValid()) ASC->RemoveActiveGameplayEffect(Member.Protection);Member.Protection.Invalidate();continue; }
        const float Reduction=FMath::Clamp(Settings.DamageReductionPerEscort*LivingEscorts[Member.Tower],0.f,1.f);
        const bool bFull=Reduction>=1.f;const float Multiplier=1.f-Reduction;
        if (Member.Protection.IsValid() && Member.bFullProtection==bFull)
        { if (!bFull) ASC->UpdateActiveGameplayEffectSetByCallerMagnitude(Member.Protection,FGameplayTag::RequestGameplayTag(TEXT("Data.Room.Curse.Multiplier")),Multiplier); }
        else
        { if (Member.Protection.IsValid()) ASC->RemoveActiveGameplayEffect(Member.Protection);Member.Protection=Apply(ASC,bFull?FullProtectionEffect:ProtectionEffect,Multiplier);Member.bFullProtection=bFull; }
    }
}
bool UWHRoomCurseComponent::ShouldCompleteEncounter() const
{
    if (ClearPolicy==EWHCurseClearPolicy::Manual) return false;
    if (ClearPolicy==EWHCurseClearPolicy::AllMembersDead)
        return !Members.IsEmpty() && !Members.ContainsByPredicate([](const FMember& M){return M.Monster.IsValid() && !M.Monster->IsDead();});
    bool bRequired=false;
    for (int32 G=0;G<Groups.Num();++G) if (Groups[G].bRequiredForClear) { bRequired=true;if (!ShamanDead[G]) return false; }
    return bRequired;
}
void UWHRoomCurseComponent::UpdateEncounter()
{
    TArray<int32> Leaders,LivingLeaders;Leaders.Init(0,Groups.Num());LivingLeaders.Init(0,Groups.Num());
    for (auto& Member:Members)
    {
        const bool bAlive=Member.Monster.IsValid() && !Member.Monster->IsDead();
        if (!bAlive && !Member.bDeathObserved)
        { if (!Member.Monster.IsValid()) UE_LOG(LogWHCurseRoom,Warning,TEXT("Encounter member disappeared; treating as dead (group=%d)"),Member.Tower);Member.bDeathObserved=true; }
        if (Member.Role==EWHCurseRole::Shaman) { ++Leaders[Member.Tower];if (bAlive) ++LivingLeaders[Member.Tower]; }
    }
    for (int32 G=0;G<Groups.Num();++G) ShamanDead[G]=Leaders[G]>0 && LivingLeaders[G]==0;
    for (auto& Assignment:Assignments) for (auto& Selection:Assignment.Curses)
        if (Selection.bActive && Groups[Selection.Group].bRemoveCurseOnLeaderDeath && ShamanDead[Selection.Group])
        { Selection.bActive=false;CurseGranter->RemoveCurseFromAllTargets(Groups[Selection.Group].GroupId); }
    if (ShouldCompleteEncounter()) { FinishEncounter();return; }
    UpdateProtection();
    for (auto& Member:Members)
        if (Member.Role==EWHCurseRole::Archer && Groups[Member.Tower].bEnrageArchersOnLeaderDeath && ShamanDead[Member.Tower] && !Member.bEnraged && Member.Monster.IsValid() && !Member.Monster->IsDead())
        { Member.Enrage=Apply(Member.Monster->GetAbilitySystemComponent(),ArcherEnrageEffect,Groups[Member.Tower].ArcherAttackMultiplier);Member.bEnraged=true; }
    UpdateLeaderSummons();
    for (int32 I=0;I<Assignments.Num();++I)
    {
        auto* Pawn=Assignments[I].Player?Cast<AWHCharacter>(Assignments[I].Player->GetPawn()):nullptr;
        if (bReapplyCursesWhileActive || Pawn!=AssignedPawns[I].Get()) ApplyAssignment(I);
    }
}
void UWHRoomCurseComponent::FinishEncounter()
{
    if (!GetOwner()->HasAuthority() || (State!=EWHCurseRoomState::Combat && State!=EWHCurseRoomState::Intro)) return;
    State=EWHCurseRoomState::Completing;StopLeaderSummons();ReleasePause();
    if (CurseGranter) CurseGranter->RemoveAllCurses();
    for (auto& Assignment:Assignments) for (auto& Selection:Assignment.Curses) Selection.bActive=false;
    for (auto& Member:Members) if (auto* Monster=Member.Monster.Get()) if (auto* ASC=Monster->GetAbilitySystemComponent())
    { if (Member.Protection.IsValid()) ASC->RemoveActiveGameplayEffect(Member.Protection);if (Member.Enrage.IsValid()) ASC->RemoveActiveGameplayEffect(Member.Enrage); }
    if (bKillRemainingMonstersOnClear) for (auto& Member:Members)
        if (auto* Monster=Member.Monster.Get();Monster && !Monster->IsDead())
        {
            TInlineComponentArray<UWHLootComponent*> Loots(Monster);for (auto* Loot:Loots) Loot->SetLootSuppressed(true);
            Monster->GetAbilitySystemComponent()->SetNumericAttributeBase(UWHCharacterAttributeSet::GetHealthAttribute(),0.f);Member.bDeathObserved=Monster->IsDead();
        }
    // 저주 멤버가 아닌 방 몬스터(방 스포너 생성분)도 클리어 시 드랍 없이 처치한다.
    if (bKillRemainingMonstersOnClear && Room.IsValid()) for (AActor* Actor:Room->GetLivingRoomMonsters())
    {
        auto* Monster=Cast<AWHMonsterCharacterBase>(Actor);auto* ASC=Monster?Monster->GetAbilitySystemComponent():nullptr;
        if (!ASC) { Actor->Destroy();continue; }
        TInlineComponentArray<UWHLootComponent*> Loots(Monster);for (auto* Loot:Loots) Loot->SetLootSuppressed(true);
        ASC->SetNumericAttributeBase(UWHCharacterAttributeSet::GetHealthAttribute(),0.f);
    }
    if (bCleanupMonsterAttacksOnClear)
    {
        TArray<AActor*> Attacks;
        for (TActorIterator<AActor> It(GetWorld());It;++It)
            if (It->IsA<AWHProjectile>() || It->IsA<AWHPersistentField>() || It->IsA<AWHShamanPoisonRain>())
                if (Members.ContainsByPredicate([&](const FMember& M){return M.Monster.IsValid() && (It->GetInstigator()==M.Monster.Get() || It->GetOwner()==M.Monster.Get());})) Attacks.Add(*It);
        for (auto* Attack:Attacks) Attack->Destroy();
    }
    if (Room.IsValid()) Room->ClearRoom();State=EWHCurseRoomState::Cleared;GetOwner()->ForceNetUpdate();
}
void UWHRoomCurseComponent::ReleasePause()
{
    if (!bOwnsPause) return;bOwnsPause=false;
    if (auto* Mode=PauseGameMode.Get()) Mode->ClearPause();
    GetWorld()->GetWorldSettings()->ForceNetUpdate();PauseGameMode.Reset();
}
bool UWHRoomCurseComponent::CanReleaseIntroPause() const { return !bOwnsPause; }
void UWHRoomCurseComponent::TickComponent(float Delta,ELevelTick Type,FActorComponentTickFunction* Fn)
{
    Super::TickComponent(Delta,Type,Fn);UpdateLocalPresentation();
    if (!GetOwner()->HasAuthority()) return;
    const double Now=FPlatformTime::Seconds();
    if (State==EWHCurseRoomState::Waiting && bAutoStartOnPartyEntry && Room.IsValid())
    {
        const auto Inside=Room->GetPlayersInRoom();int32 Expected=0;bool bReady=true;
        for (auto It=GetWorld()->GetPlayerControllerIterator();It;++It)
        {
            auto* PC=It->Get();if (!PC || !PC->PlayerState || PC->PlayerState->IsOnlyASpectator()) continue;
            auto* Pawn=Cast<AWHCharacter>(PC->GetPawn());if (!Pawn) { bReady=false;continue; }if (Pawn->IsDead()) continue;
            ++Expected;if (!Inside.Contains(PC->PlayerState)) bReady=false;
        }
        if (bReady && Expected>0 && Inside.Num()==Expected) StartEncounter();
    }
    else if (State==EWHCurseRoomState::Preparing) SpawnPendingMembers();
    else if (State==EWHCurseRoomState::Intro && Now-PauseStartedReal>=IntroSeconds)
    { ReleasePause();BeginCombat();GetOwner()->ForceNetUpdate(); }
    else if (State==EWHCurseRoomState::Combat && Now>=NextCheckReal) { NextCheckReal=Now+.05;UpdateEncounter(); }
}
FText UWHRoomCurseComponent::Describe(EWHCurseKind Kind,float Reduction) const
{
    switch (Kind)
    {
    case EWHCurseKind::Slow:return FText::Format(NSLOCTEXT("WHCurse","Slow","이동속도 {0}% 감소"),FText::AsNumber(FMath::RoundToInt(Reduction*100)));
    case EWHCurseKind::AttackDown:return FText::Format(NSLOCTEXT("WHCurse","Attack","공격력 {0}% 감소"),FText::AsNumber(FMath::RoundToInt(Reduction*100)));
    case EWHCurseKind::DefenseDown:return FText::Format(NSLOCTEXT("WHCurse","Defense","방어력 {0}% 감소"),FText::AsNumber(FMath::RoundToInt(Reduction*100)));
    case EWHCurseKind::BasicSeal:return NSLOCTEXT("WHCurse","Basic","평타 사용 불가");
    case EWHCurseKind::Skill1Seal:return NSLOCTEXT("WHCurse","Skill1","스킬 1 봉인");
    case EWHCurseKind::Skill2Seal:return NSLOCTEXT("WHCurse","Skill2","스킬 2 봉인");
    case EWHCurseKind::DashSeal:return NSLOCTEXT("WHCurse","Dash","대시 사용 불가");
    case EWHCurseKind::PotionBlocked:return bBlockAllPotions?NSLOCTEXT("WHCurse","AllPotion","포션 사용 불가"):NSLOCTEXT("WHCurse","Potion","회복 포션 사용 불가");
    default:return NSLOCTEXT("WHCurse","Reverse","이동 입력 반전");
    }
}
TSubclassOf<UGameplayEffect> UWHRoomCurseComponent::EffectFor(EWHCurseKind Kind) const
{ return Kind==EWHCurseKind::PotionBlocked && bBlockAllPotions?AllPotionBlockEffect:CurseEffects.FindRef(Kind); }
UTexture2D* UWHRoomCurseComponent::IconFor(EWHCurseKind Kind) const
{
    const auto Effect=EffectFor(Kind);if (!Effect) return nullptr;
    const auto* Data=Effect.GetDefaultObject()->FindComponent<UWHStatusEffectUIData>();return Data?Data->Icon.LoadSynchronous():nullptr;
}
void UWHRoomCurseComponent::PreloadCurseIcons()
{
    // 입장 안내 UI가 아이콘을 동기 로드(FlushAsyncLoading)하지 않도록 미리 비동기로 올려 둔다.
    if (GetNetMode()==NM_DedicatedServer || !bEnableEntryPresentation) return;
    TArray<FSoftObjectPath> Paths;
    auto AddIcon=[&](TSubclassOf<UGameplayEffect> Effect)
    {
        const auto* Data=Effect?Effect.GetDefaultObject()->FindComponent<UWHStatusEffectUIData>():nullptr;
        if (Data && !Data->Icon.IsNull() && !Data->Icon.IsValid()) Paths.AddUnique(Data->Icon.ToSoftObjectPath());
    };
    for (const auto& Pair:CurseEffects) AddIcon(Pair.Value);
    AddIcon(AllPotionBlockEffect);
    if (!Paths.IsEmpty()) IconPreloadHandle=UAssetManager::GetStreamableManager().RequestAsyncLoad(Paths);
}
void UWHRoomCurseComponent::UpdateLocalPresentation()
{
    if (GetNetMode()==NM_DedicatedServer) return;
    for (auto It=GetWorld()->GetPlayerControllerIterator();It;++It)
    {
        auto* PC=It->Get();if (!PC || !PC->IsLocalController()) continue;
        const auto* Assignment=Assignments.FindByPredicate([&](const FWHCurseAssignment& A){return A.Player==PC->PlayerState;});
        auto* Widget=LocalWidgets.FindRef(PC).Get();
        if (bEnableEntryPresentation && State==EWHCurseRoomState::Intro && Assignment && IntroWidgetClass)
        {
            if (!Widget)
            {
                Widget=CreateWidget<UWHCurseIntroWidget>(PC,IntroWidgetClass);if (!Widget) continue;
                Widget->AddToViewport(200);Widget->SetAlignmentInViewport(FVector2D(.5,.5));
                int32 Width=1280,Height=720;PC->GetViewportSize(Width,Height);
                Widget->SetPositionInViewport(FVector2D(Width*.5f,180.f),false);LocalWidgets.Add(PC,Widget);
            }
            TArray<FWHCursePresentationStruct> Entries;
            for (const auto& Selection:Assignment->Curses) if (Selection.bActive && Groups.IsValidIndex(Selection.Group))
            {
                FWHCursePresentationStruct Entry;
                const float Reduction=Selection.Kind==EWHCurseKind::Slow?SlowReduction:Selection.Kind==EWHCurseKind::AttackDown?AttackReduction:DefenseReduction;
                Entry.Description=Describe(Selection.Kind,Reduction);Entry.Icon=IconFor(Selection.Kind);Entry.Color=Groups[Selection.Group].DisplayColor;Entries.Add(Entry);
            }
            Widget->SetDesiredSizeInViewport(FVector2D(680,110+60*Entries.Num()));Widget->PresentCurses(IntroHeading,Entries);
        }
        else if (Widget) { Widget->RemoveFromParent();LocalWidgets.Remove(PC); }
    }
}
void UWHRoomCurseComponent::EndPlay(const EEndPlayReason::Type Reason)
{
    if (GetOwner()->HasAuthority())
    {
        StopLeaderSummons();ReleasePause();if (CurseGranter) CurseGranter->RemoveAllCurses();
        for (auto& Member:Members) if (auto* Monster=Member.Monster.Get()) if (auto* ASC=Monster->GetAbilitySystemComponent())
        { if (Member.Protection.IsValid()) ASC->RemoveActiveGameplayEffect(Member.Protection);if (Member.Enrage.IsValid()) ASC->RemoveActiveGameplayEffect(Member.Enrage); }
    }
    for (auto& Pair:LocalWidgets) if (auto* Widget=Pair.Value.Get()) Widget->RemoveFromParent();
    LocalWidgets.Reset();Super::EndPlay(Reason);
}

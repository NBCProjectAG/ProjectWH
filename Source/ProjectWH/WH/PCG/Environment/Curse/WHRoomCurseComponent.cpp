#include "WHRoomCurseComponent.h"
#include "WHCurseEffects.h"
#include "WH/PCG/WHRoomComponent.h"
#include "WH/PCG/WHRoomMonsterSpawnerComponent.h"
#include "Components/DungeonContentZoneComponent.h"
#include "Generation/DungeonContentSet.h"
#include "Rooms/DungeonRoomBase.h"
#include "WH/Monster/WHMonsterCharacterBase.h"
#include "WH/Monster/Shaman/WHShamanPoisonRain.h"
#include "WH/Monster/Ability/WHMonsterMeleeAbility.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "GameFramework/GameStateBase.h"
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
#include "Engine/Font.h"
#include "UObject/ConstructorHelpers.h"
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
void UWHCurseMemberComponent::TickEscortGuard(AWHMonsterCharacterBase* Monster, float Delta)
{
    static constexpr float TurnSpeed=540.f;       // 초당 회전 각도
    static constexpr float AttackFacingAngle=30.f; // 이 각도 안으로 돌아서야 공격 시작
    static constexpr float TargetGraceTime=1.f;    // 공격 대기(패턴 쿨다운) 중에도 대상을 바라보는 시간
    static constexpr float AttackInterval=.8f;     // 공격이 끝난 뒤 다음 공격까지 방어 유지 시간

    // 위치는 항상 원래 자리. 공격 패턴의 돌진도 제자리에 묶는다.
    if (!Monster->GetActorLocation().Equals(HomeTransform.GetLocation(),.1f))
        Monster->SetActorLocation(HomeTransform.GetLocation(),false,nullptr,ETeleportType::TeleportPhysics);

    const double Now=GetWorld()->GetTimeSeconds();
    auto* ASC=Monster->GetAbilitySystemComponent();
    const bool bAttacking=ASC && ASC->HasMatchingGameplayTag(FGameplayTag::RequestGameplayTag(TEXT("State.Attacking")));
    if (bAttacking) { bEscortWasAttacking=true;return; } // 공격 중 방향은 공격 능력이 맞춘다.
    if (bEscortWasAttacking) { bEscortWasAttacking=false;EscortNextAttackTime=Now+AttackInterval; }
    if (!Monster->IsBlocking()) Monster->StartBlocking();

    // 근접 공격 사거리(거리·높이·가림) 안에 있는 가장 가까운 살아 있는 플레이어
    const TSubclassOf<UWHMonsterMeleeAbility> AttackClass=Monster->GetMeleeAbilityClass();
    const UWHMonsterMeleeAbility* Attack=AttackClass?AttackClass.GetDefaultObject():nullptr;
    AWHCharacter* InRange=nullptr;double BestDistSq=TNumericLimits<double>::Max();
    if (Attack) if (const AGameStateBase* GameState=GetWorld()->GetGameState())
        for (const APlayerState* PlayerState:GameState->PlayerArray)
        {
            auto* Player=PlayerState?Cast<AWHCharacter>(PlayerState->GetPawn()):nullptr;
            if (!Player || Player->IsDead() || !Attack->CanStartMeleeAttack(Monster,Player)) continue;
            const double DistSq=FVector::DistSquared2D(Player->GetActorLocation(),Monster->GetActorLocation());
            if (DistSq<BestDistSq) { BestDistSq=DistSq;InRange=Player; }
        }
    if (InRange) { EscortTarget=InRange;EscortTargetSeenTime=Now; }
    else if (auto* Previous=Cast<AWHCharacter>(EscortTarget.Get()); !Previous || Previous->IsDead() || Now-EscortTargetSeenTime>TargetGraceTime)
        EscortTarget.Reset();

    // 대상이 있으면 대상 쪽으로, 없으면 원래 방향으로 돌아간다.
    const AActor* Target=EscortTarget.Get();
    const float DesiredYaw=float(Target?(Target->GetActorLocation()-Monster->GetActorLocation()).Rotation().Yaw:HomeTransform.Rotator().Yaw);
    FRotator Rotation=Monster->GetActorRotation();
    const float NewYaw=FMath::FixedTurn(float(Rotation.Yaw),DesiredYaw,TurnSpeed*Delta);
    if (!FMath::IsNearlyEqual(float(Rotation.Yaw),NewYaw,.01f)) { Rotation.Yaw=NewYaw;Monster->SetActorRotation(Rotation); }

    if (!InRange || !ASC || Now<EscortNextAttackTime || FMath::Abs(FMath::FindDeltaAngleDegrees(NewYaw,DesiredYaw))>AttackFacingAngle) return;
    const FGameplayAbilitySpec* Spec=ASC->FindAbilitySpecFromClass(AttackClass);
    auto* AI=Cast<AAIController>(Monster->GetController());
    UBlackboardComponent* Blackboard=AI?AI->GetBlackboardComponent():nullptr;
    if (!Spec || Spec->IsActive() || !Blackboard) return;
    // 공격 능력은 블랙보드의 TargetActor를 대상으로 쓴다.
    Blackboard->SetValueAsObject(TEXT("TargetActor"),InRange);
    Monster->StopBlocking();
    if (!ASC->TryActivateAbility(Spec->Handle)) { Monster->StartBlocking();EscortNextAttackTime=Now+AttackInterval; }
}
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
            if (Role==EWHCurseRole::Escort) TickEscortGuard(Monster,Delta);
            else if (!Monster->GetActorTransform().Equals(HomeTransform,.1f)) Monster->SetActorTransform(HomeTransform,false,nullptr,ETeleportType::TeleportPhysics);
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


UWHCurseIntroWidget::UWHCurseIntroWidget(const FObjectInitializer& ObjectInitializer):Super(ObjectInitializer)
{
    // WBP_WHTutorialObjective와 같은 에셋을 기본값으로 쓴다(WBP 클래스 기본값에서 교체 가능).
    static ConstructorHelpers::FObjectFinder<UTexture2D> Frame(TEXT("/Game/WH/UI/Textures/T_WHUI_Bar_Frame.T_WHUI_Bar_Frame"));
    static ConstructorHelpers::FObjectFinder<UTexture2D> Divider(TEXT("/Game/WH/UI/Textures/T_WHUI_Fade_H.T_WHUI_Fade_H"));
    static ConstructorHelpers::FObjectFinder<UObject> TitleFontAsset(TEXT("/Game/WH/UI/Fonts/Font_WHUI_Title.Font_WHUI_Title"));
    static ConstructorHelpers::FObjectFinder<UObject> BodyFontAsset(TEXT("/Game/WH/UI/Fonts/Font_WHUI_Body.Font_WHUI_Body"));
    static ConstructorHelpers::FObjectFinder<UTexture2D> Strike(TEXT("/Engine/EngineResources/WhiteSquareTexture.WhiteSquareTexture"));
    FrameTexture=Frame.Object;DividerTexture=Divider.Object;TitleFont=TitleFontAsset.Object;BodyFont=BodyFontAsset.Object;StrikeTexture=Strike.Object;
}
void UWHCurseIntroWidget::NativeOnInitialized()
{
    Super::NativeOnInitialized();
    const float S=PanelScale;
    auto* Background=WidgetTree->ConstructWidget<UBorder>();
    if (FrameTexture)
    {
        // 튜토리얼 목표창 Frame: Box 그리기, 마진 0.25.
        FSlateBrush Brush;Brush.SetResourceObject(FrameTexture);Brush.DrawAs=ESlateBrushDrawType::Box;Brush.Margin=FMargin(.25f);
        Background->SetBrush(Brush);Background->SetBrushColor(FLinearColor::White);
    }
    else Background->SetBrushColor(FLinearColor(.015f,.02f,.035f,.94f));
    Background->SetPadding(FMargin(28*S));
    WidgetTree->RootWidget=Background;
    auto* Column=WidgetTree->ConstructWidget<UVerticalBox>();Background->SetContent(Column);
    Title=WidgetTree->ConstructWidget<UTextBlock>();Column->AddChildToVerticalBox(Title);
    // 튜토리얼 제목색(금색).
    Title->SetColorAndOpacity(FSlateColor(FLinearColor(.830770f,.637597f,.278894f)));
    if (TitleFont) Title->SetFont(FSlateFontInfo(TitleFont,FMath::RoundToInt(24*S),TEXT("Regular")));
    else { auto Font=Title->GetFont();Font.Size=FMath::RoundToInt(24*S);Title->SetFont(Font); }
    if (DividerTexture)
    {
        // 튜토리얼 목표창 Divider: 가로 페이드 + 갈색 틴트.
        auto* DividerSize=WidgetTree->ConstructWidget<USizeBox>();DividerSize->SetHeightOverride(2);
        auto* Divider=WidgetTree->ConstructWidget<UImage>();Divider->SetBrushFromTexture(DividerTexture);
        Divider->SetColorAndOpacity(FLinearColor(.584078f,.371238f,.107023f,.6f));DividerSize->SetContent(Divider);
        Column->AddChildToVerticalBox(DividerSize)->SetPadding(FMargin(0,10*S,0,10*S));
    }
    else if (auto* TitleSlot=Cast<UVerticalBoxSlot>(Title->Slot)) TitleSlot->SetPadding(FMargin(0,0,0,14*S));
    Lines=WidgetTree->ConstructWidget<UVerticalBox>();Column->AddChildToVerticalBox(Lines);
    SetVisibility(ESlateVisibility::HitTestInvisible);
}
void UWHCurseIntroWidget::PresentCurses(const FText& Heading,const TArray<FWHCursePresentationStruct>& Entries)
{
    if (!Lines || !Title) return;
    Title->SetText(Heading);
    while (Texts.Num()<Entries.Num())
    {
        const float S=PanelScale;
        auto* Row=WidgetTree->ConstructWidget<UHorizontalBox>();Lines->AddChildToVerticalBox(Row)->SetPadding(FMargin(0,6*S));
        auto* Size=WidgetTree->ConstructWidget<USizeBox>();Size->SetWidthOverride(44*S);Size->SetHeightOverride(44*S);
        auto* Image=WidgetTree->ConstructWidget<UImage>();Size->SetContent(Image);Row->AddChildToHorizontalBox(Size)->SetPadding(FMargin(0,0,14*S,0));
        auto* Text=WidgetTree->ConstructWidget<UTextBlock>();Text->SetAutoWrapText(true);
        // Auto 슬롯에서는 자동 줄바꿈 폭이 좁게 잡혀 짧은 문구도 넘어가므로, 남은 폭을 모두 쓰는 Fill로 둔다.
        auto* TextSlot=Row->AddChildToHorizontalBox(Text);TextSlot->SetVerticalAlignment(VAlign_Center);TextSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
        if (BodyFont) Text->SetFont(FSlateFontInfo(BodyFont,FMath::RoundToInt(24*S),TEXT("Regular")));
        else { auto Font=Text->GetFont();Font.Size=FMath::RoundToInt(24*S);Text->SetFont(Font); }
        Images.Add(Image);Texts.Add(Text);
    }
    for (int32 I=0;I<Texts.Num();++I)
    {
        const bool bVisible=Entries.IsValidIndex(I);
        Lines->GetChildAt(I)->SetVisibility(bVisible?ESlateVisibility::HitTestInvisible:ESlateVisibility::Collapsed);
        if (!bVisible) continue;
        const bool bCleared=Entries[I].bCleared;
        FLinearColor Color=Entries[I].Color;if (bCleared) Color.A*=ClearedOpacity;
        Texts[I]->SetText(Entries[I].Description);Texts[I]->SetColorAndOpacity(FSlateColor(Color));
        // 풀린 저주는 같은 색을 연하게 하고 가운데 취소선을 긋는다(리소스가 없는 브러시는 취소선을 그리지 않음).
        FSlateBrush Strike;
        if (bCleared && StrikeTexture) { Strike.SetResourceObject(StrikeTexture);Strike.TintColor=FSlateColor(Color); }
        Texts[I]->SetStrikeBrush(Strike);
        Images[I]->SetBrushFromTexture(Entries[I].Icon);Images[I]->SetRenderOpacity(bCleared?ClearedOpacity:1.f);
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
            if ((Kind==EWHCurseKind::ReverseForwardBack || Kind==EWHCurseKind::ReverseLeftRight) && (ReverseMoveAction.IsNull() || ReverseMoveSourceContext.IsNull())) { Reason=TEXT("Missing reverse movement input action/context");return false; }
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
    // 입장 시 월드 일시정지는 사용하지 않는다(bPauseWorldForEntry 무시). 안내창은 전투 중 계속 표시된다.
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
    BeginCombat();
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
    case EWHCurseKind::ReverseForwardBack:return NSLOCTEXT("WHCurse","ReverseForwardBack","전후 이동 반전");
    case EWHCurseKind::ReverseLeftRight:return NSLOCTEXT("WHCurse","ReverseLeftRight","좌우 이동 반전");
    default:return FText::GetEmpty();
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
        // 전투 중(클리어 전까지) 계속 표시한다. 주술사 처치로 풀린 저주 줄은 연하게 + 취소선으로 남긴다.
        TArray<FWHCursePresentationStruct> Entries;uint32 Signature=0;
        if (Assignment && State==EWHCurseRoomState::Combat)
            for (const auto& Selection:Assignment->Curses) if (Groups.IsValidIndex(Selection.Group))
            {
                Signature=HashCombine(Signature,GetTypeHash((Selection.Group*32+int32(Selection.Kind))*2+(Selection.bActive?1:0)+1));
                FWHCursePresentationStruct Entry;Entry.bCleared=!Selection.bActive;
                const float Reduction=Selection.Kind==EWHCurseKind::Slow?SlowReduction:Selection.Kind==EWHCurseKind::AttackDown?AttackReduction:DefenseReduction;
                Entry.Description=Describe(Selection.Kind,Reduction);Entry.Icon=IconFor(Selection.Kind);Entry.Color=Groups[Selection.Group].DisplayColor;Entries.Add(Entry);
            }
        if (bEnableEntryPresentation && IntroWidgetClass && !Entries.IsEmpty())
        {
            if (!Widget)
            {
                Widget=CreateWidget<UWHCurseIntroWidget>(PC,IntroWidgetClass);if (!Widget) continue;
                // 좌측 상단 고정(슬레이트 단위 오프셋).
                Widget->AddToViewport(200);Widget->SetAlignmentInViewport(FVector2D::ZeroVector);
                Widget->SetPositionInViewport(FVector2D(32.f,32.f),false);LocalWidgets.Add(PC,Widget);LocalSignatures.Remove(PC);
            }
            // 계속 떠 있으므로 내용이 바뀔 때만 다시 그린다.
            if (const uint32* Last=LocalSignatures.Find(PC);!Last || *Last!=Signature)
            { Widget->SetDesiredSizeInViewport(FVector2D(680,130+60*Entries.Num())*UWHCurseIntroWidget::PanelScale);Widget->PresentCurses(IntroHeading,Entries);LocalSignatures.Add(PC,Signature); }
        }
        else if (Widget) { Widget->RemoveFromParent();LocalWidgets.Remove(PC);LocalSignatures.Remove(PC); }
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
    LocalWidgets.Reset();LocalSignatures.Reset();Super::EndPlay(Reason);
}

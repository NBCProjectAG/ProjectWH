#include "WHRoomCurseComponent.h"
#include "WHCurseEffects.h"
#include "WH/PCG/WHRoomComponent.h"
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
    DOREPLIFETIME(UWHCurseMemberComponent,MovementOrigin);
}
void UWHCurseMemberComponent::Initialize(EWHCurseRole InRole, bool bGuardPose, const FTransform& Home, const FVector& TowerCenter, UAnimMontage* Montage, float PoseTime, FVector2D Bounds)
{
    Role=InRole; bFixed=Role==EWHCurseRole::Shaman || (Role==EWHCurseRole::Escort && bGuardPose);
    HomeTransform=Home; ShamanMontage=Montage; ShamanPoseTime=PoseTime; MovementBounds=Bounds;
    MovementOrigin=Home;
    MovementOrigin.SetRotation(GetOwner()->GetOwner()?GetOwner()->GetOwner()->GetActorQuat():FQuat::Identity);
    MovementOrigin.SetLocation(FVector(TowerCenter.X,TowerCenter.Y,Home.GetLocation().Z));
    auto* Monster=Cast<AWHMonsterCharacterBase>(GetOwner());
    if (!Monster) return;
    if (auto* Rain=Monster->FindComponentByClass<UWHShamanPoisonRainComponent>()) Rain->bAutoCast=false;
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
        else if (Role==EWHCurseRole::Archer || Role==EWHCurseRole::Escort)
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
    if (Role==EWHCurseRole::Shaman && ShamanMontage && GetNetMode()!=NM_DedicatedServer)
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
    if (WidgetTree->RootWidget) return;
    auto* Background=WidgetTree->ConstructWidget<UBorder>();
    Background->SetBrushColor(FLinearColor(.015f,.02f,.035f,.94f)); Background->SetPadding(FMargin(28));
    WidgetTree->RootWidget=Background;
    auto* Column=WidgetTree->ConstructWidget<UVerticalBox>(); Background->SetContent(Column);
    auto* Title=WidgetTree->ConstructWidget<UTextBlock>();
    Title->SetText(NSLOCTEXT("WHCurse","Title","저주방 · 두 주술사를 처치하여 저주를 해제하세요"));
    Column->AddChildToVerticalBox(Title)->SetPadding(FMargin(0,0,0,14));
    auto AddLine=[&](UImage*& OutImage,UTextBlock*& OutText,FLinearColor Color)
    {
        auto* Row=WidgetTree->ConstructWidget<UHorizontalBox>();
        Column->AddChildToVerticalBox(Row)->SetPadding(FMargin(0,6));
        auto* Size=WidgetTree->ConstructWidget<USizeBox>(); Size->SetWidthOverride(44); Size->SetHeightOverride(44);
        OutImage=WidgetTree->ConstructWidget<UImage>(); Size->SetContent(OutImage); Row->AddChildToHorizontalBox(Size)->SetPadding(FMargin(0,0,14,0));
        OutText=WidgetTree->ConstructWidget<UTextBlock>(); OutText->SetColorAndOpacity(FSlateColor(Color)); OutText->SetAutoWrapText(true);
        Row->AddChildToHorizontalBox(OutText)->SetVerticalAlignment(VAlign_Center);
    };
    UImage* R=nullptr; UImage* B=nullptr; UTextBlock* RT=nullptr; UTextBlock* BT=nullptr;
    AddLine(R,RT,FLinearColor(1,.25f,.2f)); AddLine(B,BT,FLinearColor(.25f,.6f,1));
    RedImage=R;BlueImage=B;RedText=RT;BlueText=BT;
    PrototypeText=WidgetTree->ConstructWidget<UTextBlock>(); PrototypeText->SetColorAndOpacity(FSlateColor(FLinearColor(1,.75f,.3f)));
    PrototypeText->SetText(NSLOCTEXT("WHCurse","Prototype","개발용: 회복 금지·이동 반전은 타 파트 연동 대기"));
    Column->AddChildToVerticalBox(PrototypeText)->SetPadding(FMargin(0,14,0,0));
    SetVisibility(ESlateVisibility::HitTestInvisible);
}
void UWHCurseIntroWidget::Present(const FText& Red,const FText& Blue,UTexture2D* R,UTexture2D* B,bool bPrototype)
{
    if (RedText) RedText->SetText(Red); if (BlueText) BlueText->SetText(Blue);
    if (RedImage) RedImage->SetBrushFromTexture(R); if (BlueImage) BlueImage->SetBrushFromTexture(B);
    if (PrototypeText) PrototypeText->SetVisibility(bPrototype?ESlateVisibility::HitTestInvisible:ESlateVisibility::Collapsed);
}

UWHRoomCurseComponent::UWHRoomCurseComponent()
{
    SetIsReplicatedByDefault(true); PrimaryComponentTick.bCanEverTick=true; PrimaryComponentTick.bTickEvenWhenPaused=true;
    IntroWidgetClass=UWHCurseIntroWidget::StaticClass();
    CurseEffects.Add(EWHCurseKind::Slow,UWHCurseSlowEffect::StaticClass());
    CurseEffects.Add(EWHCurseKind::AttackDown,UWHCurseAttackEffect::StaticClass());
    CurseEffects.Add(EWHCurseKind::DefenseDown,UWHCurseDefenseEffect::StaticClass());
    CurseEffects.Add(EWHCurseKind::BasicSeal,UWHCurseBasicSealEffect::StaticClass());
    CurseEffects.Add(EWHCurseKind::Skill1Seal,UWHCurseSkill1SealEffect::StaticClass());
    CurseEffects.Add(EWHCurseKind::Skill2Seal,UWHCurseSkill2SealEffect::StaticClass());
    CurseEffects.Add(EWHCurseKind::DashSeal,UWHCurseDashSealEffect::StaticClass());
    ProtectionEffect=UWHCurseProtectionEffect::StaticClass(); FullProtectionEffect=UWHCurseFullProtectionEffect::StaticClass(); ArcherEnrageEffect=UWHCurseArcherEnrageEffect::StaticClass();
    ShamanDead.Init(false,2); LivingEscorts.Init(4,2);
}
void UWHRoomCurseComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(UWHRoomCurseComponent,State); DOREPLIFETIME(UWHRoomCurseComponent,Assignments);
    DOREPLIFETIME(UWHRoomCurseComponent,ShamanDead); DOREPLIFETIME(UWHRoomCurseComponent,LivingEscorts);
    DOREPLIFETIME(UWHRoomCurseComponent,ConfigurationError);
}
void UWHRoomCurseComponent::BeginPlay()
{
    Super::BeginPlay(); Room=GetOwner()->FindComponentByClass<UWHRoomComponent>();
    GetOwner()->PrimaryActorTick.bTickEvenWhenPaused=true;
    if (!GetOwner()->HasAuthority()) return;
    Random.Initialize(bUseFixedRandomSeed ? RandomSeed : int32(GetTypeHash(FGuid::NewGuid())));
    UE_LOG(LogWHCurseRoom,Log,TEXT("Server curse seed: %d (fixed: %s)"),Random.GetInitialSeed(),bUseFixedRandomSeed?TEXT("true"):TEXT("false"));
    if (!Room.IsValid() || !Room->ConfigureManualClearRule()) { State=EWHCurseRoomState::ConfigurationError;ConfigurationError=TEXT("Manual room rule unavailable");return; }
    if (bInitializeStandalonePreview && GetNetMode()==NM_Standalone) Room->InitRoom(true,{});
}
bool UWHRoomCurseComponent::ValidateConfiguration(FString& Reason) const
{
    if (!bPrototypeImplementedCursesOnly) { Reason=TEXT("회복 금지·이동 입력 반전 연동 전입니다. 개발용 시험 모드를 명시적으로 켜세요.");return false; }
    if (SpawnSlots.Num()!=28) { Reason=TEXT("Exactly 28 spawn slots are required.");return false; }
    int32 Counts[2][4]={{0}};TSet<FName> Names;
    for (const auto& S:SpawnSlots)
    {
        if (!S.MonsterClass || S.ComponentName.IsNone() || Names.Contains(S.ComponentName) || S.Tower<0 || S.Tower>1) { Reason=TEXT("Invalid/duplicate monster slot");return false; }
        Names.Add(S.ComponentName);Counts[S.Tower][int32(S.Role)]++;
        bool bFound=false;TInlineComponentArray<USceneComponent*> Components(GetOwner());
        for (auto* C:Components) if (C->GetFName()==S.ComponentName) bFound=true;
        if (!bFound) { Reason=FString::Printf(TEXT("Missing placement component: %s"),*S.ComponentName.ToString());return false; }
    }
    for (int32 T=0;T<2;++T) if (Counts[T][0]!=1 || Counts[T][1]!=4 || Counts[T][2]!=4 || Counts[T][3]!=5) { Reason=TEXT("Each tower needs 1 shaman, 4 escorts, 4 archers, 5 goblins.");return false; }
    if (!ProtectionEffect || !FullProtectionEffect || !ArcherEnrageEffect || !ShamanPoseMontage) { Reason=TEXT("Missing room effects or shaman montage");return false; }
    for (EWHCurseKind K:{EWHCurseKind::Slow,EWHCurseKind::AttackDown,EWHCurseKind::DefenseDown,EWHCurseKind::BasicSeal,EWHCurseKind::Skill1Seal,EWHCurseKind::Skill2Seal,EWHCurseKind::DashSeal})
        if (!CurseEffects.Contains(K) || !CurseEffects[K]) { Reason=TEXT("Missing implemented curse GE");return false; }
    Reason.Reset();return true;
}
FActiveGameplayEffectHandle UWHRoomCurseComponent::Apply(UAbilitySystemComponent* ASC,TSubclassOf<UGameplayEffect> Effect,float Multiplier) const
{
    if (!ASC || !Effect) return {};
    FGameplayEffectContextHandle Context=ASC->MakeEffectContext();Context.AddSourceObject(this);
    FGameplayEffectSpec Spec(Effect.GetDefaultObject(),Context,1.f);
    Spec.SetSetByCallerMagnitude(FGameplayTag::RequestGameplayTag(TEXT("Data.Room.Curse.Multiplier")),Multiplier);
    return ASC->ApplyGameplayEffectSpecToSelf(Spec);
}
void UWHRoomCurseComponent::StartEncounter()
{
    // Wait for an unrelated pause to finish; never take ownership of it.
    if (UGameplayStatics::IsGamePaused(this)) return;
    FString Reason;
    if (!ValidateConfiguration(Reason)) { ConfigurationError=Reason;State=EWHCurseRoomState::ConfigurationError;UE_LOG(LogWHCurseRoom,Error,TEXT("%s"),*Reason);return; }
    if (Room->GetRoomState()==EWHRoomStateType::Unvisited) Room->StartRoom();
    if (Room->GetRoomState()!=EWHRoomStateType::Active) return;
    const auto Players=Room->GetPlayersInRoom();
    for (auto* Player:Players)
    {
        FWHCurseAssignment A;A.Player=Player;A.Red=EWHCurseKind(Random.RandRange(0,2));
        // Visible prototype mode: three implemented BLUE categories, with a second draw for skill slot.
        const int32 Blue=Random.RandRange(0,2);
        A.Blue=Blue==0?EWHCurseKind::BasicSeal:Blue==2?EWHCurseKind::DashSeal:Random.RandRange(0,1)==0?EWHCurseKind::Skill1Seal:EWHCurseKind::Skill2Seal;
        Assignments.Add(A);PlayerEffects.AddDefaulted();ApplyAssignment(Assignments.Num()-1);
    }
    if (bEnableEntryPresentation)
    {
        APlayerController* Participant=nullptr;
        for (const auto& A:Assignments)
            if (auto* PC=A.Player?Cast<APlayerController>(A.Player->GetOwner()):nullptr; IsValid(PC)) { Participant=PC;break; }
        auto* Mode=GetWorld()->GetAuthGameMode();
        // Bind to the room, not the requesting controller: disconnection cannot orphan the timer/delegate.
        bOwnsPause=Mode && Participant && Mode->SetPause(Participant,FCanUnpause::CreateUObject(this,&ThisClass::CanReleaseIntroPause));
        if (!bOwnsPause)
        {
            for (int32 I=0;I<PlayerEffects.Num();++I) RemovePlayerEffects(I,true,true);
            ConfigurationError=TEXT("World pause rejected by GameMode");State=EWHCurseRoomState::ConfigurationError;return;
        }
        PauseGameMode=Mode;
    }
    // Pause BEFORE spawning: no monster gets an unpaused Preparing/AI/attack window.
    TInlineComponentArray<USceneComponent*> Components(GetOwner());
    for (const auto& S:SpawnSlots)
    {
        auto* Point=*Components.FindByPredicate([&](const USceneComponent* C){return C->GetFName()==S.ComponentName;});
        FTransform Transform=Point->GetComponentTransform();Transform.SetScale3D(FVector::OneVector);
        const auto* Defaults=S.MonsterClass.GetDefaultObject();
        Transform.AddToTranslation(FVector(0,0,Defaults->GetCapsuleComponent()->GetScaledCapsuleHalfHeight()+2));
        FActorSpawnParameters Params;Params.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;Params.Owner=GetOwner();
        auto* Monster=GetWorld()->SpawnActor<AWHMonsterCharacterBase>(S.MonsterClass,Transform,Params);
        if (!Monster) { ReleasePause();State=EWHCurseRoomState::ConfigurationError;ConfigurationError=TEXT("Monster spawn failed");return; }
        Monster->Tags.AddUnique(TEXT("CurseRoomMonster"));Monster->Tags.AddUnique(S.Tower==0?TEXT("CurseRedTower"):TEXT("CurseBlueTower"));
        TInlineComponentArray<UWHLootComponent*> Loots(Monster);
        for (auto* Loot:Loots) Loot->SetLootSuppressed(bSuppressCombatDrops);
        auto* Policy=NewObject<UWHCurseMemberComponent>(Monster);Monster->AddInstanceComponent(Policy);Policy->RegisterComponent();
        const FName CenterName=S.Tower==0?TEXT("CurseTower_Red"):TEXT("CurseTower_Blue");
        auto** Center=Components.FindByPredicate([&](const USceneComponent* C){return C->GetFName()==CenterName;});
        Policy->Initialize(S.Role,bFixedEscortGuardPose,Transform,Center?(*Center)->GetComponentLocation():Transform.GetLocation(),ShamanPoseMontage,ShamanPoseTime,TowerMovementBounds);
        Members.Add({Monster,S.Role,S.Tower});Room->RegisterRoomMonster(Monster);
    }
    UpdateProtection();
    State=bEnableEntryPresentation?EWHCurseRoomState::Intro:EWHCurseRoomState::Combat;
    PauseStartedReal=FPlatformTime::Seconds();GetOwner()->ForceNetUpdate();
    UE_LOG(LogWHCurseRoom,Log,TEXT("Started prototype curse room: 28 monsters, %d participants; external integrations pending"),Assignments.Num());
}
void UWHRoomCurseComponent::ApplyAssignment(int32 Index)
{
    auto& A=Assignments[Index];auto& E=PlayerEffects[Index];
    auto* Pawn=A.Player?Cast<AWHCharacter>(A.Player->GetPawn()):nullptr;
    if (!Pawn || Pawn->IsDead()) return;
    if (E.Pawn.Get()!=Pawn) { RemovePlayerEffects(Index,true,true);E.Pawn=Pawn; }
    auto* ASC=Pawn->GetAbilitySystemComponent();if (!ASC) return;
    if (A.bRedActive && (!E.Red.IsValid() || !ASC->GetActiveGameplayEffect(E.Red)))
    {
        const float Reduction=A.Red==EWHCurseKind::Slow?SlowReduction:A.Red==EWHCurseKind::AttackDown?AttackReduction:DefenseReduction;
        E.Red=Apply(ASC,CurseEffects.FindRef(A.Red),1.f-Reduction);
    }
    if (A.bBlueActive && (!E.Blue.IsValid() || !ASC->GetActiveGameplayEffect(E.Blue))) E.Blue=Apply(ASC,CurseEffects.FindRef(A.Blue),1.f);
}
void UWHRoomCurseComponent::RemovePlayerEffects(int32 Index,bool bRed,bool bBlue)
{
    if (!PlayerEffects.IsValidIndex(Index)) return;
    auto& E=PlayerEffects[Index];auto* ASC=E.Pawn.IsValid()?E.Pawn->GetAbilitySystemComponent():nullptr;
    if (bRed) { if (ASC && E.Red.IsValid()) ASC->RemoveActiveGameplayEffect(E.Red);E.Red.Invalidate(); }
    if (bBlue) { if (ASC && E.Blue.IsValid()) ASC->RemoveActiveGameplayEffect(E.Blue);E.Blue.Invalidate(); }
}
void UWHRoomCurseComponent::UpdateProtection()
{
    for (auto& M:Members)
    {
        if (M.Role!=EWHCurseRole::Shaman || !M.Monster.IsValid() || M.Monster->IsDead()) continue;
        auto* ASC=M.Monster->GetAbilitySystemComponent();const bool bFull=LivingEscorts[M.Tower]==4;
        const float Multiplier=1.f-.25f*LivingEscorts[M.Tower];
        if (M.Protection.IsValid() && M.bFullProtection==bFull)
        {
            if (!bFull) ASC->UpdateActiveGameplayEffectSetByCallerMagnitude(M.Protection,FGameplayTag::RequestGameplayTag(TEXT("Data.Room.Curse.Multiplier")),Multiplier);
        }
        else
        {
            if (M.Protection.IsValid()) ASC->RemoveActiveGameplayEffect(M.Protection);
            M.Protection=Apply(ASC,bFull?FullProtectionEffect:ProtectionEffect,Multiplier);M.bFullProtection=bFull;
        }
    }
}
void UWHRoomCurseComponent::UpdateEncounter()
{
    LivingEscorts.Init(0,2);
    for (auto& M:Members)
    {
        if (!M.Monster.IsValid())
        {
            if (!M.bDeathObserved)
            {
                UE_LOG(LogWHCurseRoom,Warning,TEXT("Curse member disappeared without a death event; treating as dead (role=%d, tower=%d)"),int32(M.Role),M.Tower);
                M.bDeathObserved=true;
            }
            if (M.Role==EWHCurseRole::Shaman) ShamanDead[M.Tower]=true;
            continue;
        }
        if (M.Monster->IsDead())
        {
            M.bDeathObserved=true;if (M.Role==EWHCurseRole::Shaman) ShamanDead[M.Tower]=true;
        }
        else if (M.Role==EWHCurseRole::Escort) LivingEscorts[M.Tower]++;
    }
    // Observe BOTH deaths before enrage: simultaneous shaman deaths go straight to completion.
    for (int32 I=0;I<Assignments.Num();++I)
    {
        auto& A=Assignments[I];
        if (A.bRedActive && ShamanDead[0]) { A.bRedActive=false;RemovePlayerEffects(I,true,false); }
        if (A.bBlueActive && ShamanDead[1]) { A.bBlueActive=false;RemovePlayerEffects(I,false,true); }
    }
    if (ShamanDead[0] && ShamanDead[1]) { FinishEncounter();return; }
    UpdateProtection();
    for (auto& M:Members)
        if (M.Role==EWHCurseRole::Archer && ShamanDead[M.Tower] && !M.bEnraged && M.Monster.IsValid() && !M.Monster->IsDead())
        { Apply(M.Monster->GetAbilitySystemComponent(),ArcherEnrageEffect,2.f);M.bEnraged=true; }
    for (int32 I=0;I<Assignments.Num();++I) ApplyAssignment(I);
}
void UWHRoomCurseComponent::FinishEncounter()
{
    if (State==EWHCurseRoomState::Completing || State==EWHCurseRoomState::Cleared) return;
    State=EWHCurseRoomState::Completing;ReleasePause();
    for (int32 I=0;I<Assignments.Num();++I) { Assignments[I].bRedActive=false;Assignments[I].bBlueActive=false;RemovePlayerEffects(I,true,true); }
    for (auto& M:Members) if (auto* Monster=M.Monster.Get(); Monster && !Monster->IsDead())
    {
        TInlineComponentArray<UWHLootComponent*> Loots(Monster);
        for (auto* Loot:Loots) Loot->SetLootSuppressed(true);
        // Room completion is not a player damage event. Existing monster Health delegate handles death.
        Monster->GetAbilitySystemComponent()->SetNumericAttributeBase(UWHCharacterAttributeSet::GetHealthAttribute(),0.f);
        M.bDeathObserved=Monster->IsDead();
    }
    // Only attacks owned/instigated by this room's monsters; unrelated rooms and player attacks remain intact.
    TArray<AActor*> Attacks;
    for (TActorIterator<AActor> It(GetWorld());It;++It)
    {
        AActor* Attack=*It;
        if (!(Attack->IsA<AWHProjectile>() || Attack->IsA<AWHPersistentField>() || Attack->IsA<AWHShamanPoisonRain>())) continue;
        if (Members.ContainsByPredicate([&](const FMember& M){return M.Monster.IsValid() && (Attack->GetInstigator()==M.Monster.Get() || Attack->GetOwner()==M.Monster.Get());})) Attacks.Add(Attack);
    }
    for (AActor* Attack:Attacks) Attack->Destroy();
    if (Room.IsValid()) Room->ClearRoom();State=EWHCurseRoomState::Cleared;GetOwner()->ForceNetUpdate();
    UE_LOG(LogWHCurseRoom,Log,TEXT("Both shamans dead: remaining room monsters died with loot suppressed"));
}
void UWHRoomCurseComponent::ReleasePause()
{
    if (!bOwnsPause) return;
    bOwnsPause=false;
    // ClearPause runs on the server and evaluates pause delegates without needing a connected PC.
    if (auto* Mode=PauseGameMode.Get()) Mode->ClearPause();
    PauseGameMode.Reset();
}
bool UWHRoomCurseComponent::CanReleaseIntroPause() const { return !bOwnsPause; }
void UWHRoomCurseComponent::TickComponent(float Delta,ELevelTick Type,FActorComponentTickFunction* Fn)
{
    Super::TickComponent(Delta,Type,Fn);UpdateLocalPresentation();
    if (!GetOwner()->HasAuthority()) return;
    const double Now=FPlatformTime::Seconds();
    if (State==EWHCurseRoomState::Waiting && Room.IsValid())
    {
        const auto Inside=Room->GetPlayersInRoom();int32 Expected=0;bool bReady=true;
        for (auto It=GetWorld()->GetPlayerControllerIterator();It;++It)
        {
            auto* PC=It->Get();if (!PC || !PC->PlayerState || PC->PlayerState->IsOnlyASpectator()) continue;
            auto* Pawn=Cast<AWHCharacter>(PC->GetPawn());
            if (!Pawn) { bReady=false;continue; }
            if (Pawn->IsDead()) continue;
            ++Expected;if (!Inside.Contains(PC->PlayerState)) bReady=false;
        }
        if (bReady && Expected>0 && Inside.Num()==Expected) StartEncounter();
    }
    else if (State==EWHCurseRoomState::Intro && Now-PauseStartedReal>=IntroSeconds)
    {
        ReleasePause();State=EWHCurseRoomState::Combat;GetOwner()->ForceNetUpdate();
        UE_LOG(LogWHCurseRoom,Log,TEXT("Intro auto-resumed after %.3f real seconds"),Now-PauseStartedReal);
    }
    else if (State==EWHCurseRoomState::Combat && Now>=NextCheckReal)
    { NextCheckReal=Now+.05;UpdateEncounter(); }
}
FText UWHRoomCurseComponent::Describe(EWHCurseKind K,float Reduction)
{
    switch (K)
    {
    case EWHCurseKind::Slow:return FText::Format(NSLOCTEXT("WHCurse","Slow","이동속도 {0}% 감소"),FText::AsNumber(FMath::RoundToInt(Reduction*100)));
    case EWHCurseKind::AttackDown:return FText::Format(NSLOCTEXT("WHCurse","Attack","공격력 {0}% 감소"),FText::AsNumber(FMath::RoundToInt(Reduction*100)));
    case EWHCurseKind::DefenseDown:return FText::Format(NSLOCTEXT("WHCurse","Defense","방어력 {0}% 감소"),FText::AsNumber(FMath::RoundToInt(Reduction*100)));
    case EWHCurseKind::BasicSeal:return NSLOCTEXT("WHCurse","Basic","평타 사용 불가");
    case EWHCurseKind::Skill1Seal:return NSLOCTEXT("WHCurse","Skill1","스킬 1 봉인");
    case EWHCurseKind::Skill2Seal:return NSLOCTEXT("WHCurse","Skill2","스킬 2 봉인");
    case EWHCurseKind::DashSeal:return NSLOCTEXT("WHCurse","Dash","대시 사용 불가");
    case EWHCurseKind::NoHealing:return NSLOCTEXT("WHCurse","Heal","회복 불가 · 연동 대기");
    default:return NSLOCTEXT("WHCurse","Reverse","이동 입력 반전 · 연동 대기");
    }
}
UTexture2D* UWHRoomCurseComponent::IconFor(EWHCurseKind Kind) const
{
    const auto Effect=CurseEffects.FindRef(Kind);if (!Effect) return nullptr;
    const auto* Data=Effect.GetDefaultObject()->FindComponent<UWHStatusEffectUIData>();return Data?Data->Icon.LoadSynchronous():nullptr;
}
void UWHRoomCurseComponent::UpdateLocalPresentation()
{
    if (GetNetMode()==NM_DedicatedServer) return;
    const bool bShow=State==EWHCurseRoomState::Preparing || State==EWHCurseRoomState::Intro;
    for (auto It=GetWorld()->GetPlayerControllerIterator();It;++It)
    {
        auto* PC=It->Get();if (!PC || !PC->IsLocalController()) continue;
        const auto* A=Assignments.FindByPredicate([&](const FWHCurseAssignment& X){return X.Player==PC->PlayerState;});
        auto* Widget=LocalWidgets.FindRef(PC).Get();
        if (bShow && A)
        {
            if (!Widget && IntroWidgetClass)
            {
                Widget=CreateWidget<UWHCurseIntroWidget>(PC,IntroWidgetClass);if (!Widget) continue;
                Widget->AddToViewport(200);Widget->SetAlignmentInViewport(FVector2D(.5,.5));
                int32 Width=1280,Height=720;PC->GetViewportSize(Width,Height);
                Widget->SetPositionInViewport(FVector2D(Width*.5f,180.f),false);
                Widget->SetDesiredSizeInViewport(FVector2D(680,230));LocalWidgets.Add(PC,Widget);
            }
            const float Reduction=A->Red==EWHCurseKind::Slow?SlowReduction:A->Red==EWHCurseKind::AttackDown?AttackReduction:DefenseReduction;
            if (Widget) Widget->Present(Describe(A->Red,Reduction),Describe(A->Blue,0),IconFor(A->Red),IconFor(A->Blue),bPrototypeImplementedCursesOnly);
        }
        else if (Widget) { Widget->RemoveFromParent();LocalWidgets.Remove(PC); }
    }
}
void UWHRoomCurseComponent::EndPlay(const EEndPlayReason::Type Reason)
{
    if (GetOwner()->HasAuthority())
    {
        ReleasePause();for (int32 I=0;I<PlayerEffects.Num();++I) RemovePlayerEffects(I,true,true);
        for (auto& M:Members) if (auto* Monster=M.Monster.Get()) if (auto* ASC=Monster->GetAbilitySystemComponent()) if (M.Protection.IsValid()) ASC->RemoveActiveGameplayEffect(M.Protection);
    }
    for (auto& Pair:LocalWidgets) if (auto* Widget=Pair.Value.Get()) Widget->RemoveFromParent();
    LocalWidgets.Reset();Super::EndPlay(Reason);
}

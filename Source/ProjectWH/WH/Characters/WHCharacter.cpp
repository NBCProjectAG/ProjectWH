#include "WHCharacter.h"
#include "WHCharacterMovementComponent.h"
#include "WHAnimInstance.h"
#include "WHFloatingOrbComponent.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "WHWeaponVisualDataAsset.h"
#include "WHHeroData.h"
#include "WHMotionData.h"
#include "WHHeroStatRowStruct.h"
#include "Engine/AssetManager.h"
#include "Net/UnrealNetwork.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "TimerManager.h"
#include "Engine/OverlapResult.h"
#include "Abilities/GameplayAbility.h"
#include "../Core/WHPlayerController.h"
#include "../Core/WHGameMode.h"
#include "../Core/WHPlayerState.h"
#include "../Core/Message/WHMessageTags.h"
#include "../AbilitySystem/Component/WHAbilitySystemComponent.h"
#include "../AbilitySystem/Component/WHAugmentComponent.h"
#include "../Combat/WHLockOnComponent.h"
#include "../Combat/WHCombatSettings.h"
#include "../Interaction/WHInteractionComponent.h"
#include "../AbilitySystem/Component/WHStatusEffectComponent.h"
#include "../Item/Components/WHRelicComponent.h"
#include "../AbilitySystem/Attribute/WHCharacterAttributeSet.h"
#include "../AbilitySystem/Ability/WHGameplayAbility.h"
#include "../AbilitySystem/Ability/WHAbility_BasicAttack.h"
#include "../AbilitySystem/Ability/WHAbility_Dash.h"
#include "../AbilitySystem/Ability/WHAbility_Dodge.h"
#include "../AbilitySystem/Ability/WHAbility_HitReact.h"
#include "../Combat/WHGhostTrail.h"
#include "Kismet/GameplayStatics.h"
#include "Components/AudioComponent.h"
#include "WH/Audio/WHAudioSettings.h"
#include "GameFramework/WorldSettings.h"
#include "../AbilitySystem/Ability/WHTargetActor_FieldGrid.h"
#include "ProjectWH.h"
#include "../Input/WHInputUserSettings.h"
#include "WH/UI/InGame/WHFloorMapWidget.h"
#include "EngineUtils.h"
#include "WH/Monster/WHMonsterCharacterBase.h"
#include "WH/Monster/Hitbox/WHMonsterWeaponHitbox.h"

AWHCharacter::AWHCharacter(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer.SetDefaultSubobjectClass<UWHCharacterMovementComponent>(ACharacter::CharacterMovementComponentName))
{
	// 근접 콤보 중 몸 회전만 Tick에서 한다 (평소엔 꺼 둠)
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;

	// 다른 플레이어가 내 카메라 암을 밀어내지 않게 한다 (Pawn 프리셋은 Camera를 Block)
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	GetMesh()->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);

	// Don't rotate character when the camera rotates. Let that just affect the camera.
	bUseControllerRotationPitch = false;
	bUseControllerRotationYaw = false;
	bUseControllerRotationRoll = false;

	// Configure character movement
	UCharacterMovementComponent* MoveComp = GetCharacterMovement();
	if (MoveComp)
	{
		MoveComp->bOrientRotationToMovement = true; // Character moves in the direction of input...
		MoveComp->RotationRate = FRotator(0.0f, 720.0f, 0.0f); // ...at this rotation rate
		MoveComp->JumpZVelocity = 600.f;
		MoveComp->AirControl = 0.35f;
		MoveComp->MinAnalogWalkSpeed = 20.f;
		MoveComp->BrakingDecelerationWalking = 2000.f;
		MoveComp->BrakingDecelerationFalling = 1500.0f;
	}

	// Create a camera boom (pulls in towards the player if there is a collision)
	CameraBoom = CreateDefaultSubobject<USpringArmComponent>(TEXT("CameraBoom"));
	CameraBoom->SetupAttachment(RootComponent);
	CameraBoom->TargetArmLength = 350.0f; // Comfortable 3rd person distance
	CameraBoom->SocketOffset = FVector::ZeroVector; // Centered behind character (no lopsided offset)
	CameraBoom->TargetOffset = FVector(0.0f, 0.0f, 50.0f); // Look at upper body/shoulders, not pelvis
	CameraBoom->bUsePawnControlRotation = true; // Rotate the arm based on the controller
	CameraBoom->bDoCollisionTest = true;
	CameraBoom->ProbeSize = 12.0f; // 캡슐 반지름(26)보다 충분히 작게: 벽에 붙었을 때 시작점이 벽에 박혀 카메라가 튀지 않게

	// Create a follow camera
	FollowCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("FollowCamera"));
	FollowCamera->SetupAttachment(CameraBoom, USpringArmComponent::SocketName); // Attach camera to end of boom
	FollowCamera->bUsePawnControlRotation = false; // Camera does not rotate relative to arm

	WeaponMeshComponent = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("WeaponMesh"));
	WeaponMeshComponent->SetupAttachment(GetMesh(), TEXT("weapon_r"));
	WeaponMeshComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	WeaponMeshComponent->SetGenerateOverlapEvents(false);
	WeaponMeshComponent->CanCharacterStepUpOn = ECB_No;

	AuraComponent = CreateDefaultSubobject<UNiagaraComponent>(TEXT("AuraComponent"));
	AuraComponent->SetupAttachment(RootComponent);
	AuraComponent->bAutoActivate = false;

	// 보조광은 조명 채널 2만 비추고, 캐릭터 메시·무기만 채널 2를 같이 받는다 (바닥·벽은 안 밝힌다)
	CharacterFillLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("CharacterFillLight"));
	CharacterFillLight->SetupAttachment(RootComponent);
	CharacterFillLight->SetCastShadows(false);
	CharacterFillLight->SetLightingChannels(false, false, true);
	GetMesh()->LightingChannels.bChannel2 = true;
	WeaponMeshComponent->LightingChannels.bChannel2 = true;

	// 캐릭터 픽셀 표시 (스텐실 1). 카메라 후처리가 이 영역만 불빛 색 물듦을 줄인다
	GetMesh()->SetRenderCustomDepth(true);
	GetMesh()->SetCustomDepthStencilValue(1);
	WeaponMeshComponent->SetRenderCustomDepth(true);
	WeaponMeshComponent->SetCustomDepthStencilValue(1);

	// Ability System Setup
	AbilitySystemComponent = CreateDefaultSubobject<UWHAbilitySystemComponent>(TEXT("AbilitySystemComponent"));
	AttributeSet = CreateDefaultSubobject<UWHCharacterAttributeSet>(TEXT("AttributeSet"));
	AugmentComponent = CreateDefaultSubobject<UWHAugmentComponent>(TEXT("AugmentComponent"));
	LockOnComponent = CreateDefaultSubobject<UWHLockOnComponent>(TEXT("LockOnComponent"));
	InteractionComponent = CreateDefaultSubobject<UWHInteractionComponent>(TEXT("InteractionComponent"));
	StatusEffectComponent = CreateDefaultSubobject<UWHStatusEffectComponent>(TEXT("StatusEffectComponent"));

	// Default team tag for hero characters
	TeamTag = FGameplayTag::RequestGameplayTag(TEXT("Team.Player"), false);
}

UAbilitySystemComponent* AWHCharacter::GetAbilitySystemComponent() const
{
	return AbilitySystemComponent;
}

void AWHCharacter::PossessedBy(AController* NewController)
{
	Super::PossessedBy(NewController);
	InitAbilityActorInfo();
	if (HasAuthority())
	{
		InitializeHeroStats();
	}
	GiveStartupAbilities();
	if (const APlayerState* PS = GetPlayerState())
	{
		StatusEffectComponent->SetRelicSource(PS->FindComponentByClass<UWHRelicComponent>());
	}

	// 원소 선택은 봉인: 원소를 쓰는 직업은 영웅 정의의 고정 원소로 시작한다. 증강 컴포넌트 BeginPlay 뒤에 고른다.
	// 이어 하기로 저장된 원소가 먼저 들어왔으면(FinishRestartPlayer) 그대로 둔다.
	if (HasAuthority() && HeroData && HeroData->bUsesElement && AugmentComponent)
	{
		GetWorldTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(this, [this]()
		{
			const AWHPlayerState* WHPS = GetPlayerState<AWHPlayerState>();
			if (WHPS && WHPS->GetStartingElement().IsNone() && HeroData)
			{
				AugmentComponent->RequestSelectStartingElement(HeroData->FixedElement);
			}
		}));
	}
}

void AWHCharacter::GiveStartupAbilities()
{
	// In multiplayer, abilities must only be granted on the server authority
	if (!HasAuthority() || !AbilitySystemComponent || bAbilitiesGiven)
	{
		return;
	}

	// Grant action-specific ability classes
	if (BasicAttackAbilityClass)
	{
		AbilitySystemComponent->GiveAbility(FGameplayAbilitySpec(BasicAttackAbilityClass, 1, INDEX_NONE, this));
	}
	if (DashAbilityClass)
	{
		AbilitySystemComponent->GiveAbility(FGameplayAbilitySpec(DashAbilityClass, 1, INDEX_NONE, this));
	}
	if (DodgeAbilityClass)
	{
		AbilitySystemComponent->GiveAbility(FGameplayAbilitySpec(DodgeAbilityClass, 1, INDEX_NONE, this));
	}
	if (Skill1AbilityClass)
	{
		AbilitySystemComponent->GiveAbility(FGameplayAbilitySpec(Skill1AbilityClass, 1, INDEX_NONE, this));
	}
	if (Skill2AbilityClass)
	{
		AbilitySystemComponent->GiveAbility(FGameplayAbilitySpec(Skill2AbilityClass, 1, INDEX_NONE, this));
	}
	if (HitReactAbilityClass)
	{
		AbilitySystemComponent->GiveAbility(FGameplayAbilitySpec(HitReactAbilityClass, 1, INDEX_NONE, this));
	}

	// Grant generic startup abilities
	for (const TSubclassOf<UWHGameplayAbility>& AbilityClass : StartupAbilities)
	{
		if (AbilityClass)
		{
			AbilitySystemComponent->GiveAbility(FGameplayAbilitySpec(AbilityClass, 1, INDEX_NONE, this));
		}
	}

	// 기본공격/스킬/대쉬/회피 사용 횟수 (서버에서 실제로 발동된 것만)
	AbilitySystemComponent->AbilityActivatedCallbacks.AddUObject(this, &AWHCharacter::HandleAbilityActivated);
	// 피격 반응이 끝나면 잠깐 다시 묶이지 않게 (ReactToHit)
	AbilitySystemComponent->OnAbilityEnded.AddUObject(this, &AWHCharacter::HandleAbilityEnded);

	bAbilitiesGiven = true;
	UE_LOG(LogTemp, Log, TEXT("[WHCharacter] Startup abilities successfully granted to %s"), *GetName());
}

void AWHCharacter::OnRep_PlayerState()
{
	Super::OnRep_PlayerState();
	InitAbilityActorInfo();
	RefreshElementVisuals();
	StatusEffectComponent->RefreshDisplay();
}

void AWHCharacter::RefreshElementVisuals()
{
	if (GetNetMode() == NM_DedicatedServer)
	{
		return;
	}

	const AWHPlayerState* WHPS = GetPlayerState<AWHPlayerState>();
	const FName Element = WHPS ? WHPS->GetStartingElement() : NAME_None;
	const FWHElementVisualStruct* Visual = ElementVisuals.Find(Element);
	if (Element == AppliedVisualElement || (!Visual && !Element.IsNone()))
	{
		return;
	}
	AppliedVisualElement = Element;

	if (UWHFloatingOrbComponent* Orb = FindComponentByClass<UWHFloatingOrbComponent>())
	{
		Orb->SetOrbMaterial(Visual ? Visual->OrbMaterial.Get() : nullptr);
	}

	// 원소 해제 (개발 도구): 오라를 끄고 눈·머리를 원래 머티리얼 값으로
	if (!Visual)
	{
		AuraComponent->Deactivate();
		USkeletalMeshComponent* MeshComp = GetMesh();
		const int32 FaceIndex = MeshComp->GetMaterialIndex(FaceMaterialSlot);
		UMaterialInstanceDynamic* FaceMID = FaceIndex != INDEX_NONE ? Cast<UMaterialInstanceDynamic>(MeshComp->GetMaterial(FaceIndex)) : nullptr;
		if (FaceMID && FaceMID->Parent)
		{
			for (const FName& Param : EyeTextureParameters)
			{
				UTexture* Original = nullptr;
				if (FaceMID->Parent->GetTextureParameterValue(FHashedMaterialParameterInfo(Param), Original))
				{
					FaceMID->SetTextureParameterValue(Param, Original);
				}
			}
		}
		const int32 HairIndex = MeshComp->GetMaterialIndex(HairMaterialSlot);
		UMaterialInstanceDynamic* HairMID = HairIndex != INDEX_NONE ? Cast<UMaterialInstanceDynamic>(MeshComp->GetMaterial(HairIndex)) : nullptr;
		if (HairMID && HairMID->Parent)
		{
			for (const FName& Param : HairColorParameters)
			{
				FLinearColor Original;
				if (HairMID->Parent->GetVectorParameterValue(FHashedMaterialParameterInfo(Param), Original))
				{
					HairMID->SetVectorParameterValue(Param, Original);
				}
			}
		}
		return;
	}

	if (Visual->AuraSystem)
	{
		AuraComponent->SetAsset(Visual->AuraSystem);
		for (const TPair<FName, FVector>& Color : Visual->AuraColors)
		{
			AuraComponent->SetVariableVec3(Color.Key, Color.Value);
		}
		AuraComponent->Activate(true);
	}

	USkeletalMeshComponent* MeshComp = GetMesh();
	const int32 FaceIndex = MeshComp->GetMaterialIndex(FaceMaterialSlot);
	if (Visual->EyeTexture && FaceIndex != INDEX_NONE)
	{
		if (UMaterialInstanceDynamic* MID = MeshComp->CreateDynamicMaterialInstance(FaceIndex))
		{
			for (const FName& Param : EyeTextureParameters)
			{
				MID->SetTextureParameterValue(Param, Visual->EyeTexture);
			}
		}
	}

	const int32 HairIndex = MeshComp->GetMaterialIndex(HairMaterialSlot);
	UMaterialInstanceDynamic* HairMID = HairIndex != INDEX_NONE ? MeshComp->CreateDynamicMaterialInstance(HairIndex) : nullptr;
	if (HairMID && HairMID->Parent)
	{
		// 원래 값(부모 머티리얼)에 곱하므로 원소를 바꿔도 색이 겹쳐 쌓이지 않는다
		for (const FName& Param : HairColorParameters)
		{
			FLinearColor Base;
			if (HairMID->Parent->GetVectorParameterValue(FHashedMaterialParameterInfo(Param), Base))
			{
				HairMID->SetVectorParameterValue(Param, Base * Visual->HairColor);
			}
		}
	}
}

void AWHCharacter::SetFaceExpressionActive(FName Expression, bool bActive)
{
	if (!HasAuthority() || !FaceExpressions.Contains(Expression) || bActive == ActiveFaceExpressions.Contains(Expression))
	{
		return;
	}
	if (bActive)
	{
		ActiveFaceExpressions.Add(Expression);
	}
	else
	{
		ActiveFaceExpressions.Remove(Expression);
	}
	// 리슨/스탠드얼론 호스트는 OnRep이 안 불린다
	ApplyFaceExpressions();
}

void AWHCharacter::ClearFaceExpressions()
{
	if (!HasAuthority() || ActiveFaceExpressions.IsEmpty())
	{
		return;
	}
	ActiveFaceExpressions.Reset();
	ApplyFaceExpressions();
}

TArray<FName> AWHCharacter::GetFaceExpressionNames() const
{
	TArray<FName> Names;
	FaceExpressions.GetKeys(Names);
	return Names;
}

void AWHCharacter::OnRep_ActiveFaceExpressions()
{
	ApplyFaceExpressions();
}

void AWHCharacter::ApplyFaceExpressions()
{
	if (GetNetMode() == NM_DedicatedServer)
	{
		return;
	}

	// 표정들이 쓰는 셰이프키를 모두 0으로 두고, 켜진 표정마다 큰 값으로 올린다 (끈 표정 값이 남지 않게)
	TMap<FName, float> Weights;
	for (const TPair<FName, FWHFaceExpressionStruct>& Expression : FaceExpressions)
	{
		const bool bActive = ActiveFaceExpressions.Contains(Expression.Key);
		for (const TPair<FName, float>& Morph : Expression.Value.MorphTargetWeights)
		{
			float& Weight = Weights.FindOrAdd(Morph.Key, 0.f);
			if (bActive)
			{
				Weight = FMath::Max(Weight, Morph.Value);
			}
		}
	}

	USkeletalMeshComponent* MeshComp = GetMesh();
	for (const TPair<FName, float>& Morph : Weights)
	{
		MeshComp->SetMorphTarget(Morph.Key, Morph.Value);
	}
}

void AWHCharacter::PawnClientRestart()
{
	Super::PawnClientRestart();

	// Ensure AbilityActorInfo is initialized on client with local PlayerController
	InitAbilityActorInfo();

	// In multiplayer, PawnClientRestart is called on the local player controller when possessing this pawn
	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		if (UEnhancedInputLocalPlayerSubsystem* Subsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PC->GetLocalPlayer()))
		{
			Subsystem->ClearAllMappings();
			if (DefaultMappingContext)
			{
				// 입력 사용자 설정(키매핑 옵션)에 등록해야 옵션 창 키 목록에 나오고, 바꾼 키가 적용된다
				FModifyContextOptions Options;
				Options.bNotifyUserSettings = true;
				Subsystem->AddMappingContext(DefaultMappingContext, DefaultMappingPriority, Options);
			}
		}
	}
}

void AWHCharacter::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	// 스폰 때 한 번 정해지고 안 바뀐다
	DOREPLIFETIME_CONDITION(AWHCharacter, HeroData, COND_InitialOnly);
	DOREPLIFETIME(AWHCharacter, ActiveFaceExpressions);
}

void AWHCharacter::InitializeHeroStats()
{
	const FWHHeroStatRowStruct* Row = nullptr;
	if (HeroData)
	{
		if (UDataTable* Table = GetMutableDefault<UWHCombatSettings>()->GetHeroStatTable())
		{
			Row = Table->FindRow<FWHHeroStatRowStruct>(HeroData->StatRowName, TEXT("InitializeHeroStats"), false);
		}
	}
	if (!Row)
	{
		// 기본값으로 몰래 대신하지 않는다: 능력치가 0인 채로 두고 바로 드러나게
		UE_LOG(LogTemp, Warning, TEXT("[WHCharacter] %s: hero stat row '%s' not found (HeroData %s). Stats stay 0."),
			*GetName(), HeroData ? *HeroData->StatRowName.ToString() : TEXT("-"), *GetNameSafe(HeroData));
		return;
	}

	// 최대 체력·마나를 먼저 넣어야 현재 값이 0으로 잘리지 않는다
	AttributeSet->InitMaxHealth(Row->MaxHealth);
	AttributeSet->InitHealth(Row->MaxHealth);
	AttributeSet->InitMaxMana(Row->MaxMana);
	AttributeSet->InitMana(Row->MaxMana);
	AttributeSet->InitAttackPower(Row->AttackPower);
	AttributeSet->InitDefense(Row->Defense);
	AttributeSet->InitAttackSpeed(Row->AttackSpeed);
	AttributeSet->InitMoveSpeed(Row->MoveSpeed);
	AttributeSet->InitCriticalChance(Row->CriticalChance);
	AttributeSet->InitCriticalDamage(Row->CriticalDamage);

	// Init은 변경 알림을 안 보내므로 직접 맞춘다
	SyncMaxWalkSpeed();

	UE_LOG(LogTemp, Log, TEXT("[WHCharacter] %s stats from %s: HP %.0f MP %.0f ATK %.0f DEF %.0f AS %.2f MS %.0f Crit %.2f x%.2f"),
		*GetName(), *HeroData->StatRowName.ToString(), Row->MaxHealth, Row->MaxMana, Row->AttackPower, Row->Defense,
		Row->AttackSpeed, Row->MoveSpeed, Row->CriticalChance, Row->CriticalDamage);
}

void AWHCharacter::SyncMaxWalkSpeed()
{
	if (AbilitySystemComponent && GetCharacterMovement())
	{
		GetCharacterMovement()->MaxWalkSpeed = FMath::Max(0.f, AbilitySystemComponent->GetNumericAttribute(UWHCharacterAttributeSet::GetMoveSpeedAttribute()));
	}
}

const UWHMotionData* AWHCharacter::GetMotionData() const
{
	return HeroData ? HeroData->MotionData.Get() : nullptr;
}

void AWHCharacter::OnRep_HeroData()
{
	if (HeroData)
	{
		UAssetManager::Get().LoadPrimaryAsset(HeroData->GetPrimaryAssetId(), { UWHHeroData::GameBundle });
	}
}

void AWHCharacter::PostInitializeComponents()
{
	Super::PostInitializeComponents();

	AuraComponent->SetRelativeLocation(AuraBodyOffset);
	SetWeaponVisual(DefaultWeaponVisual);

	// InitAbilityActorInfo는 여러 번 불리므로 등록은 한 번만 불리는 여기서 한다.
	// 하위 태그(State.Attacking.Locked)가 붙어도 State.Attacking 이벤트가 같이 온다.
	if (AbilitySystemComponent)
	{
		// 걷기 속도는 MoveSpeed 능력치가 주인. 버프·장비·독 감속이 바뀌면 무브먼트에 바로 맞춘다 (서버·모든 클라)
		AbilitySystemComponent->GetGameplayAttributeValueChangeDelegate(UWHCharacterAttributeSet::GetMoveSpeedAttribute())
			.AddWeakLambda(this, [this](const FOnAttributeChangeData&) { SyncMaxWalkSpeed(); });

		AbilitySystemComponent->RegisterGameplayTagEvent(
			FGameplayTag::RequestGameplayTag(TEXT("State.Attacking"), false), EGameplayTagEventType::NewOrRemoved)
			.AddUObject(this, &AWHCharacter::OnAttackingTagChanged);
		AbilitySystemComponent->RegisterGameplayTagEvent(
			FGameplayTag::RequestGameplayTag(TEXT("State.AttackCancel.Skill"), false), EGameplayTagEventType::NewOrRemoved)
			.AddUObject(this, &AWHCharacter::OnSkillCancelWindowTagChanged);
		AbilitySystemComponent->RegisterGameplayTagEvent(
			FGameplayTag::RequestGameplayTag(TEXT("State.Dashing"), false), EGameplayTagEventType::NewOrRemoved)
			.AddUObject(this, &AWHCharacter::OnDashingTagChanged);
		AbilitySystemComponent->RegisterGameplayTagEvent(
			FGameplayTag::RequestGameplayTag(TEXT("State.Dodging"), false), EGameplayTagEventType::NewOrRemoved)
			.AddUObject(this, &AWHCharacter::OnDodgingTagChanged);
		if (bHideWeaponOutOfCombat)
		{
			const FGameplayTag CombatTag = FGameplayTag::RequestGameplayTag(TEXT("State.Combat"), false);
			AbilitySystemComponent->RegisterGameplayTagEvent(CombatTag, EGameplayTagEventType::NewOrRemoved)
				.AddUObject(this, &AWHCharacter::OnCombatTagChanged);
			WeaponMeshComponent->SetVisibility(false);
			OnCombatTagChanged(CombatTag, AbilitySystemComponent->GetTagCount(CombatTag));
		}
	}
}

bool AWHCharacter::IsAttacking() const
{
	const FGameplayTag AttackingTag = FGameplayTag::RequestGameplayTag(TEXT("State.Attacking"), false);
	return AbilitySystemComponent && AttackingTag.IsValid() && AbilitySystemComponent->HasMatchingGameplayTag(AttackingTag);
}

void AWHCharacter::EnterCombatState()
{
	if (!HasAuthority() || !AbilitySystemComponent)
	{
		return;
	}

	AbilitySystemComponent->SetLooseGameplayTagCount(
		FGameplayTag::RequestGameplayTag(TEXT("State.Combat"), false), 1, EGameplayTagReplicationState::TagOnly);
	GetWorldTimerManager().SetTimer(CombatStateTimerHandle, this, &AWHCharacter::ExitCombatState, CombatStateDuration, false);
}

void AWHCharacter::ReactToHit(const FGameplayEffectContextHandle& Context, float DamageRatio)
{
	if (!HasAuthority() || bIsDead || !AbilitySystemComponent || !HitReactAbilityClass)
	{
		return;
	}

	// 대쉬·회피·끊기지 않는 공격 중엔 맞아도 동작을 이어 간다
	FGameplayTagContainer IgnoreTags;
	IgnoreTags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("State.Dashing"), false));
	IgnoreTags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("State.DashRecovery"), false));
	IgnoreTags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("State.Dodging"), false));
	IgnoreTags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("State.Attacking.Locked"), false));
	if (AbilitySystemComponent->HasAnyMatchingGameplayTags(IgnoreTags))
	{
		return;
	}
	if (GetWorld()->GetTimeSeconds() < HitReactImmuneUntil)
	{
		return;
	}
	if (IsAttacking() && FMath::FRand() >= HitReactAttackInterruptChance)
	{
		return;
	}

	EWHHitReactType Type;
	if (GetCharacterMovement()->IsFalling())
	{
		Type = EWHHitReactType::Air;
	}
	else if (DamageRatio >= HeavyHitDamageRatio)
	{
		Type = EWHHitReactType::Heavy;
	}
	else
	{
		// 때린 쪽(투사체면 투사체, 아니면 공격한 액터)이 몸 기준 어느 방향에 있는지
		const AActor* Source = Context.GetEffectCauser() ? Context.GetEffectCauser() : Context.GetOriginalInstigator();
		const FHitResult* Hit = Context.GetHitResult();
		const FVector SourceLocation = Source ? Source->GetActorLocation() : (Hit ? FVector(Hit->TraceStart) : GetActorLocation() + GetActorForwardVector());
		const FVector ToSource = (SourceLocation - GetActorLocation()).GetSafeNormal2D();
		const float Forward = FVector::DotProduct(ToSource, GetActorForwardVector());
		const float Right = FVector::DotProduct(ToSource, GetActorRightVector());
		if (FMath::Abs(Forward) >= FMath::Abs(Right))
		{
			Type = Forward >= 0.f ? EWHHitReactType::Front : EWHHitReactType::Back;
		}
		else
		{
			Type = Right >= 0.f ? EWHHitReactType::Right : EWHHitReactType::Left;
		}
	}

	FGameplayEventData Payload;
	Payload.EventTag = FGameplayTag::RequestGameplayTag(TEXT("Event.HitReact"), false);
	Payload.EventMagnitude = static_cast<float>(Type);
	Payload.Instigator = Context.GetOriginalInstigator();
	AbilitySystemComponent->HandleGameplayEvent(Payload.EventTag, &Payload);
}

void AWHCharacter::ExitCombatState()
{
	// 전투 중 질주를 이어 가면 풀지 않는다. 질주가 끝난 뒤부터 다시 센다
	// 락온 중에도 풀지 않는다 (지팡이를 든 채 대상을 보며 이동)
	const UWHCharacterMovementComponent* WHMove = Cast<UWHCharacterMovementComponent>(GetCharacterMovement());
	if ((WHMove && WHMove->IsSprinting()) || (LockOnComponent && LockOnComponent->IsLockedOn()))
	{
		GetWorldTimerManager().SetTimer(CombatStateTimerHandle, this, &AWHCharacter::ExitCombatState, CombatStateDuration, false);
		return;
	}

	// 공격·스킬이 길게 이어지는 중(예: 스킬2 조준)에도 풀지 않는다. 끝나는 순간 OnAttackingTagChanged가 다시 센다
	if (IsAttacking())
	{
		return;
	}

	if (AbilitySystemComponent)
	{
		AbilitySystemComponent->SetLooseGameplayTagCount(
			FGameplayTag::RequestGameplayTag(TEXT("State.Combat"), false), 0, EGameplayTagReplicationState::TagOnly);
	}
}

void AWHCharacter::OnDashingTagChanged(const FGameplayTag Tag, int32 NewCount)
{
	// 대쉬는 지팡이를 든 자세로 만든 모션이라 대쉬하면 항상 전투 상태로 들어간다
	EnterCombatState();
}

void AWHCharacter::OnCombatTagChanged(const FGameplayTag Tag, int32 NewCount)
{
	const bool bSummon = NewCount > 0;
	if (bSummon == bWeaponSummoned)
	{
		return;
	}
	bWeaponSummoned = bSummon;

	// 데디 서버는 겉모습이 필요 없다
	if (GetNetMode() == NM_DedicatedServer || !WeaponVisual)
	{
		WeaponMeshComponent->SetVisibility(bSummon);
		return;
	}

	const FWHWeaponElementVisualStruct* ElementVisual = GetWeaponElementVisual();
	if (USoundBase* Sound = bSummon ? WeaponVisual->SummonSound.Get() : WeaponVisual->DismissSound.Get())
	{
		UGameplayStatics::SpawnSoundAttached(Sound, WeaponMeshComponent, NAME_None, FVector::ZeroVector,
			EAttachLocation::KeepRelativeOffset, true, 1.f, 1.f, 0.f, WeaponVisual->SoundAttenuation);
	}
	if (bSummon)
	{
		AttachWeaponToHand();
		if (!WeaponMaterial)
		{
			WeaponMaterial = WeaponMeshComponent->CreateDynamicMaterialInstance(0);
		}
		if (WeaponMaterial)
		{
			// 무기마다 대가리·끝 방향이 달라 소켓 위치(메시 기준)를 넘겨 그 축으로 차오르게 한다
			WeaponMaterial->SetVectorParameterValue(WeaponHeadPositionParameter,
				FLinearColor(WeaponMeshComponent->GetSocketTransform(WeaponVisual->HeadSocket, RTS_Component).GetLocation()));
			WeaponMaterial->SetVectorParameterValue(WeaponTailPositionParameter,
				FLinearColor(WeaponMeshComponent->GetSocketTransform(WeaponVisual->TailSocket, RTS_Component).GetLocation()));
			if (ElementVisual)
			{
				WeaponMaterial->SetVectorParameterValue(WeaponGlowColorParameter, ElementVisual->GlowColor);
			}
		}
		SpawnWeaponEffect(ElementVisual ? ElementVisual->SummonSystem.Get() : nullptr, true);
		if (WeaponDissolveSparkle)
		{
			WeaponDissolveSparkle->Deactivate();
			WeaponDissolveSparkle = nullptr;
		}
	}
	else
	{
		// 팔이 비전투 자세로 돌아가도 무기는 해제 시작 자리에 멈춘 채 사라진다
		WeaponMeshComponent->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
	}

	if (!bSummon && ElementVisual && ElementVisual->DissolveSparkleSystem && WeaponSummonAlpha > 0.f)
	{
		// 위치는 ApplyWeaponSummon이 매 프레임 경계선으로 옮긴다
		WeaponDissolveSparkle = UNiagaraFunctionLibrary::SpawnSystemAttached(ElementVisual->DissolveSparkleSystem, WeaponMeshComponent,
			NAME_None, GetWeaponDissolveEdge(), FRotator::ZeroRotator, EAttachLocation::KeepWorldPosition, true);
	}

	// 반대로 가는 도중이면 지금 값에서 이어서 돌린다
	if (!GetWorldTimerManager().TimerExists(WeaponSummonTimerHandle))
	{
		WeaponSummonTimerHandle = GetWorldTimerManager().SetTimerForNextTick(this, &AWHCharacter::TickWeaponSummon);
	}
}

void AWHCharacter::TickWeaponSummon()
{
	const float Step = WeaponVisual ? GetWorld()->GetDeltaSeconds() / WeaponVisual->SummonDuration : 1.f;
	WeaponSummonAlpha = FMath::Clamp(WeaponSummonAlpha + (bWeaponSummoned ? Step : -Step), 0.f, 1.f);
	ApplyWeaponSummon();

	const bool bDone = bWeaponSummoned ? WeaponSummonAlpha >= 1.f : WeaponSummonAlpha <= 0.f;
	if (!bDone)
	{
		WeaponSummonTimerHandle = GetWorldTimerManager().SetTimerForNextTick(this, &AWHCharacter::TickWeaponSummon);
		return;
	}

	WeaponSummonTimerHandle.Invalidate();
	if (!bWeaponSummoned)
	{
		if (WeaponDissolveSparkle)
		{
			WeaponDissolveSparkle->Deactivate();
			WeaponDissolveSparkle = nullptr;
		}
		const FWHWeaponElementVisualStruct* ElementVisual = GetWeaponElementVisual();
		SpawnWeaponEffect(ElementVisual ? ElementVisual->DismissSystem.Get() : nullptr, false);
	}
}

void AWHCharacter::ApplyWeaponSummon()
{
	WeaponMeshComponent->SetVisibility(WeaponSummonAlpha > 0.f);
	if (WeaponMaterial)
	{
		WeaponMaterial->SetScalarParameterValue(WeaponRevealParameter, WeaponSummonAlpha);
	}
	if (!WeaponVisual)
	{
		return;
	}
	if (WeaponDissolveSparkle)
	{
		WeaponDissolveSparkle->SetWorldLocation(GetWeaponDissolveEdge());
	}

	// 오라: 끝에 닿으면 몸이나 무기 대가리에 붙이고, 가는 동안은 둘 사이를 매 프레임 옮긴다
	const float Blend = FMath::SmoothStep(0.f, 1.f, WeaponSummonAlpha);
	const FAttachmentTransformRules SnapRules(EAttachmentRule::SnapToTarget, EAttachmentRule::SnapToTarget, EAttachmentRule::KeepWorld, false);
	if (Blend >= 1.f)
	{
		AuraComponent->AttachToComponent(WeaponMeshComponent, SnapRules, WeaponVisual->HeadSocket);
	}
	else
	{
		AuraComponent->AttachToComponent(GetRootComponent(), SnapRules);
		AuraComponent->SetRelativeLocation(AuraBodyOffset);
		if (Blend > 0.f)
		{
			const FTransform Body = AuraComponent->GetComponentTransform();
			const FTransform Head = WeaponMeshComponent->GetSocketTransform(WeaponVisual->HeadSocket);
			AuraComponent->SetWorldLocationAndRotation(
				FMath::Lerp(Body.GetLocation(), Head.GetLocation(), Blend),
				FQuat::Slerp(Body.GetRotation(), Head.GetRotation(), Blend));
		}
	}
	AuraComponent->SetWorldScale3D(FVector::OneVector);

	// 궤도 반지름·리본·별 크기를 몸 오라 값에서 대가리 값으로
	if (const UNiagaraSystem* AuraSystem = AuraComponent->GetAsset())
	{
		for (const TPair<FName, float>& Param : WeaponVisual->HeadAuraParameterScales)
		{
			const FNiagaraVariable Variable(FNiagaraTypeDefinition::GetFloatDef(), FName(TEXT("User.") + Param.Key.ToString()));
			const TOptional<float> Base = AuraSystem->GetExposedParameters().GetParameterOptionalValue<float>(Variable);
			if (Base.IsSet())
			{
				AuraComponent->SetVariableFloat(Param.Key, Base.GetValue() * FMath::Lerp(1.f, Param.Value, Blend));
			}
		}
	}
}

void AWHCharacter::SpawnWeaponEffect(UNiagaraSystem* System, bool bAttach)
{
	if (!System || !WeaponVisual)
	{
		return;
	}

	if (bAttach)
	{
		UNiagaraFunctionLibrary::SpawnSystemAttached(System, WeaponMeshComponent, WeaponVisual->HeadSocket,
			FVector::ZeroVector, FRotator::ZeroRotator, EAttachLocation::SnapToTarget, true);
	}
	else
	{
		const FTransform Head = WeaponMeshComponent->GetSocketTransform(WeaponVisual->HeadSocket);
		UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, System, Head.GetLocation(), Head.Rotator());
	}
}

FVector AWHCharacter::GetWeaponDissolveEdge() const
{
	// 머티리얼과 같은 식: 대가리(0)→끝(1) 중 Reveal × (1 + EdgeWidth) 지점까지 보인다
	float EdgeWidth = 0.f;
	if (WeaponMaterial)
	{
		WeaponMaterial->GetScalarParameterValue(FHashedMaterialParameterInfo(WeaponEdgeWidthParameter), EdgeWidth);
	}
	const float Edge = FMath::Clamp(WeaponSummonAlpha * (1.f + EdgeWidth), 0.f, 1.f);
	return FMath::Lerp(WeaponMeshComponent->GetSocketLocation(WeaponVisual->HeadSocket),
		WeaponMeshComponent->GetSocketLocation(WeaponVisual->TailSocket), Edge);
}

const FWHWeaponElementVisualStruct* AWHCharacter::GetWeaponElementVisual() const
{
	return WeaponVisual ? WeaponVisual->ElementVisuals.Find(AppliedVisualElement) : nullptr;
}

void AWHCharacter::SetWeaponVisual(UWHWeaponVisualDataAsset* NewVisual)
{
	WeaponVisual = NewVisual;
	WeaponMaterial = nullptr;
	if (!WeaponVisual)
	{
		return;
	}

	WeaponMeshComponent->SetStaticMesh(WeaponVisual->Mesh);
	AttachWeaponToHand();
}

void AWHCharacter::AttachWeaponToHand()
{
	WeaponMeshComponent->AttachToComponent(GetMesh(), FAttachmentTransformRules::SnapToTargetNotIncludingScale, WeaponVisual->HandSocket);
	WeaponMeshComponent->SetRelativeTransform(WeaponVisual->HandTransform);
}

void AWHCharacter::ServerPlayNonCombatStop_Implementation(bool bMirror, bool bSprint, float PlayRate, float StartTime)
{
	if (UWHAnimInstance* AnimInstance = Cast<UWHAnimInstance>(GetMesh()->GetAnimInstance()))
	{
		AnimInstance->PlayNonCombatStop(bMirror, bSprint, PlayRate, StartTime);
	}
}

void AWHCharacter::ServerPlaySprintTurn_Implementation(bool bMirror, float PlayRate, float StartTime)
{
	if (UWHAnimInstance* AnimInstance = Cast<UWHAnimInstance>(GetMesh()->GetAnimInstance()))
	{
		AnimInstance->PlaySprintTurn(bMirror, PlayRate, StartTime);
	}
}

void AWHCharacter::OnMovementModeChanged(EMovementMode PrevMovementMode, uint8 PreviousCustomMode)
{
	Super::OnMovementModeChanged(PrevMovementMode, PreviousCustomMode);

	if (GetCharacterMovement()->IsFalling() && PrevMovementMode != MOVE_Falling)
	{
		FallStartTime = GetWorld()->GetTimeSeconds();
	}
}

void AWHCharacter::Landed(const FHitResult& Hit)
{
	Super::Landed(Hit);

	// 착지음은 착지 애니 노티파이 대신 여기서 (착지 애니가 블렌드로 건너뛰어지면 노티파이가 안 울린다)
	if (GetNetMode() != NM_DedicatedServer)
	{
		const UWHAudioSettings* AudioSettings = GetDefault<UWHAudioSettings>();
		if (USoundBase* LandSound = AudioSettings->GetFootstepSound(EWHFootstepType::Land))
		{
			const FVector FootLocation = GetActorLocation() - FVector(0.0f, 0.0f, GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
			UGameplayStatics::PlaySoundAtLocation(this, LandSound, FootLocation, FRotator::ZeroRotator, 1.0f, 1.0f, 0.0f, AudioSettings->GetFootstepAttenuation());
		}
	}

	// 서버와 본인 클라이언트가 각자 착지를 시뮬레이션하므로 양쪽이 같은 판정으로 이동을 막는다
	if (bIsDead || GetWorld()->GetTimeSeconds() - FallStartTime < HeavyLandFallTime)
	{
		return;
	}

	GetCharacterMovement()->DisableMovement();
	GetWorldTimerManager().SetTimer(HeavyLandTimerHandle, this, &AWHCharacter::EndHeavyLand, HeavyLandLockDuration, false);
}

void AWHCharacter::EndHeavyLand()
{
	if (!bIsDead)
	{
		GetCharacterMovement()->SetMovementMode(MOVE_Walking);
	}
}

void AWHCharacter::OnAttackingTagChanged(const FGameplayTag Tag, int32 NewCount)
{
	// 공격 시작과 끝 모두 전투 행동이라, 끝난 순간부터 CombatStateDuration을 센다
	EnterCombatState();

	// 회전은 본인 클라이언트와 서버가 각자 계산하고, 다른 플레이어에겐 결과 회전이 복제된다
	UCharacterMovementComponent* MoveComp = GetCharacterMovement();
	if (!MoveComp || GetLocalRole() == ROLE_SimulatedProxy)
	{
		return;
	}

	if (NewCount > 0)
	{
		// 몸은 누른 순간의 공격 방향(락온 중이면 대상)으로 돈다. 몸이 다 돌기 전에 공격이 나가지 않도록 회전은 공격 준비 동작 안에 끝난다
		MoveComp->bOrientRotationToMovement = false;
		SetActorTickEnabled(true);

		// 공중 공격은 막혀 있으므로 남은 속도는 지면 이동뿐이다
		MoveComp->StopMovementImmediately();
	}
	else
	{
		BufferedSkillClass = nullptr;
		SetMeleeFacing(false);
		SetActorTickEnabled(false);
		MoveComp->bOrientRotationToMovement = true;
	}
}

void AWHCharacter::SetMeleeFacing(bool bEnable)
{
	if (GetLocalRole() == ROLE_SimulatedProxy)
	{
		return;
	}

	// 근접 콤보 중 회전은 이동 시스템 밖(Tick)이라 서버·본인 클라의 루트 모션 전진 위치가 몇 cm씩 어긋나
	// 서버 보정으로 튄다. 그동안만 작은 오차는 클라 위치를 받는다 (타마다 합계 초기화)
	if (HasAuthority())
	{
		if (UWHCharacterMovementComponent* WHMove = Cast<UWHCharacterMovementComponent>(GetCharacterMovement()))
		{
			WHMove->SetMeleeLenientCorrection(bEnable);
		}
	}

	bMeleeFacing = bEnable;
	if (!bEnable)
	{
		SetAnimRootMotionTranslationScale(1.0f);
	}
}

void AWHCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	TickAttackFacing(DeltaSeconds);
}

void AWHCharacter::TickAttackFacing(float DeltaSeconds)
{
	// 락온 중이면 공격 내내 대상을 따라 돈다 (서버는 본인 클라가 보낸 대상으로 같은 계산을 한다)
	if (const AActor* LockTarget = LockOnComponent ? LockOnComponent->GetLockTarget() : nullptr)
	{
		AttackFacingYaw = (UWHLockOnComponent::GetTargetPoint(LockTarget) - GetActorLocation()).Rotation().Yaw;
	}

	// 카메라 팔(PostPhysics)보다 먼저 돌아야 한다. 타이머에서 돌리면 카메라가 계산된 뒤 몸이 돌아 그 프레임만 카메라가 같이 돌아가 흔들린다
	const FRotator Current = GetActorRotation();
	const FRotator Target(0.0f, AttackFacingYaw, 0.0f);
	SetActorRotation(FMath::RInterpConstantTo(Current, Target, DeltaSeconds, AttackRotationRate));

	// 근접: 앞에 적이 붙어 있으면 전진을 멈춘다. 캡슐끼리 밀며 옆으로 미끄러지지 않고 그 자리에서 때린다
	if (bMeleeFacing)
	{
		SetAnimRootMotionTranslationScale(IsEnemyInMeleeStopRange() ? 0.0f : 1.0f);
	}
}

FVector AWHCharacter::GetAttackAimDirection(const FVector& From) const
{
	if (const AActor* LockTarget = LockOnComponent ? LockOnComponent->GetLockTarget() : nullptr)
	{
		return (UWHLockOnComponent::GetTargetPoint(LockTarget) - From).GetSafeNormal();
	}
	return FRotator(0.0f, AttackFacingYaw, 0.0f).Vector();
}

void AWHCharacter::UpdateAttackFacingFromInput()
{
	const AActor* LockTarget = LockOnComponent ? LockOnComponent->GetLockTarget() : nullptr;
	AttackFacingYaw = LockTarget ? (UWHLockOnComponent::GetTargetPoint(LockTarget) - GetActorLocation()).Rotation().Yaw : GetDashInputYaw();
}

void AWHCharacter::Server_SetAttackFacingYaw_Implementation(float Yaw)
{
	AttackFacingYaw = Yaw;
}

void AWHCharacter::ActivateSkillWithFacing(TSubclassOf<UWHGameplayAbility> SkillClass)
{
	UpdateAttackFacingFromInput();
	if (!HasAuthority())
	{
		Server_SetAttackFacingYaw(AttackFacingYaw);
	}
	ActivateOrRequestAbility(SkillClass);
}

bool AWHCharacter::IsEnemyInMeleeStopRange() const
{
	FCollisionQueryParams Params;
	Params.AddIgnoredActor(this);
	TArray<FOverlapResult> Overlaps;
	GetWorld()->OverlapMultiByObjectType(Overlaps, GetActorLocation(), FQuat::Identity,
		FCollisionObjectQueryParams(ECC_Pawn), FCollisionShape::MakeSphere(MeleeStopDistance), Params);

	const FVector Forward = GetActorForwardVector();
	for (const FOverlapResult& Overlap : Overlaps)
	{
		const APawn* Other = Cast<APawn>(Overlap.GetActor());
		if (!Other)
		{
			continue;
		}

		const AWHCharacter* OtherCharacter = Cast<AWHCharacter>(Other);
		if (OtherCharacter && GetTeamTag().IsValid() && OtherCharacter->GetTeamTag().MatchesTagExact(GetTeamTag()))
		{
			continue;
		}

		const FVector ToOther = (Other->GetActorLocation() - GetActorLocation()).GetSafeNormal2D();
		if (FVector::DotProduct(Forward, ToOther) > 0.5f)
		{
			return true;
		}
	}
	return false;
}

bool AWHCharacter::CanJumpInternal_Implementation() const
{
	return !IsAttacking() && Super::CanJumpInternal_Implementation();
}

void AWHCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);

	if (UEnhancedInputComponent* EnhancedInputComponent = Cast<UEnhancedInputComponent>(PlayerInputComponent))
	{
		// Moving (WASD)
		if (IA_Move)
		{
			EnhancedInputComponent->BindAction(IA_Move, ETriggerEvent::Triggered, this, &AWHCharacter::Input_Move);
		}

		// Looking (Mouse X/Y)
		if (IA_Look)
		{
			EnhancedInputComponent->BindAction(IA_Look, ETriggerEvent::Triggered, this, &AWHCharacter::Input_Look);
		}

		// Zoom (Mouse Wheel)
		if (IA_Zoom)
		{
			EnhancedInputComponent->BindAction(IA_Zoom, ETriggerEvent::Triggered, this, &AWHCharacter::Input_Zoom);
		}

		// Lock-on (Mouse Wheel Click)
		if (IA_LockOn)
		{
			EnhancedInputComponent->BindAction(IA_LockOn, ETriggerEvent::Started, this, &AWHCharacter::Input_LockOn);
		}

		// Jumping (Space)
		if (IA_Jump)
		{
			EnhancedInputComponent->BindAction(IA_Jump, ETriggerEvent::Started, this, &AWHCharacter::Input_Jump);
			EnhancedInputComponent->BindAction(IA_Jump, ETriggerEvent::Completed, this, &ACharacter::StopJumping);
		}

		// Dash (Left Shift - Instant directional burst)
		if (IA_Dash)
		{
			EnhancedInputComponent->BindAction(IA_Dash, ETriggerEvent::Started, this, &AWHCharacter::Input_Dash);
		}

		// Dodge (RMB - Just dodge timing window)
		if (IA_Dodge)
		{
			EnhancedInputComponent->BindAction(IA_Dodge, ETriggerEvent::Started, this, &AWHCharacter::Input_Dodge);
		}

		// Basic Attack & Parry (LMB - Attack and parry counter on telegraph). Also doubles as the
		// ground-targeting confirm button (see Input_BasicAttack) — deliberately a single binding so
		// the "am I targeting?" check and the action it gates can't run out of order.
		if (IA_BasicAttack)
		{
			EnhancedInputComponent->BindAction(IA_BasicAttack, ETriggerEvent::Started, this, &AWHCharacter::Input_BasicAttack);
		}

		// Skill 1 (Key 1)
		if (IA_Skill1)
		{
			EnhancedInputComponent->BindAction(IA_Skill1, ETriggerEvent::Started, this, &AWHCharacter::Input_Skill1);
		}

		// Skill 2 (Key 2)
		if (IA_Skill2)
		{
			EnhancedInputComponent->BindAction(IA_Skill2, ETriggerEvent::Started, this, &AWHCharacter::Input_Skill2);
		}

		// Interact (Key F)
		if (IA_Interact)
		{
			EnhancedInputComponent->BindAction(IA_Interact, ETriggerEvent::Started, this, &AWHCharacter::Input_Interact);
			EnhancedInputComponent->BindAction(IA_Interact, ETriggerEvent::Completed, this, &AWHCharacter::Input_InteractReleased);
		}

		// Map (Tab - 눌러서 열고 다시 눌러 닫는다. 열린 동안은 지도 위젯이 키를 받는다)
		if (IA_Map)
		{
			EnhancedInputComponent->BindAction(IA_Map, ETriggerEvent::Started, this, &AWHCharacter::Input_MapStarted);
		}

		// Quick Slot (Q - Tap to use, Hold to open selection dropdown)
		if (IA_QuickSlot)
		{
			EnhancedInputComponent->BindAction(IA_QuickSlot, ETriggerEvent::Started, this, &AWHCharacter::Input_QuickSlotStarted);
			EnhancedInputComponent->BindAction(IA_QuickSlot, ETriggerEvent::Completed, this, &AWHCharacter::Input_QuickSlotCompleted);
		}

		// Quick Slot Next (E - select next registered slot)
		if (IA_QuickSlotNext)
		{
			EnhancedInputComponent->BindAction(IA_QuickSlotNext, ETriggerEvent::Started, this, &AWHCharacter::Input_QuickSlotNext);
		}
	}
}

void AWHCharacter::Input_Move(const FInputActionValue& Value)
{
	const FVector2D MovementVector = Value.Get<FVector2D>();

	// While a ground-targeting reticle (e.g. Skill2's field grid) is active, WASD nudges the reticle
	// across the ground instead of moving the character.
	if (ActiveFieldTargetActor)
	{
		ActiveFieldTargetActor->MoveCenter(MovementVector, GetWorld()->GetDeltaSeconds());
		return;
	}

	// 공격 중엔 제자리에 선다. 후딜 구간이면 이동 입력으로 공격을 끊고 바로 움직인다
	if (IsAttacking() && (MovementVector.IsNearlyZero() || !CancelAttackInWindow(TEXT("State.AttackRecovery"))))
	{
		return;
	}

	// 대쉬가 튀어나가는 동안은 대쉬로만 움직인다 (이동 입력이 속도·방향에 섞이지 않게). 피격 반응 중엔 움직이지 않는다
	FGameplayTagContainer NoMoveTags;
	NoMoveTags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("State.Dashing"), false));
	NoMoveTags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("State.HitReact"), false));
	if (AbilitySystemComponent && AbilitySystemComponent->HasAnyMatchingGameplayTags(NoMoveTags))
	{
		return;
	}

	if (!MovementVector.IsNearlyZero())
	{
		// 대쉬 착지 구간을 이동 입력으로 끊으면 질주로 이어진다 (끊기며 깎이는 속도도 질주 기준이 되도록 먼저 켠다)
		UWHCharacterMovementComponent* WHMove = Cast<UWHCharacterMovementComponent>(GetCharacterMovement());
		const bool bWasSprinting = WHMove && WHMove->IsSprinting();
		if (WHMove)
		{
			WHMove->SetWantsToSprint(true);
		}
		if (!CancelDashRecovery() && WHMove)
		{
			WHMove->SetWantsToSprint(bWasSprinting);
		}
	}

	if (Controller != nullptr)
	{
		// Find out which way is forward based on camera/controller
		const FRotator Rotation = Controller->GetControlRotation();
		const FRotator YawRotation(0, Rotation.Yaw, 0);

		// Get forward vector
		const FVector ForwardDirection = FRotationMatrix(YawRotation).GetUnitAxis(EAxis::X);

		// Get right vector
		const FVector RightDirection = FRotationMatrix(YawRotation).GetUnitAxis(EAxis::Y);

		// Add movement in directions
		AddMovementInput(ForwardDirection, MovementVector.Y);
		AddMovementInput(RightDirection, MovementVector.X);
	}
}

void AWHCharacter::Input_Look(const FInputActionValue& Value)
{
	const FVector2D LookAxisVector = Value.Get<FVector2D>();

	// 락온 중엔 카메라를 락온이 움직인다
	if (LockOnComponent && LockOnComponent->IsLockedOn())
	{
		return;
	}

	if (Controller != nullptr)
	{
		// 반전 옵션은 키매핑과 같은 입력 사용자 설정(세이브 슬롯)에 있다
		const APlayerController* PC = Cast<APlayerController>(Controller);
		const UEnhancedInputLocalPlayerSubsystem* InputSubsystem = PC ? ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PC->GetLocalPlayer()) : nullptr;
		const UWHInputUserSettings* InputSettings = InputSubsystem ? Cast<UWHInputUserSettings>(InputSubsystem->GetUserSettings()) : nullptr;
		const bool bInvertX = InputSettings && InputSettings->bInvertLookX;
		const bool bInvertY = InputSettings && InputSettings->bInvertLookY;
		const float Sensitivity = InputSettings ? InputSettings->LookSensitivity : 1.0f;
		AddControllerYawInput((bInvertX ? -LookAxisVector.X : LookAxisVector.X) * Sensitivity);
		AddControllerPitchInput((bInvertY ? -LookAxisVector.Y : LookAxisVector.Y) * Sensitivity);
	}
}

void AWHCharacter::Input_Zoom(const FInputActionValue& Value)
{
	// 락온 중엔 휠이 대상 좌우 전환 (휠 위 = 오른쪽)
	if (LockOnComponent && LockOnComponent->IsLockedOn())
	{
		LockOnComponent->SwitchTarget(Value.Get<float>());
		return;
	}

	// 휠을 올리면 가까이
	CameraBoom->TargetArmLength = FMath::Clamp(CameraBoom->TargetArmLength - Value.Get<float>() * ZoomStep, MinZoomDistance, MaxZoomDistance);
}

void AWHCharacter::Input_LockOn()
{
	if (IsInputBlockedByInteraction())
	{
		return;
	}

	if (LockOnComponent)
	{
		LockOnComponent->ToggleLockOn();
	}
}

void AWHCharacter::ActivateOrRequestAbility(TSubclassOf<UWHGameplayAbility> InAbilityClass)
{
	if (!InAbilityClass || !AbilitySystemComponent)
	{
		return;
	}

	const bool bSuccess = AbilitySystemComponent->TryActivateAbilityByClass(InAbilityClass);

	// If activation failed on client, check if this specific ability hasn't replicated from server yet
	if (!bSuccess && IsLocallyControlled() && !HasAuthority())
	{
		// If the spec has not arrived yet, request activation from server via Reliable RPC
		// If spec is already present, failure was legitimate (cooldown, cost, stun) and should not bypass
		if (!AbilitySystemComponent->FindAbilitySpecFromClass(InAbilityClass))
		{
			ServerTryActivateAbilityByClass(InAbilityClass);
		}
	}
}

bool AWHCharacter::ServerTryActivateAbilityByClass_Validate(TSubclassOf<UWHGameplayAbility> InAbilityToActivate)
{
	return InAbilityToActivate != nullptr;
}

void AWHCharacter::ServerTryActivateAbilityByClass_Implementation(TSubclassOf<UWHGameplayAbility> InAbilityToActivate)
{
	if (AbilitySystemComponent && InAbilityToActivate)
	{
		AbilitySystemComponent->TryActivateAbilityByClass(InAbilityToActivate);
	}
}

void AWHCharacter::Input_Dash()
{
	if (IsInputBlockedByInteraction())
	{
		return;
	}

	// 공중에서는 대쉬하지 않는다 (공격 후딜도 끊지 않는다)
	if (GetCharacterMovement()->IsFalling())
	{
		return;
	}

	// 기본 공격 후딜이면 끊고 대쉬한다
	CancelAttackInWindow(TEXT("State.AttackRecovery"));


	// 방향은 누른 순간의 이동 입력(없으면 몸 정면)으로 정해 발동 이벤트 데이터로 넘긴다 (서버 발동 RPC에 같이 실려 감)
	FGameplayAbilitySpec* Spec = AbilitySystemComponent ? AbilitySystemComponent->FindAbilitySpecFromClass(DashAbilityClass) : nullptr;
	if (!Spec)
	{
		ActivateOrRequestAbility(DashAbilityClass);
		return;
	}

	// 대쉬 도중이면 연속 대쉬 입력으로 넘긴다 (이어갈 수 있는지는 어빌리티가 정한다)
	if (Spec->IsActive())
	{
		AbilitySystemComponent->AbilitySpecInputPressed(*Spec);
		return;
	}

	const FGameplayEventData Payload = UWHAbility_Dash::MakeActivationPayload(GetDashInputYaw());
	AbilitySystemComponent->TriggerAbilityFromGameplayEvent(Spec->Handle, AbilitySystemComponent->AbilityActorInfo.Get(), Payload.EventTag, &Payload, *AbilitySystemComponent);
}

float AWHCharacter::GetDashInputYaw() const
{
	const FVector InputDirection = GetLastMovementInputVector().GetSafeNormal2D();
	return InputDirection.IsNearlyZero() ? GetActorRotation().Yaw : InputDirection.Rotation().Yaw;
}

bool AWHCharacter::CancelDashRecovery()
{
	// 대쉬 착지 구간(과 2번째 대쉬 전체)은 이동·점프로 끊는다 (취소는 서버로도 복제된다)
	const FGameplayTag RecoveryTag = FGameplayTag::RequestGameplayTag(TEXT("State.DashRecovery"), false);
	if (AbilitySystemComponent && RecoveryTag.IsValid() && AbilitySystemComponent->HasMatchingGameplayTag(RecoveryTag))
	{
		const FGameplayTagContainer DashTags(FGameplayTag::RequestGameplayTag(TEXT("Ability.Movement.Dash"), false));
		AbilitySystemComponent->CancelAbilities(&DashTags);
		return true;
	}
	return false;
}

bool AWHCharacter::CancelDodgeRecovery()
{
	// 급정지 구간(회피 어빌리티는 살아 있고 State.Dodging은 빠짐)은 점프·다시 회피로 끊는다. 이동은 어빌리티가, 공격은 몽타주가 끊는다
	const FGameplayAbilitySpec* Spec = AbilitySystemComponent ? AbilitySystemComponent->FindAbilitySpecFromClass(DodgeAbilityClass) : nullptr;
	const FGameplayTag DodgingTag = FGameplayTag::RequestGameplayTag(TEXT("State.Dodging"), false);
	if (Spec && Spec->IsActive() && !AbilitySystemComponent->HasMatchingGameplayTag(DodgingTag))
	{
		AbilitySystemComponent->CancelAbilityHandle(Spec->Handle);
		return true;
	}
	return false;
}

bool AWHCharacter::CancelAttackInWindow(const TCHAR* WindowTag)
{
	// 취소는 서버로도 복제된다. 끊긴 뒤에도 다른 공격(State.Attacking)이 남아 있으면 계속 막힌다
	const FGameplayTag Tag = FGameplayTag::RequestGameplayTag(WindowTag, false);
	if (!AbilitySystemComponent || !Tag.IsValid() || !AbilitySystemComponent->HasMatchingGameplayTag(Tag))
	{
		return false;
	}

	// 스킬2는 확정 뒤 내려찍기 동작 전체가, 스킬1은 쏜 뒤 남은 시전 동작이 후딜 구간이다
	FGameplayTagContainer AttackTags(FGameplayTag::RequestGameplayTag(TEXT("Ability.Attack.Basic"), false));
	AttackTags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("Ability.Skill1"), false));
	AttackTags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("Ability.Skill2"), false));
	AbilitySystemComponent->CancelAbilities(&AttackTags);
	return !IsAttacking();
}

void AWHCharacter::ActivateSkillOrBuffer(TSubclassOf<UWHGameplayAbility> SkillClass)
{
	// 쿨타임·비용이 안 되는 스킬로는 공격을 끊지 않는다 (콤보만 날아가지 않게)
	const FGameplayAbilitySpec* SkillSpec = AbilitySystemComponent ? AbilitySystemComponent->FindAbilitySpecFromClass(SkillClass) : nullptr;
	const FGameplayAbilityActorInfo* ActorInfo = AbilitySystemComponent ? AbilitySystemComponent->AbilityActorInfo.Get() : nullptr;
	const bool bSkillReady = !SkillSpec || !SkillSpec->Ability
		|| (SkillSpec->Ability->CheckCooldown(SkillSpec->Handle, ActorInfo) && SkillSpec->Ability->CheckCost(SkillSpec->Handle, ActorInfo));

	const FGameplayAbilitySpec* AttackSpec = AbilitySystemComponent ? AbilitySystemComponent->FindAbilitySpecFromClass(BasicAttackAbilityClass) : nullptr;
	if (bSkillReady && AttackSpec && AttackSpec->IsActive() && !CancelAttackInWindow(TEXT("State.AttackCancel.Skill")))
	{
		BufferedSkillClass = SkillClass;
		return;
	}

	ActivateSkillWithFacing(SkillClass);
}

void AWHCharacter::OnSkillCancelWindowTagChanged(const FGameplayTag Tag, int32 NewCount)
{
	// 어빌리티가 태그를 붙이는 도중이므로 끊고 발동하는 건 다음 틱에 한다
	if (NewCount > 0 && BufferedSkillClass && IsLocallyControlled())
	{
		GetWorldTimerManager().SetTimerForNextTick(this, &AWHCharacter::ActivateBufferedSkill);
	}
}

void AWHCharacter::ActivateBufferedSkill()
{
	const TSubclassOf<UWHGameplayAbility> SkillClass = BufferedSkillClass;
	BufferedSkillClass = nullptr;
	if (SkillClass && CancelAttackInWindow(TEXT("State.AttackCancel.Skill")))
	{
		ActivateSkillWithFacing(SkillClass);
	}
}

void AWHCharacter::Input_Jump()
{
	if (IsInputBlockedByInteraction())
	{
		return;
	}

	CancelDashRecovery();
	CancelDodgeRecovery();
	CancelAttackInWindow(TEXT("State.AttackRecovery"));
	Jump();
}

void AWHCharacter::Input_Dodge()
{
	if (IsInputBlockedByInteraction())
	{
		return;
	}

	// 스킬2 후딜은 회피를 막는 State.Attacking.Locked를 달고 있어 먼저 끊는다
	CancelAttackInWindow(TEXT("State.AttackRecovery"));
	CancelDodgeRecovery();

	// 방향은 누른 순간의 이동 입력(없으면 몸 뒤쪽)으로 정해 발동 이벤트 데이터로 넘긴다 (서버 발동 RPC에 같이 실려 감)
	FGameplayAbilitySpec* Spec = AbilitySystemComponent ? AbilitySystemComponent->FindAbilitySpecFromClass(DodgeAbilityClass) : nullptr;
	if (!Spec)
	{
		ActivateOrRequestAbility(DodgeAbilityClass);
		return;
	}

	const FVector InputDirection = GetLastMovementInputVector().GetSafeNormal2D();
	const float DodgeYaw = InputDirection.IsNearlyZero() ? GetActorRotation().Yaw + 180.0f : InputDirection.Rotation().Yaw;
	const FGameplayEventData Payload = UWHAbility_Dodge::MakeActivationPayload(DodgeYaw);
	AbilitySystemComponent->TriggerAbilityFromGameplayEvent(Spec->Handle, AbilitySystemComponent->AbilityActorInfo.Get(), Payload.EventTag, &Payload, *AbilitySystemComponent);
}

void AWHCharacter::Input_BasicAttack()
{
	// 관전 중(사망)엔 같은 버튼이 다음 팀원 보기. bIsDead는 서버 전용이라 복제되는 사망 태그로 판단한다.
	const FGameplayTag DeadTag = FGameplayTag::RequestGameplayTag(TEXT("State.Debuff.Dead"), false);
	if (AbilitySystemComponent && DeadTag.IsValid() && AbilitySystemComponent->HasMatchingGameplayTag(DeadTag))
	{
		if (AWHPlayerController* WHPC = Cast<AWHPlayerController>(GetController()))
		{
			WHPC->Server_SpectateNextTarget();
		}
		return;
	}

	if (IsInputBlockedByInteraction())
	{
		return;
	}

	// Same button also confirms ground-targeting (e.g. Skill2's field grid). Checked and consumed
	// as ONE atomic branch — never both — because ConfirmTargeting synchronously clears
	// ActiveFieldTargetActor, so a separate "check flag, then separately confirm" binding could run
	// its confirm first and leave the basic-attack binding seeing a stale cleared flag.
	if (ActiveFieldTargetActor)
	{
		UE_LOG(LogProjectWHGAS, Log, TEXT("Input_BasicAttack: consumed as targeting confirm (ActiveFieldTargetActor=%s)"), *ActiveFieldTargetActor->GetName());
		if (AbilitySystemComponent)
		{
			AbilitySystemComponent->LocalInputConfirm();
		}
		return;
	}

	// 방향은 누를 때마다 정한다 (락온 대상, 아니면 이동 입력·몸 정면). 서버로는 어빌리티가 발동 이벤트 데이터/타겟 데이터로 보낸다
	UpdateAttackFacingFromInput();

	FGameplayAbilitySpec* Spec = AbilitySystemComponent ? AbilitySystemComponent->FindAbilitySpecFromClass(BasicAttackAbilityClass) : nullptr;

	// 콤보 도중이면 새로 발동하지 않고 다음 타 입력으로 넘긴다
	if (Spec && Spec->IsActive())
	{
		AbilitySystemComponent->AbilitySpecInputPressed(*Spec);
		return;
	}

	// 근접/원거리를 여기서 정해 방향과 함께 발동 이벤트 데이터로 넘긴다 (서버 발동 RPC에 같이 실려 감)
	const UWHAbility_BasicAttack* AttackCDO = BasicAttackAbilityClass ? Cast<UWHAbility_BasicAttack>(BasicAttackAbilityClass->GetDefaultObject()) : nullptr;
	if (Spec && AttackCDO)
	{
		FHitResult MeleeHit;
		const bool bMelee = AttackCDO->FindMeleeTarget(this, MeleeHit, AttackCDO->GetMeleeTriggerRange());
		const UWHAbility_BasicAttack* AttackInstance = Cast<UWHAbility_BasicAttack>(Spec->GetPrimaryInstance());
		const int32 ResumeStep = AttackInstance ? AttackInstance->GetResumeComboStep(bMelee) : 0;
		const FGameplayEventData Payload = UWHAbility_BasicAttack::MakeActivationPayload(AttackFacingYaw, bMelee, ResumeStep);
		AbilitySystemComponent->TriggerAbilityFromGameplayEvent(Spec->Handle, AbilitySystemComponent->AbilityActorInfo.Get(), Payload.EventTag, &Payload, *AbilitySystemComponent);
		return;
	}

	UE_LOG(LogProjectWHGAS, Log, TEXT("Input_BasicAttack: ActiveFieldTargetActor=None, proceeding to ActivateOrRequestAbility"));
	ActivateOrRequestAbility(BasicAttackAbilityClass);
}

TSubclassOf<UWHGameplayAbility> AWHCharacter::GetSkillAbilityClass(int32 SkillIndex) const
{
	const FGameplayTag SkillTag = FGameplayTag::RequestGameplayTag(SkillIndex == 1 ? TEXT("Ability.Skill1") : TEXT("Ability.Skill2"), false);
	if (const TSubclassOf<UWHGameplayAbility> Replacement = AugmentComponent ? AugmentComponent->GetSlotAbility(SkillTag) : nullptr)
	{
		return Replacement;
	}
	return SkillIndex == 1 ? Skill1AbilityClass : Skill2AbilityClass;
}

void AWHCharacter::Input_Skill1()
{
	if (IsInputBlockedByInteraction())
	{
		return;
	}
	ActivateSkillOrBuffer(GetSkillAbilityClass(1));
}

void AWHCharacter::Input_Skill2()
{
	if (IsInputBlockedByInteraction())
	{
		return;
	}
	ActivateSkillOrBuffer(GetSkillAbilityClass(2));
}

void AWHCharacter::Input_Interact()
{
	if (InteractionComponent)
	{
		InteractionComponent->Interact();
	}

	// 꾹 누르기 상호작용을 시작했으면 직전에 예약된 스킬을 버린다 (누르는 도중이나 뗀 뒤에 튀어나오지 않게)
	if (IsInputBlockedByInteraction())
	{
		BufferedSkillClass = nullptr;
	}
}

void AWHCharacter::Input_InteractReleased()
{
	if (InteractionComponent)
	{
		InteractionComponent->ReleaseInteract();
	}
}

bool AWHCharacter::IsInputBlockedByInteraction() const
{
	return InteractionComponent && InteractionComponent->IsInteractInputBlocked();
}

void AWHCharacter::Input_MapStarted()
{
	UWHFloorMapWidget::Toggle(Cast<APlayerController>(GetController()));
}

void AWHCharacter::Input_QuickSlotStarted()
{
	if (IsInputBlockedByInteraction())
	{
		return;
	}

	bQuickSlotHoldTriggered = false;

	// Start timer for Hold threshold (e.g. 0.35s)
	GetWorldTimerManager().SetTimer(
		QuickSlotHoldTimerHandle,
		this,
		&AWHCharacter::Input_QuickSlotHold,
		QuickSlotHoldThreshold,
		false
	);
}

void AWHCharacter::Input_QuickSlotCompleted()
{
	// If key was released before hold threshold, it's a Tap (Use Item)
	if (GetWorldTimerManager().IsTimerActive(QuickSlotHoldTimerHandle))
	{
		GetWorldTimerManager().ClearTimer(QuickSlotHoldTimerHandle);
	}

	// 상호작용 중 뗀 Q는 아이템 사용으로 치지 않는다
	if (IsInputBlockedByInteraction())
	{
		return;
	}

	if (!bQuickSlotHoldTriggered)
	{
		Input_QuickSlotTap();
	}
}

void AWHCharacter::Input_QuickSlotTap()
{
	// Short press (Tap): Notify controller to use registered quick slot item
	if (AWHPlayerController* WHPC = Cast<AWHPlayerController>(GetController()))
	{
		WHPC->RequestUseQuickSlot();
	}
}

void AWHCharacter::Input_QuickSlotHold()
{
	// Long press (Hold): Notify controller to open registrable item dropdown menu
	bQuickSlotHoldTriggered = true;
	if (AWHPlayerController* WHPC = Cast<AWHPlayerController>(GetController()))
	{
		WHPC->RequestOpenQuickSlotMenu();
	}
}

void AWHCharacter::Input_QuickSlotNext()
{
	if (IsInputBlockedByInteraction())
	{
		return;
	}

	if (AWHPlayerController* WHPC = Cast<AWHPlayerController>(GetController()))
	{
		WHPC->RequestNextQuickSlot();
	}
}

bool AWHCharacter::IsDead() const
{
	return bIsDead;
}

void AWHCharacter::Debug_SelectElement(const FString& ElementName)
{
	if (!AugmentComponent)
	{
		UE_LOG(LogProjectWHGAS, Warning, TEXT("Debug_SelectElement: no AugmentComponent on %s"), *GetName());
		return;
	}

	EWHElementType Element = EWHElementType::Fire;
	if (ElementName.Equals(TEXT("Ice"), ESearchCase::IgnoreCase))
	{
		Element = EWHElementType::Ice;
	}
	else if (ElementName.Equals(TEXT("Cosmic"), ESearchCase::IgnoreCase))
	{
		Element = EWHElementType::Cosmic;
	}

	UE_LOG(LogProjectWHGAS, Log, TEXT("Debug_SelectElement: %s requesting element %s"), *GetName(), *ElementName);
	AugmentComponent->RequestSelectStartingElement(Element);
}

void AWHCharacter::Debug_ApplyAugmentNode(const FString& NodeID)
{
	if (!AugmentComponent)
	{
		UE_LOG(LogProjectWHGAS, Warning, TEXT("Debug_ApplyAugmentNode: no AugmentComponent on %s"), *GetName());
		return;
	}

	const bool bApplied = AugmentComponent->TryApplyAugmentNode(FName(*NodeID));
	UE_LOG(LogProjectWHGAS, Log, TEXT("Debug_ApplyAugmentNode(%s) on %s -> %s"), *NodeID, *GetName(), bApplied ? TEXT("applied") : TEXT("rejected"));
}

void AWHCharacter::Debug_ApplyEnteredNode()
{
	Debug_ApplyAugmentNode(DebugNodeID);
}

void AWHCharacter::Debug_SelectFire()
{
	Debug_SelectElement(TEXT("Fire"));
}

void AWHCharacter::Debug_SelectIce()
{
	Debug_SelectElement(TEXT("Ice"));
}

void AWHCharacter::Debug_SelectCosmic()
{
	Debug_SelectElement(TEXT("Cosmic"));
}

void AWHCharacter::Debug_Skill1Amplify_T1() { Debug_ApplyAugmentNode(TEXT("Skill1_FireAmplify_T1")); }
void AWHCharacter::Debug_Skill1Amplify_T2() { Debug_ApplyAugmentNode(TEXT("Skill1_FireAmplify_T2")); }
void AWHCharacter::Debug_Skill1Amplify_T3() { Debug_ApplyAugmentNode(TEXT("Skill1_FireAmplify_T3")); }

void AWHCharacter::Debug_Skill2Persistent_T1() { Debug_ApplyAugmentNode(TEXT("Skill2_FirePersistent_T1")); }
void AWHCharacter::Debug_Skill2Persistent_T2() { Debug_ApplyAugmentNode(TEXT("Skill2_FirePersistent_T2")); }
void AWHCharacter::Debug_Skill2Persistent_T3() { Debug_ApplyAugmentNode(TEXT("Skill2_FirePersistent_T3")); }

void AWHCharacter::Debug_SharedCount_T1() { Debug_ApplyAugmentNode(TEXT("Shared_Count_T1")); }
void AWHCharacter::Debug_SharedCount_T2() { Debug_ApplyAugmentNode(TEXT("Shared_Count_T2")); }
void AWHCharacter::Debug_SharedCount_T3() { Debug_ApplyAugmentNode(TEXT("Shared_Count_T3")); }

void AWHCharacter::Debug_SharedCD_T1() { Debug_ApplyAugmentNode(TEXT("Shared_CD_T1")); }
void AWHCharacter::Debug_SharedCD_T2() { Debug_ApplyAugmentNode(TEXT("Shared_CD_T2")); }
void AWHCharacter::Debug_SharedCD_T3() { Debug_ApplyAugmentNode(TEXT("Shared_CD_T3")); }

void AWHCharacter::HandleDeath()
{
	// Death is decided by the server only; clients receive the state via replicated tag + Multicast_OnDeath
	if (!HasAuthority() || bIsDead)
	{
		return;
	}

	// 부활 유물: 사망 태그/연출/관전 등 사망 이후 처리를 아예 하지 않는다
	if (TryPreventDeath())
	{
		return;
	}
	bIsDead = true;

	if (AWHPlayerState* WHPS = GetPlayerState<AWHPlayerState>())
	{
		WHPS->RecordDeath();
	}

	if (AbilitySystemComponent)
	{
		AbilitySystemComponent->CancelAllAbilities();

		const FGameplayTag DeadTag = FGameplayTag::RequestGameplayTag(TEXT("State.Debuff.Dead"), false);
		if (DeadTag.IsValid())
		{
			AbilitySystemComponent->AddLooseGameplayTag(DeadTag, 1, EGameplayTagReplicationState::TagAndCountToAll);
		}
	}

	// Stop further movement input from being processed; MovementMode replicates to the owning client
	if (UCharacterMovementComponent* MoveComp = GetCharacterMovement())
	{
		MoveComp->DisableMovement();
	}

	Multicast_OnDeath();

	// 런 FSM 입력 (개인 사망 -> 관전 / 전멸 판정). 튜토리얼 등 AWHGameMode가 아닌 레벨에선 null이라 무시됨.
	if (AWHGameMode* WHGameMode = GetWorld()->GetAuthGameMode<AWHGameMode>())
	{
		WHGameMode->NotifyPlayerDied(GetPlayerState(), this);
	}

	UE_LOG(LogTemp, Log, TEXT("[WHCharacter] %s died"), *GetName());
}

void AWHCharacter::Multicast_OnDeath_Implementation()
{
	// Multicast는 서버+전 클라이언트에서 실행되므로 GMR 사망 알림도 모든 머신의 로컬 리스너에게 전달된다.
	FWHRunPlayerMessageStruct Message;
	Message.PlayerState = GetPlayerState();
	Message.Pawn = this;
	WHMessageTags::Broadcast(this, WHMessageTags::Run_PlayerDied, Message);

	// 시체를 남기지 않는다: 동료가 지나갈 수 있게 폰 충돌만 끈다 (폰은 관전/ASC 때문에 유지 — ADR-001)
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);

	// Dedicated server is headless, only clients and listen host execute cosmetic events
	if (GetNetMode() != NM_DedicatedServer)
	{
		PlayDissolve(false);
		OnDeath();
	}
}

bool AWHCharacter::TryPreventDeath()
{
	const FGameplayTag ReviveTag = FGameplayTag::RequestGameplayTag(TEXT("State.Buff.Revive"), false);
	if (!AbilitySystemComponent || !ReviveTag.IsValid() || !AbilitySystemComponent->HasMatchingGameplayTag(ReviveTag))
	{
		return false;
	}

	const float MaxHealth = AbilitySystemComponent->GetNumericAttribute(UWHCharacterAttributeSet::GetMaxHealthAttribute());
	AbilitySystemComponent->SetNumericAttributeBase(UWHCharacterAttributeSet::GetHealthAttribute(), MaxHealth * ReviveHealthRatio);

	// 유물 소모는 아이템 쪽이 받아서 처리한다 (유물 아이템 제거 → OnRemoved로 태그 제거). 서버에서만 발행.
	FWHRunPlayerMessageStruct Message;
	Message.PlayerState = GetPlayerState();
	Message.Pawn = this;
	WHMessageTags::Broadcast(this, WHMessageTags::Character_DeathPrevented, Message);

	Multicast_OnDeathPrevented();

	if (AWHPlayerState* WHPS = GetPlayerState<AWHPlayerState>())
	{
		WHPS->AddStat(EWHStatType::RevivesByRelic);
	}

	UE_LOG(LogTemp, Log, TEXT("[WHCharacter] %s death prevented by revive relic"), *GetName());
	return true;
}

void AWHCharacter::Multicast_OnDeathPrevented_Implementation()
{
	if (GetNetMode() != NM_DedicatedServer)
	{
		OnDeathPrevented();
	}
}

void AWHCharacter::Revive(const FVector& Location)
{
	if (!HasAuthority() || !bIsDead)
	{
		return;
	}
	bIsDead = false;

	RestoreFullHealth();

	if (AbilitySystemComponent)
	{
		const FGameplayTag DeadTag = FGameplayTag::RequestGameplayTag(TEXT("State.Debuff.Dead"), false);
		if (DeadTag.IsValid())
		{
			AbilitySystemComponent->RemoveLooseGameplayTag(DeadTag, 1, EGameplayTagReplicationState::TagAndCountToAll);
		}
	}

	if (UCharacterMovementComponent* MoveComp = GetCharacterMovement())
	{
		MoveComp->SetMovementMode(MOVE_Walking);
	}

	TeleportTo(Location, GetActorRotation());

	Multicast_OnRevive();

	// 부활은 화톳불 방 도착(AWHGameMode::RejoinDeadPlayers)에서만 일어난다
	if (AWHPlayerState* WHPS = GetPlayerState<AWHPlayerState>())
	{
		WHPS->AddStat(EWHStatType::RevivesAtBonfire);
	}

	UE_LOG(LogTemp, Log, TEXT("[WHCharacter] %s revived"), *GetName());
}

void AWHCharacter::RestoreFullHealth()
{
	if (HasAuthority() && AbilitySystemComponent)
	{
		const float MaxHealth = AbilitySystemComponent->GetNumericAttribute(UWHCharacterAttributeSet::GetMaxHealthAttribute());
		AbilitySystemComponent->SetNumericAttributeBase(UWHCharacterAttributeSet::GetHealthAttribute(), MaxHealth);
	}
}

void AWHCharacter::Multicast_OnRevive_Implementation()
{
	FWHRunPlayerMessageStruct Message;
	Message.PlayerState = GetPlayerState();
	Message.Pawn = this;
	WHMessageTags::Broadcast(this, WHMessageTags::Run_PlayerRejoined, Message);

	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);

	if (GetNetMode() != NM_DedicatedServer)
	{
		PlayDissolve(true);
		OnRevive();
	}
}

void AWHCharacter::PlayDissolve(bool bAppear)
{
	USkeletalMeshComponent* MeshComp = GetMesh();
	if (!MeshComp)
	{
		return;
	}

	if (DissolveMaterials.Num() == 0)
	{
		for (int32 Index = 0; Index < MeshComp->GetNumMaterials(); ++Index)
		{
			if (UMaterialInstanceDynamic* MID = MeshComp->CreateDynamicMaterialInstance(Index))
			{
				DissolveMaterials.Add(MID);
			}
		}
	}

	// 무기 등 붙어 있는 것도 같이 숨겼다가 보인다
	MeshComp->SetHiddenInGame(false, true);
	// 지팡이와 오라는 소환·해제 때 메시에서 떨어지기도 해서 따로 되돌린다
	WeaponMeshComponent->SetHiddenInGame(false);
	AuraComponent->SetHiddenInGame(false);

	bDissolveAppearing = bAppear;
	DissolveStartTime = GetWorld()->GetTimeSeconds();
	SetDissolveValue(bAppear ? 0.0f : 1.0f);
	GetWorldTimerManager().SetTimer(DissolveTimerHandle, this, &AWHCharacter::TickDissolve, 1.0f / 60.0f, true);
}

void AWHCharacter::TickDissolve()
{
	const float Alpha = FMath::Clamp((GetWorld()->GetTimeSeconds() - DissolveStartTime) / DissolveDuration, 0.0f, 1.0f);
	SetDissolveValue(bDissolveAppearing ? Alpha : 1.0f - Alpha);

	if (Alpha >= 1.0f)
	{
		GetWorldTimerManager().ClearTimer(DissolveTimerHandle);
		if (!bDissolveAppearing)
		{
			GetMesh()->SetHiddenInGame(true, true);
			WeaponMeshComponent->SetHiddenInGame(true);
			AuraComponent->SetHiddenInGame(true);
		}
	}
}

void AWHCharacter::SetDissolveValue(float Value)
{
	for (UMaterialInstanceDynamic* MID : DissolveMaterials)
	{
		if (MID)
		{
			MID->SetScalarParameterValue(DissolveParameterName, Value);
		}
	}
}

void AWHCharacter::HandleAbilityEnded(const FAbilityEndedData& Data)
{
	if (HitReactAbilityClass && Data.AbilityThatEnded && Data.AbilityThatEnded->IsA(HitReactAbilityClass))
	{
		HitReactImmuneUntil = GetWorld()->GetTimeSeconds() + HitReactImmunitySeconds;
	}
}

void AWHCharacter::HandleAbilityActivated(UGameplayAbility* Ability)
{
	AWHPlayerState* WHPS = GetPlayerState<AWHPlayerState>();
	const UClass* AbilityClass = Ability ? Ability->GetClass() : nullptr;
	if (!HasAuthority() || !WHPS || !AbilityClass)
	{
		return;
	}

	const TPair<TSubclassOf<UWHGameplayAbility>, EWHStatType> AbilityStats[] = {
		{ BasicAttackAbilityClass, EWHStatType::BasicAttacksUsed },
		{ GetSkillAbilityClass(1), EWHStatType::Skill1Used },
		{ GetSkillAbilityClass(2), EWHStatType::Skill2Used },
		{ DashAbilityClass, EWHStatType::DashesUsed },
		{ DodgeAbilityClass, EWHStatType::DodgesUsed },
	};
	for (const TPair<TSubclassOf<UWHGameplayAbility>, EWHStatType>& Entry : AbilityStats)
	{
		if (Entry.Key && AbilityClass->IsChildOf(Entry.Key))
		{
			WHPS->AddStat(Entry.Value);
			return;
		}
	}
}

void AWHCharacter::InitAbilityActorInfo()
{
	if (AbilitySystemComponent)
	{
		AbilitySystemComponent->InitAbilityActorInfo(this, this);
	}
}

void AWHCharacter::PlayDashCameraKick(float Duration)
{
	if (!IsLocallyControlled() || !FollowCamera)
	{
		return;
	}

	DashKickEndTime = GetWorld()->GetTimeSeconds() + Duration;
	StartCameraFX();
}

void AWHCharacter::StartCameraFX()
{
	if (bCameraFXActive)
	{
		return;
	}
	bCameraFXActive = true;
	CameraFXLastTime = GetWorld()->GetTimeSeconds();
	BaseFieldOfView = FollowCamera->FieldOfView;
	GetWorldTimerManager().SetTimerForNextTick(this, &AWHCharacter::TickCameraFX);
}

void AWHCharacter::TickCameraFX()
{
	const float Now = GetWorld()->GetTimeSeconds();
	const float DeltaSeconds = Now - CameraFXLastTime;
	CameraFXLastTime = Now;

	// 대쉬·회피 연출 값은 영웅마다 다르다 (MotionData). 없으면 연출 없이 원래 시야로 돌아간다
	const UWHMotionData* Motion = GetMotionData();
	const float DashFOVAdd = Motion ? Motion->DashFOVAdd : 0.f;
	UMaterialInterface* DashSpeedMaterial = Motion ? Motion->DashSpeedMaterial.Get() : nullptr;

	// 대쉬: 시야각은 빠르게 넓히고 천천히 되돌린다. 속도선·블러 세기도 같은 곡선을 따른다
	const float TargetOffset = Now < DashKickEndTime ? DashFOVAdd : 0.f;
	DashFOVOffset = FMath::FInterpTo(DashFOVOffset, TargetOffset, DeltaSeconds, TargetOffset > DashFOVOffset ? 25.f : 8.f);
	const float DashAlpha = DashFOVAdd > 0.f ? FMath::Clamp(DashFOVOffset / DashFOVAdd, 0.f, 1.f) : 0.f;
	if (DashSpeedMaterial)
	{
		if (!DashSpeedMID)
		{
			DashSpeedMID = UMaterialInstanceDynamic::Create(DashSpeedMaterial, this);
			FollowCamera->PostProcessSettings.WeightedBlendables.Array.Add(FWeightedBlendable(1.f, DashSpeedMID));
		}
		DashSpeedMID->SetScalarParameterValue(TEXT("Intensity"), DashAlpha);
	}
	const bool bDashDone = TargetOffset == 0.f && DashFOVOffset < 0.01f;
	if (bDashDone)
	{
		DashFOVOffset = 0.f;
	}

	// 회피로 씹음: 실제 시간 기준(슬로우와 상관없이). 빠르게 줌인해 슬로우 동안 유지하고 풀리면 되돌린다
	const float DodgeT = GetWorld()->GetRealTimeSeconds() - DodgeFXStartTime;
	const float HoldEnd = Motion ? Motion->DodgeSlowDuration : 0.f;
	const float DodgeZoomFOV = Motion ? Motion->DodgeZoomFOV : 0.f;
	constexpr float ZoomInTime = 0.06f;
	constexpr float ZoomOutTime = 0.25f;
	float ZoomAlpha = 0.f;
	if (DodgeT < ZoomInTime)
	{
		ZoomAlpha = FMath::InterpEaseOut(0.f, 1.f, FMath::Max(DodgeT, 0.f) / ZoomInTime, 2.f);
	}
	else if (DodgeT < HoldEnd)
	{
		ZoomAlpha = 1.f;
	}
	else if (DodgeT < HoldEnd + ZoomOutTime)
	{
		ZoomAlpha = FMath::InterpEaseInOut(1.f, 0.f, (DodgeT - HoldEnd) / ZoomOutTime, 2.f);
	}
	const bool bDodgeDone = DodgeT >= HoldEnd + ZoomOutTime;

	FollowCamera->SetFieldOfView(BaseFieldOfView + DashFOVOffset - DodgeZoomFOV * ZoomAlpha);

	if (bDashDone && bDodgeDone)
	{
		bCameraFXActive = false;
		return;
	}
	GetWorldTimerManager().SetTimerForNextTick(this, &AWHCharacter::TickCameraFX);
}

void AWHCharacter::OnDodgingTagChanged(const FGameplayTag Tag, int32 NewCount)
{
	if (NewCount > 0)
	{
		bDodgeRewarded = false;
	}

	const UWHCombatSettings* Settings = GetDefault<UWHCombatSettings>();
	if (!HasAuthority() || Settings->PerfectDodgeNearMissDistance <= 0.f)
	{
		return;
	}
	if (NewCount > 0)
	{
		NearMissDodgeEndTime = TNumericLimits<double>::Max();
		GetWorldTimerManager().SetTimer(NearMissDodgeTimer, this, &AWHCharacter::CheckNearMissDodge, Settings->PerfectDodgeCheckInterval, true, 0.f);
	}
	else
	{
		NearMissDodgeEndTime = GetWorld()->GetTimeSeconds() + Settings->PerfectDodgeLateGraceSeconds;
	}
}

void AWHCharacter::CheckNearMissDodge()
{
	if (bDodgeRewarded || GetWorld()->GetTimeSeconds() > NearMissDodgeEndTime)
	{
		GetWorldTimerManager().ClearTimer(NearMissDodgeTimer);
		return;
	}

	const float Margin = GetDefault<UWHCombatSettings>()->PerfectDodgeNearMissDistance + GetCapsuleComponent()->GetScaledCapsuleRadius();
	const FVector Location = GetActorLocation();
	for (TActorIterator<AWHMonsterCharacterBase> It(GetWorld()); It; ++It)
	{
		TInlineComponentArray<UWHMonsterWeaponHitbox*> Hitboxes(*It);
		for (const UWHMonsterWeaponHitbox* Hitbox : Hitboxes)
		{
			if (!Hitbox->IsHitWindowOpen())
			{
				continue;
			}
			// 상자 좌표계에서 각 축 거리가 (상자 반쪽 + 여유) 안이면 근접
			const FVector Local = Hitbox->GetComponentTransform().InverseTransformPositionNoScale(Location).GetAbs();
			const FVector Reach = Hitbox->GetScaledBoxExtent() + FVector(Margin, Margin, Margin + GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
			if (Local.X <= Reach.X && Local.Y <= Reach.Y && Local.Z <= Reach.Z)
			{
				OnDamageDodged();
				GetWorldTimerManager().ClearTimer(NearMissDodgeTimer);
				return;
			}
		}
	}
}

void AWHCharacter::OnDamageDodged()
{
	if (!HasAuthority() || bDodgeRewarded)
	{
		return;
	}
	bDodgeRewarded = true;

	// 퍼펙트 회피: 회피 GA가 이 이벤트를 받아 버프를 준다
	const FGameplayTag DodgedEventTag = GetDefault<UWHCombatSettings>()->AttackDodgedEventTag;
	if (AbilitySystemComponent && DodgedEventTag.IsValid())
	{
		FGameplayEventData Payload;
		Payload.EventTag = DodgedEventTag;
		Payload.Target = this;
		AbilitySystemComponent->HandleGameplayEvent(DodgedEventTag, &Payload);
	}

	// 화면 전체 슬로우: 월드 시간 배율은 서버가 바꾸면 모든 클라이언트로 복제되어 이동 예측과 어긋나지 않는다
	// (같은 방의 다른 플레이어 화면도 함께 느려진다)
	DodgeSlowStartTime = GetWorld()->GetRealTimeSeconds();
	TickDodgeSlow();

	FName Element;
	if (const AWHPlayerState* WHPS = GetPlayerState<AWHPlayerState>())
	{
		Element = WHPS->GetStartingElement();
	}
	MulticastDamageDodged(Element);
}

void AWHCharacter::TickDodgeSlow()
{
	// 슬로우 → 원래 속도로 부드럽게 (값은 MotionData, 없으면 슬로우 없음)
	const UWHMotionData* Motion = GetMotionData();
	const float T = GetWorld()->GetRealTimeSeconds() - DodgeSlowStartTime;
	float Dilation = 1.f;
	if (Motion && T < Motion->DodgeSlowDuration)
	{
		Dilation = Motion->DodgeSlowDilation;
	}
	else if (Motion && T < Motion->DodgeSlowDuration + Motion->DodgeSlowRecoverTime)
	{
		Dilation = FMath::InterpEaseInOut(Motion->DodgeSlowDilation, 1.f, (T - Motion->DodgeSlowDuration) / Motion->DodgeSlowRecoverTime, 2.f);
	}

	if (UGameplayStatics::GetGlobalTimeDilation(this) != Dilation)
	{
		UGameplayStatics::SetGlobalTimeDilation(this, Dilation);
		if (AWorldSettings* WorldSettings = GetWorld()->GetWorldSettings())
		{
			// 짧게 바뀌는 값이라 다음 복제 주기를 기다리지 않고 바로 보낸다
			WorldSettings->ForceNetUpdate();
		}
	}
	if (Dilation < 1.f)
	{
		GetWorldTimerManager().SetTimerForNextTick(this, &AWHCharacter::TickDodgeSlow);
	}
}

void AWHCharacter::MulticastDamageDodged_Implementation(FName Element)
{
	if (GetNetMode() == NM_DedicatedServer)
	{
		return;
	}

	// 잔상은 보이기만 하는 효과라 서버에선 만들지 않는다 (값은 MotionData, 없으면 잔상 없음)
	const UWHMotionData* Motion = GetMotionData();
	const FName GhostElement = DebugGhostElement.IsNone() ? Element : DebugGhostElement;
	const TObjectPtr<UMaterialInterface>* ElementMaterial = Motion ? Motion->DodgeGhostElementMaterials.Find(GhostElement) : nullptr;
	ActiveGhostMaterial = ElementMaterial && *ElementMaterial ? ElementMaterial->Get() : (Motion ? Motion->DodgeGhostMaterial.Get() : nullptr);
	if (ActiveGhostMaterial)
	{
		DodgeGhostEndTime = GetWorld()->GetTimeSeconds() + Motion->DodgeGhostDuration;
		SpawnDodgeGhost();
		GetWorldTimerManager().SetTimer(DodgeGhostTimerHandle, this, &AWHCharacter::SpawnDodgeGhost, Motion->DodgeGhostInterval, true);

		// 슬로우는 방 전체 화면에 걸리니 소리도 모든 클라이언트에서 2D로 튼다
		if (Motion->DodgeGhostSound)
		{
			if (DodgeGhostAudio)
			{
				DodgeGhostAudio->Stop();
			}
			DodgeGhostAudio = UGameplayStatics::SpawnSound2D(this, Motion->DodgeGhostSound);
			// 마지막 잔상은 DodgeGhostDuration 안에 생겨 DodgeGhostLifetime 뒤 사라진다
			GetWorldTimerManager().SetTimer(DodgeGhostSoundTimerHandle, this, &AWHCharacter::StopDodgeGhostSound,
				Motion->DodgeGhostDuration + Motion->DodgeGhostLifetime, false);
		}
	}

	if (IsLocallyControlled() && FollowCamera)
	{
		DodgeFXStartTime = GetWorld()->GetRealTimeSeconds();
		StartCameraFX();
	}
}

void AWHCharacter::SpawnDodgeGhost()
{
	const UWHMotionData* Motion = GetMotionData();
	if (!Motion || GetWorld()->GetTimeSeconds() > DodgeGhostEndTime)
	{
		GetWorldTimerManager().ClearTimer(DodgeGhostTimerHandle);
		return;
	}

	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	if (AWHGhostTrail* Ghost = GetWorld()->SpawnActor<AWHGhostTrail>(AWHGhostTrail::StaticClass(), GetMesh()->GetComponentTransform(), SpawnParams))
	{
		Ghost->Init(GetMesh(), ActiveGhostMaterial, Motion->DodgeGhostLifetime, Motion->DodgeGhostOpacity);
	}
}

void AWHCharacter::StopDodgeGhostSound()
{
	if (DodgeGhostAudio)
	{
		const UWHMotionData* Motion = GetMotionData();
		DodgeGhostAudio->FadeOut(Motion ? Motion->DodgeGhostSoundFadeOut : 0.f, 0.f);
		DodgeGhostAudio = nullptr;
	}
}

void AWHCharacter::Debug_GhostElement(const FString& ElementName)
{
	DebugGhostElement = ElementName.IsEmpty() ? NAME_None : FName(*ElementName);
}

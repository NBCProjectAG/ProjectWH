#include "WHCharacter.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "TimerManager.h"
#include "Abilities/GameplayAbility.h"
#include "../Core/WHPlayerController.h"
#include "../Core/WHGameMode.h"
#include "../Core/WHPlayerState.h"
#include "../Core/Message/WHMessageTags.h"
#include "../AbilitySystem/Component/WHAbilitySystemComponent.h"
#include "../AbilitySystem/Component/WHAugmentComponent.h"
#include "../Interaction/WHInteractionComponent.h"
#include "../AbilitySystem/Attribute/WHCharacterAttributeSet.h"
#include "../AbilitySystem/Ability/WHGameplayAbility.h"
#include "../AbilitySystem/Ability/WHTargetActor_FieldGrid.h"
#include "ProjectWH.h"
#include "../Input/WHInputUserSettings.h"

AWHCharacter::AWHCharacter()
{
	PrimaryActorTick.bCanEverTick = false;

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
		MoveComp->MaxWalkSpeed = 600.f;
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

	// Create a follow camera
	FollowCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("FollowCamera"));
	FollowCamera->SetupAttachment(CameraBoom, USpringArmComponent::SocketName); // Attach camera to end of boom
	FollowCamera->bUsePawnControlRotation = false; // Camera does not rotate relative to arm

	WeaponMeshComponent = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("WeaponMesh"));
	WeaponMeshComponent->SetupAttachment(GetMesh(), TEXT("weapon_r"));
	WeaponMeshComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	WeaponMeshComponent->SetGenerateOverlapEvents(false);
	WeaponMeshComponent->CanCharacterStepUpOn = ECB_No;

	// Ability System Setup
	AbilitySystemComponent = CreateDefaultSubobject<UWHAbilitySystemComponent>(TEXT("AbilitySystemComponent"));
	AttributeSet = CreateDefaultSubobject<UWHCharacterAttributeSet>(TEXT("AttributeSet"));
	AugmentComponent = CreateDefaultSubobject<UWHAugmentComponent>(TEXT("AugmentComponent"));
	InteractionComponent = CreateDefaultSubobject<UWHInteractionComponent>(TEXT("InteractionComponent"));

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
	GiveStartupAbilities();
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

	bAbilitiesGiven = true;
	UE_LOG(LogTemp, Log, TEXT("[WHCharacter] Startup abilities successfully granted to %s"), *GetName());
}

void AWHCharacter::OnRep_PlayerState()
{
	Super::OnRep_PlayerState();
	InitAbilityActorInfo();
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

void AWHCharacter::PostInitializeComponents()
{
	Super::PostInitializeComponents();

	// InitAbilityActorInfo는 여러 번 불리므로 등록은 한 번만 불리는 여기서 한다.
	// 하위 태그(State.Attacking.Locked)가 붙어도 State.Attacking 이벤트가 같이 온다.
	if (AbilitySystemComponent)
	{
		AbilitySystemComponent->RegisterGameplayTagEvent(
			FGameplayTag::RequestGameplayTag(TEXT("State.Attacking"), false), EGameplayTagEventType::NewOrRemoved)
			.AddUObject(this, &AWHCharacter::OnAttackingTagChanged);
	}
}

bool AWHCharacter::IsAttacking() const
{
	const FGameplayTag AttackingTag = FGameplayTag::RequestGameplayTag(TEXT("State.Attacking"), false);
	return AbilitySystemComponent && AttackingTag.IsValid() && AbilitySystemComponent->HasMatchingGameplayTag(AttackingTag);
}

void AWHCharacter::OnAttackingTagChanged(const FGameplayTag Tag, int32 NewCount)
{
	// 회전은 본인 클라이언트와 서버가 각자 계산하고, 다른 플레이어에겐 결과 회전이 복제된다
	UCharacterMovementComponent* MoveComp = GetCharacterMovement();
	if (!MoveComp || GetLocalRole() == ROLE_SimulatedProxy)
	{
		return;
	}

	if (NewCount > 0)
	{
		// 방향은 마우스(카메라)로만 정한다. 몸이 다 돌기 전에 공격이 나가지 않도록 회전은 공격 준비 동작 안에 끝난다
		SavedRotationRate = MoveComp->RotationRate;
		MoveComp->bOrientRotationToMovement = false;
		MoveComp->bUseControllerDesiredRotation = true;
		MoveComp->RotationRate = FRotator(0.0f, AttackRotationRate, 0.0f);

		// 공중 공격은 막혀 있으므로 남은 속도는 지면 이동뿐이다
		MoveComp->StopMovementImmediately();
	}
	else
	{
		MoveComp->bOrientRotationToMovement = true;
		MoveComp->bUseControllerDesiredRotation = false;
		MoveComp->RotationRate = SavedRotationRate;
	}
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

		// Jumping (Space)
		if (IA_Jump)
		{
			EnhancedInputComponent->BindAction(IA_Jump, ETriggerEvent::Started, this, &ACharacter::Jump);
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
		}

		// Map (Tab - Hold to show, release to hide)
		if (IA_Map)
		{
			EnhancedInputComponent->BindAction(IA_Map, ETriggerEvent::Started, this, &AWHCharacter::Input_MapStarted);
			EnhancedInputComponent->BindAction(IA_Map, ETriggerEvent::Completed, this, &AWHCharacter::Input_MapCompleted);
		}

		// Quick Slot (Q - Tap to use, Hold to open selection dropdown)
		if (IA_QuickSlot)
		{
			EnhancedInputComponent->BindAction(IA_QuickSlot, ETriggerEvent::Started, this, &AWHCharacter::Input_QuickSlotStarted);
			EnhancedInputComponent->BindAction(IA_QuickSlot, ETriggerEvent::Completed, this, &AWHCharacter::Input_QuickSlotCompleted);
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

	// 공격 중엔 제자리에 선다
	if (IsAttacking())
	{
		return;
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

	if (Controller != nullptr)
	{
		// 반전 옵션은 키매핑과 같은 입력 사용자 설정(세이브 슬롯)에 있다
		const APlayerController* PC = Cast<APlayerController>(Controller);
		const UEnhancedInputLocalPlayerSubsystem* InputSubsystem = PC ? ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PC->GetLocalPlayer()) : nullptr;
		const UWHInputUserSettings* InputSettings = InputSubsystem ? Cast<UWHInputUserSettings>(InputSubsystem->GetUserSettings()) : nullptr;
		const bool bInvertX = InputSettings && InputSettings->bInvertLookX;
		const bool bInvertY = InputSettings && InputSettings->bInvertLookY;
		AddControllerYawInput(bInvertX ? -LookAxisVector.X : LookAxisVector.X);
		AddControllerPitchInput(bInvertY ? -LookAxisVector.Y : LookAxisVector.Y);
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
	ActivateOrRequestAbility(DashAbilityClass);
}

void AWHCharacter::Input_Dodge()
{
	ActivateOrRequestAbility(DodgeAbilityClass);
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

	UE_LOG(LogProjectWHGAS, Log, TEXT("Input_BasicAttack: ActiveFieldTargetActor=None, proceeding to ActivateOrRequestAbility"));
	ActivateOrRequestAbility(BasicAttackAbilityClass);
}

void AWHCharacter::Input_Skill1()
{
	ActivateOrRequestAbility(Skill1AbilityClass);
}

void AWHCharacter::Input_Skill2()
{
	ActivateOrRequestAbility(Skill2AbilityClass);
}

void AWHCharacter::Input_Interact()
{
	if (InteractionComponent)
	{
		InteractionComponent->Interact();
	}
}

void AWHCharacter::Input_MapStarted()
{
	// Tab key pressed: Notify controller to show map UI
	if (AWHPlayerController* WHPC = Cast<AWHPlayerController>(GetController()))
	{
		WHPC->RequestSetMapVisibility(true);
	}
}

void AWHCharacter::Input_MapCompleted()
{
	// Tab key released: Notify controller to hide map UI
	if (AWHPlayerController* WHPC = Cast<AWHPlayerController>(GetController()))
	{
		WHPC->RequestSetMapVisibility(false);
	}
}

void AWHCharacter::Input_QuickSlotStarted()
{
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
	else if (ElementName.Equals(TEXT("Lightning"), ESearchCase::IgnoreCase))
	{
		Element = EWHElementType::Lightning;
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

void AWHCharacter::Debug_SelectLightning()
{
	Debug_SelectElement(TEXT("Lightning"));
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
		{ Skill1AbilityClass, EWHStatType::Skill1Used },
		{ Skill2AbilityClass, EWHStatType::Skill2Used },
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

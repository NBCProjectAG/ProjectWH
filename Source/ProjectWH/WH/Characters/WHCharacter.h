#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "AbilitySystemInterface.h"
#include "InputActionValue.h"
#include "WHCharacter.generated.h"

class USpringArmComponent;
class UCameraComponent;
class UInputMappingContext;
class UInputAction;
class UWHAbilitySystemComponent;
class UWHCharacterAttributeSet;

UCLASS()
class PROJECTWH_API AWHCharacter : public ACharacter, public IAbilitySystemInterface
{
	GENERATED_BODY()

public:
	AWHCharacter();

	virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override;

	virtual void PossessedBy(AController* NewController) override;
	virtual void OnRep_PlayerState() override;
	virtual void PawnClientRestart() override;
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;

	USpringArmComponent* GetCameraBoom() const { return CameraBoom; }
	UCameraComponent* GetFollowCamera() const { return FollowCamera; }

protected:
	/** Camera boom positioning the camera behind the character */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Camera")
	TObjectPtr<USpringArmComponent> CameraBoom;

	/** Follow camera */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Camera")
	TObjectPtr<UCameraComponent> FollowCamera;

	/** Default Input Mapping Context for character control */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Input")
	TObjectPtr<UInputMappingContext> DefaultMappingContext;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Input")
	int32 DefaultMappingPriority = 0;

	/** Input Actions */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Input")
	TObjectPtr<UInputAction> IA_Move;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Input")
	TObjectPtr<UInputAction> IA_Look;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Input")
	TObjectPtr<UInputAction> IA_Jump;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Input")
	TObjectPtr<UInputAction> IA_Dash;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Input")
	TObjectPtr<UInputAction> IA_Dodge;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Input")
	TObjectPtr<UInputAction> IA_BasicAttack;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Input")
	TObjectPtr<UInputAction> IA_Skill1;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Input")
	TObjectPtr<UInputAction> IA_Skill2;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Input")
	TObjectPtr<UInputAction> IA_Interact;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Input")
	TObjectPtr<UInputAction> IA_Map;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Input")
	TObjectPtr<UInputAction> IA_QuickSlot;

	/** Threshold in seconds to distinguish between Tap (use item) and Hold (open dropdown list) */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Input", meta = (ClampMin = "0.1", ClampMax = "1.0"))
	float QuickSlotHoldThreshold = 0.5f;

	/** Ability System */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|AbilitySystem")
	TObjectPtr<UWHAbilitySystemComponent> AbilitySystemComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|AbilitySystem")
	TObjectPtr<UWHCharacterAttributeSet> AttributeSet;

	/** Input Handlers */
	virtual void Input_Move(const FInputActionValue& Value);
	virtual void Input_Look(const FInputActionValue& Value);
	virtual void Input_Dash();
	virtual void Input_Dodge();
	virtual void Input_BasicAttack();
	virtual void Input_Skill1();
	virtual void Input_Skill2();
	virtual void Input_Interact();
	virtual void Input_MapStarted();
	virtual void Input_MapCompleted();
	virtual void Input_QuickSlotStarted();
	virtual void Input_QuickSlotCompleted();
	virtual void Input_QuickSlotTap();
	virtual void Input_QuickSlotHold();

private:
	void InitAbilityActorInfo();

	FTimerHandle QuickSlotHoldTimerHandle;
	bool bQuickSlotHoldTriggered = false;
};

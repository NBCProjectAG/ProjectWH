#include "WHGoblinCloudBuffComponent.h"
#include "WH/Monster/WHMonsterCharacterBase.h"
#include "WH/AbilitySystem/Attribute/WHCharacterAttributeSet.h"
#include "AbilitySystemComponent.h"
#include "Animation/AnimInstance.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Net/UnrealNetwork.h"

UWHGoblinCloudHasteEffect::UWHGoblinCloudHasteEffect()
{
    // 아군 강화 수치 조절 위치. 이동 2배(+100%), 공격 1.5배(+50%)
    // 독 설정의 SlowFraction과 별개. 지속 시간은 낙하 스킬의 BuffDuration에서 전달
    DurationPolicy = EGameplayEffectDurationType::Infinite;
    FGameplayModifierInfo Move;
    Move.Attribute = UWHCharacterAttributeSet::GetMoveSpeedAttribute();
    Move.ModifierOp = EGameplayModOp::MultiplyCompound;
    Move.ModifierMagnitude = FScalableFloat(2.f);
    Modifiers.Add(Move);
    FGameplayModifierInfo Attack;
    Attack.Attribute = UWHCharacterAttributeSet::GetAttackSpeedAttribute();
    Attack.ModifierOp = EGameplayModOp::MultiplyCompound;
    Attack.ModifierMagnitude = FScalableFloat(1.5f);
    Modifiers.Add(Attack);
}

UWHGoblinCloudBuffComponent::UWHGoblinCloudBuffComponent()
{
    PrimaryComponentTick.bCanEverTick = true;
    SetIsReplicatedByDefault(true);
}

bool UWHGoblinCloudBuffComponent::IsEligible(const AWHMonsterCharacterBase* Monster)
{
    const FGameplayTag Goblin = FGameplayTag::RequestGameplayTag(TEXT("Monster.Species.Goblin"), false);
    return IsValid(Monster) && !Monster->IsDead() && Goblin.IsValid()
        && Monster->GetSpeciesTag().MatchesTag(Goblin);
}

UWHGoblinCloudBuffComponent* UWHGoblinCloudBuffComponent::Apply(AWHMonsterCharacterBase* Monster, float Duration)
{
    if (!IsEligible(Monster) || !Monster->HasAuthority() || !FMath::IsFinite(Duration) || Duration <= 0.f) return nullptr;
    auto* Buff = Monster->FindComponentByClass<UWHGoblinCloudBuffComponent>();
    if (!Buff)
    {
        Buff = NewObject<UWHGoblinCloudBuffComponent>(Monster);
        Monster->AddInstanceComponent(Buff);
        Buff->RegisterComponent();
    }
    Buff->Refresh(Duration);
    return Buff;
}

void UWHGoblinCloudBuffComponent::Refresh(float Duration)
{
    auto* Monster = Cast<AWHMonsterCharacterBase>(GetOwner());
    if (!IsEligible(Monster) || !Monster->HasAuthority() || !FMath::IsFinite(Duration) || Duration <= 0.f) return;
    auto* ASC = Monster->GetAbilitySystemComponent();
    if (!ASC) return;
    // 여러 구름에 닿아도 배율을 다시 곱하지 않고 만료 시각만 늘린다.
    ExpiresAt = FMath::Max(ExpiresAt, GetWorld()->GetTimeSeconds() + double(Duration));
    if (bActive) return;
    const float Speed = ASC->GetNumericAttribute(UWHCharacterAttributeSet::GetMoveSpeedAttribute());
    MovementToAttributeRatio = Speed > KINDA_SMALL_NUMBER ? Monster->GetCharacterMovement()->MaxWalkSpeed / Speed : 1.f;
    MoveSpeedHandle = ASC->GetGameplayAttributeValueChangeDelegate(UWHCharacterAttributeSet::GetMoveSpeedAttribute())
        .AddUObject(this, &ThisClass::OnMoveSpeedChanged);
    FGameplayEffectSpec Spec(GetDefault<UWHGoblinCloudHasteEffect>(), ASC->MakeEffectContext(), 1.f);
    EffectHandle = ASC->ApplyGameplayEffectSpecToSelf(Spec);
    bActive = EffectHandle.IsValid();
    if (!bActive)
    {
        ASC->GetGameplayAttributeValueChangeDelegate(UWHCharacterAttributeSet::GetMoveSpeedAttribute()).Remove(MoveSpeedHandle);
        MoveSpeedHandle.Reset();
    }
    OnRep_Active();
    Monster->ForceNetUpdate();
}

void UWHGoblinCloudBuffComponent::OnMoveSpeedChanged(const FOnAttributeChangeData& Data)
{
    // 기본 몬스터는 초기화 때만 MaxWalkSpeed를 설정하므로 속성 변화를 여기서 반영한다.
    if (auto* Monster = Cast<AWHMonsterCharacterBase>(GetOwner()))
        Monster->GetCharacterMovement()->MaxWalkSpeed = FMath::Max(0.f, Data.NewValue * MovementToAttributeRatio);
}

void UWHGoblinCloudBuffComponent::RemoveBuff()
{
    if (!GetOwner() || !GetOwner()->HasAuthority()) return;
    bActive = false;
    if (auto* Monster = Cast<AWHMonsterCharacterBase>(GetOwner()))
    {
        if (auto* ASC = Monster->GetAbilitySystemComponent())
        {
            // 콜백을 해제하기 전에 효과를 제거하여 다른 감속/가속이 남은 값을 복원한다.
            if (EffectHandle.IsValid()) ASC->RemoveActiveGameplayEffect(EffectHandle);
            ASC->GetGameplayAttributeValueChangeDelegate(UWHCharacterAttributeSet::GetMoveSpeedAttribute()).Remove(MoveSpeedHandle);
        }
        Monster->ForceNetUpdate();
    }
    EffectHandle.Invalidate();
    MoveSpeedHandle.Reset();
    OnRep_Active();
}

void UWHGoblinCloudBuffComponent::OnRep_Active() { UpdateAnimation(); }

void UWHGoblinCloudBuffComponent::UpdateAnimation()
{
    auto* Monster = Cast<AWHMonsterCharacterBase>(GetOwner());
    if (!Monster || !Monster->GetMesh()) return;
    auto* Mesh = Monster->GetMesh();
    auto* Anim = Mesh->GetAnimInstance();
    float Multiplier = 1.f;
    const auto* ASC = Monster->GetAbilitySystemComponent();
    const auto Stagger = FGameplayTag::RequestGameplayTag(TEXT("State.Debuff.Staggered"), false);
    if (bActive && !Monster->IsDead() && !(ASC && Stagger.IsValid() && ASC->HasMatchingGameplayTag(Stagger)))
    {
        // 공격 몽타주는 1.5배, 이동 BlendSpace는 2배. 둘을 곱해 공격이 3배 빨라지지 않게 한다.
        if (Anim && Anim->GetCurrentActiveMontage()) Multiplier = 1.5f;
        else if (Monster->GetVelocity().SizeSquared2D() > 1.f) Multiplier = 2.f;
    }
    Mesh->GlobalAnimRateScale = Mesh->GlobalAnimRateScale / AppliedAnimationMultiplier * Multiplier;
    AppliedAnimationMultiplier = Multiplier;
}

void UWHGoblinCloudBuffComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
    Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
    auto* Monster = Cast<AWHMonsterCharacterBase>(GetOwner());
    if (bActive && Monster && Monster->HasAuthority() && (!IsEligible(Monster) || GetWorld()->GetTimeSeconds() >= ExpiresAt)) RemoveBuff();
    UpdateAnimation();
}

void UWHGoblinCloudBuffComponent::EndPlay(const EEndPlayReason::Type Reason)
{
    RemoveBuff();
    bActive = false;
    UpdateAnimation();
    Super::EndPlay(Reason);
}

void UWHGoblinCloudBuffComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(UWHGoblinCloudBuffComponent, bActive);
}

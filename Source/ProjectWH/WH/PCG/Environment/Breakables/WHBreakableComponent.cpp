//WHBreakableComponent.cpp

#include "WHBreakableComponent.h"

#include "GameFramework/Actor.h"
#include "WH/Boss/WHBossMonsterBase.h"
#include "WH/Characters/WHCharacter.h"
#include "WH/Monster/WHMonsterCharacterBase.h"

UWHBreakableComponent::UWHBreakableComponent()
{
    PrimaryComponentTick.bCanEverTick = false;
}

bool UWHBreakableComponent::IsAttackSource(
    EWHBreakSourceType Source)
{
    return Source == EWHBreakSourceType::PlayerAttack
        || Source == EWHBreakSourceType::MonsterAttack
        || Source == EWHBreakSourceType::BossAttack;
}

EWHBreakSourceType UWHBreakableComponent::GetAttackSource(
    AActor* Attacker)
{
    if (!IsValid(Attacker))
    {
        return EWHBreakSourceType::None;
    }

    if (Attacker->IsA<AWHCharacter>())
    {
        return EWHBreakSourceType::PlayerAttack;
    }

    // 현재 별도 보스 클래스도 인식한다.
    if (Attacker->IsA<AWHBossMonsterBase>())
    {
        return EWHBreakSourceType::BossAttack;
    }

    if (const AWHMonsterCharacterBase* Monster =
        Cast<AWHMonsterCharacterBase>(Attacker))
    {
        if (Monster->GetSpeciesTag().MatchesTag(
            WHMonsterTags::Species_Boss))
        {
            return EWHBreakSourceType::BossAttack;
        }

        return EWHBreakSourceType::MonsterAttack;
    }

    return EWHBreakSourceType::None;
}

bool UWHBreakableComponent::CanAcceptBreakRequest(
    const FWHBreakRequestStruct& Request) const
{
    if (!IsValid(GetOwner())
        || Request.Source == EWHBreakSourceType::None
        || !AllowedSources.Contains(Request.Source))
    {
        return false;
    }

    AActor* RequestActor = Request.InstigatorActor.Get();

    if (!IsValid(RequestActor))
    {
        return false;
    }

    if (IsAttackSource(Request.Source))
    {
        // 요청에 적힌 분류와 실제 공격자의 종류가 맞아야 한다.
        if (GetAttackSource(RequestActor) != Request.Source)
        {
            return false;
        }

        return Request.AttackTags.HasAll(RequiredAttackTags);
    }

    if (Request.Source == EWHBreakSourceType::PlayerInteraction)
    {
        return RequestActor->IsA<AWHCharacter>();
    }

    return Request.Source == EWHBreakSourceType::Gimmick;
}
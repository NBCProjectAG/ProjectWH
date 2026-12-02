#include "WHDamageTypes.h"

namespace WHDamageTags
{
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(SetByCaller_Coefficient, "Data.Damage.Coefficient", "Damage table row coefficient for WHBasicDamageExecution");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(SetByCaller_Flat, "Data.Damage.Flat", "Damage table row flat damage for WHBasicDamageExecution");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Property_CanCrit, "Damage.Property.CanCrit", "This hit may roll a critical");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Property_IgnoreDefense, "Damage.Property.IgnoreDefense", "This hit ignores defense and damage reduction");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(HitSound, "Damage.HitSound", "Which hit sound the attacker hears (children in DefaultGameplayTags.ini)");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Grade_Normal, "Monster.Grade.Normal", "Normal monster grade");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Grade_Elite, "Monster.Grade.Elite", "Elite monster grade");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Grade_Boss, "Monster.Grade.Boss", "Boss monster grade");
}

#include "PhysicAbilitySystemComponent.h"
#include "PhysicGameplayAbilities.h"
#include "PhysicAttributeSet.h"
#include "PhysicGameplayTags.h"
#include "GameplayEffect.h"

UPhysicAbilitySystemComponent::UPhysicAbilitySystemComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
}

void UPhysicAbilitySystemComponent::GrantDefaultPhysicAbilities()
{
	if (bAbilitiesGranted)
	{
		return;
	}

	GiveAbility(FGameplayAbilitySpec(UGA_PhysicPunch::StaticClass(), 1, 0, this));
	GiveAbility(FGameplayAbilitySpec(UGA_PhysicKick::StaticClass(), 1, 1, this));
	GiveAbility(FGameplayAbilitySpec(UGA_PhysicJump::StaticClass(), 1, 2, this));
	GiveAbility(FGameplayAbilitySpec(UGA_PhysicCrouch::StaticClass(), 1, 3, this));
	GiveAbility(FGameplayAbilitySpec(UGA_PhysicDodge::StaticClass(), 1, 4, this));
	GiveAbility(FGameplayAbilitySpec(UGA_PhysicShockwaveUlt::StaticClass(), 1, 5, this));

	bAbilitiesGranted = true;
}

bool UPhysicAbilitySystemComponent::TryActivateAbilityByTagName(const FGameplayTag& AbilityTag)
{
	if (!AbilityTag.IsValid())
	{
		return false;
	}

	FGameplayTagContainer TagContainer;
	TagContainer.AddTag(AbilityTag);
	return TryActivateAbilitiesByTag(TagContainer);
}

void UPhysicAbilitySystemComponent::ApplyHealthDeltaViaEffect(float DeltaHealth)
{
	UGameplayEffect* InstantHealthEffect = NewObject<UGE_PhysicDamage>(GetTransientPackage(), NAME_None, RF_Transient);
	if (!InstantHealthEffect)
	{
		return;
	}

	InstantHealthEffect->DurationPolicy = EGameplayEffectDurationType::Instant;
	FGameplayModifierInfo ModInfo;
	ModInfo.Attribute = UPhysicAttributeSet::GetHealthAttribute();
	ModInfo.ModifierOp = EGameplayModOp::Additive;
	ModInfo.ModifierMagnitude = FGameplayEffectModifierMagnitude(FScalableFloat(DeltaHealth));
	InstantHealthEffect->Modifiers.Add(ModInfo);

	ApplyGameplayEffectToSelf(InstantHealthEffect, 1.0f, MakeEffectContext());
}

void UPhysicAbilitySystemComponent::ApplyFeverDeltaViaEffect(float DeltaFever)
{
	UGameplayEffect* InstantFeverEffect = NewObject<UGE_PhysicFeverGain>(GetTransientPackage(), NAME_None, RF_Transient);
	if (!InstantFeverEffect)
	{
		return;
	}

	InstantFeverEffect->DurationPolicy = EGameplayEffectDurationType::Instant;
	FGameplayModifierInfo ModInfo;
	ModInfo.Attribute = UPhysicAttributeSet::GetFeverGaugeAttribute();
	ModInfo.ModifierOp = EGameplayModOp::Additive;
	ModInfo.ModifierMagnitude = FGameplayEffectModifierMagnitude(FScalableFloat(DeltaFever));
	InstantFeverEffect->Modifiers.Add(ModInfo);

	ApplyGameplayEffectToSelf(InstantFeverEffect, 1.0f, MakeEffectContext());
}

FString UPhysicAbilitySystemComponent::GetFormattedActiveTagsString() const
{
	FGameplayTagContainer OwnedTags;
	GetOwnedGameplayTags(OwnedTags);

	if (OwnedTags.IsEmpty())
	{
		return TEXT("State.Stance.Standing");
	}

	TArray<FString> TagStrings;
	for (const FGameplayTag& Tag : OwnedTags)
	{
		TagStrings.Add(Tag.ToString());
	}
	return FString::Join(TagStrings, TEXT(" | "));
}


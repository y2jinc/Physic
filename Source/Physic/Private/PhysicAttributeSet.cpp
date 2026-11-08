#include "PhysicAttributeSet.h"
#include "GameplayEffectExtension.h"

UPhysicAttributeSet::UPhysicAttributeSet()
{
	ResetAttributes(6.0f, 100.0f);
}

void UPhysicAttributeSet::ResetAttributes(float InMaxHealth, float InMaxFever)
{
	InitMaxHealth(FMath::Max(1.0f, InMaxHealth));
	InitHealth(GetMaxHealth());
	InitMaxFeverGauge(FMath::Max(1.0f, InMaxFever));
	InitFeverGauge(0.0f);
}

void UPhysicAttributeSet::PreAttributeChange(const FGameplayAttribute& Attribute, float& NewValue)
{
	Super::PreAttributeChange(Attribute, NewValue);

	if (Attribute == GetHealthAttribute())
	{
		NewValue = FMath::Clamp(NewValue, 0.0f, GetMaxHealth());
	}
	else if (Attribute == GetFeverGaugeAttribute())
	{
		NewValue = FMath::Clamp(NewValue, 0.0f, GetMaxFeverGauge());
	}
}

void UPhysicAttributeSet::PostGameplayEffectExecute(const FGameplayEffectModCallbackData& Data)
{
	Super::PostGameplayEffectExecute(Data);

	if (Data.EvaluatedData.Attribute == GetHealthAttribute())
	{
		SetHealth(FMath::Clamp(GetHealth(), 0.0f, GetMaxHealth()));
	}
	else if (Data.EvaluatedData.Attribute == GetFeverGaugeAttribute())
	{
		SetFeverGauge(FMath::Clamp(GetFeverGauge(), 0.0f, GetMaxFeverGauge()));
	}
}


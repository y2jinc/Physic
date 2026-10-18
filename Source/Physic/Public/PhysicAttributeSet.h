#pragma once

#include "CoreMinimal.h"
#include "AttributeSet.h"
#include "AbilitySystemComponent.h"
#include "PhysicAttributeSet.generated.h"

#define ATTRIBUTE_ACCESSORS(ClassName, PropertyName) \
	GAMEPLAYATTRIBUTE_PROPERTY_GETTER(ClassName, PropertyName) \
	GAMEPLAYATTRIBUTE_VALUE_GETTER(PropertyName) \
	GAMEPLAYATTRIBUTE_VALUE_SETTER(PropertyName) \
	GAMEPLAYATTRIBUTE_VALUE_INITTER(PropertyName)

/**
 * 플레이어 캐릭터의 GAS 어트리뷰트 셋 (UAttributeSet).
 * 체력(Health / MaxHealth)과 피버 게이지(FeverGauge / MaxFeverGauge)를 관리합니다.
 */
UCLASS()
class PHYSIC_API UPhysicAttributeSet : public UAttributeSet
{
	GENERATED_BODY()

public:
	UPhysicAttributeSet();

	virtual void PreAttributeChange(const FGameplayAttribute& Attribute, float& NewValue) override;
	virtual void PostGameplayEffectExecute(const FGameplayEffectModCallbackData& Data) override;

	/** 라운드 시작/재시작 시 어트리뷰트 기본값 초기화 */
	void ResetAttributes(float InMaxHealth = 5.0f, float InMaxFever = 100.0f);

	UPROPERTY(BlueprintReadOnly, Category = "Physic|Attributes")
	FGameplayAttributeData Health;
	ATTRIBUTE_ACCESSORS(UPhysicAttributeSet, Health)

	UPROPERTY(BlueprintReadOnly, Category = "Physic|Attributes")
	FGameplayAttributeData MaxHealth;
	ATTRIBUTE_ACCESSORS(UPhysicAttributeSet, MaxHealth)

	UPROPERTY(BlueprintReadOnly, Category = "Physic|Attributes")
	FGameplayAttributeData FeverGauge;
	ATTRIBUTE_ACCESSORS(UPhysicAttributeSet, FeverGauge)

	UPROPERTY(BlueprintReadOnly, Category = "Physic|Attributes")
	FGameplayAttributeData MaxFeverGauge;
	ATTRIBUTE_ACCESSORS(UPhysicAttributeSet, MaxFeverGauge)
};


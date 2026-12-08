#pragma once

#include "CoreMinimal.h"
#include "Components/ComboBoxString.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "GameLanguage.generated.h"

class UWidgetTree;

UCLASS()
class CONTRARYSURVIVOR_API UGameLanguage : public UGameInstanceSubsystem
{
    GENERATED_BODY()

public:
    virtual void Initialize(FSubsystemCollectionBase& Collection) override;
    static FString Resolve(const FString& Choice, const FString& SystemLanguage);
    static FString Preference();
    static FString Current();
    static FSimpleMulticastDelegate OnChanged;
    static void Select(const FString& Choice);

private:
    static void Apply(const FString& Choice);
    UPROPERTY(Transient) TObjectPtr<class UFont> MenuFont;
};

UCLASS()
class CONTRARYSURVIVOR_API UMenuLanguagePicker : public UComboBoxString
{
    GENERATED_BODY()

public:
    UMenuLanguagePicker(const FObjectInitializer& Initializer);
    static void Attach(UWidgetTree* Tree);

private:
    UFUNCTION()
    void SelectLanguage(FString Option, ESelectInfo::Type Reason);
};

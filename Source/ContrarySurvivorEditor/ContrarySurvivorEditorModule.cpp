// Fill out your copyright notice in the Description page of Project Settings.

#include "Modules/ModuleManager.h"
#include "PropertyEditorModule.h"
#include "DetailCategoryBuilder.h"
#include "DetailLayoutBuilder.h"
#include "ObjectEditorUtils.h"

#include "AbandonedCarDetails.h"
#include "ContrarySurvivor/Chapter2/ToxicAnomalyZone.h"

namespace
{
	class FToxicZoneDetails final : public IDetailCustomization
	{
	public:
		virtual void CustomizeDetails(IDetailLayoutBuilder& Layout) override
		{
			TArray<FName> ZoneCategories;
			// The actor panel also exposes properties of its formation spots and fog areas.
			for (const UClass* SourceClass : { AToxicAnomalyZone::StaticClass(), UAnomalyFormationSpotComponent::StaticClass(), UPoisonFogAreaComponent::StaticClass() })
			{
				TArray<FString> PriorityNames;
				SourceClass->GetPrioritizeCategories(PriorityNames);
				for (const FString& Name : PriorityNames)
				{
					ZoneCategories.AddUnique(FName(*Name));
				}
			}

			// Include editable settings declared by the placed Blueprint as well as native settings.
			for (UClass* Class = Layout.GetBaseClass(); Class && Class != AToxicAnomalyZone::StaticClass(); Class = Class->GetSuperClass())
			{
				for (TFieldIterator<FProperty> It(Class, EFieldIterationFlags::None); It; ++It)
				{
					if (It->HasAnyPropertyFlags(CPF_Edit))
					{
						ZoneCategories.AddUnique(FObjectEditorUtils::GetCategoryFName(*It));
					}
				}
			}
			// Runs after the native Actor customization has created TransformCommon.
			Layout.SortCategories([ZoneCategories = MoveTemp(ZoneCategories)](const TMap<FName, IDetailCategoryBuilder*>& Categories)
			{
				int32 SortOrder = MIN_int32;
				for (FName Name : ZoneCategories)
				{
					if (IDetailCategoryBuilder* const* Category = Categories.Find(Name))
					{
						(*Category)->SetSortOrder(SortOrder++);
					}
				}
			});
		}
	};
}

// Содержимое модуля — editor-коммандлеты (GenerateWbpCommandlet — окна интерфейса,
// PatchAnimBpCommandlet — граф анимации; отдельной регистрации не требуют: движок находит
// их по имени класса, -run=GenerateWbp -> UGenerateWbpCommandlet) и кастомизации панели
// Details (Report1 п.9 — таблица деталей машины), которым регистрация как раз нужна.
class FContrarySurvivorEditorModule : public IModuleInterface
{
public:
	virtual void StartupModule() override
	{
		FPropertyEditorModule& PropertyModule =
			FModuleManager::LoadModuleChecked<FPropertyEditorModule>("PropertyEditor");
		// Имя КЛАССА без префикса A; действует и на BP-потомков (BP_AbandonedCar).
		PropertyModule.RegisterCustomClassLayout(TEXT("AbandonedCar"),
			FOnGetDetailCustomizationInstance::CreateStatic(&FAbandonedCarDetails::MakeInstance));
		PropertyModule.RegisterCustomClassLayout(AToxicAnomalyZone::StaticClass()->GetFName(),
			FOnGetDetailCustomizationInstance::CreateLambda([]() -> TSharedRef<IDetailCustomization> { return MakeShared<FToxicZoneDetails>(); }));
	}

	virtual void ShutdownModule() override
	{
		if (FModuleManager::Get().IsModuleLoaded("PropertyEditor"))
		{
			FPropertyEditorModule& PropertyModule = FModuleManager::GetModuleChecked<FPropertyEditorModule>("PropertyEditor");
			PropertyModule.UnregisterCustomClassLayout(TEXT("AbandonedCar"));
			PropertyModule.UnregisterCustomClassLayout(TEXT("ToxicAnomalyZone"));
		}
	}
};

IMPLEMENT_MODULE(FContrarySurvivorEditorModule, ContrarySurvivorEditor);

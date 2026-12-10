#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "AMasterInventoryItem.h"
#include "ContrarySurvivor/Actors/LootCrate.h"
#include "ContrarySurvivor/Components/CorpseLootComponent.h"
#include "ContrarySurvivor/Save/ContrarySaveGame.h"
#include "Components/MeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/ScopeExit.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLootCrateSearchTest, "ContrarySurvivor.ContentTools.LootCrate.SearchTwoInstances",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FLootCrateSearchTest::RunTest(const FString& Parameters)
{
	UClass* CrateClass = LoadClass<ALootCrate>(nullptr,
		TEXT("/Game/Environment/Props/LootCrate/BP_LootCrate.BP_LootCrate_C"));
	if (!TestNotNull(TEXT("Load the actual crate Blueprint"), CrateClass))
	{
		return false;
	}

	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	if (!TestNotNull(TEXT("Transient game world"), World))
	{
		return false;
	}
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	ON_SCOPE_EXIT
	{
		World->EndPlay(EEndPlayReason::Quit);
		GEngine->DestroyWorldContext(World);
		World->DestroyWorld(false);
	};
	World->InitializeActorsForPlay(FURL());
	World->BeginPlay();
	World->GetWorldSettings()->NotifyBeginPlay();

	auto PlaceCrate = [&](const FVector& Location, FName ItemRow, int32 Count, int32 Money)
	{
		const FTransform Transform(Location);
		auto* Crate = World->SpawnActorDeferred<ALootCrate>(CrateClass, Transform, nullptr, nullptr,
			ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (Crate)
		{
			Crate->PlacedLootList.Reset();
			FPlacedLootEntry& Entry = Crate->PlacedLootList.AddDefaulted_GetRef();
			Entry.ItemRow = ItemRow;
			Entry.Count = Count;
			Crate->MoneyRange = FInt32Interval(Money, Money);
			UGameplayStatics::FinishSpawningActor(Crate, Transform);
		}
		return Crate;
	};

	ALootCrate* First = PlaceCrate(FVector::ZeroVector, TEXT("bandage"), 2, 17);
	ALootCrate* Second = PlaceCrate(FVector(200.f, 0.f, 0.f), TEXT("water_bottle"), 3, 5);
	if (!TestNotNull(TEXT("First instance"), First) || !TestNotNull(TEXT("Second instance"), Second))
	{
		return false;
	}
	const auto FirstItems = First->LootContainer->GetLootItems();
	const auto SecondItems = Second->LootContainer->GetLootItems();
	if (!TestEqual(TEXT("One first stack"), FirstItems.Num(), 1)
		|| !TestEqual(TEXT("One second stack"), SecondItems.Num(), 1))
	{
		return false;
	}
	TestEqual(TEXT("Bandages"), FirstItems[0]->SourceItemRow, FName(TEXT("bandage")));
	TestEqual(TEXT("Bandage stack"), FirstItems[0]->GetStackCount(), 2);
	TestEqual(TEXT("Water"), SecondItems[0]->SourceItemRow, FName(TEXT("water_bottle")));
	TestEqual(TEXT("Water stack"), SecondItems[0]->GetStackCount(), 3);
	TestTrue(TEXT("Registered for player interaction"), UCorpseLootComponent::GetSearchableCorpses().Contains(First->LootContainer.Get()));
	const auto Group = UCorpseLootComponent::CollectSearchableGroup(First, 600.f);
	TestTrue(TEXT("Separate search window for this crate"), Group.Num() == 1 && Group[0] == First->LootContainer);
	First->LootContainer->PauseLifeSpanForSearchWindow();
	TestEqual(TEXT("Take money"), First->LootContainer->TakeMoney(), 17.f);
	TestTrue(TEXT("Take bandages"), First->LootContainer->TakeItem(FirstItems[0]));
	TestFalse(TEXT("Crate exhausted"), First->LootContainer->HasLoot());
	TestEqual(TEXT("Money cannot be taken twice"), First->LootContainer->TakeMoney(), 0.f);
	TestFalse(TEXT("Item cannot be taken twice"), First->LootContainer->TakeItem(FirstItems[0]));
	TestFalse(TEXT("Taking the last item leaves time to deposit"), First->LootContainer->IsDissolving());
	First->LootContainer->AddLoot(0.f, FirstItems, true);
	First->LootContainer->ResumeLifeSpanAfterSearchWindow();
	TestFalse(TEXT("Closing after a deposit keeps the crate"), First->LootContainer->IsDissolving());
	UContrarySaveGame* Deposited = NewObject<UContrarySaveGame>();
	ALootCrate::WriteToSave(World, Deposited);
	const auto* Deposit = Deposited->LootCrates.Find(First->GetFName());
	if (!TestTrue(TEXT("Saved player deposit"), Deposit && !Deposit->bRemoved && Deposit->Items.Num() == 1 && Deposit->Items[0].StackCount == 2)) return false;
	First->LootContainer->PauseLifeSpanForSearchWindow();
	First->LootContainer->TakeItem(FirstItems[0]);
	First->LootContainer->AddLoot(8.f, {}, true);
	First->LootContainer->ResumeLifeSpanAfterSearchWindow();
	TestFalse(TEXT("Money alone keeps the crate"), First->LootContainer->IsDissolving());
	First->LootContainer->PauseLifeSpanForSearchWindow();
	First->LootContainer->TakeMoney();
	First->LootContainer->ResumeLifeSpanAfterSearchWindow();
	TestTrue(TEXT("Close empty starts the actual fade"), First->LootContainer->IsDissolving());
	TestFalse(TEXT("Fading crate cannot reopen"), First->LootContainer->CanOpenSearch());
	UContrarySaveGame* Emptied = NewObject<UContrarySaveGame>();
	ALootCrate::WriteToSave(World, Emptied);
	TestTrue(TEXT("Saving during fade records retirement"), Emptied->LootCrates.FindChecked(First->GetFName()).bRemoved);
	UActorComponent* Fade = First->LootContainer.Get();
	TestTrue(TEXT("Registered component ticks while fading"),
		Fade->IsComponentTickEnabled() && Fade->PrimaryComponentTick.IsTickFunctionRegistered());
	// This synchronous test runs in one engine frame. The world scheduler dispatches a given tick
	// function only once per frame, even when World->Tick is called repeatedly from this stack.
	Fade->TickComponent(0.625f, LEVELTICK_All, &Fade->PrimaryComponentTick);
	UMeshComponent* Mesh = First->FindComponentByClass<UMeshComponent>();
	UMaterialInstanceDynamic* Material = Mesh ? Cast<UMaterialInstanceDynamic>(Mesh->GetMaterial(0)) : nullptr;
	TestTrue(TEXT("Mid-fade still visible at half opacity"), Material && !First->IsHidden()
		&& FMath::IsNearlyEqual(Material->K2_GetScalarParameterValue(TEXT("Opacity")), 0.5f, 0.05f));
	Fade->TickComponent(0.65f, LEVELTICK_All, &Fade->PrimaryComponentTick);
	TestTrue(TEXT("Finished fade hides crate"), First->IsHidden());
	TestFalse(TEXT("Finished fade clears collision"), First->GetActorEnableCollision());
	ALootCrate::RestoreFromSave(World, Deposited);
	TestFalse(TEXT("Reloading previous snapshot restores crate"), First->IsHidden());
	const auto Restored = First->LootContainer->GetLootItems();
	TestTrue(TEXT("Reload restores exact player deposit"), Restored.Num() == 1 && Restored[0]->SourceItemRow == TEXT("bandage") && Restored[0]->GetStackCount() == 2);
	ALootCrate::RestoreFromSave(World, Emptied);
	TestTrue(TEXT("Continue keeps exhausted crate gone"), First->IsHidden() && !First->LootContainer->CanOpenSearch());
	ALootCrate::ResetForNewGame(World);
	TestTrue(TEXT("New game repopulates initial crate"), !First->IsHidden() && First->LootContainer->GetMoney() == 17.f && First->LootContainer->GetLootItems().Num() == 1);
	TestEqual(TEXT("Other crate keeps its money"), Second->LootContainer->GetMoney(), 5.f);
	const auto OtherItems = Second->LootContainer->GetLootItems();
	TestTrue(TEXT("Other crate keeps its stack"), OtherItems.Num() == 1 && OtherItems[0]->SourceItemRow == TEXT("water_bottle") && OtherItems[0]->GetStackCount() == 3);
	return true;
}
#endif

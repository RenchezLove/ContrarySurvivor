#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "AMasterInventoryItem.h"
#include "ContrarySurvivor/Actors/LootCrate.h"
#include "ContrarySurvivor/Components/CorpseLootComponent.h"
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
	TestEqual(TEXT("Take money"), First->LootContainer->TakeMoney(), 17.f);
	TestTrue(TEXT("Take bandages"), First->LootContainer->TakeItem(FirstItems[0]));
	TestFalse(TEXT("Crate exhausted"), First->LootContainer->HasLoot());
	TestEqual(TEXT("Money cannot be taken twice"), First->LootContainer->TakeMoney(), 0.f);
	TestFalse(TEXT("Item cannot be taken twice"), First->LootContainer->TakeItem(FirstItems[0]));
	World->Tick(LEVELTICK_All, 5.f);
	TestTrue(TEXT("Empty crate remains on level"), IsValid(First) && !First->IsActorBeingDestroyed());
	TestEqual(TEXT("Other crate keeps its money"), Second->LootContainer->GetMoney(), 5.f);
	TestTrue(TEXT("Other crate keeps its stack"), Second->LootContainer->GetLootItems().Contains(SecondItems[0]));
	return true;
}
#endif

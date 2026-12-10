#include "ContrarySurvivor/Actors/LootCrate.h"

#include "Components/SceneComponent.h"
#include "ContrarySurvivor/Components/CorpseLootComponent.h"
#include "ContrarySurvivor/Actors/StashChest.h"
#include "ContrarySurvivor/Save/ContrarySaveGame.h"
#include "AMasterInventoryItem.h"
#include "EngineUtils.h"

ALootCrate::ALootCrate()
{
	PrimaryActorTick.bCanEverTick = false;
	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	Root->SetMobility(EComponentMobility::Static);
	SetRootComponent(Root);

	LootContainer = CreateDefaultSubobject<UCorpseLootComponent>(TEXT("CrateLoot"));
	LootContainer->bStandaloneStash = true;
	LootContainer->bRemoveOnEmptyWindowClose = true;
	LootContainer->DissolveInstantTransparency = 0.f;
	LootContainer->DissolveInstantDesaturation = 0.f;
	LootContainer->DissolveDelay = 0.f;
	LootContainer->DissolveDuration = 1.25f;
	LootContainer->DissolveMaterial = FSoftObjectPath(TEXT("/Game/Environment/Props/LootCrate/M_LootCrateFade.M_LootCrateFade"));
	LootContainer->SearchTitle = NSLOCTEXT("LootCrate", "SearchTitle", "Обыск ящика");
	LootContainer->SearchObjectName = NSLOCTEXT("LootCrate", "ObjectName", "Ящик");
}

void ALootCrate::BeginPlay()
{
	Super::BeginPlay();
	LootContainer->OnRemovalFinished.BindUObject(this, &ALootCrate::Retire);
	if (!bInitialized)
	{
		FillInitialLoot();
	}
}

void ALootCrate::FillInitialLoot()
{
	bInitialized = true;
	ShowForRestore();
	const int32 Lower = FMath::Max(0, FMath::Min(MoneyRange.Min, MoneyRange.Max));
	const int32 Upper = FMath::Max(Lower, FMath::Max(MoneyRange.Min, MoneyRange.Max));
	const auto Items = APickup::SpawnLootEntries(GetWorld(), PlacedLootList, GetActorLocation(), GetName());
	LootContainer->InitLoot(FMath::RandRange(Lower, Upper), Items, /*bRegisterSearchable=*/true);
}

void ALootCrate::Retire()
{
	SetActorHiddenInGame(true);
	SetActorEnableCollision(false);
}

void ALootCrate::ShowForRestore()
{
	LootContainer->CancelSearchedRemoval();
	LootContainer->ClearLoot();
	SetActorHiddenInGame(false);
	SetActorEnableCollision(true);
}

void ALootCrate::WriteToSave(UWorld* World, UContrarySaveGame* Save)
{
	if (!World || !Save) return;
	Save->LootCrates.Reset();
	for (TActorIterator<ALootCrate> It(World); It; ++It)
	{
		const ALootCrate& Crate = **It;
		if (!Crate.bInitialized) continue;
		const UCorpseLootComponent& Container = *Crate.LootContainer;
		FSavedLootCrate& Snapshot = Save->LootCrates.Add(Crate.GetFName());
		Snapshot.bRemoved = !Container.HasLoot() && (Crate.IsHidden() || Container.IsDissolving() || Container.IsSinking());
		Snapshot.Money = Container.GetMoney();
		for (const AMasterInventoryItem* Item : Container.GetLootItems())
		{
			Snapshot.Items.Add(APersonalStashStorage::MakeSaveEntry(*Item));
		}
	}
}

void ALootCrate::RestoreFromSave(UWorld* World, const UContrarySaveGame* Save)
{
	if (!World || !Save) return;
	for (TActorIterator<ALootCrate> It(World); It; ++It)
	{
		ALootCrate& Crate = **It;
		const FSavedLootCrate* Snapshot = Save->LootCrates.Find(Crate.GetFName());
		if (!Snapshot)
		{
			Crate.FillInitialLoot();
			continue;
		}
		Crate.ShowForRestore();
		Crate.bInitialized = true;
		TArray<AMasterInventoryItem*> Items;
		for (const FSavedInventoryEntry& Entry : Snapshot->Items)
		{
			if (AMasterInventoryItem* Item = APersonalStashStorage::SpawnFromSaveEntry(World, Entry, Crate.GetActorTransform(), &Crate))
			{
				Items.Add(Item);
			}
		}
		Crate.LootContainer->InitLoot(Snapshot->Money, Items, true);
		if (Snapshot->bRemoved && !Crate.LootContainer->HasLoot()) Crate.Retire();
	}
}

void ALootCrate::ResetForNewGame(UWorld* World)
{
	if (!World) return;
	for (TActorIterator<ALootCrate> It(World); It; ++It)
	{
		It->FillInitialLoot();
	}
}

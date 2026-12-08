#include "ContrarySurvivor/Actors/LootCrate.h"

#include "Components/SceneComponent.h"
#include "ContrarySurvivor/Components/CorpseLootComponent.h"

ALootCrate::ALootCrate()
{
	PrimaryActorTick.bCanEverTick = false;
	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	Root->SetMobility(EComponentMobility::Static);
	SetRootComponent(Root);

	LootContainer = CreateDefaultSubobject<UCorpseLootComponent>(TEXT("CrateLoot"));
	LootContainer->bStandaloneStash = true;
	LootContainer->bSinkWhenSearched = false;
	LootContainer->SearchTitle = NSLOCTEXT("LootCrate", "SearchTitle", "Обыск ящика");
	LootContainer->SearchObjectName = NSLOCTEXT("LootCrate", "ObjectName", "Ящик");
}

void ALootCrate::BeginPlay()
{
	Super::BeginPlay();
	const int32 Lower = FMath::Max(0, FMath::Min(MoneyRange.Min, MoneyRange.Max));
	const int32 Upper = FMath::Max(Lower, FMath::Max(MoneyRange.Min, MoneyRange.Max));
	const auto Items = APickup::SpawnLootEntries(GetWorld(), PlacedLootList, GetActorLocation(), GetName());
	LootContainer->InitLoot(FMath::RandRange(Lower, Upper), Items, /*bRegisterSearchable=*/true);
}

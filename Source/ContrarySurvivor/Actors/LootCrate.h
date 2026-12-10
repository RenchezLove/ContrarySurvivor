#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ContrarySurvivor/Actors/Pickup.h"
#include "LootCrate.generated.h"

class UCorpseLootComponent;
class UContrarySaveGame;

/** Stationary world container. BP_LootCrate supplies the visible crate. */
UCLASS(Blueprintable)
class CONTRARYSURVIVOR_API ALootCrate : public AActor
{
	GENERATED_BODY()

public:
	ALootCrate();
	static void WriteToSave(UWorld* World, UContrarySaveGame* Save);
	static void RestoreFromSave(UWorld* World, const UContrarySaveGame* Save);
	static void ResetForNewGame(UWorld* World);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Loot", meta = (DisplayName = "Предметы в ящике", TitleProperty = "ItemRow"))
	TArray<FPlacedLootEntry> PlacedLootList;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Loot", meta = (DisplayName = "Деньги (от и до)", ClampMin = "0"))
	FInt32Interval MoneyRange = FInt32Interval(5, 15);

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Loot", meta = (DisplayName = "Контейнер обыска"))
	TObjectPtr<UCorpseLootComponent> LootContainer;

protected:
	virtual void BeginPlay() override;

private:
	void FillInitialLoot();
	void Retire();
	void ShowForRestore();
	bool bInitialized = false;
};

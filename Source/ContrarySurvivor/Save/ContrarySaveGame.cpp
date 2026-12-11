// Fill out your copyright notice in the Description page of Project Settings.

#include "ContrarySaveGame.h"
#include "ContrarySurvivor/Chapter2/AnomalyFormationItem.h"
#include "ContrarySurvivor/Chapter2/Chapter2Rules.h"

void UContrarySaveGame::MigrateRoadFormationInventory()
{
	if (bIndependentRoadFormationInventory)
	{
		return;
	}
	bIndependentRoadFormationInventory = true;
	const int32 RoadCount = Chapter2PickedRoadFormations.Num();
	if (RoadCount == 0)
	{
		return;
	}
	int32 RemainingToConvert = RoadCount;
	for (int32 Index = InventoryEntries.Num() - 1; Index >= 0 && RemainingToConvert > 0; --Index)
	{
		FSavedInventoryEntry& Entry = InventoryEntries[Index];
		if (!AAnomalyFormationItem::IsFormationKey(Entry.ItemName))
		{
			continue;
		}
		const int32 Converted = FMath::Clamp(Entry.StackCount, 0, RemainingToConvert);
		Entry.StackCount -= Converted;
		RemainingToConvert -= Converted;
		if (Entry.StackCount <= 0)
		{
			InventoryEntries.RemoveAt(Index);
		}
	}
	// In the old format even an absent stack was reconstructed from these persisted pickup IDs.
	const int32 StackLimit = FMath::Max(1, GetDefault<AAnomalyFormationItem>()->MaxStackCount);
	for (int32 Remaining = RoadCount; Remaining > 0; Remaining -= StackLimit)
	{
		FSavedInventoryEntry& Resource = InventoryEntries.AddDefaulted_GetRef();
		Resource.ClassPath = AAnomalyFormationItem::StaticClass()->GetPathName();
		Resource.ItemName = Chapter2Ids::TradeFormationItemKey;
		Resource.StackCount = FMath::Min(Remaining, StackLimit);
	}
}

void UContrarySaveGame::CopyRetentionData(const UContrarySaveGame* From, UContrarySaveGame* To)
{
	if (!From || !To)
	{
		return;
	}

	To->LastDailyRewardDate = From->LastDailyRewardDate;
	To->DailyStreakDays     = From->DailyStreakDays;
	To->bHintMovementShown  = From->bHintMovementShown;
	To->bHintPickupShown    = From->bHintPickupShown;
	To->bHintElderShown     = From->bHintElderShown;
	To->bHintInventoryShown = From->bHintInventoryShown;
	To->bHintDeathShown     = From->bHintDeathShown;
	To->bHintLeaveVillageShown = From->bHintLeaveVillageShown; // ADR-074
	To->bHintAttackShown       = From->bHintAttackShown;       // 07.10.2026
	To->bHintWeaponSwitchShown = From->bHintWeaponSwitchShown; // 07.10.2026
	To->bHintArmorShown        = From->bHintArmorShown;        // 07.10.2026
	To->bHintHealShown = From->bHintHealShown;
	To->bElderFirstGiftGiven = From->bElderFirstGiftGiven;
	To->bElderHookShown     = From->bElderHookShown;
	To->bElderNotebookHintShown = From->bElderNotebookHintShown;
	To->ElderNotebookWaitEndPlayTime = From->ElderNotebookWaitEndPlayTime; // 10.10.2026
	To->bEndOfStoryShown    = From->bEndOfStoryShown;
	To->bLastShiftEpilogueShown = From->bLastShiftEpilogueShown;

	// Build 1.2: накопитель игрового времени и счётчики rewarded-рекламы — без переноса
	// каждый автосейв костра обнулял бы 15-минутный гейт и суточные лимиты.
	To->TotalPlayTimeSeconds   = From->TotalPlayTimeSeconds;
	To->BackpackAdCounterDate  = From->BackpackAdCounterDate;
	To->BackpackAdUsesOnDate   = From->BackpackAdUsesOnDate;
	To->ShopAdCounterDate      = From->ShopAdCounterDate;
	To->ShopAdUsesOnDate       = From->ShopAdUsesOnDate;
	To->LastShopAdTime         = From->LastShopAdTime;
	To->bQuestBanditsInterstitialUsed = From->bQuestBanditsInterstitialUsed;

	// ТЗ 22.08 (возрождение баз): память баз — те же правила, что удержание: без переноса
	// каждый автосейв костра сбрасывал бы ступени и таймеры возрождения.
	To->EnemyBaseStates        = From->EnemyBaseStates;
}

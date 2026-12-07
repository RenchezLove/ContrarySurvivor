// Fill out your copyright notice in the Description page of Project Settings.

#include "ContrarySaveGame.h"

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

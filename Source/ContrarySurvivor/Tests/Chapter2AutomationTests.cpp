// Fill out your copyright notice in the Description page of Project Settings.
//
// HEADLESS-проверки главы 2 «Вера», задание «Образцы из аномалий» (25.10.2026). Запуск:
//   UnrealEditor-Cmd "<uproject>" -ExecCmds="Automation RunTests ContrarySurvivor.Chapter2; Quit"
//        -unattended -nopause -nosplash -stdout -nullrhi -abslog=<log>
//
// Что держат:
//   - правила: урон в низине без аппарата и с пустым баллоном, воздух тратится только в маске,
//     детектор — ближе образец, сильнее сигнал и чаще писк;
//   - порядок задания: Вера молчит до сдачи ноутбука, затем сделка [212] → задание [214] →
//     взятие (аппарат выдан) → образцы видны и подбираются → после третьего задание готово;
//   - наёмник появляется ТОЛЬКО после третьего образца и только вне низины; его гибель
//     записывается; Вера принимает образцы после боя: [228] → [229] → [250] с фотографией →
//     [251] → [252] → экран конца главы;
//   - строка цели [216] дословно с числами;
//   - сохранение: аппарат, воздух, подобранные образцы, наёмник и конец главы переживают запись.
//
// Разговоры проверяются теми же вызовами, что делает окно (BuildTalkView / HandleTalkPrimary).
// Слот сохранения ИЗОЛИРОВАННЫЙ (ASaveTestPlayerCharacter), в конце удаляется.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "SaveTestPlayerCharacter.h"
#include "AMeleeWeapon.h"
#include "Engine/DamageEvents.h"
#include "ContrarySurvivor/Chapter2/AnomalyFormation.h"
#include "ContrarySurvivor/Chapter2/Chapter2Component.h"
#include "ContrarySurvivor/Chapter2/Chapter2Rules.h"
#include "ContrarySurvivor/Chapter2/Chapter2Settings.h"
#include "ContrarySurvivor/Chapter2/LastShift.h"
#include "Engine/TargetPoint.h"
#include "Sound/SoundWave.h"
#include "APistol.h"
#include "ContrarySurvivor/HUD/ContrarySurvivorHUD.h"
#include "GameFramework/PlayerController.h"
#include "Engine/LocalPlayer.h"
#include "Misc/ScopeExit.h"
#include "UObject/UnrealType.h"
#include "ContrarySurvivor/Chapter2/MercenaryEncounter.h"
#include "ContrarySurvivor/Chapter2/ToxicAnomalyZone.h"
#include "ContrarySurvivor/Chapter2/VeraNPC.h"
#include "ContrarySurvivor/Actors/ScientistNPCs.h"
#include "ContrarySurvivor/Actors/StashChest.h"
#include "ContrarySurvivor/UI/CorpseLootWidget.h"
#include "ContrarySurvivor/Characters/EnemyCharacter.h"
#include "ContrarySurvivor/Components/CorpseLootComponent.h"
#include "ContrarySurvivor/Components/QuestComponent.h"
#include "ContrarySurvivor/Components/StatsComponent.h"
#include "ContrarySurvivor/Save/ContrarySaveGame.h"
#include "ContrarySurvivor/UI/QuestObjectiveText.h"
#include "Components/BoxComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"
#include "Kismet/GameplayStatics.h"
#include "UObject/Package.h"
#include "Engine/Texture2D.h"
#include "TimerManager.h"
#include "Misc/PackageName.h"
// Правки Рината 25.10.2026 вечер.
#include "ContrarySurvivor/Chapter2/Chapter2ScreenWidget.h"
#include "ContrarySurvivor/Chapter2/ScientistGearItem.h"
#include "ContrarySurvivor/Chapter2/StoryNoteItem.h"
#include "ContrarySurvivor/Debug/QADebug.h"           // CONTRARY_WITH_QA_CHEATS
#include "ContrarySurvivor/Debug/ContraryDebugMenu.h" // точки главы 2 в меню отладки
#include "ContrarySurvivor/Actors/ElderNPC.h"
#include "ContrarySurvivor/Characters/MasterTrader.h"
#include "ContrarySurvivor/UI/PlayerStatsWidget.h"
#include "ContrarySurvivor/UI/QuestTargets.h"
#include "ContrarySurvivor/UI/PdaScreenWidget.h"
#include "Blueprint/UserWidget.h"
#include "UInventoryComponent.h"
#include "AMasterInventoryItem.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Image.h"

static constexpr EAutomationTestFlags Chapter2TestFlags =
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter;

namespace Chapter2Test
{
	static UWorld* Create()
	{
		if (!GEngine)
		{
			return nullptr;
		}
		UWorld* World = UWorld::CreateWorld(EWorldType::Game, /*bInformEngineOfWorld=*/false);
		if (!World)
		{
			return nullptr;
		}
		FWorldContext& Ctx = GEngine->CreateNewWorldContext(EWorldType::Game);
		Ctx.SetCurrentWorld(World);
		const FURL URL;
		World->InitializeActorsForPlay(URL);
		World->BeginPlay();
		if (AWorldSettings* WorldSettings = World->GetWorldSettings())
		{
			WorldSettings->NotifyBeginPlay();
		}
		return World;
	}

	static void Destroy(UWorld* World)
	{
		if (!World || !GEngine)
		{
			return;
		}
		GEngine->DestroyWorldContext(World);
		World->DestroyWorld(/*bInformEngineOfWorld=*/false);
	}

	template <typename T>
	static T* Spawn(UWorld* World, const FVector& Loc)
	{
		if (!World)
		{
			return nullptr;
		}
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		return World->SpawnActor<T>(T::StaticClass(), Loc, FRotator::ZeroRotator, Params);
	}

	static void DeleteSlot(const FString& Slot)
	{
		if (UGameplayStatics::DoesSaveGameExist(Slot, 0))
		{
			UGameplayStatics::DeleteGameInSlot(Slot, 0);
		}
	}

	static EQuestState StateOf(const APlayerCharacter* Player, FName QuestId)
	{
		const FQuest* Q = (Player && Player->GetQuests()) ? Player->GetQuests()->FindQuest(QuestId) : nullptr;
		return Q ? Q->State : EQuestState::NotStarted;
	}

	// Журнал, в котором ноутбук уже сдан квестовому учёному (с этого места говорит Вера).
	static void GiveLaptopTurnedIn(APlayerCharacter* Player)
	{
		FQuest Laptop;
		Laptop.QuestId = ContraryQuestIds::DeliverLaptopToScientists;
		Laptop.TurnInNpcTag = ScientistBaseTags::QuestScientist;
		Laptop.TargetCount = 0;
		Laptop.State = EQuestState::TurnedIn;
		Player->GetQuests()->RestoreQuests({ Laptop });
	}

	// Окружение «герой стоит здесь» для шага правил.
	static UChapter2Component::FEnv Env(bool bInZone, bool bNearZone = false, bool bInRefill = false, float SampleDist = -1.0f)
	{
		UChapter2Component::FEnv E;
		E.bInZone = bInZone;
		E.bNearZone = bNearZone || bInZone;
		E.bInRefill = bInRefill;
		E.NearestSampleDistance = SampleDist;
		return E;
	}
}

// ===========================================================================
// 1. Чистые правила: урон, воздух, детектор, наёмник.
// ===========================================================================
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FChapter2RulesTest, "ContrarySurvivor.Chapter2.Rules", Chapter2TestFlags)

bool FChapter2RulesTest::RunTest(const FString& Parameters)
{
	// Урон в низине.
	TestEqual(TEXT("Вне низины воздух безопасен"), Chapter2Rules::ZoneDamagePerSecond(false, false, 0.0f, 8.0f, 6.0f), 0.0f);
	TestEqual(TEXT("В низине без аппарата — урон каждую секунду"), Chapter2Rules::ZoneDamagePerSecond(true, false, 100.0f, 8.0f, 6.0f), 8.0f);
	TestEqual(TEXT("В низине в аппарате с воздухом — урона нет"), Chapter2Rules::ZoneDamagePerSecond(true, true, 10.0f, 8.0f, 6.0f), 0.0f);
	TestEqual(TEXT("В низине в аппарате без воздуха — тоже урон"), Chapter2Rules::ZoneDamagePerSecond(true, true, 0.0f, 8.0f, 6.0f), 6.0f);

	// Воздух.
	TestEqual(TEXT("Воздух тратится, пока аппарат надет"), Chapter2Rules::DrainAir(180.0f, true, 1.5f), 178.5f);
	TestEqual(TEXT("Без аппарата воздух не тратится"), Chapter2Rules::DrainAir(180.0f, false, 1.5f), 180.0f);
	TestEqual(TEXT("Воздух не уходит в минус"), Chapter2Rules::DrainAir(0.5f, true, 3.0f), 0.0f);

	// Детектор: ближе — сильнее сигнал и короче пауза между писками.
	const float Range = 3000.0f;
	const float Far = Chapter2Rules::SignalStrength(2800.0f, Range);
	const float Mid = Chapter2Rules::SignalStrength(1500.0f, Range);
	const float Near = Chapter2Rules::SignalStrength(100.0f, Range);
	TestTrue(TEXT("Ближе к образцу сигнал сильнее"), Near > Mid && Mid > Far && Far > 0.0f);
	TestEqual(TEXT("За дальностью сигнала нет"), Chapter2Rules::SignalStrength(3500.0f, Range), 0.0f);
	TestEqual(TEXT("Образца нет — сигнала нет"), Chapter2Rules::SignalStrength(-1.0f, Range), 0.0f);
	const float FarPause = Chapter2Rules::BeepInterval(Far, 0.15f, 1.6f);
	const float NearPause = Chapter2Rules::BeepInterval(Near, 0.15f, 1.6f);
	TestTrue(TEXT("Ближе к образцу детектор пищит чаще"), NearPause > 0.0f && NearPause < FarPause);
	TestTrue(TEXT("Без сигнала детектор молчит"), Chapter2Rules::BeepInterval(0.0f, 0.15f, 1.6f) < 0.0f);

	// Наёмник: только после третьего образца и только вне низины.
	TestFalse(TEXT("Два образца из трёх — наёмника нет"), Chapter2Rules::ShouldSpawnMercenary(2, 3, false, false));
	TestFalse(TEXT("Три образца, но герой ещё в низине — наёмника нет"), Chapter2Rules::ShouldSpawnMercenary(3, 3, false, true));
	TestTrue(TEXT("Три образца и герой вышел из низины — наёмник"), Chapter2Rules::ShouldSpawnMercenary(3, 3, false, false));
	TestFalse(TEXT("Наёмник побеждён — второй раз не появляется"), Chapter2Rules::ShouldSpawnMercenary(3, 3, true, false));

	// Настройки: решение лида — воздуха на 3 минуты.
	TestEqual(TEXT("В полном баллоне 180 секунд воздуха"), UChapter2Settings::Get()->AirCapacitySeconds, 180.0f);

	// Картинок главы ещё может не быть в проекте: пустое поле и отсутствующий файл — не падение,
	// а «картинки нет».
	const TCHAR* Expected[] = { UChapter2Settings::ExpectedMaskGlassPath, UChapter2Settings::ExpectedPhotoPath,
		UChapter2Settings::ExpectedAirIconPath, UChapter2Settings::ExpectedDetectorIconPath };
	for (const TCHAR* Path : Expected)
	{
		UTexture2D* Tex = UChapter2Settings::ResolveTexture(TSoftObjectPtr<UTexture2D>(), Path);
		if (!FPackageName::DoesPackageExist(Path))
		{
			TestNull(FString::Printf(TEXT("Файла %s нет — картинки нет, без падения"), Path), Tex);
		}
	}
	TestNull(TEXT("Нет ни поля, ни пути — картинки нет"),
		UChapter2Settings::ResolveTexture(TSoftObjectPtr<UTexture2D>(), TEXT("/Game/UI/Chapter2/T_NoSuchPicture")));
	return true;
}

// ===========================================================================
// 2. Низина в мире: внутри/у края, урон без аппарата, аппарат, воздух, заправка.
// ===========================================================================
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FChapter2ZoneAndAirTest, "ContrarySurvivor.Chapter2.ZoneDamageAndAir", Chapter2TestFlags)

bool FChapter2ZoneAndAirTest::RunTest(const FString& Parameters)
{
	const FString Slot = TEXT("ContraryChapter2ZoneQA");
	Chapter2Test::DeleteSlot(Slot);
	UWorld* World = Chapter2Test::Create();
	if (!TestNotNull(TEXT("Тестовый мир создан"), World))
	{
		return false;
	}
	ASaveTestPlayerCharacter* Player = Chapter2Test::Spawn<ASaveTestPlayerCharacter>(World, FVector(0.0f, 0.0f, 100.0f));
	AToxicAnomalyZone* Zone = Chapter2Test::Spawn<AToxicAnomalyZone>(World, FVector(10000.0f, 0.0f, 0.0f));
	UChapter2Component* C = Player ? Player->GetChapter2() : nullptr;
	UStatsComponent* Stats = Player ? Player->GetStats() : nullptr;
	if (!Player || !Zone || !C || !Stats)
	{
		AddError(TEXT("Не заспавнены герой или низина"));
		Chapter2Test::Destroy(World);
		return false;
	}
	Player->UseTestSaveSlot(Slot);
	C->ResetForNewGame();
	const UChapter2Settings* S = UChapter2Settings::Get();

	// Геометрия низины: центр внутри, у края — рядом, далеко — снаружи.
	const FVector Extent = Zone->GetVolume()->GetScaledBoxExtent();
	TestTrue(TEXT("Центр низины — внутри"), Zone->IsInside(Zone->GetActorLocation()));
	const FVector NearEdge = Zone->GetActorLocation() + FVector(Extent.X + 300.0f, 0.0f, 0.0f);
	TestFalse(TEXT("За краем — снаружи"), Zone->IsInside(NearEdge));
	TestTrue(TEXT("У края расстояние до низины небольшое"), FMath::IsNearlyEqual(Zone->DistanceTo(NearEdge), 300.0f, 1.0f));
	Player->SetActorLocation(NearEdge);
	TestTrue(TEXT("Окружение: у края низины"), C->GatherEnv().bNearZone && !C->GatherEnv().bInZone);
	Player->SetActorLocation(Zone->GetActorLocation() + FVector(0.0f, 0.0f, 100.0f));
	TestTrue(TEXT("Окружение: в низине"), C->GatherEnv().bInZone);

	// Без аппарата кнопки нет, в низине урон раз в секунду.
	Stats->SetHealth(Stats->GetMaxHealth());
	TestFalse(TEXT("Без аппарата кнопки аппарата нет"), (C->Step(0.1f, Chapter2Test::Env(true)), C->CanToggleMask()));
	const float H0 = Stats->GetHealth();
	C->Step(0.5f, Chapter2Test::Env(true));
	TestEqual(TEXT("Полсекунды в низине — урона ещё нет"), Stats->GetHealth(), H0);
	C->Step(0.6f, Chapter2Test::Env(true));
	TestEqual(TEXT("Секунда в низине без аппарата — урон"), Stats->GetHealth(), H0 - S->ZoneDamageNoMaskPerSecond);

	// Аппарат выдан: у края можно надеть, в низине урона нет, воздух тратится.
	C->GiveApparatus();
	TestEqual(TEXT("Выданный баллон полон"), C->GetAirSeconds(), S->AirCapacitySeconds);
	C->Step(0.1f, Chapter2Test::Env(false, true));
	TestTrue(TEXT("У края с аппаратом есть кнопка «Надеть»"), C->CanToggleMask());
	TestTrue(TEXT("Кнопка подписана [218]"), C->GetMaskActionText().EqualTo(S->PutOnMaskText));
	TestTrue(TEXT("Аппарат надевается"), C->ToggleMask());
	const float H1 = Stats->GetHealth();
	C->Step(2.0f, Chapter2Test::Env(true));
	TestEqual(TEXT("В аппарате с воздухом урона нет"), Stats->GetHealth(), H1);
	TestTrue(TEXT("Воздух тратится"), C->GetAirSeconds() < S->AirCapacitySeconds);
	TestFalse(TEXT("В низине снять аппарат нельзя"), C->CanToggleMask());

	// Воздух кончается — снова урон.
	C->Step(S->AirCapacitySeconds - 2.5f, Chapter2Test::Env(false, true)); // у края, без урона
	TestTrue(TEXT("Почти пустой баллон"), C->GetAirSeconds() > 0.0f && C->GetAirSeconds() < 1.0f);
	const float H2 = Stats->GetHealth();
	C->Step(1.0f, Chapter2Test::Env(true));
	TestEqual(TEXT("Воздух кончился"), C->GetAirSeconds(), 0.0f);
	TestEqual(TEXT("С пустым баллоном в низине — урон"), Stats->GetHealth(), H2 - S->ZoneDamageNoAirPerSecond);

	// Вне низины аппарат снимается ([219]); на базе учёных баллон заправляется.
	C->Step(0.1f, Chapter2Test::Env(false));
	TestTrue(TEXT("Вне низины кнопка подписана [219]"), C->GetMaskActionText().EqualTo(S->TakeOffMaskText));
	C->Step(0.1f, Chapter2Test::Env(false, false, /*bInRefill=*/true));
	TestEqual(TEXT("На базе учёных баллон полон"), C->GetAirSeconds(), S->AirCapacitySeconds);
	for (int32 i = 0; i < 20; ++i)
	{
		C->Step(0.1f, Chapter2Test::Env(false, false, /*bInRefill=*/true));
	}
	TestEqual(TEXT("На базе учёных в маске воздух не тратится"), C->GetAirSeconds(), S->AirCapacitySeconds);
	TestTrue(TEXT("Аппарат снимается вне низины"), C->ToggleMask());
	TestFalse(TEXT("Аппарат снят"), C->IsMaskOn());

	Chapter2Test::Destroy(World);
	Chapter2Test::DeleteSlot(Slot);
	return true;
}

// ===========================================================================
// 3. Порядок задания целиком: Вера → образцы → наёмник → сдача → конец главы, и сохранение.
// ===========================================================================
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FChapter2QuestFlowTest, "ContrarySurvivor.Chapter2.QuestOrderAndMercenary", Chapter2TestFlags)

bool FChapter2QuestFlowTest::RunTest(const FString& Parameters)
{
	const FString Slot = TEXT("ContraryChapter2FlowQA");
	Chapter2Test::DeleteSlot(Slot);
	UWorld* World = Chapter2Test::Create();
	if (!TestNotNull(TEXT("Тестовый мир создан"), World))
	{
		return false;
	}
	ASaveTestPlayerCharacter* Player = Chapter2Test::Spawn<ASaveTestPlayerCharacter>(World, FVector(0.0f, 0.0f, 100.0f));
	AVeraNPC* Vera = Chapter2Test::Spawn<AVeraNPC>(World, FVector(500.0f, 0.0f, 100.0f));
	AScientistQuestNPC* Scientist = Chapter2Test::Spawn<AScientistQuestNPC>(World, FVector(800.0f, 0.0f, 100.0f));
	AMercenaryEncounter* Encounter = Chapter2Test::Spawn<AMercenaryEncounter>(World, FVector(3000.0f, 0.0f, 100.0f));
	TArray<AAnomalyFormation*> Samples;
	for (int32 i = 0; i < 3; ++i)
	{
		Samples.Add(Chapter2Test::Spawn<AAnomalyFormation>(World, FVector(10000.0f + i * 500.0f, 0.0f, 50.0f)));
	}
	UChapter2Component* C = Player ? Player->GetChapter2() : nullptr;
	UQuestComponent* Quests = Player ? Player->GetQuests() : nullptr;
	if (!Player || !Vera || !Scientist || !Encounter || !C || !Quests || Samples.Contains(nullptr))
	{
		AddError(TEXT("Не заспавнены герой, Вера, учёный, точка наёмника или образцы"));
		Chapter2Test::Destroy(World);
		return false;
	}
	Player->UseTestSaveSlot(Slot);
	C->ResetForNewGame();
	Quests->RestoreQuests({});
	Encounter->SetMercenaryClassForTest(AEnemyCharacter::StaticClass());
	const FName QId = Chapter2Ids::SamplesQuest;

	// Учёный после ноутбука отсылает к Вере ([037], [038]).
	Chapter2Test::GiveLaptopTurnedIn(Player);
	FNpcTalkView View;
	Scientist->OnTalkOpened(Player);
	Scientist->BuildTalkView(Player, View);
	TestTrue(TEXT("Учёный после ноутбука говорит о Вере [038]"), View.Replica.ToString().Contains(TEXT("Вера")));
	TestFalse(TEXT("Сдача ноутбука больше не объявляет конец сюжета"), Scientist->ShouldAnnounceStoryEndOnClose());

	// До ноутбука Вера занята и задания не даёт.
	Quests->RestoreQuests({});
	Vera->OnTalkOpened(Player);
	Vera->BuildTalkView(Player, View);
	TestEqual(TEXT("До сдачи ноутбука Вера занята"), Vera->GetStage(), EVeraTalkStage::Idle);
	TestTrue(TEXT("До сдачи ноутбука у Веры нет кнопки"), View.PrimaryLabel.IsEmpty());
	TestNull(TEXT("До сдачи ноутбука задания в журнале нет"), Quests->FindQuest(QId));
	Vera->OnTalkClosed(Player);

	// После ноутбука: сделка [212] → задание [214] → взятие.
	Chapter2Test::GiveLaptopTurnedIn(Player);
	Vera->OnTalkOpened(Player);
	Vera->BuildTalkView(Player, View);
	TestEqual(TEXT("Первая встреча — сделка"), Vera->GetStage(), EVeraTalkStage::Deal);
	TestTrue(TEXT("[212] начинается со слов про ноутбук"), View.Replica.ToString().StartsWith(TEXT("Ты принёс ноутбук?")));
	TestEqual(TEXT("[213] на кнопке"), View.PrimaryLabel.ToString(), FString(TEXT("Договорились.")));
	TestEqual(TEXT("Задание предложено, но не взято"), Chapter2Test::StateOf(Player, QId), EQuestState::NotStarted);
	TestFalse(TEXT("Сделка не закрывает разговор"), Vera->HandleTalkPrimary(Player));
	Vera->BuildTalkView(Player, View);
	TestTrue(TEXT("[214] задание про низину"), View.Replica.ToString().StartsWith(TEXT("К востоку от лагеря есть отравленная низина")));
	TestEqual(TEXT("[215] на кнопке"), View.PrimaryLabel.ToString(), FString(TEXT("Принесу.")));

	// До взятия образцов не видно и подобрать их нельзя.
	C->RefreshSampleActors();
	TestFalse(TEXT("До взятия задания образцов не видно"), Samples[0]->IsFormationVisible());
	TestFalse(TEXT("До взятия задания образец не подбирается"), Samples[0]->TryCollect(Player));

	TestFalse(TEXT("Взятие не закрывает разговор"), Vera->HandleTalkPrimary(Player));
	TestEqual(TEXT("Задание взято"), Chapter2Test::StateOf(Player, QId), EQuestState::Active);
	TestTrue(TEXT("При взятии выдан дыхательный аппарат"), C->HasApparatus());
	Vera->BuildTalkView(Player, View);
	TestEqual(TEXT("Пока образцы не собраны — [227]"), Vera->GetStage(), EVeraTalkStage::Active);
	Vera->OnTalkClosed(Player);

	// Строка цели [216] дословно.
	if (const FQuest* InLog = Quests->FindQuest(QId))
	{
		const FText Line = QuestObjectiveText::BuildObjectives(*InLog, INVTEXT("{Objective} {Done} из {Total}"), INVTEXT(", "));
		TestEqual(TEXT("Строка цели [216]"), Line.ToString(), FString(TEXT("Собрать в отравленной низине аномальные образования (0 из 3)")));
		TestEqual(TEXT("[217] — куда нести собранное"), InLog->TurnInHintText.ToString(), FString(TEXT("Отнести аномальные образования Вере")));
	}

	// Образцы видны и подбираются касанием; детектор слышит ближайший.
	C->RefreshSampleActors();
	TestTrue(TEXT("После взятия образцы видны"), Samples[0]->IsFormationVisible());
	C->Step(0.1f, Chapter2Test::Env(true, true, false, 400.0f));
	TestTrue(TEXT("Рядом с образцом детектор на экране"), C->IsDetectorShown());
	TestTrue(TEXT("Рядом с образцом есть сигнал"), C->GetSignalStrength() > 0.0f);

	// Чаще ближе: считаем писки за 10 секунд вдали и вблизи.
	auto CountBeeps = [&](float Dist)
	{
		const int32 Before = C->GetBeepCount();
		for (int32 i = 0; i < 100; ++i)
		{
			C->Step(0.1f, Chapter2Test::Env(false, true, false, Dist));
		}
		return C->GetBeepCount() - Before;
	};
	const int32 FarBeeps = CountBeeps(2700.0f);
	const int32 NearBeeps = CountBeeps(150.0f);
	TestTrue(TEXT("Вдали детектор пищит"), FarBeeps > 0);
	TestTrue(TEXT("Вблизи детектор пищит чаще, чем вдали"), NearBeeps > FarBeeps);

	TestTrue(TEXT("Первый образец подобран"), Samples[0]->TryCollect(Player));
	TestFalse(TEXT("Подобранный образец второй раз не считается"), Samples[0]->TryCollect(Player));
	TestFalse(TEXT("Подобранный образец спрятан"), Samples[0]->IsFormationVisible());
	TestTrue(TEXT("Второй образец подобран"), Samples[1]->TryCollect(Player));
	TestEqual(TEXT("Два из трёх"), C->GetSamplesDone(), 2);

	// После двух образцов наёмника нет, даже вне низины.
	C->Step(0.1f, Chapter2Test::Env(false));
	Encounter->UpdateEncounter(Player);
	TestNull(TEXT("Два образца — наёмника нет"), Encounter->GetMercenary());

	// Третий образец — в низине: наёмник ещё не появляется.
	C->Step(0.1f, Chapter2Test::Env(true));
	TestTrue(TEXT("Третий образец подобран"), Samples[2]->TryCollect(Player));
	TestEqual(TEXT("Три образца — задание готово к сдаче"), Chapter2Test::StateOf(Player, QId), EQuestState::Completed);
	TestTrue(TEXT("Save before navigation to Encounter"), Player->SaveGame());
	TestTrue(TEXT("Continue before navigation to Encounter"), Player->LoadGameForContinue());
	if (const FQuest* Quest = Quests->FindQuest(QId))
	{
		const bool bMeet = QuestTargets::NeedsMercenaryEncounter(*Quest, Player);
		TestEqual(TEXT("Encounter required before turn-in (Encounter)"), bMeet, true);
		TestTrue(TEXT("Navigation points to Encounter"), QuestTargets::FindTargetActor(World, *Quest, bMeet) == Encounter);
	}
	Encounter->UpdateEncounter(Player);
	TestNull(TEXT("Герой ещё в низине — наёмника нет"), Encounter->GetMercenary());

	// Вера до боя образцы не принимает.
	Vera->OnTalkOpened(Player);
	TestEqual(TEXT("Наёмник жив — Вера образцы не принимает"), Vera->GetStage(), EVeraTalkStage::WaitMerc);
	Vera->OnTalkClosed(Player);

	// Вышел из низины — наёмник появляется, он сильнее бандита.
	C->Step(0.1f, Chapter2Test::Env(false));
	Encounter->UpdateEncounter(Player);
	AEnemyCharacter* Merc = Encounter->GetMercenary();
	if (TestNotNull(TEXT("На обратном пути появился наёмник"), Merc) && Merc->GetStats())
	{
		TestTrue(TEXT("У наёмника больше здоровья, чем у бандита (80)"), Merc->GetStats()->GetMaxHealth() > 80.0f);
		TestFalse(TEXT("До разговора бой не начат"), Encounter->IsFightStarted());
		if (const UCorpseLootComponent* Loot = Merc->FindComponentByClass<UCorpseLootComponent>())
		{
			TestEqual(TEXT("Название тела наёмника"), Loot->SearchObjectName.ToString(), FString(TEXT("Труп наемника")));
		}
		else
		{
			AddError(TEXT("У наёмника отсутствует компонент добычи"));
		}

		// Разговор [241]–[244].
		Encounter->OnTalkOpened(Player);
		Encounter->BuildTalkView(Player, View);
		TestTrue(TEXT("[241] наёмник не называет прозвище героя"), View.Replica.ToString().StartsWith(TEXT("Ну наконец-то.")));
		TestFalse(TEXT("[241] прозвища «Сыч» больше нет"), View.Replica.ToString().Contains(TEXT("Сыч")));
		TestFalse(TEXT("[241] прежнего «Седьмой» больше нет"), View.Replica.ToString().Contains(TEXT("Седьмой")));
		TestEqual(TEXT("[242] на кнопке"), View.PrimaryLabel.ToString(), FString(TEXT("Я тебя не знаю.")));
		TestFalse(TEXT("Первый ответ не закрывает разговор"), Encounter->HandleTalkPrimary(Player));
		Encounter->BuildTalkView(Player, View);
		TestTrue(TEXT("[243] перед боем"), View.Replica.ToString().StartsWith(TEXT("Зато мы тебя знаем.")));
		TestEqual(TEXT("[244] закрывает разговор"), View.CloseLabel.ToString(), FString(TEXT("Попробуй.")));
		Encounter->OnTalkClosed(Player);
		TestTrue(TEXT("После разговора начинается бой"), Encounter->IsFightStarted());

		// Наёмник убит.
		AMeleeWeapon* Knife = Chapter2Test::Spawn<AMeleeWeapon>(World, Player->GetActorLocation());
		if (TestNotNull(TEXT("Player knife spawned"), Knife))
		{
			Knife->SetInstigator(Player);
			const FDamageEvent DamageEvent;
			Merc->TakeDamage(Knife->GetDamage(), DamageEvent, Player->GetController(), Knife);
			TestTrue(TEXT("One knife hit removes at least half of mercenary health"),
				Merc->GetStats()->GetHealth() <= Merc->GetStats()->GetMaxHealth() * 0.5f);
			Merc->TakeDamage(Knife->GetDamage(), DamageEvent, Player->GetController(), Knife);
			TestTrue(TEXT("Two knife hits defeat the mercenary"), Merc->GetStats()->IsDead());
		}
		Encounter->UpdateEncounter(Player);
		TestTrue(TEXT("Гибель наёмника записана"), C->IsMercenaryDefeated());
		TestTrue(TEXT("Save before navigation to Vera"), Player->SaveGame());
		TestTrue(TEXT("Continue before navigation to Vera"), Player->LoadGameForContinue());
		if (const FQuest* Quest = Quests->FindQuest(QId))
		{
			const bool bMeet = QuestTargets::NeedsMercenaryEncounter(*Quest, Player);
			TestEqual(TEXT("Encounter required before turn-in (Vera)"), bMeet, false);
			TestTrue(TEXT("Navigation points to Vera"), QuestTargets::FindTargetActor(World, *Quest, bMeet) == Vera);
			FQuest LegacyQuest = *Quest;
			LegacyQuest.TurnInNpcTag = NAME_None;
			TestTrue(TEXT("Samples without a saved receiver still point to Vera"),
				QuestTargets::FindTargetActor(World, LegacyQuest, false) == Vera);
		}
	}

	// Сдача Вере: [228] → [229] → [250] + фото → [251] → [252] → конец главы.
	Vera->OnTalkOpened(Player);
	Vera->BuildTalkView(Player, View);
	TestEqual(TEXT("После боя Вера принимает образцы"), Vera->GetStage(), EVeraTalkStage::Samples);
	TestTrue(TEXT("[228]"), View.Replica.ToString().StartsWith(TEXT("Спасибо за образцы.")));
	TestEqual(TEXT("[229] на кнопке"), View.PrimaryLabel.ToString(), FString(TEXT("Человек Куратора узнал меня.")));
	TestFalse(TEXT("Сдача не закрывает разговор"), Vera->HandleTalkPrimary(Player));
	TestEqual(TEXT("Задание сдано"), Chapter2Test::StateOf(Player, QId), EQuestState::TurnedIn);
	Vera->BuildTalkView(Player, View);
	TestTrue(TEXT("[250] последний файл"), View.Replica.ToString().StartsWith(TEXT("Тогда взгляни на последнюю фотографию")));
	TestTrue(TEXT("Фотография на экране"), C->IsPhotoShown());
	TestEqual(TEXT("[251] на кнопке"), View.PrimaryLabel.ToString(), FString(TEXT("Это же я. А рядом… ты?")));
	TestFalse(TEXT("Ответ героя не закрывает разговор"), Vera->HandleTalkPrimary(Player));
	Vera->BuildTalkView(Player, View);
	TestTrue(TEXT("[252] конец главы"), View.Replica.ToString().StartsWith(TEXT("Да. Это мы у старой насосной.")));
	TestEqual(TEXT("Игрок может сразу спросить о станции"), View.PrimaryLabel.ToString(), FString(TEXT("Что там случилось?")));
	TestFalse(TEXT("Конец главы ещё не показан до закрытия"), C->IsChapterEndShown());
	Vera->OnTalkClosed(Player);
	TestTrue(TEXT("Закрытие разговора показывает конец главы"), C->IsChapterEndShown());
	TestFalse(TEXT("Фотография убрана"), C->IsPhotoShown());
	Vera->OnTalkOpened(Player);
	TestEqual(TEXT("Следующий разговор — после главы"), Vera->GetStage(), EVeraTalkStage::After);
	Vera->OnTalkClosed(Player);

	// Сохранение: всё переживает запись и чтение.
	UContrarySaveGame* Save = NewObject<UContrarySaveGame>(GetTransientPackage());
	C->WriteToSave(Save);
	const float Air = C->GetAirSeconds();
	C->ResetForNewGame();
	TestFalse(TEXT("Новая игра: аппарата нет"), C->HasApparatus());
	TestFalse(TEXT("Новая игра: наёмник не побеждён"), C->IsMercenaryDefeated());
	C->RestoreFromSave(Save);
	TestTrue(TEXT("Выданный аппарат сохраняется после сдачи"), C->HasApparatus());
	TestEqual(TEXT("Воздух пережил сохранение"), C->GetAirSeconds(), Air);
	TestEqual(TEXT("Подобранные образцы пережили сохранение"), C->GetPickedCount(), 3);
	TestTrue(TEXT("Образец по имени помнится подобранным"), C->IsSamplePicked(Samples[1]->GetFormationId()));
	TestTrue(TEXT("Победа над наёмником пережила сохранение"), C->IsMercenaryDefeated());
	TestTrue(TEXT("Конец главы пережил сохранение"), C->IsChapterEndShown());

	Chapter2Test::Destroy(World);
	Chapter2Test::DeleteSlot(Slot);
	return true;
}

// ===========================================================================
// 4. Сохранение середины задания и полный SaveGame героя (поля в слоте).
// ===========================================================================
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FChapter2SaveMidQuestTest, "ContrarySurvivor.Chapter2.SaveMidQuest", Chapter2TestFlags)

bool FChapter2SaveMidQuestTest::RunTest(const FString& Parameters)
{
	const FString Slot = TEXT("ContraryChapter2SaveQA");
	Chapter2Test::DeleteSlot(Slot);
	UWorld* World = Chapter2Test::Create();
	if (!TestNotNull(TEXT("Тестовый мир создан"), World))
	{
		return false;
	}
	ASaveTestPlayerCharacter* Player = Chapter2Test::Spawn<ASaveTestPlayerCharacter>(World, FVector(0.0f, 0.0f, 100.0f));
	UChapter2Component* C = Player ? Player->GetChapter2() : nullptr;
	if (!Player || !C)
	{
		AddError(TEXT("Не заспавнен герой"));
		Chapter2Test::Destroy(World);
		return false;
	}
	Player->UseTestSaveSlot(Slot);
	C->ResetForNewGame();

	C->GiveApparatus();
	C->Step(0.1f, Chapter2Test::Env(false, true));
	C->ToggleMask();
	C->Step(40.0f, Chapter2Test::Env(false, true));
	const float Air = C->GetAirSeconds();
	TestTrue(TEXT("Воздуха стало меньше"), Air < UChapter2Settings::Get()->AirCapacitySeconds);

	TestTrue(TEXT("Сохранение героя записано"), Player->SaveGame());
	const UContrarySaveGame* Saved = Cast<UContrarySaveGame>(UGameplayStatics::LoadGameFromSlot(Slot, 0));
	if (TestNotNull(TEXT("Слот читается"), Saved))
	{
		TestTrue(TEXT("В слоте: аппарат выдан"), Saved->bChapter2ApparatusGiven);
		TestTrue(TEXT("В слоте: аппарат надет"), Saved->bChapter2MaskOn);
		TestEqual(TEXT("В слоте: воздух"), Saved->Chapter2AirSeconds, Air);
		C->ResetForNewGame();
		C->RestoreFromSave(Saved);
		TestTrue(TEXT("После чтения аппарат надет"), C->IsMaskOn());
		TestEqual(TEXT("После чтения воздуха столько же"), C->GetAirSeconds(), Air);
	}

	Chapter2Test::Destroy(World);
	Chapter2Test::DeleteSlot(Slot);
	return true;
}

// ===========================================================================
// 5. Правки Рината 25.10.2026 вечер: чистые правила — локатор, стрелка, фотография, вспышка
//    здоровья, тексты [230], [235], [236], [253], шкала воздуха выше.
// ===========================================================================
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FChapter2FixesRulesTest, "ContrarySurvivor.Chapter2.Fixes2510.Rules", Chapter2TestFlags)

bool FChapter2FixesRulesTest::RunTest(const FString& Parameters)
{
	const UChapter2Settings* S = UChapter2Settings::Get();
	auto Same = [](const FVector2D& A, const FVector2D& B) { return A.Equals(B, 0.01); };

	// Локатор: верх круга — верх экрана игры (камера сверху, смотрит по своему рысканию).
	TestTrue(TEXT("Камера смотрит на +X: образец впереди — вверху локатора"),
		Same(Chapter2Rules::LocatorScreenDir(FVector2D(1000.0, 0.0), 0.0f), FVector2D(0.0, -1.0)));
	TestTrue(TEXT("Камера смотрит на +X: образец по +Y — справа"),
		Same(Chapter2Rules::LocatorScreenDir(FVector2D(0.0, 1000.0), 0.0f), FVector2D(1.0, 0.0)));
	TestTrue(TEXT("Камера повёрнута на 90°: образец по +Y — вверху"),
		Same(Chapter2Rules::LocatorScreenDir(FVector2D(0.0, 1000.0), 90.0f), FVector2D(0.0, -1.0)));
	TestTrue(TEXT("Камера повёрнута на 90°: образец по +X — слева"),
		Same(Chapter2Rules::LocatorScreenDir(FVector2D(1000.0, 0.0), 90.0f), FVector2D(-1.0, 0.0)));
	TestTrue(TEXT("Камера повёрнута на 180°: образец по +X — внизу"),
		Same(Chapter2Rules::LocatorScreenDir(FVector2D(1000.0, 0.0), 180.0f), FVector2D(0.0, 1.0)));
	TestTrue(TEXT("Образец под ногами — направление вверх, без деления на ноль"),
		Same(Chapter2Rules::LocatorScreenDir(FVector2D::ZeroVector, 37.0f), FVector2D(0.0, -1.0)));

	// Когда локатор на экране.
	TestTrue(TEXT("Задание идёт, герой в низине — локатор"), Chapter2Rules::ShouldShowLocator(true, 3, true, 0.0f, 1500.0f));
	TestTrue(TEXT("Рядом с низиной (ближе порога) — локатор"), Chapter2Rules::ShouldShowLocator(true, 3, false, 1200.0f, 1500.0f));
	TestFalse(TEXT("Дальше порога от низины — обычный стик"), Chapter2Rules::ShouldShowLocator(true, 3, false, 1600.0f, 1500.0f));
	TestFalse(TEXT("Низины на уровне нет — обычный стик"), Chapter2Rules::ShouldShowLocator(true, 3, false, -1.0f, 1500.0f));
	TestFalse(TEXT("Задание не взято — обычный стик"), Chapter2Rules::ShouldShowLocator(false, 3, true, 0.0f, 1500.0f));
	TestFalse(TEXT("Все образцы собраны — обычный стик"), Chapter2Rules::ShouldShowLocator(true, 0, true, 0.0f, 1500.0f));

	// Стрелка-подсказка: по умолчанию через 60 секунд без находки.
	TestEqual(TEXT("Стрелка по умолчанию через 60 с"), S->LocatorHintArrowDelay, 60.0f);
	TestFalse(TEXT("До срока стрелки нет"), Chapter2Rules::ShouldShowHintArrow(59.9f, 60.0f));
	TestTrue(TEXT("В срок стрелка появляется"), Chapter2Rules::ShouldShowHintArrow(60.0f, 60.0f));
	TestTrue(TEXT("Стрелка полупрозрачная"), S->LocatorArrowOpacity > 0.0f && S->LocatorArrowOpacity < 1.0f);
	TestTrue(TEXT("Стик-локатор чуть больше обычного"), S->LocatorStickScale > 1.0f && S->LocatorStickScale <= 1.5f);

	// Фотография — крупно над окном разговора (правка 26.10; подробно — Chapter2.Notes2610.PhotoAboveDialog).
	{
		const FVector2D Pc(1920.0, 1080.0);
		const FBox2D Dialog(FVector2D(165.0, 431.0), FVector2D(1755.0, 1031.0));
		const Chapter2Rules::FPhotoPlacement Place = Chapter2Rules::PlacePhotoAboveDialog(Pc, Dialog, 1.5f, S->PhotoMinHeightFraction, S->PhotoMargin);
		TestTrue(TEXT("Фотографии нашлось место над окном разговора"), Place.Photo.bIsValid && Place.Photo.Max.Y <= Dialog.Min.Y + 0.01);
	}

	// Вспышка здоровья: любое уменьшение.
	TestTrue(TEXT("Здоровье уменьшилось — вспышка"), UPlayerStatsWidget::IsHealthLoss(100.0f, 95.0f));
	TestFalse(TEXT("Здоровье не менялось — вспышки нет"), UPlayerStatsWidget::IsHealthLoss(100.0f, 100.0f));
	TestFalse(TEXT("Лечение — вспышки нет"), UPlayerStatsWidget::IsHealthLoss(50.0f, 60.0f));
	TestFalse(TEXT("Первое значение — вспышки нет"), UPlayerStatsWidget::IsHealthLoss(-1.0f, 50.0f));
	if (UPlayerStatsWidget* Stats = NewObject<UPlayerStatsWidget>(GetTransientPackage()))
	{
		Stats->NoteHealthForDamageFlash(100.0f);
		TestFalse(TEXT("Полоска здоровья в покое"), Stats->IsHealthDamageFlashing());
		Stats->NoteHealthForDamageFlash(97.0f);
		TestTrue(TEXT("Урон — полоска здоровья вспыхивает"), Stats->IsHealthDamageFlashing());
		TestTrue(TEXT("Вспышка короткая (до полсекунды)"), Stats->HealthDamageFlashDuration > 0.0f && Stats->HealthDamageFlashDuration <= 0.5f);
	}

	// Тексты дословно из РЕПЛИКИ.txt.
	TestEqual(TEXT("[230]"), S->TalkToVeraText.ToString(), FString(TEXT("Поговорить с Верой")));
	TestEqual(TEXT("[231]"), S->AirTankNameText.ToString(), FString(TEXT("Баллон с воздухом")));
	TestEqual(TEXT("[233]"), S->DetectorNameText.ToString(), FString(TEXT("Детектор")));
	TestEqual(TEXT("[235]"), S->StoryItemLockedText.ToString(), FString(TEXT("Это снаряжение учёных: его нельзя продать или выбросить.")));
	TestTrue(TEXT("[236] начало"), S->SamplesGuideText.ToString().StartsWith(TEXT("Отравленная низина лежит к востоку от лагеря учёных.")));
	TestTrue(TEXT("[236] про детектор"), S->SamplesGuideText.ToString().Contains(TEXT("В низине левый стик превращается в детектор.")));
	TestEqual(TEXT("[225] надпись над локатором"), S->DetectorLabelText.ToString(), FString(TEXT("Детектор")));

	// «Интерфейс балона подними чуть выше»: было 170 точек от верха экрана.
	TestTrue(TEXT("Шкала воздуха выше прежнего"), S->BarsOffset.Y < 170.0f);

	// Стекло маски нажатий не ловит: слой целиком пропускает касания к кнопкам.
	UChapter2ScreenWidget* Glass = NewObject<UChapter2ScreenWidget>(GetTransientPackage());
	if (Glass)
	{
		Glass->WidgetTree = NewObject<UWidgetTree>(Glass, TEXT("WidgetTree"));
		Glass->InitLayer(EChapter2ScreenLayer::MaskGlass);
		const UWidget* Root = Glass->GetRootForTest();
		TestTrue(TEXT("Корень слоя стекла пропускает касания"),
			Root && Root->GetVisibility() == ESlateVisibility::SelfHitTestInvisible);
		const UImage* GlassImage = Glass->GetGlassImageForTest();
		TestTrue(TEXT("Стекло не перехватывает касания"),
			GlassImage && GlassImage->GetVisibility() != ESlateVisibility::Visible);
	}
	return true;
}

// ===========================================================================
// 6. Правки Рината 25.10.2026 вечер: цель «Поговорить с Верой» [230] с меткой на Вере;
//    снаряжение учёных в сумке — нельзя продать и выбросить, выдаётся и старому сохранению,
//    Вера забирает его при сдаче; локатор и стрелка-подсказка по времени.
// ===========================================================================
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FChapter2TalkAndGearTest, "ContrarySurvivor.Chapter2.Fixes2510.TalkToVeraAndGear", Chapter2TestFlags)

bool FChapter2TalkAndGearTest::RunTest(const FString& Parameters)
{
	const FString Slot = TEXT("ContraryChapter2GearQA");
	Chapter2Test::DeleteSlot(Slot);
	UWorld* World = Chapter2Test::Create();
	if (!TestNotNull(TEXT("Тестовый мир создан"), World))
	{
		return false;
	}
	ASaveTestPlayerCharacter* Player = Chapter2Test::Spawn<ASaveTestPlayerCharacter>(World, FVector(0.0f, 0.0f, 100.0f));
	AVeraNPC* Vera = Chapter2Test::Spawn<AVeraNPC>(World, FVector(500.0f, 0.0f, 100.0f));
	UChapter2Component* C = Player ? Player->GetChapter2() : nullptr;
	UQuestComponent* Quests = Player ? Player->GetQuests() : nullptr;
	UInventoryComponent* Inventory = Player ? Player->GetInventory() : nullptr;
	if (!Player || !Vera || !C || !Quests || !Inventory)
	{
		AddError(TEXT("Не заспавнены герой или Вера"));
		Chapter2Test::Destroy(World);
		return false;
	}
	Player->UseTestSaveSlot(Slot);
	C->ResetForNewGame();
	Quests->RestoreQuests({});
	const UChapter2Settings* S = UChapter2Settings::Get();
	const FName QId = Chapter2Ids::SamplesQuest;

	auto FindGear = [Inventory](const TCHAR* Key) -> AMasterInventoryItem*
	{
		for (AMasterInventoryItem* Item : Inventory->GetInventoryItems())
		{
			if (IsValid(Item) && Item->ItemName.Equals(Key, ESearchCase::CaseSensitive))
			{
				return Item;
			}
		}
		return nullptr;
	};

	// --- Цель [230] ---
	C->SyncStoryState();
	TestNull(TEXT("До сдачи ноутбука цели «Поговорить с Верой» нет"), Quests->FindQuest(Chapter2Ids::TalkToVeraQuest));
	Chapter2Test::GiveLaptopTurnedIn(Player);
	C->SyncStoryState();
	C->SyncStoryState(); // второй раз ничего не добавляет
	const FQuest* Talk = Quests->FindQuest(Chapter2Ids::TalkToVeraQuest);
	if (TestNotNull(TEXT("Ноутбук сдан учёному — в списке заданий «Поговорить с Верой»"), Talk))
	{
		TestEqual(TEXT("Цель [230] активна"), Talk->State, EQuestState::Active);
		TestEqual(TEXT("Название цели — [230]"), Talk->Title.ToString(), FString(TEXT("Поговорить с Верой")));
		TestEqual(TEXT("Цель — основное задание (оранжевая метка)"), Talk->Kind, EQuestKind::Main);
		TestTrue(TEXT("Метка цели стоит на Вере (экран и карта смартфона)"), QuestTargets::FindTargetActor(World, *Talk) == Vera);
		TestEqual(TEXT("Подпись метки — [230]"), QuestTargets::BuildMarkerLabel(*Talk, TEXT("Сдать: ")), FString(TEXT("Поговорить с Верой")));
		const FText Line = QuestObjectiveText::BuildObjectives(*Talk, INVTEXT("{Objective} {Done} из {Total}"), INVTEXT(", "));
		TestEqual(TEXT("Строка цели на экране — [230]"), Line.ToString(), FString(TEXT("Поговорить с Верой")));
	}
	int32 TalkCount = 0;
	for (const FQuest& Q : Quests->GetQuests())
	{
		TalkCount += (Q.QuestId == Chapter2Ids::TalkToVeraQuest) ? 1 : 0;
	}
	TestEqual(TEXT("Цель «Поговорить с Верой» в журнале одна"), TalkCount, 1);
	TestEqual(TEXT("До взятия задания снаряжения нет"), C->CountGearInBag(), 0);

	// --- Вера выдаёт задание и снаряжение ---
	FNpcTalkView View;
	Vera->OnTalkOpened(Player);
	Vera->BuildTalkView(Player, View);
	Vera->HandleTalkPrimary(Player); // [213] сделка
	Vera->BuildTalkView(Player, View);
	Vera->HandleTalkPrimary(Player); // [215] взять
	Vera->OnTalkClosed(Player);
	TestEqual(TEXT("Задание взято"), Chapter2Test::StateOf(Player, QId), EQuestState::Active);
	TestNull(TEXT("Взято задание — цель «Поговорить с Верой» ушла"), Quests->FindQuest(Chapter2Ids::TalkToVeraQuest));
	TestEqual(TEXT("В сумке баллон и детектор"), C->CountGearInBag(), 2);
	AMasterInventoryItem* Air = FindGear(Chapter2Ids::AirTankKey);
	AMasterInventoryItem* Detector = FindGear(Chapter2Ids::DetectorKey);
	if (!TestNotNull(TEXT("Баллон в сумке"), Air) || !TestNotNull(TEXT("Детектор в сумке"), Detector))
	{
		Chapter2Test::Destroy(World);
		Chapter2Test::DeleteSlot(Slot);
		return false;
	}
	TestTrue(TEXT("Баллон — сюжетный предмет"), Air->bStoryItem);
	TestTrue(TEXT("Детектор — сюжетный предмет"), Detector->bStoryItem);
	TestEqual(TEXT("[231] название баллона"), Air->ItemDisplayText.ToString(), FString(TEXT("Баллон с воздухом")));
	TestEqual(TEXT("[232] описание баллона"), Air->ItemDescription, S->AirTankDescriptionText.ToString());
	TestEqual(TEXT("[233] название детектора"), Detector->ItemDisplayText.ToString(), FString(TEXT("Детектор")));
	TestEqual(TEXT("[234] описание детектора"), Detector->ItemDescription, S->DetectorDescriptionText.ToString());
	TestTrue(TEXT("Значок баллона — T_IconAir"), Air->ItemIcon.ToSoftObjectPath().ToString().Contains(TEXT("T_IconAir")));
	TestTrue(TEXT("Значок детектора — T_IconDetector"), Detector->ItemIcon.ToSoftObjectPath().ToString().Contains(TEXT("T_IconDetector")));

	// --- Продать и выбросить нельзя ---
	const float MoneyBefore = Player->GetStats() ? Player->GetStats()->GetMoney() : 0.0f;
	Player->Inv_DropItem(Air);
	TestTrue(TEXT("Баллон не выбрасывается"), Inventory->GetInventoryItems().Contains(Air));
	Player->Shop_SellItem(Air, 50.0f);
	Player->Shop_SellItemQty(Detector, 50.0f, 1);
	TestTrue(TEXT("Баллон не продаётся"), Inventory->GetInventoryItems().Contains(Air));
	TestTrue(TEXT("Детектор не продаётся"), Inventory->GetInventoryItems().Contains(Detector));
	TestEqual(TEXT("Денег не прибавилось"), Player->GetStats() ? Player->GetStats()->GetMoney() : 0.0f, MoneyBefore);
	FText Reason;
	TestFalse(TEXT("Торговец снаряжение не берёт"), GetDefault<AMasterTrader>()->CanBuyFromPlayer(Air, Player, Reason));
	TestEqual(TEXT("Торговец объясняет словами [235]"), Reason.ToString(), S->StoryItemLockedText.ToString());
	TestTrue(TEXT("Отказ для сюжетного предмета"), Player->RefuseStoryItem(Detector));
	TestFalse(TEXT("Пустой предмет — не сюжетный"), Player->RefuseStoryItem(nullptr));

	// --- Сохранение, записанное до появления предметов: задание взято, а в сумке пусто ---
	for (AMasterInventoryItem* Item : { Air, Detector })
	{
		Inventory->RemoveItem(Item);
		Item->Destroy();
	}
	TestEqual(TEXT("Как в старом сохранении — сумка без снаряжения"), C->CountGearInBag(), 0);
	C->Step(0.1f, Chapter2Test::Env(false));
	TestEqual(TEXT("Снаряжение выдано само"), C->CountGearInBag(), 2);

	// --- Локатор и стрелка-подсказка ---
	UChapter2Component::FEnv Near = Chapter2Test::Env(false, /*bNearZone=*/true, false, 600.0f);
	Near.ZoneDistance = 100.0f;
	Near.HeroLocation = FVector::ZeroVector;
	Near.SampleLocations = { FVector(600.0f, 0.0f, 0.0f), FVector(0.0f, 2000.0f, 0.0f) };
	C->Step(1.0f, Near);
	TestTrue(TEXT("У края низины стик стал локатором"), C->IsDetectorShown());
	TestFalse(TEXT("Сразу стрелки нет"), C->IsHintArrowShown());
	C->Step(FMath::Max(0.0f, S->LocatorHintArrowDelay - 2.0f), Near);
	TestFalse(TEXT("За секунду до срока стрелки нет"), C->IsHintArrowShown());
	C->Step(2.0f, Near);
	TestTrue(TEXT("Не нашёл за отведённое время — стрелка"), C->IsHintArrowShown());
	FVector Nearest;
	TestTrue(TEXT("Есть ближайший образец"), C->GetNearestSampleLocation(Nearest));
	TestTrue(TEXT("Стрелка указывает на ближайший образец"), Nearest.Equals(FVector(600.0f, 0.0f, 0.0f), 1.0f));
	const FVector2D ToNearest(Nearest.X - Near.HeroLocation.X, Nearest.Y - Near.HeroLocation.Y);
	TestTrue(TEXT("Камера на +X: ближайший образец — вверху локатора"),
		Chapter2Rules::LocatorScreenDir(ToNearest, 0.0f).Equals(FVector2D(0.0, -1.0), 0.01));
	TestTrue(TEXT("Камера повёрнута на 90°: тот же образец — слева"),
		Chapter2Rules::LocatorScreenDir(ToNearest, 90.0f).Equals(FVector2D(-1.0, 0.0), 0.01));
	TestTrue(TEXT("Образец найден"), C->CollectSample(TEXT("GearQA_A")));
	TestEqual(TEXT("Находка начинает отсчёт заново"), C->GetLocatorSecondsWithoutPickup(), 0.0f);
	TestFalse(TEXT("После находки стрелки нет"), C->IsHintArrowShown());

	UChapter2Component::FEnv Far = Chapter2Test::Env(false, false, false, 5000.0f);
	Far.ZoneDistance = S->LocatorShowDistance + 500.0f;
	C->Step(0.1f, Far);
	TestFalse(TEXT("Далеко от низины — обычный стик"), C->IsDetectorShown());
	Far.ZoneDistance = S->LocatorShowDistance * 0.5f;
	C->Step(0.1f, Far);
	TestTrue(TEXT("Ближе порога к низине — локатор"), C->IsDetectorShown());

	// Снаряжение на сдаче сохраняет те же экземпляры и запас воздуха.
	TestTrue(TEXT("Второй образец"), C->CollectSample(TEXT("GearQA_B")));
	TestTrue(TEXT("Третий образец"), C->CollectSample(TEXT("GearQA_C")));
	C->Step(0.1f, Chapter2Test::Env(false));
	TestFalse(TEXT("Все образцы собраны — обычный стик"), C->IsDetectorShown());
	C->NotifyMercenaryDefeated();
	Air = FindGear(Chapter2Ids::AirTankKey);
	Detector = FindGear(Chapter2Ids::DetectorKey);
	Inventory->SetItemEquipped(Detector, true);
	const float AirBeforeTurnIn = C->GetAirSeconds();
	TestTrue(TEXT("Задание сдаётся Вере"), Quests->TurnInQuest(QId, Chapter2Ids::VeraTag));
	C->SyncStoryState();
	TestEqual(TEXT("Оба предмета остаются после сдачи"), C->CountGearInBag(), 2);
	TestTrue(TEXT("Исходный детектор остаётся выбранным"), Detector && FindGear(Chapter2Ids::DetectorKey) == Detector && Inventory->IsItemEquipped(Detector));
	AMasterInventoryItem* Extra = Chapter2Test::Spawn<AScientistGearItem>(World, Player->GetActorLocation());
	if (TestNotNull(TEXT("Экземпляр для проверки дубликата из старого слота"), Extra))
	{
		Extra->ItemName = Chapter2Ids::DetectorKey;
		Inventory->AddItem(Extra);
		C->SyncStoryState();
		TestEqual(TEXT("Лишний детектор удалён"), C->CountGearInBag(), 2);
		TestTrue(TEXT("Экипированный детектор пережил чистку"), FindGear(Chapter2Ids::DetectorKey) == Detector && Inventory->IsItemEquipped(Detector));
	}
	TestTrue(TEXT("Игрок сохраняет тот же баллон"), Air && FindGear(Chapter2Ids::AirTankKey) == Air && C->HasApparatus());
	TestEqual(TEXT("Сдача не заправляет баллон"), C->GetAirSeconds(), AirBeforeTurnIn);
	Inventory->SetItemEquipped(Detector, false);
	APersonalStashStorage* Stash = APersonalStashStorage::Get(World, true);
	if (TestNotNull(TEXT("Создан личный сундук"), Stash) && Detector)
	{
		UCorpseLootWidget* Window = NewObject<UCorpseLootWidget>();
		Window->InitCorpseLoot(Stash->GetContainer(), Player);
		TestFalse(TEXT("Сюжетный детектор нельзя убрать в личный сундук"), Window->TakeItemFromPlayer(Detector));
		TestTrue(TEXT("После попытки переноса детектор остался в рюкзаке"), FindGear(Chapter2Ids::DetectorKey) == Detector);
	}
	// Старая версия сохраняла сдачу образцов с удалённым детектором.
	if (Detector)
	{
		Inventory->RemoveItem(Detector);
		Detector->Destroy();
	}
	TestTrue(TEXT("Записан старый слот без детектора"), Player->SaveGame());
	TestTrue(TEXT("Загрузка старого слота"), Player->LoadGame());
	C->SyncStoryState();
	C->SyncStoryState();
	TestNotNull(TEXT("После загрузки детектор восстановлен"), FindGear(Chapter2Ids::DetectorKey));
	TestEqual(TEXT("Повторная сверка не создаёт дубликатов"), C->CountGearInBag(), 2);
	TestNull(TEXT("После сдачи цели «Поговорить с Верой» нет"), Quests->FindQuest(Chapter2Ids::TalkToVeraQuest));

	Chapter2Test::Destroy(World);
	Chapter2Test::DeleteSlot(Slot);
	return true;
}

// ===========================================================================
// 8. Правка Рината 25.10.2026 вечер: в смартфоне у задания «Образцы из аномалий» инструкция
//    [236] и картинки баллона и детектора; у других заданий — их обычное описание.
// ===========================================================================
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FChapter2PdaGuideTest, "ContrarySurvivor.Chapter2.Fixes2510.PdaSamplesGuide", Chapter2TestFlags)

bool FChapter2PdaGuideTest::RunTest(const FString& Parameters)
{
	UClass* AssetClass = StaticLoadClass(UPdaScreenWidget::StaticClass(), nullptr, TEXT("/Game/UI/WBP_Pda.WBP_Pda_C"));
	if (!TestNotNull(TEXT("Окно смартфона /Game/UI/WBP_Pda загрузилось"), AssetClass))
	{
		return false;
	}
	const FString Slot = TEXT("ContraryChapter2PdaQA");
	Chapter2Test::DeleteSlot(Slot);
	UWorld* World = Chapter2Test::Create();
	if (!TestNotNull(TEXT("Тестовый мир создан"), World))
	{
		return false;
	}
	ASaveTestPlayerCharacter* Player = Chapter2Test::Spawn<ASaveTestPlayerCharacter>(World, FVector(0.0f, 0.0f, 100.0f));
	UQuestComponent* Quests = Player ? Player->GetQuests() : nullptr;
	if (!Player || !Quests)
	{
		AddError(TEXT("Не заспавнен герой"));
		Chapter2Test::Destroy(World);
		return false;
	}
	Player->UseTestSaveSlot(Slot);

	FQuest Samples = GetDefault<AVeraNPC>()->GetSamplesQuest();
	Samples.State = EQuestState::Active;
	FQuest Other;
	Other.QuestId = FName(TEXT("Chapter2PdaOther"));
	Other.Title = INVTEXT("Другое задание");
	Other.Description = INVTEXT("Обычное описание задания.");
	Other.Kind = EQuestKind::Side;
	Other.TargetCount = 1;
	Other.State = EQuestState::Active;
	Quests->RestoreQuests({ Samples, Other }, Samples.QuestId);

	UPdaScreenWidget* Window = CreateWidget<UPdaScreenWidget>(World, AssetClass);
	if (TestNotNull(TEXT("Окно смартфона создалось"), Window))
	{
		Window->InitPda(Player);
		Window->SelectQuest(Samples.QuestId);
		Window->RefreshNow();
		TestEqual(TEXT("У задания учёных — инструкция [236]"), Window->GetDetailDescriptionForTest().ToString(),
			UChapter2Settings::Get()->SamplesGuideText.ToString());
		TestEqual(TEXT("Под инструкцией картинки баллона и детектора"), Window->GetQuestGuideImageCountForTest(), 2);

		Window->SelectQuest(Other.QuestId);
		Window->RefreshNow();
		TestEqual(TEXT("У другого задания — его описание"), Window->GetDetailDescriptionForTest().ToString(),
			FString(TEXT("Обычное описание задания.")));
		TestEqual(TEXT("У другого задания картинок снаряжения нет"), Window->GetQuestGuideImageCountForTest(), 0);
	}

	Chapter2Test::Destroy(World);
	Chapter2Test::DeleteSlot(Slot);
	return true;
}

#if CONTRARY_WITH_QA_CHEATS
// ===========================================================================
// 7. Правка Рината 25.10.2026 вечер: точки главы 2 в меню отладки ставят верное состояние из
//    любого исходного и пишут его в сохранение.
// ===========================================================================
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FChapter2DebugPointsTest, "ContrarySurvivor.Chapter2.Fixes2510.DebugMenuPoints", Chapter2TestFlags)

bool FChapter2DebugPointsTest::RunTest(const FString& Parameters)
{
	using namespace ContraryDebugTools;
	const FString Slot = TEXT("ContraryChapter2DebugQA");
	Chapter2Test::DeleteSlot(Slot);
	UWorld* World = Chapter2Test::Create();
	if (!TestNotNull(TEXT("Тестовый мир создан"), World))
	{
		return false;
	}
	AActor* Ground = Chapter2Test::Spawn<AActor>(World, FVector::ZeroVector);
	ATargetPoint* Generator = Chapter2Test::Spawn<ATargetPoint>(World, FVector(30200, 0, 85));
	ATargetPoint* Radio = Chapter2Test::Spawn<ATargetPoint>(World, FVector(28680, 295, 90));
	if (!Ground || !Generator || !Radio) { Chapter2Test::Destroy(World); return false; }
	Generator->Tags.Add(LastShift::Generator);
	Radio->Tags.Add(LastShift::Radio);
	UBoxComponent* GroundBox = NewObject<UBoxComponent>(Ground);
	GroundBox->InitBoxExtent(FVector(2500, 1500, 25));
	GroundBox->SetCollisionProfileName(TEXT("BlockAll"));
	GroundBox->RegisterComponent();
	Ground->SetRootComponent(GroundBox);
	GroundBox->SetWorldLocation(FVector(29200, 0, -25));
	ASaveTestPlayerCharacter* Player = Chapter2Test::Spawn<ASaveTestPlayerCharacter>(World, FVector(-20000.0f, 0.0f, 100.0f));
	AElderNPC* Elder = Chapter2Test::Spawn<AElderNPC>(World, FVector(0.0f, 0.0f, 100.0f));
	AScientistQuestNPC* Scientist = Chapter2Test::Spawn<AScientistQuestNPC>(World, FVector(3000.0f, 0.0f, 100.0f));
	AScientistGuardNPC* Guard = Chapter2Test::Spawn<AScientistGuardNPC>(World, FVector(2500.0f, 800.0f, 100.0f));
	AVeraNPC* Vera = Chapter2Test::Spawn<AVeraNPC>(World, FVector(3500.0f, 0.0f, 100.0f));
	AToxicAnomalyZone* Zone = Chapter2Test::Spawn<AToxicAnomalyZone>(World, FVector(12000.0f, 0.0f, 300.0f));
	AMercenaryEncounter* Encounter = Chapter2Test::Spawn<AMercenaryEncounter>(World, FVector(6000.0f, 0.0f, 100.0f));
	UChapter2Component* C = Player ? Player->GetChapter2() : nullptr;
	UQuestComponent* Quests = Player ? Player->GetQuests() : nullptr;
	if (!Player || !Elder || !Scientist || !Guard || !Vera || !Zone || !Encounter || !C || !Quests)
	{
		AddError(TEXT("Не заспавнены герой, староста, учёные, Вера, низина или наёмник"));
		Chapter2Test::Destroy(World);
		return false;
	}
	Player->UseTestSaveSlot(Slot);
	Player->ReloadStoryStateFromSave();
	C->ResetForNewGame();
	Quests->RestoreQuests({});
	Encounter->SetMercenaryClassForTest(AEnemyCharacter::StaticClass());
	const FName QId = Chapter2Ids::SamplesQuest;
	const float EdgeDistance = UChapter2Settings::Get()->MaskButtonEdgeDistance;

	// Расстояние до низины в её плоскости (высота героя в пустом тестовом мире условна).
	auto ZoneDist = [Zone, Player]()
	{
		FVector Loc = Player->GetActorLocation();
		Loc.Z = Zone->GetActorLocation().Z;
		return Zone->DistanceTo(Loc);
	};
	TestEqual(TEXT("Низина сама поставила три образца на свои места"), Zone->GetSpawnedFormations().Num(), 3);

	// --- Точка 1: ноутбук сдан учёному — идти к Вере ---
	TestTrue(TEXT("Точка «ноутбук сдан — к Вере» отработала"), SetStoryChapter2(Player, EChapter2DebugPoint::TalkToVera));
	TestTrue(TEXT("Ноутбук сдан учёному"), Quests->IsQuestTurnedIn(ContraryQuestIds::DeliverLaptopToScientists));
	TestTrue(TEXT("Рация охранника сдана"), Quests->IsQuestTurnedIn(Guard->GetOfferedQuest().QuestId));
	TestNull(TEXT("Задание Веры ещё не предложено"), Quests->FindQuest(QId));
	TestNotNull(TEXT("В списке заданий «Поговорить с Верой»"), Quests->FindQuest(Chapter2Ids::TalkToVeraQuest));
	TestEqual(TEXT("Снаряжения в сумке нет"), C->CountGearInBag(), 0);
	TestTrue(TEXT("Герой у учёного"), FVector::Dist2D(Player->GetActorLocation(), Scientist->GetActorLocation()) <= 700.0f);
	if (const UContrarySaveGame* Save = Player->LoadOrCreateSaveObject())
	{
		TestTrue(TEXT("Точка записана в сохранение"), Save->bHasData
			&& Save->Quests.ContainsByPredicate([](const FQuest& Q) { return Q.QuestId == Chapter2Ids::TalkToVeraQuest; }));
	}

	// --- Точка 2: задание взято, герой у края низины ---
	TestTrue(TEXT("Точка «задание взято» отработала"), SetStoryChapter2(Player, EChapter2DebugPoint::SamplesTaken));
	TestEqual(TEXT("Задание Веры взято"), Chapter2Test::StateOf(Player, QId), EQuestState::Active);
	TestTrue(TEXT("Аппарат выдан"), C->HasApparatus());
	TestEqual(TEXT("Баллон и детектор в сумке"), C->CountGearInBag(), 2);
	TestEqual(TEXT("Образцы не собраны"), C->GetSamplesDone(), 0);
	TestNull(TEXT("Цель «Поговорить с Верой» ушла"), Quests->FindQuest(Chapter2Ids::TalkToVeraQuest));
	TestTrue(TEXT("Герой снаружи низины"), ZoneDist() > 0.0f);
	TestTrue(TEXT("Герой у края низины (видна кнопка аппарата)"), ZoneDist() <= EdgeDistance);

	// --- Точка 3: три образца, сразу перед наёмником ---
	TestTrue(TEXT("Точка «три образца» отработала"), SetStoryChapter2(Player, EChapter2DebugPoint::SamplesCollected));
	TestEqual(TEXT("Задание готово к сдаче"), Chapter2Test::StateOf(Player, QId), EQuestState::Completed);
	TestEqual(TEXT("Собраны три образца"), C->GetSamplesDone(), 3);
	bool bAllLevelSamplesPicked = true;
	for (const TWeakObjectPtr<AAnomalyFormation>& Sample : Zone->GetSpawnedFormations())
	{
		bAllLevelSamplesPicked &= Sample.IsValid() && C->IsSamplePicked(Sample->GetFormationId());
	}
	TestTrue(TEXT("Подобраны именно образцы уровня"), bAllLevelSamplesPicked);
	TestFalse(TEXT("Наёмник ещё не побеждён"), C->IsMercenaryDefeated());
	TestEqual(TEXT("Снаряжение ещё в сумке"), C->CountGearInBag(), 2);
	TestTrue(TEXT("Герой вне низины"), ZoneDist() > 0.0f);
	const float ToEncounter = FVector::Dist2D(Player->GetActorLocation(), Encounter->GetActorLocation());
	TestTrue(TEXT("Герой рядом с местом наёмника, но разговор ещё не начат"),
		ToEncounter > Encounter->GetTalkDistance() && ToEncounter <= Encounter->GetTalkDistance() + 1200.0f);
	C->Step(0.1f, Chapter2Test::Env(false));
	Encounter->UpdateEncounter(Player);
	TestNotNull(TEXT("Наёмник появился сразу"), Encounter->GetMercenary());

	// --- Точка 4: наёмник побеждён, герой у Веры ---
	TestTrue(TEXT("Точка «наёмник побеждён» отработала"), SetStoryChapter2(Player, EChapter2DebugPoint::MercenaryDefeated));
	TestTrue(TEXT("Наёмник побеждён"), C->IsMercenaryDefeated());
	TestTrue(TEXT("Точка «наёмник побеждён» даёт записку наёмника в заметки"), C->HasNote(StoryNoteIds::MercenaryNote));
	TestFalse(TEXT("Фото из ноутбука в этой точке ещё нет"), C->HasNote(StoryNoteIds::VeraPhoto));
	TestNull(TEXT("Наёмника прошлой точки на уровне нет"), Encounter->GetMercenary());
	TestEqual(TEXT("Задание готово к сдаче"), Chapter2Test::StateOf(Player, QId), EQuestState::Completed);
	TestTrue(TEXT("Герой у Веры"), FVector::Dist2D(Player->GetActorLocation(), Vera->GetActorLocation()) <= 700.0f);
	Vera->OnTalkOpened(Player);
	TestEqual(TEXT("Вера принимает образцы"), Vera->GetStage(), EVeraTalkStage::Samples);
	Vera->OnTalkClosed(Player);
	if (const UContrarySaveGame* Save = Player->LoadOrCreateSaveObject())
	{
		TestTrue(TEXT("В сохранении наёмник побеждён"), Save->bChapter2MercenaryDefeated);
		TestEqual(TEXT("В сохранении три образца"), Save->Chapter2PickedSamples.Num(), 3);
	}

	auto CheckPumpStage = [this, Player, C, Quests](EChapter2DebugPoint Point, EQuestState Expected, AActor* Marker)
	{
		TestTrue(TEXT("Переход к точке насосной"), SetStoryChapter2(Player, Point));
		TestTrue(TEXT("Вера уже получила образцы"), Quests->IsQuestTurnedIn(Chapter2Ids::SamplesQuest));
		TestTrue(TEXT("Фотография Веры в КПК"), C->HasNote(StoryNoteIds::VeraPhoto));
		TestEqual(TEXT("Состояние задания насосной"), Chapter2Test::StateOf(Player, LastShift::QuestId), Expected);
		TestEqual(TEXT("Доступное оборудование"), C->GetPumpInteraction(), Marker);
		TestEqual(TEXT("Переход отладки сбрасывает промежуточный запуск"), C->GetPumpStartupSeconds(), 0);
		TestEqual(TEXT("У каждой точки насосной есть баллон и детектор"), C->CountGearInBag(), 2);
		if (Point != EChapter2DebugPoint::PumpInvitation)
		{
			UChapter2Component::FEnv Edge;
			Edge.bNearZone = true;
			C->Step(0.1f, Edge);
			TestTrue(TEXT("На пути к насосной аппарат можно надеть"), C->CanToggleMask());
		}
	};
	CheckPumpStage(EChapter2DebugPoint::PumpRecordingHeard, EQuestState::TurnedIn, nullptr);
	TestTrue(TEXT("Запись сохраняется в КПК"), C->HasNote(LastShift::Recording));
	if (const UContrarySaveGame* Save = Player->LoadOrCreateSaveObject())
	{
		TestTrue(TEXT("Запись и этап сохраняются вместе"), Save->StoryNotes.Contains(LastShift::Recording)
			&& Save->Quests.ContainsByPredicate([](const FQuest& Q){ return Q.QuestId == LastShift::QuestId && Q.State == EQuestState::TurnedIn; }));
	}
	CheckPumpStage(EChapter2DebugPoint::PumpPowerOn, EQuestState::Completed, Radio);
	TestFalse(TEXT("При перемотке запись исчезает из КПК"), C->HasNote(LastShift::Recording));
	TestTrue(TEXT("Герой у радио"), FVector::Dist2D(Player->GetActorLocation(), Radio->GetActorLocation()) < 300);
	CheckPumpStage(EChapter2DebugPoint::PumpPowerOff, EQuestState::Active, Generator);
	TestTrue(TEXT("Герой у генератора"), FVector::Dist2D(Player->GetActorLocation(), Generator->GetActorLocation()) < 300);
	CheckPumpStage(EChapter2DebugPoint::PumpInvitation, EQuestState::NotStarted, nullptr);
	TestEqual(TEXT("Маркер на Вере"), Quests->GetTrackedQuestId(), LastShift::Invitation);
	Vera->OnTalkOpened(Player);
	TestEqual(TEXT("Вера открывает разговор о фотографии"), Vera->GetStage(), EVeraTalkStage::After);
	Vera->HandleTalkPrimary(Player);
	Vera->HandleTalkPrimary(Player);
	Vera->HandleTalkPrimary(Player);
	Vera->OnTalkClosed(Player);
	TestTrue(TEXT("Обычный разговор начинает этап генератора"), C->GetPumpInteraction() == Generator);
	TArray<FContraryDebugTeleportPoint> Points;
	CollectTeleportPoints(World, Points);
	const auto* Entrance = Points.FindByPredicate([](const FContraryDebugTeleportPoint& P){ return P.Label == TEXT("Насосная станция"); });
	if (TestNotNull(TEXT("Кнопка телепорта к насосной"), Entrance))
	{
		TestTrue(TEXT("Телепорт ставит перед воротами"), TeleportPawnNear(Player, Entrance->Location, Entrance->bExact, Entrance->bCheckFloorHeight));
		TestTrue(TEXT("Герой стоит на земле у входа"), FVector::Dist2D(Player->GetActorLocation(), Entrance->Location) < 60 && FMath::Abs(Player->GetActorLocation().Z - Player->GetSimpleCollisionHalfHeight() - 10) < 5);
		TestTrue(TEXT("Отдельный телепорт сохраняет задание"), C->GetPumpInteraction() == Generator);
	}
	// --- Назад к старосте: глава 2 сбрасывается ---
	TestTrue(TEXT("Точка старосты отработала"), SetStoryElderOffersBanditQuest(Player));
	TestFalse(TEXT("Аппарата нет"), C->HasApparatus());
	TestEqual(TEXT("Снаряжения нет"), C->CountGearInBag(), 0);
	TestEqual(TEXT("Образцы не подобраны"), C->GetPickedCount(), 0);
	TestFalse(TEXT("Наёмник не побеждён"), C->IsMercenaryDefeated());
	TestNull(TEXT("Цели «Поговорить с Верой» нет"), Quests->FindQuest(Chapter2Ids::TalkToVeraQuest));

	Chapter2Test::Destroy(World);
	Chapter2Test::DeleteSlot(Slot);
	return true;
}
#endif // CONTRARY_WITH_QA_CHEATS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLastShiftRouteTest, "ContrarySurvivor.LastShift.RouteAndReload", Chapter2TestFlags)
bool FLastShiftRouteTest::RunTest(const FString& Parameters)
{
	const FString Slot = TEXT("QA_LastShift_RouteAndReload");
	const FVector Origin(0, 0, 95);
	UWorld* World = Chapter2Test::Create();
	if (!TestNotNull(TEXT("Test world"), World)) { return false; }
	ON_SCOPE_EXIT { Chapter2Test::Destroy(World); Chapter2Test::DeleteSlot(Slot); };
	ATargetPoint* Generator = Chapter2Test::Spawn<ATargetPoint>(World, Origin + FVector(1000, 0, 0));
	ATargetPoint* Radio = Chapter2Test::Spawn<ATargetPoint>(World, Origin + FVector(1800, 0, 0));
	if (!Generator || !Radio) { AddError(TEXT("Missing station test fixtures")); return false; }
	Generator->Tags.Add(LastShift::Generator);
	Radio->Tags.Add(LastShift::Radio);
	ASaveTestPlayerCharacter* Hero = Chapter2Test::Spawn<ASaveTestPlayerCharacter>(World, Origin);
	AVeraNPC* Vera = Chapter2Test::Spawn<AVeraNPC>(World, Origin + FVector(0,500,0));
	if (!Hero || !Vera) { AddError(TEXT("Missing quest test actors")); return false; }
	Hero->UseTestSaveSlot(Slot);
	UChapter2Component* Chapter = Hero->GetChapter2();
	UQuestComponent* Quests = Hero->GetQuests();
	APlayerController* Controller = Chapter2Test::Spawn<APlayerController>(World, Origin);
	if (!TestNotNull(TEXT("Story controller"), Controller)) { return false; }
	ULocalPlayer* LocalPlayer = NewObject<ULocalPlayer>(GEngine);
	LocalPlayer->PlayerController = Controller;
	Controller->Player = LocalPlayer;
	Controller->Possess(Hero);
	Controller->ClientSetHUD(AContrarySurvivorHUD::StaticClass());
	AContrarySurvivorHUD* HUD = Controller->GetHUD<AContrarySurvivorHUD>();
	if (!TestNotNull(TEXT("Story HUD"), HUD)) { return false; }
	FQuest Laptop, Samples;
	Laptop.QuestId = ContraryQuestIds::DeliverLaptopToScientists;
	Samples.QuestId = Chapter2Ids::SamplesQuest;
	Laptop.State = Samples.State = EQuestState::TurnedIn;
	Quests->RestoreQuests({Laptop, Samples});
	UContrarySaveGame* Legacy = NewObject<UContrarySaveGame>();
	Legacy->bChapter2EndShown = true;
	Legacy->bEndOfStoryShown = true;
	Legacy->Chapter2PickedSamples = {TEXT("Sample1"), TEXT("Sample2"), TEXT("Sample3")};
	TestTrue(TEXT("Old ending flag stored"), Hero->WriteSaveObject(Legacy));
	Chapter->RestoreFromSave(Legacy);
	HUD->NotifyStoryEpilogueFinished();
	TestFalse(TEXT("No new ending on old save before radio"), HUD->IsEpilogueTimerActiveForTest());
	Chapter->SyncStoryState();
	TestNotNull(TEXT("Old save gets the invitation"), Quests->FindQuest(LastShift::Invitation));
	Vera->OnTalkOpened(Hero);
	FNpcTalkView View;
	Vera->BuildTalkView(Hero, View);
	TestEqual(TEXT("Photo leads directly to the question"), View.PrimaryLabel.ToString(), FString(TEXT("Что там случилось?")));
	TestFalse(TEXT("Ask about the missing crates"), Vera->HandleTalkPrimary(Hero));
	TestEqual(TEXT("Cargo stage"), Vera->GetStage(), EVeraTalkStage::MissingCargo);
	TestFalse(TEXT("Ask how to trace the hero"), Vera->HandleTalkPrimary(Hero));
	TestEqual(TEXT("Lead to the radio"), Vera->GetStage(), EVeraTalkStage::RadioLead);
	TestTrue(TEXT("Accept the trip"), Vera->HandleTalkPrimary(Hero));
	TestTrue(TEXT("Vera supplies a tank for the trip"), Chapter->HasApparatus());
	TestEqual(TEXT("Tank and detector stay for the trip"), Chapter->CountGearInBag(), 2);
	AToxicAnomalyZone* SampleZone = Chapter2Test::Spawn<AToxicAnomalyZone>(World, Origin + FVector(10000, 0, 0));
	const FTransform PumpZoneTransform(Origin + FVector(25000, 0, 0));
	UClass* RoadClass = LoadClass<AToxicAnomalyZone>(nullptr, TEXT("/Game/Environment/Chapter2/BP_ToxicAnomalyZone.BP_ToxicAnomalyZone_C"));
	if (!TestNotNull(TEXT("Road lowland blueprint from L_World_C"), RoadClass)) { return false; }
	AToxicAnomalyZone* PumpZone = World->SpawnActorDeferred<AToxicAnomalyZone>(
		RoadClass, PumpZoneTransform, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!SampleZone || !PumpZone) { AddError(TEXT("Missing two toxic zones")); return false; }
	PumpZone->Tags.Add(LastShift::RoadHazard);
	PumpZone->FinishSpawning(PumpZoneTransform);
	Chapter->RefreshSampleActors();
	const auto& RoadFormations = PumpZone->GetSpawnedFormations();
	TestEqual(TEXT("Road respects its own formation count"), RoadFormations.Num(), PumpZone->GetFormationCount());
	if (RoadFormations.IsEmpty() || !RoadFormations[0].IsValid()) { return false; }
	TestEqual(TEXT("Rebuilding the road does not duplicate formations"), PumpZone->SpawnFormationsAtSpots(), 0);
	const float EdgeOffset = PumpZone->GetVolume()->GetScaledBoxExtent().X + UChapter2Settings::Get()->MaskButtonEdgeDistance * 0.5f;
	Hero->SetActorLocation(PumpZone->GetActorLocation() + FVector(EdgeOffset, 0, 0));
	const UChapter2Component::FEnv RoadEdge = Chapter->GatherEnv();
	TestFalse(TEXT("Outside the second toxic volume"), RoadEdge.bInZone);
	TestTrue(TEXT("Approaching the second toxic volume"), RoadEdge.bNearZone);
	const int32 BeepsBeforeApproach = Chapter->GetBeepCount();
	Chapter->Step(0.1f, RoadEdge);
	TestTrue(TEXT("Offer to put on the mask at the edge"), Chapter->CanToggleMask());
	TestTrue(TEXT("Detector wakes at the road lowland after talking to Vera"), Chapter->IsDetectorShown());
	const float EdgeSignal = Chapter->GetSignalStrength();
	TestTrue(TEXT("Approach produces a proximity signal and a beep"), EdgeSignal > 0.0f && Chapter->GetBeepCount() > BeepsBeforeApproach);
	TestEqual(TEXT("Only actual road formations are radar targets"), RoadEdge.SampleLocations.Num(), RoadFormations.Num());
	FVector Nearest;
	if (!TestTrue(TEXT("Road detector offers a real target"), Chapter->GetNearestSampleLocation(Nearest))) { return false; }
	TestTrue(TEXT("Target belongs to the road lowland"), RoadFormations.ContainsByPredicate([&](const TWeakObjectPtr<AAnomalyFormation>& F)
		{ return F.IsValid() && F->GetActorLocation().Equals(Nearest, 1.0); }));
	Hero->SetActorLocation(Nearest + FVector(250,0,0));
	Chapter->Step(0.1f, Chapter->GatherEnv());
	TestTrue(TEXT("Signal strengthens near the formation"), Chapter->GetSignalStrength() > EdgeSignal);
	Hero->SetActorLocation(PumpZone->GetActorLocation() + FVector(PumpZone->GetVolume()->GetScaledBoxExtent().X + UChapter2Settings::Get()->LocatorShowDistance + 100, 0, 0));
	Chapter->Step(0.1f, Chapter->GatherEnv());
	TestFalse(TEXT("Road detector closes on leaving its radius"), Chapter->IsDetectorShown());
	TestEqual(TEXT("Road detector falls silent outside its radius"), Chapter->GetSignalStrength(), 0.0f);
	const int32 OriginalProgress = Chapter->GetSamplesDone();
	for (const TWeakObjectPtr<AAnomalyFormation>& Formation : RoadFormations)
	{
		if (!TestTrue(TEXT("Road formation exists in the world"), Formation.IsValid())) { return false; }
		TestTrue(TEXT("Road formation is collectible after the first quest"), Formation->TryCollect(Hero));
		TestFalse(TEXT("Road formation cannot be collected twice"), Formation->TryCollect(Hero));
	}
	TestEqual(TEXT("Road loot remains in inventory"), Chapter->CountFormationsInBag(), RoadFormations.Num());
	TestEqual(TEXT("Road loot does not change Vera's quest"), Chapter->GetSamplesDone(), OriginalProgress);
	TestTrue(TEXT("Save collected road loot"), Hero->SaveGame());
	TestTrue(TEXT("Continue after collecting road loot"), Hero->LoadGameForContinue());
	Hero->SetActorLocation(PumpZone->GetActorLocation());
	Chapter->Step(0.1f, Chapter->GatherEnv());
	TestEqual(TEXT("Collected road loot survives Continue"), Chapter->CountFormationsInBag(), RoadFormations.Num());
	TestTrue(TEXT("No phantom road signals after Continue"), Chapter->GetLastEnv().SampleLocations.IsEmpty());
	TestFalse(TEXT("Empty road has no detector target"), Chapter->IsDetectorShown());
	Hero->SetActorLocation(Origin);
	TestNull(TEXT("Invitation consumed"), Quests->FindQuest(LastShift::Invitation));
	TestTrue(TEXT("Power first"), Chapter->GetPumpInteraction() == Generator);
	Chapter->UsePumpInteraction(Generator, 300);
	TestTrue(TEXT("Out-of-range interaction ignored"), Chapter->GetPumpInteraction() == Generator);
	Generator->SetActorLocation(Origin);
	Radio->SetActorLocation(Origin);
	const auto AdvancePumpClock = [World](float Seconds)
	{
		++GFrameCounter;
		World->GetTimerManager().Tick(Seconds);
	};
	AdvancePumpClock(0.f);
	Chapter->UsePumpInteraction(Generator, 300);
	TestEqual(TEXT("Seven seconds on the quest tracker"), Chapter->GetPumpStartupSeconds(), 7);
	TestEqual(TEXT("Tracker countdown text"), LastShift::StartupObjective(7).ToString(), FString(TEXT("Запуск генератора — 7 с")));
	TestNull(TEXT("Both switches are locked while starting"), Chapter->GetPumpInteraction());
	AdvancePumpClock(2.f);
	Chapter->UsePumpInteraction(Generator, 300);
	Chapter->UsePumpInteraction(Radio, 300);
	TestEqual(TEXT("Repeated presses do not restart the engine"), Chapter->GetPumpStartupSeconds(), 5);
	TestFalse(TEXT("Radio cannot play early"), Chapter->HasNote(LastShift::Recording));
	TestTrue(TEXT("Save in the middle of startup"), Hero->SaveGame());
	AdvancePumpClock(1.f);
	TestTrue(TEXT("Continue in the middle of startup"), Hero->LoadGameForContinue());
	TestEqual(TEXT("Reload restores remaining time"), Chapter->GetPumpStartupSeconds(), 5);
	AdvancePumpClock(4.99f);
	TestEqual(TEXT("Last second still displayed"), Chapter->GetPumpStartupSeconds(), 1);
	TestNull(TEXT("Radio remains locked until the end"), Chapter->GetPumpInteraction());
	AdvancePumpClock(0.011f);
	TestEqual(TEXT("At seven seconds the countdown disappears"), Chapter->GetPumpStartupSeconds(), 0);
	TestTrue(TEXT("Powered generator hands off to the radio"), Chapter->GetPumpInteraction() == Radio);
	USoundWave* Startup = LoadObject<USoundWave>(nullptr, TEXT("/Game/Audio/Story/PumpGeneratorStartup.PumpGeneratorStartup"));
	TestTrue(TEXT("Generator audio covers the countdown and ends with the radio power cue"), Startup && Startup->Duration >= LastShift::StartupDuration && Startup->Duration < LastShift::StartupDuration + 1.f);
	USoundWave* Idle = LoadObject<USoundWave>(nullptr, TEXT("/Game/Audio/Story/PumpGeneratorIdle.PumpGeneratorIdle"));
	TestTrue(TEXT("Local engine uses a short looping recording"), Idle && Idle->bLooping && Idle->Duration > 3.f && Idle->Duration < 10.f);
	const auto IdleRemaining = [Chapter]()
	{
		UContrarySaveGame* Snapshot = NewObject<UContrarySaveGame>();
		Chapter->WriteToSave(Snapshot);
		return Snapshot->PumpIdleRemaining;
	};
	// A timer scheduled from another timer's callback is pending until the end of that frame.
	TestTrue(TEXT("Engine starts a 90-second run"), FMath::IsNearlyEqual(IdleRemaining(), 90.f, 0.01f));
	TestEqual(TEXT("Engine is silent outside the station"), LastShift::IdleGain(1850.f, 80.f), 0.f);
	TestTrue(TEXT("Engine is audible near the generator and quieter at the end"), LastShift::IdleGain(0.f, 80.f) > LastShift::IdleGain(0.f, 2.f) && LastShift::IdleGain(0.f, 2.f) > 0.f);
	AdvancePumpClock(25.f);
	TestTrue(TEXT("Save mid-quest"), Hero->SaveGame());
	TestTrue(TEXT("Continue mid-quest"), Hero->LoadGameForContinue());
	TestTrue(TEXT("Continue resumes the engine for the remaining time only"), FMath::IsNearlyEqual(IdleRemaining(), 65.f, .01f));
	TestEqual(TEXT("No countdown on HUD while the motor runs"), Chapter->GetPumpStartupSeconds(), 0);
	const FQuest* Pump = Quests->FindQuest(LastShift::QuestId);
	if (!TestNotNull(TEXT("Saved journal contains quest"), Pump)) { return false; }
	TestTrue(TEXT("Map leads to the radio after load"), QuestTargets::FindTargetActor(World, *Pump) == Radio);
	Radio->SetActorLocation(Hero->GetActorLocation());
	Chapter->UsePumpInteraction(Radio, 300);
	TestTrue(TEXT("Radio completes the quest"), Quests->IsQuestTurnedIn(LastShift::QuestId));
	TestTrue(TEXT("Live listening schedules the new ending even if the old ending was shown"), HUD->IsEpilogueTimerActiveForTest());
	TestTrue(TEXT("Clue is in PDA"), Chapter->HasNote(LastShift::Recording));
	TestNull(TEXT("Repeated press cannot repeat quest"), Chapter->GetPumpInteraction());
	TestTrue(TEXT("Save finished quest"), Hero->SaveGame());
	TestTrue(TEXT("Continue finished quest"), Hero->LoadGameForContinue());
	TestTrue(TEXT("PDA clue survives reload"), Chapter->HasNote(LastShift::Recording));
	TestTrue(TEXT("Engine keeps running while the recording is heard"), IdleRemaining() > 0.f);
	AdvancePumpClock(65.01f);
	TestEqual(TEXT("Engine stops after its 90 seconds"), IdleRemaining(), 0.f);
	HUD->ResetEndOfStoryState();
	UContrarySaveGame* Seen = Hero->LoadOrCreateSaveObject();
	Seen->bLastShiftEpilogueShown = true;
	TestTrue(TEXT("New ending shown flag stored"), Hero->WriteSaveObject(Seen));
	HUD->NotifyStoryEpilogueFinished();
	TestFalse(TEXT("New ending does not repeat"), HUD->IsEpilogueTimerActiveForTest());
	USoundWave* Voice = LoadObject<USoundWave>(nullptr, TEXT("/Game/Audio/Story/SychRadio.SychRadio"));
	TestTrue(TEXT("Recorded Russian transmission has audio"), Voice && Voice->Duration > 0.f && Voice->NumChannels > 0 && Voice->GetSampleRateForCurrentPlatform() > 0.f);

	APistol* Gun = Chapter2Test::Spawn<APistol>(World, Origin);
	if (!TestNotNull(TEXT("Pistol"), Gun)) { return false; }
	Hero->EquipWeapon(Gun);
	Gun->DrainReserveAmmo();
	FIntProperty* Clip = FindFProperty<FIntProperty>(AMasterWeapon::StaticClass(), TEXT("CurrentAmmoInClip"));
	if (!TestNotNull(TEXT("Clip field"), Clip)) { return false; }
	Clip->SetPropertyValue_InContainer(Gun, 1);
	Hero->AddAmmoToInventory(4, Gun->GetAmmoType());
	const int32 Reserve = Hero->GetReserveAmmoInInventory(Gun->GetAmmoType());
	Hero->FireCurrentWeapon(Radio);
	const int32 Loaded = FMath::Min(Reserve, Gun->GetMaxAmmoInClip());
	TestEqual(TEXT("Last shot reloads directly from backpack"), Gun->GetCurrentAmmoInClip(), Loaded);
	TestEqual(TEXT("Only matching rounds spent"), Hero->GetReserveAmmoInInventory(Gun->GetAmmoType()), Reserve - Loaded);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS

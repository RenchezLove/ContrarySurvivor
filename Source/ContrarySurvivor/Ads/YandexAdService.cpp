// Fill out your copyright notice in the Description page of Project Settings.

#include "ContrarySurvivor/Ads/YandexAdService.h"
#include "ContrarySurvivor/Ads/ContraryAdSettings.h"
#include "ContrarySurvivor/Analytics/AnalyticsSubsystem.h"
#include "ContrarySurvivor/ContrarySurvivor.h" // LogQA
#include "Containers/Ticker.h"
#include "Engine/GameInstance.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/App.h"
#include "Misc/CoreDelegates.h"
#include "YandexAdsBridge.h"

namespace YandexAdServiceLocal
{
	// Задержки повторного заказа ролика после неудачи: первая, вторая, все последующие.
	// Без них одна пропавшая сеть выключала бы рекламу до конца сессии.
	static constexpr float FirstRetrySeconds = 5.0f;
	static constexpr float SecondRetrySeconds = 15.0f;
	static constexpr float LaterRetrySeconds = 60.0f;

	// Сколько ждать событие о закрытии ролика после возвращения игры на передний план.
	// Страховка от зависшей паузы, если окно рекламы умерло, не позвав ни один обработчик.
	static constexpr float WatchdogSeconds = 4.0f;
}

bool UYandexAdService::ShouldCreateSubsystem(UObject* Outer) const
{
	if (!Super::ShouldCreateSubsystem(Outer))
	{
		return false;
	}

	// Реальный SDK есть только под Android. В редакторе и на десктопе сабсистемы нет,
	// поэтому AdService::Get() возвращает прежнюю заглушку и проверки в редакторе живут.
	return UContraryAdSettings::Get().bAdvertisingEnabled && FYandexAdsBridge::IsSupported();
}

void UYandexAdService::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	AdEventHandle = FYandexAdsBridge::OnAdEvent().AddUObject(this, &UYandexAdService::HandleAdEvent);
	ForegroundHandle = FCoreDelegates::ApplicationHasEnteredForegroundDelegate.AddUObject(
		this, &UYandexAdService::HandleApplicationForeground);

	// Б6: SDK здесь НЕ поднимаем. Согласие передаётся в SDK ровно один раз, при его
	// инициализации, поэтому ждём ответа игрока — его пришлёт UDataConsentSubsystem
	// вызовом ApplyUserConsent (сразу при старте, если игрок отвечал в прошлые запуски,
	// либо после экрана согласия при самом первом запуске).
	UE_LOG(LogQA, Display, TEXT("QA: YANDEX-AD waiting for user consent before SDK init (sdk log=%s)"),
		bEnableSdkLogging ? TEXT("on") : TEXT("off"));
}

void UYandexAdService::ApplyUserConsent(bool bGranted)
{
	if (bInitializeRequested)
	{
		// Игрок передумал уже после запуска. У Яндекса согласие меняется только новой
		// инициализацией SDK, а второй раз её звать нельзя — новое значение вступит в силу
		// со следующего запуска игры. Сохранённое решение к тому моменту уже лежит на диске.
		UE_LOG(LogQA, Display,
			TEXT("QA: YANDEX-AD consent changed to '%s' - applies on next game launch (SDK already initialized)"),
			bGranted ? TEXT("yes") : TEXT("no"));
		return;
	}

	bInitializeRequested = true;
	UE_LOG(LogQA, Display, TEXT("QA: YANDEX-AD init requested (consent=%s, sdk log=%s)"),
		bGranted ? TEXT("yes") : TEXT("no"), bEnableSdkLogging ? TEXT("on") : TEXT("off"));

	FYandexAdsBridge::Initialize(bGranted, bEnableSdkLogging);
}

void UYandexAdService::Deinitialize()
{
	if (AdEventHandle.IsValid())
	{
		FYandexAdsBridge::OnAdEvent().Remove(AdEventHandle);
		AdEventHandle.Reset();
	}
	if (ForegroundHandle.IsValid())
	{
		FCoreDelegates::ApplicationHasEnteredForegroundDelegate.Remove(ForegroundHandle);
		ForegroundHandle.Reset();
	}

	for (const TPair<FString, FTSTicker::FDelegateHandle>& Pair : RetryHandles)
	{
		FTSTicker::RemoveTicker(Pair.Value);
	}
	RetryHandles.Empty();

	if (WatchdogHandle.IsValid())
	{
		FTSTicker::RemoveTicker(WatchdogHandle);
		WatchdogHandle.Reset();
	}

	// Баннер — родное окно Android и вместе с игровым объектом сам не исчезнет.
	if (BannerState.IsRequested())
	{
		FYandexAdsBridge::HideBanner();
		BannerState.Reset();
		ActiveBannerAdUnitId.Reset();
		AdGameArea::Apply(GetGameInstance(), 0.0f);
	}

	Super::Deinitialize();
}

bool UYandexAdService::IsRewardedReady() const
{
	if (!bSdkInitialized || bShowInProgress)
	{
		return false;
	}

	const TArray<FString> Units = GetConfiguredAdUnitIds();
	if (Units.Num() == 0)
	{
		return false;
	}

	// Интерфейс спрашивает про готовность вообще, без указания точки, поэтому отвечаем
	// строго: готовы все настроенные рекламные места. При обычной настройке (одно место
	// на все три точки) это ровно «ролик лежит и ждёт».
	for (const FString& Unit : Units)
	{
		if (!LoadedAdUnitIds.Contains(Unit))
		{
			return false;
		}
	}
	return true;
}

bool UYandexAdService::IsRewardedReadyFor(FName Placement) const
{
	if (!bSdkInitialized || bShowInProgress)
	{
		return false;
	}
	// Готовность одной точки: у неё есть рекламный блок и ролик этого блока уже загружен.
	const FString Unit = GetAdUnitIdForPlacement(Placement);
	return !Unit.IsEmpty() && LoadedAdUnitIds.Contains(Unit);
}

void UYandexAdService::ShowRewarded(FName Placement, FSimpleDelegate OnSuccess, FSimpleDelegate OnFail)
{
	// Один ролик за раз: повторный вызов до закрытия — отказ показа, награды нет.
	if (bShowInProgress)
	{
		UE_LOG(LogQA, Warning, TEXT("QA: YANDEX-AD '%s' rejected - another ad is already showing"),
			*Placement.ToString());
		OnFail.ExecuteIfBound();
		return;
	}

	const FString AdUnitId = GetAdUnitIdForPlacement(Placement);
	if (AdUnitId.IsEmpty())
	{
		UE_LOG(LogQA, Warning, TEXT("QA: YANDEX-AD '%s' rejected - no ad unit id in config"),
			*Placement.ToString());
		OnFail.ExecuteIfBound();
		return;
	}

	if (!LoadedAdUnitIds.Contains(AdUnitId))
	{
		// Сюда попадать не должны: кнопку показывают только при IsRewardedReady() == true.
		UE_LOG(LogQA, Warning, TEXT("QA: YANDEX-AD '%s' rejected - no preloaded ad for unit '%s'"),
			*Placement.ToString(), *AdUnitId);
		RequestLoad(AdUnitId);
		OnFail.ExecuteIfBound();
		return;
	}

	bShowInProgress = true;
	bRewardGranted = false;
	ShowingPlacement = Placement;
	ShowingAdUnitId = AdUnitId;
	PendingSuccess = OnSuccess;
	PendingFail = OnFail;

	// Ролик одноразовый: с этого момента он больше не «готовый».
	LoadedAdUnitIds.Remove(AdUnitId);

	PauseGameForAd();

	UE_LOG(LogQA, Display, TEXT("QA: YANDEX-AD '%s' show requested (unit '%s')"),
		*Placement.ToString(), *AdUnitId);

	FYandexAdsBridge::ShowRewarded(AdUnitId);
}

bool UYandexAdService::IsInterstitialReady(FName Placement) const
{
	if (!bSdkInitialized || bShowInProgress || Placement != AdPlacements::QuestBanditsDone)
	{
		return false;
	}
	return !UContraryAdSettings::Get().AdUnitIdQuestInterstitial.IsEmpty() && LoadedAdUnitIds.Contains(UContraryAdSettings::Get().AdUnitIdQuestInterstitial);
}

void UYandexAdService::ShowInterstitial(FName Placement, FSimpleDelegate OnClosed)
{
	if (!IsInterstitialReady(Placement))
	{
		// Точки показа сами проверяют готовность; сюда попадаем, только если показ успел
		// разгрузиться или уже идёт другая реклама. Игру не задерживаем.
		UE_LOG(LogQA, Display, TEXT("QA: YANDEX-AD interstitial '%s' skipped - not ready"), *Placement.ToString());
		if (bSdkInitialized)
		{
			RequestLoad(UContraryAdSettings::Get().AdUnitIdQuestInterstitial);
		}
		OnClosed.ExecuteIfBound();
		return;
	}

	bShowInProgress = true;
	bShowingInterstitial = true;
	bRewardGranted = false;
	ShowingPlacement = Placement;
	ShowingAdUnitId = UContraryAdSettings::Get().AdUnitIdQuestInterstitial;
	PendingInterstitialClosed = OnClosed;

	// Показ одноразовый: с этого момента он больше не «готовый».
	LoadedAdUnitIds.Remove(ShowingAdUnitId);

	// Пауза и звук — ровно как у ролика.
	PauseGameForAd();

	UE_LOG(LogQA, Display, TEXT("QA: YANDEX-AD interstitial '%s' show requested (unit '%s')"),
		*Placement.ToString(), *ShowingAdUnitId);

	FYandexAdsBridge::ShowInterstitial(ShowingAdUnitId);
}

void UYandexAdService::ShowBanner(FName Placement)
{
	const FString AdUnitId = GetBannerAdUnitId(Placement);
	if (!bSdkInitialized || AdUnitId.IsEmpty())
	{
		// SDK не поднят (игрок ещё не ответил про данные) или место не настроено — баннера
		// нет, экран работает как раньше.
		return;
	}

	// Заказан, но ещё не загружен: места не занимает, игра остаётся на весь экран
	// (прежний баннер другой точки Java-сторона уберёт сама — возвращаем и его место).
	BannerState.OnRequested(Placement);
	ActiveBannerAdUnitId = AdUnitId;
	bBannerShownReported = false;
	AdGameArea::Apply(GetGameInstance(), 0.0f);
	UE_LOG(LogQA, Display, TEXT("QA: YANDEX-AD banner '%s' requested (unit '%s')"),
		*Placement.ToString(), *AdUnitId);

	FYandexAdsBridge::ShowBanner(AdUnitId,
		FMath::Clamp(UContraryAdSettings::Get().BannerMaxHeightFraction, 0.05f, AdGameArea::MaxBannerFraction));
}

void UYandexAdService::HideBanner(FName Placement)
{
	if (!BannerState.OnHidden(Placement))
	{
		return;
	}
	ActiveBannerAdUnitId.Reset();
	FYandexAdsBridge::HideBanner();
	// Игра сразу возвращается на весь экран.
	AdGameArea::Apply(GetGameInstance(), 0.0f);
	UE_LOG(LogQA, Display, TEXT("QA: YANDEX-AD banner '%s' removed"), *Placement.ToString());
}

FString UYandexAdService::GetBannerAdUnitId(FName Placement) const
{
	if (Placement == AdPlacements::BannerDeath)
	{
		return UContraryAdSettings::Get().AdUnitIdBannerDeath;
	}
	if (Placement == AdPlacements::BannerShop)
	{
		return UContraryAdSettings::Get().AdUnitIdBannerShop;
	}
	return FString();
}

bool UYandexAdService::IsInterstitialUnit(const FString& AdUnitId) const
{
	return !AdUnitId.IsEmpty() && AdUnitId == UContraryAdSettings::Get().AdUnitIdQuestInterstitial;
}

void UYandexAdService::HandleAdEvent(const FString& AdUnitId, EYandexAdEvent Event, const FString& Detail)
{
	switch (Event)
	{
	case EYandexAdEvent::Initialized:
	{
		bSdkInitialized = true;
		UE_LOG(LogQA, Display, TEXT("QA: YANDEX-AD sdk initialized (version %s)"), *Detail);

		// Предзагрузка заранее (требование издателя): ролик заказываем сразу, чтобы к
		// моменту смерти или открытия магазина он уже лежал готовым.
		for (const FString& Unit : GetConfiguredAdUnitIds())
		{
			RequestLoad(Unit);
		}
		// Полноэкранный показ без награды — тоже заранее (пустой идентификатор — точки нет).
		RequestLoad(UContraryAdSettings::Get().AdUnitIdQuestInterstitial);
		break;
	}

	case EYandexAdEvent::BannerLoaded:
	case EYandexAdEvent::BannerLoadFailed:
	{
		// Событие баннера, который уже убрали или заменили, не интересно.
		if (!BannerState.IsRequested() || AdUnitId != ActiveBannerAdUnitId)
		{
			break;
		}
		const FName BannerPlacement = BannerState.GetPlacement();
		bool bLoaded = (Event == EYandexAdEvent::BannerLoaded);
		if (bLoaded)
		{
			// Detail — фактическая высота баннера долей высоты окна. Игра освобождает под
			// него ровно столько; событие приходит повторно, если высота изменилась.
			bLoaded = BannerState.OnLoaded(FCString::Atof(*Detail));
		}
		if (!bLoaded)
		{
			BannerState.OnLoadFailed();
		}
		AdGameArea::Apply(GetGameInstance(), BannerState.GetHeightFraction());

		UE_LOG(LogQA, Display, TEXT("QA: YANDEX-AD banner '%s' %s %s"), *BannerPlacement.ToString(),
			bLoaded ? TEXT("shown, height") : TEXT("failed -"), *Detail);
		if (!bLoaded || !bBannerShownReported)
		{
			bBannerShownReported = bLoaded;
			if (UAnalyticsSubsystem* Analytics = UAnalyticsSubsystem::Get(this))
			{
				Analytics->RecordAdStage(PlacementToAnalyticsPoint(BannerPlacement),
					bLoaded ? TEXT("shown") : TEXT("failed"));
			}
		}
		break;
	}

	case EYandexAdEvent::Loaded:
	{
		LoadedAdUnitIds.Add(AdUnitId);
		LoadFailureCounts.Remove(AdUnitId);
		CancelRetry(AdUnitId);
		UE_LOG(LogQA, Display, TEXT("QA: YANDEX-AD loaded (unit '%s')"), *AdUnitId);
		break;
	}

	case EYandexAdEvent::LoadFailed:
	{
		LoadedAdUnitIds.Remove(AdUnitId);
		int32& Failures = LoadFailureCounts.FindOrAdd(AdUnitId);
		++Failures;
		UE_LOG(LogQA, Warning, TEXT("QA: YANDEX-AD load failed (unit '%s', attempt %d) - %s"),
			*AdUnitId, Failures, *Detail);
		ScheduleRetry(AdUnitId);
		break;
	}

	case EYandexAdEvent::Shown:
	{
		UE_LOG(LogQA, Display, TEXT("QA: YANDEX-AD shown (unit '%s')"), *AdUnitId);
		break;
	}

	case EYandexAdEvent::Rewarded:
	{
		// Награду фиксируем, но делегат зовём только после закрытия окна ролика.
		bRewardGranted = true;
		UE_LOG(LogQA, Display, TEXT("QA: YANDEX-AD rewarded (unit '%s') - %s"), *AdUnitId, *Detail);
		break;
	}

	case EYandexAdEvent::Dismissed:
	{
		// Досмотрел до конца — награда есть. Закрыл раньше — награды нет.
		FinishShow(bRewardGranted, bRewardGranted ? TEXT("completed") : TEXT("dismissed"));
		break;
	}

	case EYandexAdEvent::ShowFailed:
	{
		// Осознанное требование издателя: техническая ошибка сети или SDK — награду выдаём.
		UE_LOG(LogQA, Warning, TEXT("QA: YANDEX-AD show failed (unit '%s') - %s, reward granted anyway"),
			*AdUnitId, *Detail);
		if (UAnalyticsSubsystem* Analytics = UAnalyticsSubsystem::Get(this))
		{
			Analytics->RecordAdStage(PlacementToAnalyticsPoint(ShowingPlacement), TEXT("failed"));
		}
		FinishShow(/*bGrantReward=*/true, TEXT("show failed"));
		break;
	}

	case EYandexAdEvent::NoAdToShow:
	{
		// Показ заказали, а ролика нет. Это ошибка нашей логики, а не сбой сети,
		// поэтому награду НЕ выдаём.
		UE_LOG(LogQA, Warning, TEXT("QA: YANDEX-AD nothing to show (unit '%s') - %s"), *AdUnitId, *Detail);
		FinishShow(/*bGrantReward=*/false, TEXT("no ad"));
		break;
	}

	default:
		break;
	}
}

void UYandexAdService::HandleApplicationForeground()
{
	// Игра вернулась на передний план. Если показ всё ещё числится идущим, ждём событие
	// закрытия совсем недолго — иначе снимаем паузу сами, чтобы игра не осталась висеть.
	if (!bShowInProgress || WatchdogHandle.IsValid())
	{
		return;
	}

	TWeakObjectPtr<UYandexAdService> WeakThis(this);
	WatchdogHandle = FTSTicker::GetCoreTicker().AddTicker(TEXT("YandexAdWatchdog"),
		YandexAdServiceLocal::WatchdogSeconds,
		[WeakThis](float) -> bool
		{
			if (UYandexAdService* Self = WeakThis.Get())
			{
				Self->WatchdogHandle.Reset();
				if (Self->bShowInProgress)
				{
					UE_LOG(LogQA, Warning, TEXT("QA: YANDEX-AD no close event after returning to game - releasing pause"));
					if (UAnalyticsSubsystem* Analytics = UAnalyticsSubsystem::Get(Self))
					{
						Analytics->RecordAdStage(PlacementToAnalyticsPoint(Self->ShowingPlacement), TEXT("failed"));
					}
					// Считаем это технической ошибкой — по правилу издателя награда выдаётся.
					Self->FinishShow(/*bGrantReward=*/true, TEXT("watchdog"));
				}
			}
			return false;
		});
}

void UYandexAdService::FinishShow(bool bGrantReward, const TCHAR* Reason)
{
	if (!bShowInProgress)
	{
		return;
	}
	bShowInProgress = false;

	if (WatchdogHandle.IsValid())
	{
		FTSTicker::RemoveTicker(WatchdogHandle);
		WatchdogHandle.Reset();
	}

	RestoreGameAfterAd();

	const FString FinishedUnit = ShowingAdUnitId;
	const FName FinishedPlacement = ShowingPlacement;
	const bool bWasInterstitial = bShowingInterstitial;
	ShowingAdUnitId.Reset();
	ShowingPlacement = NAME_None;
	bRewardGranted = false;
	bShowingInterstitial = false;

	FSimpleDelegate InterstitialClosed = PendingInterstitialClosed;
	PendingInterstitialClosed.Unbind();

	// Метка «игрок только что смотрел ролик с наградой» — по ней полноэкранный показ без
	// награды пропускается (досмотрен ролик или закрыт — не важно, рекламу он видел).
	if (!bWasInterstitial)
	{
		LastRewardedShowUtc = FDateTime::UtcNow();
	}

	UE_LOG(LogQA, Display, TEXT("QA: YANDEX-AD '%s' finished (%s), reward=%s"),
		*FinishedPlacement.ToString(), Reason, bGrantReward ? TEXT("yes") : TEXT("no"));

	FSimpleDelegate Success = PendingSuccess;
	FSimpleDelegate Fail = PendingFail;
	PendingSuccess.Unbind();
	PendingFail.Unbind();

	// Следующий ролик заказываем заранее, ещё до обработчика результата: обработчик
	// успеха может открыть новый экран и тут же спросить готовность.
	if (!FinishedUnit.IsEmpty())
	{
		RequestLoad(FinishedUnit);
	}

	// Делегат зовём последним — он может привести к новому показу.
	if (bWasInterstitial)
	{
		// Награды у полноэкранного показа нет: любой исход для игры — просто «закрылся».
		InterstitialClosed.ExecuteIfBound();
	}
	else if (bGrantReward)
	{
		Success.ExecuteIfBound();
	}
	else
	{
		Fail.ExecuteIfBound();
	}
}

void UYandexAdService::PauseGameForAd()
{
	UGameInstance* GI = GetGameInstance();
	APlayerController* PC = GI ? GI->GetFirstLocalPlayerController() : nullptr;

	bWasPausedBefore = PC ? UGameplayStatics::IsGamePaused(PC) : false;
	if (PC && !bWasPausedBefore)
	{
		UGameplayStatics::SetGamePaused(PC, true);
	}

	// Звук глушим общим множителем громкости приложения и возвращаем прежнее значение
	// после ролика (движок сам приглушает звук при уходе в фон, но полагаться только на
	// это нельзя: окно рекламы не всегда уводит игру в фон).
	VolumeBeforeAd = FApp::GetVolumeMultiplier();
	FApp::SetVolumeMultiplier(0.0f);
}

void UYandexAdService::RestoreGameAfterAd()
{
	FApp::SetVolumeMultiplier(VolumeBeforeAd);

	UGameInstance* GI = GetGameInstance();
	APlayerController* PC = GI ? GI->GetFirstLocalPlayerController() : nullptr;
	if (PC && !bWasPausedBefore)
	{
		UGameplayStatics::SetGamePaused(PC, false);
	}
}

FString UYandexAdService::GetAdUnitIdForPlacement(FName Placement) const
{
	if (Placement == AdPlacements::DeathBackpack && !AdUnitIdDeathBackpack.IsEmpty())
	{
		return AdUnitIdDeathBackpack;
	}
	if (Placement == AdPlacements::ShopSellBonus && !AdUnitIdShopSellBonus.IsEmpty())
	{
		return AdUnitIdShopSellBonus;
	}
	if (Placement == AdPlacements::DailyDouble && !AdUnitIdDailyDouble.IsEmpty())
	{
		return AdUnitIdDailyDouble;
	}
	if (Placement == AdPlacements::SupportAuthor && !AdUnitIdSupportAuthor.IsEmpty())
	{
		return AdUnitIdSupportAuthor;
	}
	if (Placement == AdPlacements::ScientistHelmet)
	{
		// Общий идентификатор сюда НЕ подставляется: в боевом конфиге он демонстрационный
		// (издатель запретил один блок на несколько точек). Нет своего блока — точка не готова.
		return AdUnitIdScientistHelmet;
	}
	return RewardedAdUnitId;
}

TArray<FString> UYandexAdService::GetConfiguredAdUnitIds() const
{
	TArray<FString> Units;
	const FName AllPlacements[] = { AdPlacements::DeathBackpack, AdPlacements::ShopSellBonus,
		AdPlacements::DailyDouble, AdPlacements::SupportAuthor };
	for (const FName& Placement : AllPlacements)
	{
		const FString Unit = GetAdUnitIdForPlacement(Placement);
		if (!Unit.IsEmpty())
		{
			Units.AddUnique(Unit);
		}
	}
	// Учёный со шлемом: блок грузится заранее только если он задан в конфиге (см. выше).
	if (!AdUnitIdScientistHelmet.IsEmpty())
	{
		Units.AddUnique(AdUnitIdScientistHelmet);
	}
	return Units;
}

void UYandexAdService::RequestLoad(const FString& AdUnitId)
{
	if (AdUnitId.IsEmpty() || LoadedAdUnitIds.Contains(AdUnitId))
	{
		return;
	}
	if (IsInterstitialUnit(AdUnitId))
	{
		FYandexAdsBridge::LoadInterstitial(AdUnitId);
		return;
	}
	FYandexAdsBridge::LoadRewarded(AdUnitId);
}

void UYandexAdService::ScheduleRetry(const FString& AdUnitId)
{
	CancelRetry(AdUnitId);

	const int32 Failures = LoadFailureCounts.FindRef(AdUnitId);
	float Delay = YandexAdServiceLocal::LaterRetrySeconds;
	if (Failures <= 1)
	{
		Delay = YandexAdServiceLocal::FirstRetrySeconds;
	}
	else if (Failures == 2)
	{
		Delay = YandexAdServiceLocal::SecondRetrySeconds;
	}

	TWeakObjectPtr<UYandexAdService> WeakThis(this);
	const FString Unit = AdUnitId;
	const FTSTicker::FDelegateHandle Handle = FTSTicker::GetCoreTicker().AddTicker(TEXT("YandexAdRetry"), Delay,
		[WeakThis, Unit](float) -> bool
		{
			if (UYandexAdService* Self = WeakThis.Get())
			{
				Self->RetryHandles.Remove(Unit);
				Self->RequestLoad(Unit);
			}
			return false;
		});
	RetryHandles.Add(AdUnitId, Handle);
}

void UYandexAdService::CancelRetry(const FString& AdUnitId)
{
	if (const FTSTicker::FDelegateHandle* Handle = RetryHandles.Find(AdUnitId))
	{
		FTSTicker::RemoveTicker(*Handle);
		RetryHandles.Remove(AdUnitId);
	}
}

FString UYandexAdService::PlacementToAnalyticsPoint(FName Placement)
{
	// Имена точек берутся из таблицы соответствия в шапке AnalyticsSubsystem.h.
	if (Placement == AdPlacements::DeathBackpack)
	{
		return TEXT("backpack");
	}
	if (Placement == AdPlacements::ShopSellBonus)
	{
		return TEXT("shop");
	}
	if (Placement == AdPlacements::DailyDouble)
	{
		return TEXT("daily");
	}
	if (Placement == AdPlacements::SupportAuthor)
	{
		return TEXT("support");
	}
	if (Placement == AdPlacements::QuestBanditsDone)
	{
		return TEXT("quest_bandits");
	}
	if (Placement == AdPlacements::BannerDeath)
	{
		return TEXT("banner_death");
	}
	if (Placement == AdPlacements::BannerShop)
	{
		return TEXT("banner_shop");
	}
	if (Placement == AdPlacements::ScientistHelmet)
	{
		return TEXT("scientist_helmet");
	}
	return TEXT("unknown");
}

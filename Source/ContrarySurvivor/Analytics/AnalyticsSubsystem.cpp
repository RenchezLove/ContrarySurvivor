// Fill out your copyright notice in the Description page of Project Settings.

#include "ContrarySurvivor/Analytics/AnalyticsSubsystem.h"
#include "ContrarySurvivor/Analytics/AnalyticsProfileSave.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Engine/World.h"
#include "Engine/GameInstance.h"

#if WITH_GAMEANALYTICS
#include "GameAnalytics.h" // официальный плагин GameAnalytics (Plugins/GameAnalytics, ADR-038)
#endif

#if defined(CONTRARY_MYTRACKER_SDK_KEY)
#include "Android/AndroidJavaEnv.h"

namespace
{
jmethodID FindActivityMethod(JNIEnv* Env, jobject Activity, const char* Name, const char* Signature)
{
	if (!Env || !Activity)
	{
		return nullptr;
	}
	FScopedJavaObject<jclass> ActivityClass(Env, Env->GetObjectClass(Activity));
	const jmethodID Method = Env->GetMethodID(*ActivityClass, Name, Signature);
	AndroidJavaEnv::CheckJavaException();
	return Method;
}

bool StartMyTracker()
{
	JNIEnv* Env = AndroidJavaEnv::GetJavaEnv();
	jobject Activity = AndroidJavaEnv::GetGameActivityThis();
	const jmethodID Method = FindActivityMethod(Env, Activity, "startContraryMyTracker", "(Ljava/lang/String;)V");
	if (!Method)
	{
		return false;
	}
	auto Key = FJavaHelper::ToJavaString(Env, TEXT(CONTRARY_MYTRACKER_SDK_KEY));
	Env->CallVoidMethod(Activity, Method, *Key);
	return !AndroidJavaEnv::CheckJavaException();
}

void TrackMyTrackerEvent(const FString& EventId, float Value, bool bWithValue)
{
	JNIEnv* Env = AndroidJavaEnv::GetJavaEnv();
	jobject Activity = AndroidJavaEnv::GetGameActivityThis();
	static const jmethodID Method = FindActivityMethod(Env, Activity, "trackContraryMyTrackerEvent", "(Ljava/lang/String;FZ)V");
	if (Env && Activity && Method)
	{
		auto Name = FJavaHelper::ToJavaString(Env, EventId);
		Env->CallVoidMethod(Activity, Method, *Name, static_cast<jfloat>(Value), static_cast<jboolean>(bWithValue));
		AndroidJavaEnv::CheckJavaException();
	}
}
}
#endif

void UAnalyticsSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

#if WITH_GAMEANALYTICS
	ResolveKeys();
#endif

#if WITH_GAMEANALYTICS || defined(CONTRARY_MYTRACKER_SDK_KEY)
	// Б6: до ответа игрока на экране согласия SDK не поднимаем и НИЧЕГО не отправляем —
	// согласие за игрока не ставится (условие издателя по РИ-30). Ответ придёт от
	// UDataConsentSubsystem вызовом SetDataConsent.
	const EDataConsentState Consent = GetStoredConsentState();
	if (Consent == EDataConsentState::Accepted)
	{
		StartSdkAndEnable();
	}
	else
	{
		UE_LOG(LogTemp, Display, TEXT("Analytics: статистика ждёт согласия игрока (сохранённый ответ: %s)"),
			Consent == EDataConsentState::Declined ? TEXT("отказ") : TEXT("ещё не спрашивали"));
	}
#else
	UE_LOG(LogTemp, Display, TEXT("Analytics: built without an analytics provider"));
#endif
}

bool UAnalyticsSubsystem::ResolveKeys()
{
	// Ключи (ADR-013: репо публичный, значений в исходниках нет). Сначала вшитые компилятором —
	// это единственный источник, который доезжает до собранной игры на телефоне (Б4); если
	// сборка делалась без папки ключей, откатываемся на прежнее чтение файлов с диска.
	FString KeySource;

#if CONTRARY_GA_KEYS_COMPILED_IN
	ResolvedGameKey = TEXT(CONTRARY_GA_GAME_KEY);
	ResolvedSecretKey = TEXT(CONTRARY_GA_SECRET_KEY);
	KeySource = TEXT("вшиты в сборку на этапе компиляции");
#endif

	if (ResolvedGameKey.IsEmpty() || ResolvedSecretKey.IsEmpty())
	{
		const FString GameKeyPath = FPaths::Combine(KeysFolder, TEXT("GameKey.txt"));
		const FString SecretKeyPath = FPaths::Combine(KeysFolder, TEXT("SecretKey.txt"));
		FFileHelper::LoadFileToString(ResolvedGameKey, *GameKeyPath);
		FFileHelper::LoadFileToString(ResolvedSecretKey, *SecretKeyPath);
		ResolvedGameKey.TrimStartAndEndInline();
		ResolvedSecretKey.TrimStartAndEndInline();
		KeySource = FString::Printf(TEXT("прочитаны из файлов папки '%s'"), *KeysFolder);
	}

	if (ResolvedGameKey.IsEmpty() || ResolvedSecretKey.IsEmpty())
	{
		UE_LOG(LogTemp, Warning,
			TEXT("Analytics: КЛЮЧИ НЕ НАЙДЕНЫ - в сборку не вшиты (CONTRARY_GA_KEYS_COMPILED_IN=%d) и файлов GameKey.txt/SecretKey.txt нет в '%s'. Аналитика выключена, события не отправляются."),
			static_cast<int32>(CONTRARY_GA_KEYS_COMPILED_IN), *KeysFolder);
		ResolvedGameKey.Reset();
		ResolvedSecretKey.Reset();
		return false;
	}

	// Значения ключей в журнал НЕ выводим никогда — только источник и длины (диагностика формата).
	UE_LOG(LogTemp, Display, TEXT("Analytics: ключи найдены (%s), длины %d/%d символов."),
		*KeySource, ResolvedGameKey.Len(), ResolvedSecretKey.Len());
	return true;
}

void UAnalyticsSubsystem::StartSdkAndEnable()
{
#if defined(CONTRARY_MYTRACKER_SDK_KEY)
	if (!bMyTrackerEnabled)
	{
		bMyTrackerEnabled = StartMyTracker();
		UE_LOG(LogTemp, Display, TEXT("Analytics: MyTracker initialized=%d"), bMyTrackerEnabled);
	}
#endif

#if WITH_GAMEANALYTICS
	// GA-синглтон живёт на процесс: повторный Initialize (второй PIE-запуск в той же сессии
	// редактора) SDK не нужен — просто включаем отправку у уже настроенного инстанса.
	static bool bSDKInitializedThisProcess = false;
	UGameAnalytics* GA = ResolvedGameKey.IsEmpty() ? nullptr : UGameAnalytics::GetInstance();
	if (GA)
	{
		if (!bSDKInitializedThisProcess)
		{
			UE_LOG(LogTemp, Display, TEXT("Analytics: initializing GameAnalytics"));
			GA->ConfigureAutoDetectAppVersion(true);
			GA->Initialize(ResolvedGameKey, ResolvedSecretKey); // старт сессии SDK делает сам
			bSDKInitializedThisProcess = true;
		}
		bGameAnalyticsEnabled = true;
	}
#endif

	bEnabled = bGameAnalyticsEnabled || bMyTrackerEnabled;
	if (bEnabled)
	{
		RecordFirstLaunchIfNeeded();
	}
}

EDataConsentState UAnalyticsSubsystem::GetStoredConsentState()
{
	const UAnalyticsProfileSave* Save = LoadOrCreateProfileSave();
	return Save ? Save->ConsentState : EDataConsentState::Unknown;
}

void UAnalyticsSubsystem::SetDataConsent(bool bGranted)
{
	UAnalyticsProfileSave* Save = LoadOrCreateProfileSave();
	if (Save)
	{
		Save->ConsentState = bGranted ? EDataConsentState::Accepted : EDataConsentState::Declined;
		WriteProfileSave(Save);
	}

	if (bGranted)
	{
		StartSdkAndEnable();
		UE_LOG(LogTemp, Display, TEXT("Analytics: игрок дал согласие - статистика включена"));
	}
	else
	{
		// Уже поднятый SDK погасить нельзя, но отправку прекращаем немедленно: все события
		// проходят через SendDesignEvent, а он смотрит на этот признак.
		bEnabled = false;
		UE_LOG(LogTemp, Display, TEXT("Analytics: игрок отказал - статистика ничего не отправляет"));
	}
}

UAnalyticsSubsystem* UAnalyticsSubsystem::Get(const UObject* WorldContextObject)
{
	const UWorld* World = WorldContextObject ? WorldContextObject->GetWorld() : nullptr;
	const UGameInstance* GI = World ? World->GetGameInstance() : nullptr;
	return GI ? GI->GetSubsystem<UAnalyticsSubsystem>() : nullptr;
}

FString UAnalyticsSubsystem::MakePlayerDeathEventId(const FString& KillerType)
{
	// Кто убил едет третьей частью имени и чистится тем же правилом, что остальные части
	// (GameAnalytics принимает только латиницу, цифры и немного знаков; пусто -> unknown).
	return FString::Printf(TEXT("player:death:%s"), *SanitizeEventPart(KillerType));
}

void UAnalyticsSubsystem::RecordPlayerDeath(const FString& KillerType)
{
	SendDesignEvent(MakePlayerDeathEventId(KillerType));
}

FString UAnalyticsSubsystem::MakeQuestOfferedEventId(FName QuestId)
{
	return FString::Printf(TEXT("quest:offered:%s"), *SanitizeEventPart(QuestId.ToString()));
}

void UAnalyticsSubsystem::RecordQuestOffered(FName QuestId)
{
	SendDesignEvent(MakeQuestOfferedEventId(QuestId));
}

void UAnalyticsSubsystem::RecordQuestAccepted(FName QuestId)
{
	SendDesignEvent(FString::Printf(TEXT("quest:accept:%s"), *SanitizeEventPart(QuestId.ToString())));
}

void UAnalyticsSubsystem::RecordQuestTurnedIn(FName QuestId)
{
	SendDesignEvent(FString::Printf(TEXT("quest:turnin:%s"), *SanitizeEventPart(QuestId.ToString())));
}

void UAnalyticsSubsystem::RecordQuestStep(FName QuestId, const FString& StepId)
{
	SendDesignEvent(MakeQuestStepEventId(QuestId, StepId));
}

FString UAnalyticsSubsystem::MakeQuestStepEventId(FName QuestId, const FString& StepId)
{
	return FString::Printf(TEXT("quest:step:%s:%s"), *SanitizeEventPart(QuestId.ToString()), *SanitizeEventPart(StepId));
}

void UAnalyticsSubsystem::RecordPurchase(const FString& ItemName, float TotalPrice)
{
	SendDesignEvent(FString::Printf(TEXT("shop:buy:%s"), *SanitizeEventPart(ItemName)),
		TotalPrice, /*bWithValue=*/true);
}

void UAnalyticsSubsystem::RecordEnemyKill(const FString& EnemyType)
{
	SendDesignEvent(FString::Printf(TEXT("combat:kill:%s"), *SanitizeEventPart(EnemyType)));
}

void UAnalyticsSubsystem::RecordDailyLogin(int32 StreakDay)
{
	SendDesignEvent(TEXT("retention:daily_login"), static_cast<float>(StreakDay), /*bWithValue=*/true);
}

void UAnalyticsSubsystem::RecordAdStage(const FString& Point, const FString& Stage,
	float Value, bool bWithValue)
{
	SendDesignEvent(FString::Printf(TEXT("ad:%s:%s"),
		*SanitizeEventPart(Point), *SanitizeEventPart(Stage)), Value, bWithValue);
}

void UAnalyticsSubsystem::RecordAdNotShown(const FString& Point, const FString& Reason)
{
	SendDesignEvent(FString::Printf(TEXT("ad:%s:not_shown:%s"),
		*SanitizeEventPart(Point), *SanitizeEventPart(Reason)));
}

// --- Окно «Поддержать автора» (задание издателя, решение Рината 11.08.2026) ---

FString UAnalyticsSubsystem::MakeSupportWindowOpenedEventId(const FString& Source)
{
	return FString::Printf(TEXT("support:window_opened:%s"), *SanitizeEventPart(Source));
}

FString UAnalyticsSubsystem::MakeSupportAdStartedEventId()
{
	return TEXT("support:ad_started");
}

FString UAnalyticsSubsystem::MakeSupportAdCompletedEventId()
{
	return TEXT("support:ad_completed");
}

FString UAnalyticsSubsystem::MakeSupportLinkOpenedEventId()
{
	return TEXT("support:link_opened");
}

void UAnalyticsSubsystem::RecordSupportWindowOpened(const FString& Source)
{
	SendDesignEvent(MakeSupportWindowOpenedEventId(Source));
}

void UAnalyticsSubsystem::RecordSupportAdStarted()
{
	SendDesignEvent(MakeSupportAdStartedEventId());
}

void UAnalyticsSubsystem::RecordSupportAdCompleted()
{
	SendDesignEvent(MakeSupportAdCompletedEventId());
}

void UAnalyticsSubsystem::RecordSupportLinkOpened()
{
	SendDesignEvent(MakeSupportLinkOpenedEventId());
}

FString UAnalyticsSubsystem::MakePdaOpenedEventId()
{
	return TEXT("pda:opened");
}

void UAnalyticsSubsystem::RecordPdaOpened()
{
	SendDesignEvent(MakePdaOpenedEventId());
}

// --- Сводное ТЗ издателя 13.08 (задача 3): предложение ролика и отказ от него ---

FString UAnalyticsSubsystem::MakeSupportAdOfferedEventId()
{
	return TEXT("support:ad_offered");
}

FString UAnalyticsSubsystem::MakeSupportAdNotShownEventId(const FString& Reason)
{
	return FString::Printf(TEXT("support:ad_not_shown:%s"), *SanitizeEventPart(Reason));
}

FString UAnalyticsSubsystem::MakeSupportAdDismissedEventId()
{
	return TEXT("support:ad_dismissed");
}

FString UAnalyticsSubsystem::MakeSupportAdOfferEventId(bool bAdReady)
{
	// Ролик готов — предложили; не готов — единственная возможная причина «нечего показывать»
	// (порог времени к этой точке не применяется по условию задания об окне поддержки).
	return bAdReady ? MakeSupportAdOfferedEventId()
		: MakeSupportAdNotShownEventId(SupportAdReasonNoAd());
}

void UAnalyticsSubsystem::RecordSupportAdOffer(bool bAdReady)
{
	SendDesignEvent(MakeSupportAdOfferEventId(bAdReady));
}

void UAnalyticsSubsystem::RecordSupportAdDismissed()
{
	SendDesignEvent(MakeSupportAdDismissedEventId());
}

void UAnalyticsSubsystem::RecordShopSellCompleted(float Amount)
{
	SendDesignEvent(TEXT("shop:sell_completed"), Amount, /*bWithValue=*/true);
}

void UAnalyticsSubsystem::RecordDailyRewardClaimed(int32 StreakDay)
{
	SendDesignEvent(TEXT("retention:daily_reward_claimed"),
		static_cast<float>(StreakDay), /*bWithValue=*/true);
}

void UAnalyticsSubsystem::RecordTutorialStep(const FString& StepId, int32 StepIndex)
{
	if (!bEnabled)
	{
		return; // без ключей/плагина ни события, ни записи служебного слота
	}

	const FString SafeStepId = SanitizeEventPart(StepId);
	UAnalyticsProfileSave* Save = LoadOrCreateProfileSave();
	if (!Save || !Save->MarkTutorialStepReported(SafeStepId))
	{
		return; // этот шаг за текущую установку игры уже отправляли
	}

	SendDesignEvent(MakeTutorialStepEventId(SafeStepId), static_cast<float>(StepIndex), /*bWithValue=*/true);
	WriteProfileSave(Save);
	UE_LOG(LogTemp, Log, TEXT("Analytics: шаг обучения '%s' (номер %d) отправлен впервые за установку"),
		*SafeStepId, StepIndex);
}

void UAnalyticsSubsystem::RecordTutorialCompleted(int32 TotalSteps)
{
	if (!bEnabled)
	{
		return;
	}

	UAnalyticsProfileSave* Save = LoadOrCreateProfileSave();
	if (!Save || !Save->MarkTutorialCompletedReported())
	{
		return; // завершение обучения за эту установку уже отправляли
	}

	SendDesignEvent(MakeTutorialCompletedEventId(), static_cast<float>(TotalSteps), /*bWithValue=*/true);
	WriteProfileSave(Save);
	UE_LOG(LogTemp, Log, TEXT("Analytics: обучение пройдено целиком (%d шагов) - событие отправлено"),
		TotalSteps);
}

bool UAnalyticsSubsystem::MarkLaunchAndCheckWasLaunchedBefore()
{
	UAnalyticsProfileSave* Save = LoadOrCreateProfileSave();
	if (!Save)
	{
		// Память на установку не читается (крайний случай) — считаем запуск повторным:
		// лишнее меню безобиднее, чем пропуск меню у игрока со стажем.
		return true;
	}
	if (Save->MarkGameLaunched())
	{
		WriteProfileSave(Save);
		return false; // самый первый запуск после установки
	}
	return true;
}

void UAnalyticsSubsystem::RecordFirstLaunchIfNeeded()
{
	UAnalyticsProfileSave* Save = LoadOrCreateProfileSave();
	if (!Save || !Save->MarkFirstLaunchReported())
	{
		return; // игра на этом устройстве уже запускалась
	}

	SendDesignEvent(MakeFirstLaunchEventId());
	WriteProfileSave(Save);
	UE_LOG(LogTemp, Display, TEXT("Analytics: первый запуск игры на устройстве - отправлено '%s'"),
		*MakeFirstLaunchEventId());
}

FString UAnalyticsSubsystem::MakeFirstLaunchEventId()
{
	return TEXT("app:first_launch");
}

FString UAnalyticsSubsystem::MakeTutorialStepEventId(const FString& StepId)
{
	return FString::Printf(TEXT("tutorial:step:%s"), *SanitizeEventPart(StepId));
}

FString UAnalyticsSubsystem::MakeTutorialCompletedEventId()
{
	return TEXT("tutorial:completed");
}

bool UAnalyticsSubsystem::AreKeysCompiledIn()
{
#if CONTRARY_GA_KEYS_COMPILED_IN
	return true;
#else
	return false;
#endif
}

int32 UAnalyticsSubsystem::GetCompiledGameKeyLength()
{
#if CONTRARY_GA_KEYS_COMPILED_IN
	return FCString::Strlen(TEXT(CONTRARY_GA_GAME_KEY));
#else
	return 0;
#endif
}

int32 UAnalyticsSubsystem::GetCompiledSecretKeyLength()
{
#if CONTRARY_GA_KEYS_COMPILED_IN
	return FCString::Strlen(TEXT(CONTRARY_GA_SECRET_KEY));
#else
	return 0;
#endif
}

int32 UAnalyticsSubsystem::CountAdBannerScreenOpen(bool bShopScreen)
{
	UAnalyticsProfileSave* Save = LoadOrCreateProfileSave();
	if (!Save)
	{
		return 0; // памяти нет — считаем «открытий ещё не было», баннер не покажется
	}
	const int32 OpenNumber = Save->CountAdBannerScreenOpen(bShopScreen);
	WriteProfileSave(Save);
	return OpenNumber;
}

UAnalyticsProfileSave* UAnalyticsSubsystem::LoadOrCreateProfileSave()
{
	if (!ProfileSave)
	{
		ProfileSave = UAnalyticsProfileSave::LoadOrCreate();
	}
	return ProfileSave;
}

void UAnalyticsSubsystem::WriteProfileSave(UAnalyticsProfileSave* Save)
{
	if (Save && !UAnalyticsProfileSave::Write(Save))
	{
		UE_LOG(LogTemp, Warning, TEXT("Analytics: не удалось записать служебный слот '%s'"),
			UAnalyticsProfileSave::GetSlotName());
	}
}

void UAnalyticsSubsystem::SendDesignEvent(const FString& EventId, float Value, bool bWithValue)
{
	if (!bEnabled)
	{
		return; // тихо: без ключей/плагина события не отправляются и не спамят лог
	}
#if defined(CONTRARY_MYTRACKER_SDK_KEY)
	if (bMyTrackerEnabled)
	{
		TrackMyTrackerEvent(EventId, Value, bWithValue);
	}
#endif
#if WITH_GAMEANALYTICS
	UGameAnalytics* GA = bGameAnalyticsEnabled ? UGameAnalytics::GetInstance() : nullptr;
	if (GA)
	{
		if (bWithValue)
		{
			GA->AddDesignEventWithValue(EventId, Value);
		}
		else
		{
			GA->AddDesignEvent(EventId);
		}
	}
#endif
}

FString UAnalyticsSubsystem::SanitizeEventPart(const FString& Raw)
{
	FString Out;
	Out.Reserve(Raw.Len());
	for (const TCHAR C : Raw)
	{
		const bool bAllowed = (C >= 'a' && C <= 'z') || (C >= 'A' && C <= 'Z')
			|| (C >= '0' && C <= '9') || C == '_' || C == '-' || C == '.';
		Out.AppendChar(bAllowed ? C : TEXT('_'));
	}
	// Пустых сегментов GA не любит; ограничим и длину (лимит GA на сегмент — 64).
	if (Out.IsEmpty())
	{
		Out = TEXT("unknown");
	}
	return Out.Left(48);
}

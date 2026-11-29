// Fill out your copyright notice in the Description page of Project Settings.

// PlayerCharacter.h
// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "MasterHumanoidCharacter.h" // InheritingFrom от AMasterHumanoidCharacter
#include "GameFramework/SpringArmComponent.h" 
#include "Camera/CameraComponent.h" 
#include "GameFramework/Controller.h" // Enhanced Input
//#include "PlayerController.h"
#include "AMasterWeapon.h"
#include "ARangedWeapon.h" // EFirearmSlot: два слота огнестрела
#include "ContrarySurvivor/UI/LimpIndicatorWidget.h" // ULimpIndicatorWidget + FLimpFirstHintState (индикатор хромоты, Build 1)
#include "ContrarySurvivor/Ads/DeathLossLogic.h" // DeathLoss::FPlan (потери при смерти, Build 1.2)
#include "ContrarySurvivor/Debug/QADebug.h"      // CONTRARY_WITH_QA_CHEATS: отладочной клавиши нет в Shipping
#include "ContrarySurvivor/Components/QuestComponent.h" // FQuest в обработчике события журнала
#include "PlayerCharacter.generated.h"

class UStatsComponent;
class UQuestComponent;
struct FQuest;
enum class EQuestPrepPossession : uint8;
class UContrarySaveGame;
class AMasterInventoryItem;
enum class EConsumableType : uint8; // тип расходника (AConsumableItem.h) — параметр GiveConsumableToBackpack
class USoundBase;
class UAudioComponent;
class UNavigationInvokerComponent;
class UDailyRewardComponent;
class UOnboardingComponent;
class UMapExplorationComponent;
class UChapter2Component;
class UMeleeSectorIndicatorComponent;
class APickup;
struct FShopEntry;

/**
 * 
 */
UCLASS()
class CONTRARYSURVIVOR_API APlayerCharacter : public AMasterHumanoidCharacter
{
    GENERATED_BODY()

public:
    APlayerCharacter();

    // Отзывчивость игрока (03.11.2026). Скорость ходьбы/спринта и враги не меняются.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Movement|Response", meta = (ClampMin = "1.0", DisplayName = "Ускорение игрока (см/с²)"))
    float MovementResponseAcceleration = 8192.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Movement|Response", meta = (ClampMin = "1.0", DisplayName = "Торможение игрока (см/с²)"))
    float MovementResponseBraking = 8192.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Movement|Response", meta = (ClampMin = "1.0", DisplayName = "Скорость поворота игрока (град/с)"))
    float MovementResponseTurnRate = 1080.0f;

    // Поверх унаследованных настроек CMC после загрузки BP. Не меняет режим доворота
    // при стрельбе: bOrientRotationToMovement и боевое прицеливание остаются прежними.
    void ApplyMovementResponseSettings();


protected:

    // Spring Arm
    // meta DisplayPriority — поднять наши настройки наверх Details (фидбек Рината), сразу после Transform.
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Camera", meta = (AllowPrivateAccess = "true", DisplayPriority = "1"))
    USpringArmComponent* SpringArmComponent;

    // Camera Component
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Camera", meta = (AllowPrivateAccess = "true"))
    UCameraComponent* CameraComponent;

    // --- Камера в стиле Last Day on Earth (#20) ---
    // Тюнингуемые из редактора параметры камеры. Применяются в конструкторе (дефолты) и
    // в BeginPlay (на случай оверрайда в BP/инстансе), чтобы можно было подбирать без кода.
    // ВАЖНО: Yaw=90 сохраняет исходную ориентацию обзора уровня (не ломает курсорный
    // прицел — он работает через deproject экрана, угол-агностичен).

    // Угол наклона камеры вниз (Pitch) и направление обзора (Yaw). DRAFT LDoE-ракурс.
    // BugReport 12: фиксированная изометрия СВЕРХУ — делаем угол круче к вертикали (-60),
    // чтобы вид был обзорнее «сверху-сбоку», как в Last Day on Earth. Yaw 90 сохранён
    // (ориентация обзора уровня). Игрок камеру НЕ вращает (bUsePawnControlRotation/inherit=false).
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera", meta = (DisplayPriority = "12"))
    FRotator CameraBoomRotation = FRotator(-60.0f, 90.0f, 0.0f);

    // Дистанция камеры от персонажа. Единственный источник истины по длине арма: меняется
    // ЗДЕСЬ (Camera-категория в дефолтах BP), применяется в OnConstruction (живой knob,
    // виден в редакторе сразу, не перетирается в рантайме). DRAFT, Ринат подкрутит.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera", meta = (DisplayPriority = "10"))
    float CameraArmLength = 3000.0f;

    // Угол обзора камеры (перспектива). Узкий FOV ~40 даёт «сжатый» LDoE-вид.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera", meta = (DisplayPriority = "11"))
    float CameraFieldOfView = 40.0f;

    // Плавное отставание камеры (lag) — оживляет движение, чтобы камера не была «приклеена».
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera", meta = (DisplayPriority = "13"))
    bool bEnableCameraLag = true;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera", meta = (ClampMin = "0.0", DisplayPriority = "14"))
    float CameraLagSpeed = 7.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera", meta = (ClampMin = "0.0", DisplayPriority = "15"))
    float CameraLagMaxDistance = 150.0f;

    // --- «Дыхание» камеры + look-ahead по ходу движения (#28) ---
    // Эффекты ЕДВА ЗАМЕТНЫЕ (запрос Рината «чуть-чуть»; на мобиле сильное покачивание укачивает).
    // Реализованы процедурно в Tick через SpringArm->TargetOffset (world space): look-ahead по
    // вектору скорости пешки + крошечный синусный боб.

    // «Дыхание»: лёгкий постоянный вертикальный боб камеры (амплитуда в см — крошечная).
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Feel", meta = (DisplayPriority = "16"))
    bool bEnableCameraBreathing = true;

    // Амплитуда дыхания (см). Держать малой (~1-2), иначе заметно/укачивает.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Feel", meta = (ClampMin = "0.0", DisplayPriority = "17"))
    float BreathingAmplitude = 1.5f;

    // Скорость дыхания (рад/сек ~ циклов). Медленно = «живо», не нервно.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Feel", meta = (ClampMin = "0.0", DisplayPriority = "18"))
    float BreathingSpeed = 1.1f;

    // Look-ahead: при движении камера чуть смещается в сторону движения.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Feel", meta = (DisplayPriority = "19"))
    bool bEnableCameraLookAhead = true;

    // Максимальное смещение look-ahead (см) — камера ведёт таргет в сторону движения, чтобы
    // игрок видел больше по ходу (BugReport 12). При отодвинутой обзорной камере 70 см незаметно,
    // поэтому заметный «лид» ~300 см. DRAFT, Ринат подкрутит (игрок всё ещё близко к центру).
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Feel", meta = (ClampMin = "0.0", DisplayPriority = "20"))
    float LookAheadAmount = 300.0f;

    // Скорость плавного подмешивания look-ahead (VInterpTo). Меньше = плавнее/ленивее.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Feel", meta = (ClampMin = "0.0", DisplayPriority = "21"))
    float LookAheadInterpSpeed = 2.5f;

    // Порог скорости пешки (см/с), выше которого включается look-ahead (отсекает дрожь покоя).
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Feel", meta = (ClampMin = "0.0", DisplayPriority = "22"))
    float LookAheadSpeedThreshold = 50.0f;

    // --- Боевой режим камеры (D6, ADR-035) ---
    // «Камера — ДВА режима: 1. Исследование: лёгкий look-ahead (как сейчас). 2. Бой: камера
    // ПЕРЕСТАЁТ смотреть вперёд и слегка смещается к ближайшей угрозе (или к центру угроз)…
    // БЕЗ отдаления/зума. Плавно, без рывков». Реализация: пока есть враги, ведущие бой
    // (AEnemyAIController::IsEngagingPlayer) в радиусе, look-ahead ЗАМЕЩАЕТСЯ смещением к
    // центру угроз — тот же интерполятор (CameraLookAheadOffset), переход бесшовный. Зум не трогаем.

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Combat", meta = (DisplayPriority = "23"))
    bool bEnableCombatCamera = true;

    // Радиус (см), в котором ведущие бой враги считаются угрозами для смещения камеры.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Combat", meta = (ClampMin = "0.0", DisplayPriority = "24"))
    float CombatCameraThreatRadius = 2200.0f;

    // Доля вектора «игрок -> центр угроз», на которую смещается камера [0..1].
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Combat", meta = (ClampMin = "0.0", ClampMax = "1.0", DisplayPriority = "25"))
    float CombatCameraOffsetFactor = 0.45f;

    // Кламп смещения камеры к угрозам (см) — «слегка», без увода игрока из кадра.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Combat", meta = (ClampMin = "0.0", DisplayPriority = "26"))
    float CombatCameraMaxOffset = 500.0f;

    // Скорость плавного перехода камеры В боевое смещение (VInterpTo, «без рывков»).
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Combat", meta = (ClampMin = "0.1", DisplayPriority = "27"))
    float CombatCameraInterpSpeed = 2.0f;

    // Скорость ВЫХОДА камеры из боя (возврат к look-ahead исследования). Отдельная и заметно
    // мягче боевого входа — фидбек Рината 07-05: «при потере противника камера смещается
    // в сторону движения достаточно резко».
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Combat", meta = (ClampMin = "0.1", DisplayPriority = "28"))
    float CombatCameraExitInterpSpeed = 1.0f;

    // --- Тряска камеры (D5) ---
    // Процедурная trauma-модель: AddCameraShake копит «травму» [0..1], затухающую со временем;
    // смещение = PerlinNoise1D * амплитуда * травма² — подмешивается в SpringArm->TargetOffset.
    // БЕЗ плагина EngineCameras (паттерны CameraShake живут в плагине) — дёшево для Android.

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Shake", meta = (DisplayPriority = "28"))
    bool bEnableCameraShake = true;

    // Максимальная амплитуда смещения камеры при полной травме (см, world XY).
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Shake", meta = (ClampMin = "0.0", DisplayPriority = "29"))
    float CameraShakeMaxAmplitude = 40.0f;

    // Частота дрожи (скорость пробега по шуму Перлина).
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Shake", meta = (ClampMin = "0.1", DisplayPriority = "30"))
    float CameraShakeFrequency = 14.0f;

    // Скорость затухания травмы (единиц травмы в секунду).
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Shake", meta = (ClampMin = "0.1", DisplayPriority = "31"))
    float CameraShakeDecay = 1.8f;

    // Травма при ПОЛУЧЕНИИ урона игроком (D5: «тряска при получении урона»). 0 = выкл.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Shake", meta = (ClampMin = "0.0", ClampMax = "1.0", DisplayPriority = "32"))
    float DamageShakeTrauma = 0.5f;

    // --- Постобработка камеры (Build 1, ТЗ издателя раздел 4) ---
    // Умеренные стартовые значения, Ринат подправит. Применяются к PostProcessSettings камеры в
    // ApplyCameraSettings (OnConstruction — живой knob на размещённом экземпляре). Туман — НЕ здесь.

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|PostProcess", meta = (DisplayPriority = "1"))
    bool bEnablePostProcess = true;

    // Виньетка — мягкое затемнение краёв. Умеренно (~0.35), НЕ «тоннель».
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|PostProcess", meta = (ClampMin = "0.0", ClampMax = "1.0", DisplayPriority = "2"))
    float PPVignetteIntensity = 0.35f;

    // Фиксированная экспозиция: отключает авто-адаптацию глаза (кадр не «дышит» яркостью).
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|PostProcess", meta = (DisplayPriority = "3"))
    bool bPPFixedExposure = true;

    // Значение экспозиции (EV) в ручном режиме. 0 — нейтрально.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|PostProcess", meta = (DisplayPriority = "4"))
    float PPExposureCompensation = 0.0f;

    // Лёгкое зерно (film grain), очень слабое — «плёнка/потрёпанность».
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|PostProcess", meta = (ClampMin = "0.0", ClampMax = "1.0", DisplayPriority = "5"))
    float PPFilmGrainIntensity = 0.1f;

    // Насыщенность (1 — как есть, <1 — лёгкая десатурация под тон «потрёпанного новичка»).
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|PostProcess", meta = (ClampMin = "0.0", ClampMax = "2.0", DisplayPriority = "6"))
    float PPSaturation = 0.92f;

    // Теплота светов [0..~0.3]: сдвигает света к тёплому (больше красного, меньше синего).
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|PostProcess", meta = (ClampMin = "0.0", ClampMax = "0.3", DisplayPriority = "7"))
    float PPHighlightWarmth = 0.05f;

    // Холод теней [0..~0.3]: сдвигает тени к холодному (больше синего, меньше красного).
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|PostProcess", meta = (ClampMin = "0.0", ClampMax = "0.3", DisplayPriority = "8"))
    float PPShadowCoolness = 0.05f;

    // --- Арка постобработки интро (Build 1, ТЗ раздел 4): по пути к деревне грейд плавно идёт
    // от «темнее и обесцвеченнее» к нормальному. Интерполяция альфой [0..1]: 0 = старт (значения
    // ниже), 1 = норма (значения выше). Альфу ведёт интро-последовательность (SetIntroGradeAlpha).
    // Без нового арта — только интерполяция экспозиции и насыщенности. ---

    // Экспозиция на старте интро (темнее нормы), EV.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|PostProcess|Intro", meta = (DisplayPriority = "1"))
    float PPIntroStartExposure = -1.5f;

    // Насыщенность на старте интро (сильнее обесцвечено).
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|PostProcess|Intro", meta = (ClampMin = "0.0", ClampMax = "2.0", DisplayPriority = "2"))
    float PPIntroStartSaturation = 0.5f;

    // --- Хромота от низкого HP (Build 1, ТЗ издателя раздел 2) ---
    // Дёшево, БЕЗ анимации (издатель разрешил): при HP на пороге и ниже — сниженная скорость
    // ходьбы; после лечения аптечкой скорость восстанавливается — игрок физически чувствует
    // выздоровление. Порог и коэффициент — тюнинг Рината.

    // Порог здоровья (доля от максимума), НА КОТОРОМ И НИЖЕ включается хромота. 0.5 = при HP <= 50%
    // (старт игрока — ровно половина HP, поэтому «на пороге» тоже хромает — приходит раненым).
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Movement|Limp", meta = (ClampMin = "0.0", ClampMax = "1.0", DisplayPriority = "1"))
    float LimpHealthFraction = 0.5f;

    // Множитель скорости ходьбы во время хромоты (0.6 = 60% скорости). Тюнинг Рината.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Movement|Limp", meta = (ClampMin = "0.1", ClampMax = "1.0", DisplayPriority = "2"))
    float LimpSpeedMultiplier = 0.6f;

    // ПУСТАЯ точка подключения под звук тяжёлого дыхания при хромоте (звук Ринат добавит позже).
    // Пусто — ничего не играет; задан — зацикливается, пока игрок хромает, и глохнет при выздоровлении.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Movement|Limp", meta = (DisplayPriority = "3"))
    USoundBase* LimpBreathingSound = nullptr;

    // --- Индикация хромоты игроку (приёмка Рината 07-27: «обозначить, что герой хромает
    // из-за низкого здоровья, а не ходит так всегда»). Окно — WBP_LimpIndicator.
    // Тексты, тайминги подсказки и стиль плашки переехали на сам виджет — ULimpIndicatorWidget
    // (директива владельца 08-29, ADR-077 п.0: вид ЛЮБОГО окна настраивается в его WBP, а не
    // на владельце). Здесь остались только правила игры (порог/скорость/звук выше). ---

    // Компонент статов игрока (ADR-015) — ИСТОЧНИК ИСТИНЫ по HP/голоду/жажде/деньгам
    // (Фаза 2). Инлайн-Health базы AMasterHumanoidCharacter для игрока не используется,
    // как и у врага: TakeDamage роутится в Stats.
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Stats", meta = (AllowPrivateAccess = "true", DisplayPriority = "2"))
    UStatsComponent* Stats;

    // Журнал квестов игрока (Фаза 5, GDD §7.7). C++-сабобъект — добавляется детерминированно,
    // без BP. Староста предлагает квест, убийства целей инкрементят прогресс, сдача даёт деньги.
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Quest", meta = (AllowPrivateAccess = "true", DisplayPriority = "3"))
    UQuestComponent* Quests;

    // Какую часть карты КПК герой уже видел (Ринат 10.10.2026: «изначально на карте ничего не
    // должно быть видно, кроме деревни»). Пишется в сохранение вместе с журналом заданий.
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Pda", meta = (AllowPrivateAccess = "true"))
    UMapExplorationComponent* MapExploration;

    // Глава 2 «Вера» (25.10.2026): дыхательный аппарат, воздух, детектор, подобранные образцы,
    // наёмник и конец главы. Пишется в то же сохранение, что журнал заданий.
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Quest", meta = (AllowPrivateAccess = "true"))
    UChapter2Component* Chapter2;

    // Ежедневная награда за вход (Этап F2, ADR-044 п.4). Проверка даты/начисление/окно — в
    // компоненте; числа (база/шаг/потолок) настраиваются на нём в редакторе.
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Retention", meta = (AllowPrivateAccess = "true", DisplayPriority = "4"))
    UDailyRewardComponent* DailyReward;

    // Онбординг первых минут (Этап F1): одноразовые контекстные подсказки. События дёргает
    // контроллер (подбор/староста/инвентарь/смерть), стартовую — сам компонент.
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Retention", meta = (AllowPrivateAccess = "true", DisplayPriority = "5"))
    UOnboardingComponent* Onboarding;

    // Подсветка сектора ближнего боя на земле (Build 1.1, п.5 Рината). Декаль привязана к
    // капсуле, зажигается сама, когда есть цель и в руках нож; угол и дальность берёт из
    // самого ножа. Настройки (материал, непрозрачность, выключатель) — на компоненте.
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Combat", meta = (AllowPrivateAccess = "true", DisplayPriority = "6"))
    UMeleeSectorIndicatorComponent* MeleeSectorIndicator;

    // Navigation Invoker (Фаза 5): навмеш генерится ТОЛЬКО вокруг игрока и следует за ним
    // (см. DefaultEngine.ini bGenerateNavigationOnlyAroundNavigationInvokers=true). Это даёт
    // тайлы навмеша у боевых зон (база бандитов/Логово), куда бы игрок ни пришёл, и не требует
    // строить весь огромный пол — важно для Android. Радиусы задаются в конструкторе
    // (NavInvokerGenerationRadius/NavInvokerRemovalRadius) через SetGenerationRadii.
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Navigation", meta = (AllowPrivateAccess = "true", DisplayPriority = "4"))
    UNavigationInvokerComponent* NavInvoker;

    // Радиус генерации тайлов навмеша вокруг игрока (см). Должен покрывать зону деревни +
    // боевые точки, когда игрок там. DRAFT-тюнинг.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Navigation", meta = (ClampMin = "0.1"))
    float NavInvokerGenerationRadius = 5000.0f;

    // Радиус удаления тайлов навмеша (см). > радиуса генерации, чтобы тайлы не «мигали»
    // на границе при движении игрока (гистерезис). DRAFT-тюнинг.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Navigation", meta = (ClampMin = "0.1"))
    float NavInvokerRemovalRadius = 7000.0f;

    // Стартовое здоровье игрока. Тюнингуемое черновое значение.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Stats")
    float PlayerMaxHealth = 100.0f;

    // Стартовые деньги НОВОГО персонажа (GDD §7.6 = 50). Применяются в BeginPlay (новый игрок)
    // через Stats->InitMoney — детерминированно, независимо от дефолта компонента/оверрайда в BP.
    // НЕ перетирают загруженный сейв: загрузка идёт только при смерти/у костра (LoadGame ->
    // RestoreState), а BeginPlay сейв не загружает.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stats")
    float StartingMoney = 50.0f;

    // Стартовые статы НОВОЙ игры (Build 1, ТЗ раздел 2: «примерно на половине»). Применяются
    // ТОЛЬКО при новой игре (сейва ещё нет): HP и голод/жажда ставятся в эту долю от максимума —
    // раненый приход (нужен для хромоты) и мягкий толчок к еде/воде. При наличии сейва не трогаются.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stats|New Game", meta = (ClampMin = "0.0", ClampMax = "1.0", DisplayPriority = "1"))
    float NewGameHealthFraction = 0.5f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stats|New Game", meta = (ClampMin = "0.0", ClampMax = "1.0", DisplayPriority = "2"))
    float NewGameSurvivalFraction = 0.5f;

    // Доля MaxHealth, до которой восстанавливается HP при респауне (решение game-lead:
    // респаун = полный HP). 1.0 -> Health = MaxHealth. Остальные статы — из сейва.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Save", meta = (ClampMin = "0.0", ClampMax = "1.0", DisplayPriority = "5"))
    float RespawnHealthFraction = 1.0f;

    // Доля SurvivalMax, до которой восстанавливаются Голод/Жажда при death-респауне
    // (решение game-lead: респаун = полные статы). 1.0 -> полные. Применяется ТОЛЬКО в
    // ветке HandleDeath, не ломает обычный save/load (quit->reload восстанавливает точные значения).
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Save", meta = (ClampMin = "0.0", ClampMax = "1.0"))
    float RespawnSurvivalFraction = 1.0f;

    // Радиус (см), в котором применённая из сейва точка считается «у костра» (решение
    // лида 08-06, вариант 1+3 против петли смерти в поле). Дальше от ближайшего костра —
    // значит, сейва не было (фолбэк на стартовое поле) или в слоте закреплена точка вне
    // костра (пере-сейв смерти прошлых версий) — игрок ставится к костру деревни.
    // Умолчание — от размера зоны костра: автосейв срабатывает на её краю (радиус зоны 300),
    // берём тройной запас. Проверяются оба пути применения сейва: смертельное возрождение
    // и «Продолжить» (08-07: испорченный слот старой сборки ронял игрока в поле и на старте).
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Save", meta = (ClampMin = "100.0", DisplayPriority = "6"))
    float RespawnNearCampfireRadius = 1000.0f;

    // --- Потери при смерти (Build 1.2, переопределение Рината поверх ТЗ издателя №1):
    // без рекламы теряется DeathConsumableLossFraction расходников и DeathMoneyLossFraction
    // денег; со «Спасти рюкзак» (просмотр ролика) — DeathRescuedLossFraction и того и
    // другого. Из потерянного DeathDropShareFraction падает мешком на месте гибели,
    // остальное исчезает. Пока экран смерти открыт — НИЧЕГО не списано; применение — в
    // Respawn(bBackpackRescued). Арифметика — DeathLoss::Compute (headless-тесты). ---

    // Доля денег, изымаемая при смерти БЕЗ просмотра рекламы (Ринат, Build 1.2: 50%;
    // прежний баланс ADR-027 был 40%). База — деньги на момент смерти (снимок HandleDeath).
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Save", meta = (ClampMin = "0.0", ClampMax = "1.0"))
    float DeathMoneyLossFraction = 0.50f;

    // Доля неэкипированных расходников, теряемая при смерти БЕЗ рекламы (Ринат: 70%).
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Save", meta = (ClampMin = "0.0", ClampMax = "1.0"))
    float DeathConsumableLossFraction = 0.70f;

    // Доля потерь (и расходников, и денег) при смерти С просмотром «Спасти рюкзак» (Ринат: 10%).
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Save", meta = (ClampMin = "0.0", ClampMax = "1.0"))
    float DeathRescuedLossFraction = 0.10f;

    // Какая доля ПОТЕРЯННОГО падает мешком на месте гибели (Ринат: половина). Остальное исчезает.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Save", meta = (ClampMin = "0.0", ClampMax = "1.0"))
    float DeathDropShareFraction = 0.50f;

    // ADR-063 п.3 (РИ-29, было 360 по В1): порог суммарного игрового времени, после
    // которого доступны все три rewarded-точки (рюкзак на экране смерти/магазин/ежедневка).
    // Порог обходится раньше, если сдан первый квест (HasTurnedInFirstQuest) — обе части
    // условия сводит AdGating::IsAdGatePassed, её зовут все три точки.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ads", meta = (ClampMin = "0.0", DisplayName = "Порог рекламы (сек игрового времени)", DisplayPriority = "1"))
    float AdMinPlaytimeSeconds = 300.0f;

    // Лимит показов «Спасти рюкзак» в календарные сутки (ТЗ №1 п.3: не более 3).
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ads", meta = (ClampMin = "0"))
    int32 BackpackAdDailyLimit = 3;

    // Как часто сбрасывать накопленное игровое время в сейв (сек). Гейт «15 минут без
    // рекламы» считается по сейву + несброшенному остатку, так что точность не страдает.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ads", meta = (ClampMin = "5.0"))
    float PlaytimeFlushInterval = 60.0f;

    // --- Сейв/респаун (GDD §7.8) ---

    // Имя слота сохранения — ПАРАМЕТР, а не константа в коде (архитектурная оговорка спеки
    // glavnoe-menu-spec.md: «имя слота сохранения — параметр… чтобы слоты можно было добавить
    // позже без переделки»). Снаружи читается через GetSaveSlotName(); менять его в рантайме
    // нельзя намеренно — слот это идентичность персонажа (тестам служит ASaveTestPlayerCharacter).
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Save")
    FString SaveSlotName = TEXT("ContrarySave");

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Save")
    int32 SaveUserIndex = 0;

    // Надпись, всплывающая у костра в момент автосохранения (спека: текст-инструкцию не пишем,
    // игрок сам поймёт, что костёр — точка сохранения).
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Save",
        meta = (DisplayName = "Надпись при сохранении у костра"))
    FText ProgressSavedMessage = NSLOCTEXT("PlayerCharacter", "ProgressSaved", "Прогресс сохранён");

    // --- Вибрация телефона (подход 3 волны меню, решение game-lead 08-09). Вешаем на два
    // события: игрок получил урон (короткий импульс) и игрок погиб (подлиннее). На взмах ножа
    // и выстрел НЕ вешаем намеренно — игрок машет ножом постоянно, телефон тряс бы без
    // остановки и сажал батарею. Выключатель — на экране настроек; здесь только сила и
    // длительность, чтобы крутить их без пересборки. ---

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Feel|Vibration",
        meta = (DisplayName = "Сила вибрации при уроне", ClampMin = "0.0", ClampMax = "1.0"))
    float DamageVibrationIntensity = 0.45f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Feel|Vibration",
        meta = (DisplayName = "Длительность вибрации при уроне, сек", ClampMin = "0.0", ClampMax = "2.0"))
    float DamageVibrationDuration = 0.12f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Feel|Vibration",
        meta = (DisplayName = "Сила вибрации при смерти", ClampMin = "0.0", ClampMax = "1.0"))
    float DeathVibrationIntensity = 0.9f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Feel|Vibration",
        meta = (DisplayName = "Длительность вибрации при смерти, сек", ClampMin = "0.0", ClampMax = "2.0"))
    float DeathVibrationDuration = 0.5f;

    // Куда падает выброшенный из рюкзака предмет (мировой пикап): вперёд от игрока и вниз
    // к ногам (см). DRAFT-тюнинг (BUG3: выброс = пикап, а не Destroy).
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Inventory", meta = (DisplayPriority = "6"))
    float DropForwardOffset = 120.0f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Inventory")
    float DropDownOffset = 80.0f;

    // Build 1.2 п.6: класс пикапа, которым игрок роняет предмет из рюкзака и мешок смерти
    // (оба места спавна — одно поле). Дефолт — BP_Pickup (/Game/System): Ринат настраивает
    // его в редакторе (меш мешка, масштаб, триггер), и мешок игрока подхватывает те же
    // настройки, что дроп бандитов. Пусто/ассета нет — базовый APickup (мягкий фолбэк).
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Loot", meta = (DisplayName = "Класс пикапа (мешок)", DisplayPriority = "1"))
    TSubclassOf<APickup> PickupSpawnClass;

    // ADR-076 п.2 (решение Рината: «радиус группового обыска — настройкой в BP игрока»).
    // Тела И МЕШКИ ближе этого расстояния ОТ ПОДСВЕЧЕННОГО объекта обыскиваются одним
    // нажатием (меряется от якоря, не от игрока; цепочек нет — ADR-071). Контроллер читает
    // это поле с пешки; его прежнее одноимённое поле — устаревший запасной путь.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Loot", meta = (ClampMin = "0.0", DisplayPriority = "2",
        DisplayName = "Обыск: радиус группы (см)",
        ToolTip = "Тела и мешки ближе этого расстояния от подсвеченного объекта обыскиваются одним нажатием «Обыскать». Расстояние меряется от подсвеченного объекта, не от игрока."))
    float CorpseGroupSearchRadius = 600.0f;

    // УСТАРЕЛО (Фаза 1): инлайн-поля голода/жажды. Источник истины теперь Stats.
    // Оставлены, чтобы не ломать возможные ссылки BP; не используются логикой.
    UPROPERTY(VisibleAnywhere, BlueprintReadWrite, Category = "Stats|Deprecated")
    float Hunger;

    UPROPERTY(VisibleAnywhere, BlueprintReadWrite, Category = "Stats|Deprecated")
    float Thirst;

    // --- Аудио (Демо) ---

    // Звуки шагов: при ходьбе по земле проигрывается СЛУЧАЙНЫЙ из списка по таймеру.
    // Дефолты грузятся в конструкторе из /Game/Audio/Demo/footstep_soft_1..4 (FObjectFinder).
    // Анимаций нет — поэтому шаги по таймеру/скорости в Tick, без AnimNotify.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Audio|Footsteps", meta = (DisplayPriority = "8"))
    TArray<USoundBase*> FootstepSounds;

    // Интервал между шагами (сек) при движении. Тюнингуется.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Audio|Footsteps", meta = (ClampMin = "0.05"))
    float FootstepInterval = 0.45f;

    // Громкость шагов (тихо). Тюнингуется.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Audio|Footsteps", meta = (ClampMin = "0.0"))
    float FootstepVolume = 0.35f;

    // Порог скорости (см/с), выше которого считаем, что персонаж идёт.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Audio|Footsteps", meta = (ClampMin = "0.0"))
    float FootstepSpeedThreshold = 50.0f;

    // Фоновый эмбиент леса (зациклен, тихо). Дефолт из /Game/Audio/Demo/forest_ambience_loop.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Audio|Ambience")
    USoundBase* AmbienceSound;

    // Громкость эмбиента (фоном, негромко). Тюнингуется.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Audio|Ambience", meta = (ClampMin = "0.0"))
    float AmbienceVolume = 0.2f;

    // Выдавать ли новому игроку огнестрел на старте (Build 1.2.2, решение Рината 05-08:
    // НЕ выдавать — игрок начинает с одним ножом, а пистолет копит и покупает у торговца
    // за 150 монет). Выключатель, а не удаление класса ниже: включив галочку, стартовый
    // огнестрел возвращается для отладки и для будущих режимов, ассет BP трогать не нужно.
    // Патроны отдельно не выдаются: они приходят внутри самого пистолета (обойма + резерв),
    // поэтому без него у игрока их нет.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Equipment", meta = (DisplayPriority = "6",
        DisplayName = "Выдавать огнестрел на старте"))
    bool bStartWithRangedWeapon = false;

    // Класс стартового оружия. Спавнится и экипируется в BeginPlay, только если включена
    // галочка выше. Значение (например, BP_Pistol) выставляется в дефолтах BP игрока.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Equipment", meta = (DisplayPriority = "7"))
    TSubclassOf<AMasterWeapon> DefaultWeaponClass;

    // Класс стартового ближнего оружия (нож). По умолчанию AMeleeWeapon (конкретный класс),
    // чтобы нож был доступен без создания нового .uasset в редакторе (Фаза 3).
    // Спавнится в BeginPlay и держится «в кобуре»; переключение — SwitchWeapon().
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Equipment")
    TSubclassOf<AMasterWeapon> DefaultMeleeWeaponClass;

    // Удар ножом с отдельной кнопки при огнестреле в руках: сколько секунд нож показан в
    // ладони вместо ствола и заперта стрельба. Подбирается под длину анимации удара: меньше —
    // ствол вернётся в руку до конца взмаха, больше — после удара дольше нельзя стрелять.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Equipment", meta = (ClampMin = "0.05", DisplayPriority = "7",
        DisplayName = "Удар ножом с кнопки: время замаха, сек"))
    float QuickMeleeLockTime = 0.6f;

    // Тест-комплект брони для QA-клавиши F3 (EquipTestArmor). ADR-042: автонадевание брони
    // при старте УБРАНО (игрок начинает с нулевой защитой), поэтому эти классы используются
    // ТОЛЬКО тест-клавишей. По умолчанию — полный сет Т3 (0.48 суммарно), верх прогрессии.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Equipment|Armor", meta = (DisplayPriority = "8"))
    TSubclassOf<AArmor> TestHeadArmorClass;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Equipment|Armor", meta = (DisplayPriority = "9"))
    TSubclassOf<AArmor> TestTorsoArmorClass;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Equipment|Armor", meta = (DisplayPriority = "10"))
    TSubclassOf<AArmor> TestPantsArmorClass;

    // --- Стартовая одежда Т0 (ADR-042) ---
    // НЕ предмет: базовые меши слотов тела (нельзя снять/продать, защиты не даёт). Назначается
    // в PostInitializeComponents — ДО снимка базовых мешей CacheBaseSlotMeshes (BeginPlay базы),
    // поэтому снятие ЛЮБОЙ брони возвращает одежду Т0, а не белого манекена. Пустая ссылка или
    // недогрузившийся ассет = слот остаётся с мешем из BP (мягкий фолбэк, без краша).
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Body", meta = (DisplayPriority = "1"))
    TSoftObjectPtr<USkeletalMesh> StartClothHeadMesh;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Body", meta = (DisplayPriority = "2"))
    TSoftObjectPtr<USkeletalMesh> StartClothTorsoMesh;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Body", meta = (DisplayPriority = "3"))
    TSoftObjectPtr<USkeletalMesh> StartClothLegsMesh;

    // Called when the game starts or when spawned
    virtual void BeginPlay() override;

    // Назначает стартовую одежду Т0 в слоты тела (ApplyStartClothing). Зовётся ЗДЕСЬ, а не в
    // BeginPlay: PostInitializeComponents идёт ПОСЛЕ применения дефолтов BP, но ДО BeginPlay
    // базы, где CacheBaseSlotMeshes снимает «базовые меши слотов» — снимок должен увидеть Т0.
    virtual void PostInitializeComponents() override;

    // Процедурные эффекты камеры (#28): дыхание + look-ahead через SpringArm->TargetOffset.
    virtual void Tick(float DeltaTime) override;

    // Применяет тюнингуемые knob-параметры камеры (#20) к компонентам SpringArm/Camera один раз
    // на этапе конструирования. ВАЖНО: не зовём в BeginPlay/Tick — иначе перетирались бы правки
    // и рантайм-эффекты. Источник истины по камере = Camera-категория UPROPERTY (CameraArmLength
    // и т.д.), а не «сырые» поля компонента; их и редактирует дизайнер в дефолтах BP.
    virtual void OnConstruction(const FTransform& Transform) override;

    // Применяет knob-значения камеры к SpringArm/Camera. Зовётся из конструктора (дефолты CDO)
    // и из OnConstruction (после сериализации BP-оверрайдов → они применяются и видны в редакторе).
    void ApplyCameraSettings();

    // Применяет постобработку (виньетка/экспозиция/зерно/цветокор) к PostProcessSettings камеры с
    // учётом IntroGradeAlpha (экспозиция и насыщенность интерполируются от старта интро к норме).
    void ApplyPostProcessSettings();

    // Спавнит DefaultWeaponClass и экипирует через EquipWeapon (если класс задан).
    void EquipDefaultWeapon();

    // Спавнит DefaultMeleeWeaponClass (нож) и держит «в кобуре» (скрыт, не экипирован).
    void SpawnMeleeWeapon();

public:
    // ДВА СЛОТА ОГНЕСТРЕЛА (Ринат 10.10.2026): короткое оружие и длинное двуручное носятся
    // одновременно, каждый ствол встаёт в слот своего вида (ARangedWeapon::GetFirearmSlot).
    // Всё ниже работает со слотом ИМЕННО ЭТОГО ствола: «слот занят» значит «занят слот его вида».
    //
    // Занять пустой слот огнестрела предметом из рюкзака. Единый поток огнестрела (ТЗ
    // Рината 08-08 + ADR-063 п.2): ЛЮБОЙ полученный ствол (покупка И лут с трупа) лежит в
    // рюкзаке, а в слот его переносит сам игрок тапом по плитке в окне инвентаря
    // (UInventoryScreenWidget::HandleTileUse) — единственный штатный вызывающий.
    // Слот уже занят — предмет остаётся в рюкзаке (второй ствол не отбираем). Оружие встаёт
    // «в кобуру», как нож: в руки его берёт игрок кнопкой «Оружие» (SwitchWeapon).
    // Возвращает true, если предмет забран из рюкзака в слот.
    bool TryAdoptRangedWeapon(AMasterInventoryItem* Item);

    // Поменять огнестрел в ЗАНЯТОМ слоте на другой из рюкзака (двустволка, 09.10.2026: с
    // появлением второго ствола игроку нужен способ взять его вместо пистолета). Прежний
    // ствол уходит в рюкзак со всем, что у него в магазине, новый встаёт в слот тем же путём,
    // что TryAdoptRangedWeapon (его запас патронов — видимой пачкой в рюкзак). Если прежний
    // был в руках — в руках оказывается новый. Зовётся только нажатием на плитку огнестрела
    // в окне инвентаря; покупка и восстановление из сохранения по-прежнему ничего сами не
    // отбирают. Слот пуст, предмет не огнестрел или это тот же ствол — false, ничего не меняется.
    bool SwapRangedWeaponFromBackpack(AMasterInventoryItem* Item);

    // Снять ствол из слота обратно в рюкзак (нажатие на занятый слот оружия в окне сумки).
    // Патроны в его магазине остаются при нём. Был в руках — в руки берётся второй ствол,
    // а если его нет, нож. Слот пуст — false, ничего не меняется.
    bool UnequipFirearmToBackpack(EFirearmSlot Slot);

    // Страховка от «огнестрела мимо слота» (корень спама 07-08: легаси-граф BP_PlayerCharacter
    // на ReceiveBeginPlay спавнит BP_Pistol и зовёт EquipWeapon НАПРЯМУЮ — CurrentWeapon
    // становится пистолетом, а RangedWeaponInstance остаётся null; отсюда рассинхрон
    // «CurrentWeapon is ARangedWeapon, but != RangedWeaponInstance» в виджетах). Все штатные
    // C++-пути ставят слот ДО экипировки, поэтому дальнобой в руках без слота — всегда
    // артефакт. По дизайну (Build 1.2.2, решение Рината 05-08) на старте огнестрела нет —
    // артефакт снимается и уничтожается, в руки возвращается нож. Зовётся в конце BeginPlay
    // (BP-событие успевает отработать в Super::BeginPlay); публичный — для автотеста.
    void ReconcileOutOfSlotRangedWeapon();

protected:

    // Грузит меши StartCloth*Mesh (одежда Т0) и ставит их в слоты Head/Torso/Legs.
    // Мягкий фолбэк: не загрузился ассет — слот не трогаем (остаётся меш из BP).
    void ApplyStartClothing();

    // Запускает зацикленный фоновый эмбиент леса (Демо) тихо. Зовётся в BeginPlay.
    void StartAmbience();

    // Обновляет таймер шагов: при ходьбе по земле проигрывает шаги (Демо). Зовётся в Tick.
    void UpdateFootsteps(float DeltaTime);

    /**
     * Sets movement parameters
     */
    void SetUpMovement();

public:
    // Перехват стандартного пайплайна урона UE и роутинг в UStatsComponent
    // (как у AEnemyCharacter), чтобы система оружия работала без правок.
    virtual float TakeDamage(float DamageAmount, struct FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser) override;

    UFUNCTION(BlueprintPure, Category = "Stats")
    UStatsComponent* GetStats() const { return Stats; }

    UFUNCTION(BlueprintPure, Category = "Quest")
    UQuestComponent* GetQuests() const { return Quests; }

    UMapExplorationComponent* GetMapExploration() const { return MapExploration; }

    UChapter2Component* GetChapter2() const { return Chapter2; }

    // ADR-063: сдан ли хотя бы один квест. «Первый квест выполнен» читаем существующим
    // сигналом журнала (GetTurnedInQuestCount — квест сдан старосте, награда получена).
    // Общее условие двух механик: порога рекламы (РИ-29) и снятия приглушения истощения.
    UFUNCTION(BlueprintPure, Category = "Quest")
    bool HasTurnedInFirstQuest() const;

    // Ствол в слоте огнестрела (null — слот пуст). Экземпляры живут все сразу, в руках один —
    // CurrentWeapon базы.
    UFUNCTION(BlueprintPure, Category = "Weapon")
    ARangedWeapon* GetFirearmInSlot(EFirearmSlot Slot) const;

    // Стоит ли это оружие в одном из слотов огнестрела. Экранные индикаторы этим проверяют,
    // что огнестрел в руках — штатный, а не экипированный мимо слотов.
    UFUNCTION(BlueprintPure, Category = "Weapon")
    bool IsSlotFirearm(const AMasterWeapon* Weapon) const;

    // Сколько слотов огнестрела занято (0..2).
    UFUNCTION(BlueprintPure, Category = "Weapon")
    int32 GetEquippedFirearmCount() const;

    // «Огнестрел игрока» одним указателем — для мест, которым хватает одного ствола (экранные
    // индикаторы, старые проверки): ствол в руках; если в руках нож — тот ствол, который
    // кнопка смены оружия возьмёт первым (последний, что был в руках, иначе любой занятый
    // слот). Ни одного ствола — null. Оба слота сразу — GetFirearmInSlot.
    UFUNCTION(BlueprintPure, Category = "Weapon")
    AMasterWeapon* GetRangedWeaponInstance() const;

    UFUNCTION(BlueprintPure, Category = "Weapon")
    AMasterWeapon* GetMeleeWeaponInstance() const { return MeleeWeaponInstance; }

    // Хромает ли игрок сейчас (HP на пороге LimpHealthFraction и ниже). Читает экранный
    // индикатор хромоты (ULimpIndicatorWidget) каждый тик для своей видимости.
    UFUNCTION(BlueprintPure, Category = "Movement|Limp")
    bool IsLimping() const { return bLimping; }

    // --- Экран смерти (#26) — статистика последней жизни для HUD ---

    // Сколько секунд прожил игрок в последней жизни (момент смерти − старт жизни/респаун).
    UFUNCTION(BlueprintPure, Category = "Death")
    float GetLastLifeDuration() const { return LastLifeDuration; }

    // От кого погиб (читаемое имя последнего нанёсшего урон). «Неизвестно», если урон не от врага.
    UFUNCTION(BlueprintPure, Category = "Death")
    FText GetLastDamagerName() const { return LastDamagerName; }

    // Кто убил — для статистики (решение Рината 05–06.10.2026): тип врага латиницей,
    // wolf / bandit / other. Едет в событие player:death. Отдельно от LastDamagerName:
    // то — переводимая надпись экрана смерти, а в имя события годится только латиница.
    const FString& GetLastDamagerAnalyticsType() const { return LastDamagerAnalyticsType; }

    // Староста только что выдал подарок первой встречи (зовёт AElderNPC). С этого момента
    // развёрнутая подсказка о хромоте снова разрешена (решение Рината 07.10.2026: до подарка
    // игрок видит только короткую строку «Ранен: скорость снижена»).
    // В ЭТОЙ игровой сессии развёрнутая подсказка считается уже показанной: объяснение про
    // лечение игрок только что получил в надписи о подарке, второй раз подряд оно ни к чему.
    void NotifyElderGiftGiven() { bElderGiftGiven = true; LimpFirstHint.bConsumed = true; }
    bool IsElderGiftGiven() const { return bElderGiftGiven; }

    // --- Ожидание после сценки старосты про ноутбук (Ринат 10.10.2026) ---
    // Староста «разбирается с ноутбуком» заданное игровое время; пока оно не вышло, третье
    // задание не открывается, а список заданий на экране показывает остаток. Признаки лежат в
    // сохранении, здесь — их копия в памяти (остаток спрашивают каждый кадр).

    // Сценка про ноутбук доиграна: ставит признак «показана» и запускает ожидание на
    // WaitSeconds игрового времени, сразу пишет в сохранение. Повторный вызов ничего не меняет.
    void MarkElderNotebookHintShown(float WaitSeconds);

    // Закончить ожидание сейчас (меню отладки). true — ожидание шло и снято.
    bool SkipElderNotebookWait();

    bool IsElderNotebookHintShown() const { return bElderNotebookHintShown; }

    // Сколько секунд игрового времени осталось ждать (0 — не ждём: время вышло либо таймера нет).
    float GetElderNotebookWaitRemaining() const;

    // Перечитать эти признаки из сохранения (после «Продолжить», правок меню отладки, в автотестах).
    void ReloadStoryStateFromSave();

    // Есть ли у игрока хоть одна броня — в сумке или надетая. По этому признаку при открытии
    // сумки показывается подсказка про слоты брони (решение Рината 07.10.2026).
    bool HasAnyArmor() const;

    // Тип источника урона для статистики: волк -> wolf, бандит -> bandit, всё прочее
    // (и отсутствие источника) -> other. Чистая функция, её держит автотест.
    static FString GetKillerAnalyticsType(const AActor* DamageCauser);

    // Сколько врагов убито за сессию (инкремент при смерти врага от игрока).
    UFUNCTION(BlueprintPure, Category = "Death")
    int32 GetEnemyKillCount() const { return EnemyKillCount; }

    // Засчитать убийство врага игроком (зовётся из HandleDeath врага/волка). +1 к счётчику
    // киллов + событие аналитики F3 с типом врага (Wolf/Bandit; латиницей — id событий GA).
    UFUNCTION(BlueprintCallable, Category = "Death")
    void RegisterEnemyKill(const FString& EnemyType = TEXT("Unknown"));

    // Возрождение по кнопке экрана смерти / клавише: применяет план потерь (без рекламы —
    // 70% расходников и 50% денег; bBackpackRescued=true после досмотра «Спасти рюкзак» —
    // по 10%), роняет долю потерянного мешком на месте гибели, затем респаун у костра +
    // возврат управления + скрытие экрана смерти. Клавиши Enter/Пробел зовут без аргумента.
    UFUNCTION(BlueprintCallable, Category = "Death")
    void Respawn(bool bBackpackRescued = false);

    // D5: добавить «травму» тряски камеры [0..1] (копится, затухает CameraShakeDecay).
    // Зовут: TakeDamage игрока (DamageShakeTrauma) и выстрел игрока (ARangedWeapon, лёгкая).
    UFUNCTION(BlueprintCallable, Category = "Camera|Shake")
    void AddCameraShake(float Trauma);

    // Ставит альфу арки грейда интро [0..1] и сразу применяет пост-процесс (экспозиция и
    // насыщенность интерполируются от старта интро к норме). 1 — обычная игра (по умолчанию),
    // 0 — самый тёмный/обесцвеченный старт интро. Зовёт интро-последовательность по пути к деревне.
    UFUNCTION(BlueprintCallable, Category = "Camera|PostProcess")
    void SetIntroGradeAlpha(float Alpha);

    // Кнопка смены оружия (Ринат 10.10.2026). Оба слота огнестрела заняты — переключает
    // короткое и длинное, нож в цикл не входит (у него своя кнопка, QuickMeleeAttack). Занят
    // один слот — переключает этот ствол и нож, как раньше. Стволов нет — в руках нож.
    // Вызывается из контроллера по legacy-инпуту (DefaultInput.ini), без нового .uasset.
    UFUNCTION(BlueprintCallable, Category = "Equipment")
    void SwitchWeapon();

    // Взять в руки ствол из заданного слота (прямой выбор). Слот пуст — false, в руках
    // остаётся прежнее оружие.
    UFUNCTION(BlueprintCallable, Category = "Equipment")
    bool SelectFirearmSlot(EFirearmSlot Slot);

    // Взять в руки нож (стволы остаются в слотах). false — ножа нет.
    UFUNCTION(BlueprintCallable, Category = "Equipment")
    bool TakeKnifeInHands();

    // Удар ножом с отдельной кнопки (Ринат 10.10.2026): работает при любом оружии в руках.
    // Удар тот же, что у ножа в руках (AMeleeWeapon: урон, сектор, доворот к ближайшему
    // врагу, кулдаун), оружие в руках не меняется. С огнестрелом в руках нож на время замаха
    // показывается в ладони вместо ствола, а стрельба заперта (QuickMeleeLockTime).
    // true — замах начался.
    UFUNCTION(BlueprintCallable, Category = "Combat")
    bool QuickMeleeAttack();

    // Идёт ли замах ножом с отдельной кнопки при огнестреле в руках (стрельба заперта).
    UFUNCTION(BlueprintPure, Category = "Combat")
    bool IsQuickMeleeInProgress() const;

    // Пока идёт замах ножом с отдельной кнопки, оружие в руках не стреляет.
    virtual void FireCurrentWeapon(AActor* Target) override;

    // Нож игрока бьёт и при огнестреле в руках — метке удара отдаём его всегда.
    virtual AMeleeWeapon* GetSwingMeleeWeapon() const override;

    // Доля денег, теряемая при смерти (для текста попапа смерти на HUD — чтобы не расходился
    // с фактическим штрафом при смене параметра). 0.50 = 50%.
    UFUNCTION(BlueprintPure, Category = "Death")
    float GetDeathMoneyLossFraction() const { return DeathMoneyLossFraction; }

    // --- Build 1.2: данные для экрана смерти (блок «Будет потеряно» + «Спасти рюкзак») ---

    // Доли потерь для текстов экрана смерти (живые из настроек, не литералы).
    UFUNCTION(BlueprintPure, Category = "Death")
    float GetDeathConsumableLossFraction() const { return DeathConsumableLossFraction; }

    UFUNCTION(BlueprintPure, Category = "Death")
    float GetDeathRescuedLossFraction() const { return DeathRescuedLossFraction; }

    // Деньги на момент смерти (снимок HandleDeath) — база плана потерь и превью.
    UFUNCTION(BlueprintPure, Category = "Death")
    float GetMoneyAtDeath() const { return MoneyAtDeath; }

    // Номер смерти за сессию (параметр аналитики ad_backpack_button_shown, ТЗ №1 п.5).
    UFUNCTION(BlueprintPure, Category = "Death")
    int32 GetDeathCountThisSession() const { return DeathCountThisSession; }

    // Кандидаты на потерю: НЕэкипированные расходники рюкзака, в порядке инвентаря
    // (тот же порядок использует применение плана — превью не разойдётся с фактом).
    TArray<AMasterInventoryItem*> GetDeathLossCandidates() const;

    // План потерь для показа и применения. bBackpackRescued=true — вариант «после ролика».
    DeathLoss::FPlan ComputeDeathLossPlan(bool bBackpackRescued) const;

    UFUNCTION(BlueprintPure, Category = "Ads")
    int32 GetBackpackAdDailyLimit() const { return BackpackAdDailyLimit; }

    // --- Build 1.2: суммарное игровое время + счётчики rewarded-рекламы (хранятся в сейве) ---

    // Суммарное игровое время профиля с установки, сек (сейв + несброшенный остаток сессии).
    // По нему работает глобальный запрет рекламы до порога AdMinPlaytimeSeconds (AdGating).
    UFUNCTION(BlueprintPure, Category = "Ads")
    float GetTotalPlayTimeSeconds() const { return SavedPlayTimeBase + UnflushedPlayTime; }

    // Порог игрового времени для рекламы (ТЗ В1) — его передают точки показа в AdGating.
    UFUNCTION(BlueprintPure, Category = "Ads")
    float GetAdMinPlaytimeSeconds() const { return AdMinPlaytimeSeconds; }

    // Использований «Спасти рюкзак» за сегодняшние календарные сутки (лимит 3/сутки).
    int32 GetBackpackAdUsesToday() const;

    // Засчитать использование «Спасти рюкзак» (пишет счётчик в сейв). Звать ПОСЛЕ досмотра.
    void RegisterBackpackAdUse();

    // Использований «Продать дороже» за сегодня (лимит настраивается в магазине, ТЗ: 4).
    int32 GetShopAdUsesToday() const;

    // Прошло ли CooldownSeconds с прошлого «Продать дороже» (ТЗ №2: 3 минуты).
    bool IsShopAdCooldownPassed(float CooldownSeconds) const;

    // Засчитать использование «Продать дороже» (счётчик + момент — в сейв).
    void RegisterShopAdUse();

    // --- Сейв/респаун API (GDD §7.8) ---

    // Сохраняет текущее состояние (статы + позиция) в слот. Вызывается костром (автосейв)
    // и доступно из UI/кнопки (ручной сейв, задел). Возвращает true при успехе.
    UFUNCTION(BlueprintCallable, Category = "Save")
    bool SaveGame();

    // Загружает сейв в текущего игрока (статы + позиция). Возвращает true, если сейв был.
    // Респаун после смерти зовёт ИМЕННО эту версию (инвентарь между чекпоинтами НЕ откатывается —
    // это текущее поведение, ломать нельзя); полное восстановление — LoadGameForContinue.
    UFUNCTION(BlueprintCallable, Category = "Save")
    bool LoadGame();

    // Б3 («Продолжить» на стартовом экране): статы+позиция (как LoadGame) ПЛЮС содержимое
    // рюкзака, экипированная броня и журнал квестов. Отдельная функция от LoadGame — иначе
    // смерть/респаун откатывали бы инвентарь до последнего автосейва костра при КАЖДОЙ смерти.
    // Точка из слота дальше RespawnNearCampfireRadius от костра (испорченный сейв старой
    // сборки) лечится перестановкой к костру — как при смертельном возрождении.
    // Возвращает true, если реальный сейв был и восстановление прошло.
    UFUNCTION(BlueprintCallable, Category = "Save")
    bool LoadGameForContinue();

    // Б3 («Новая игра» поверх существующего сейва, ТЗ издателя п.4 «честно стирает прогресс»):
    // удаляет слот сейва и приводит ЖИВЫЕ статы/позицию/накопитель времени к стартовым значениям
    // новой игры. Нужна отдельно от BeginPlay: пока сейв ещё существовал, BeginPlay применил
    // «статы как при загрузке» (полные HP/деньги), а не «половина HP» новой игры.
    UFUNCTION(BlueprintCallable, Category = "Save")
    void ResetToNewGame();

    // Есть ли сохранение в слоте С РЕАЛЬНЫМ ПРОГРЕССОМ (bHasData=true у объекта в слоте), а не
    // просто существование файла слота: FlushPlayTime создаёт файл уже через минуту игры (только
    // накопитель времени, bHasData остаётся false), поэтому «файл есть» и «есть что продолжать» —
    // РАЗНЫЕ вещи (Б3, находка лида по журналу с телефона).
    UFUNCTION(BlueprintPure, Category = "Save")
    bool HasSaveGame() const;

    // --- Работа с сохранением БЕЗ ЖИВОГО ПЕРСОНАЖА (переезд запуска на загрузочный уровень,
    // ADR-067 п.5). На загрузочном уровне пешки нет вовсе, а главное меню обязано знать, есть
    // ли что продолжать, и уметь стереть сохранение по кнопке «Новая игра». Логика та же самая:
    // проверка ниже — источник истины, а HasSaveGame() у живого персонажа зовёт именно её,
    // чтобы два места не разошлись. ---

    // Есть ли в слоте сохранение С РЕАЛЬНЫМ ПРОГРЕССОМ: файл слота существует И у объекта в
    // слоте взведён признак реальных данных (bHasData).
    static bool HasSaveGameInSlot(const FString& SlotName, int32 UserIndex);

    // То же для слота по умолчанию — им и играют (имя слота берётся из умолчаний класса).
    static bool HasDefaultSaveGame();

    // Стереть слот сохранения. Живых статов эта функция не касается намеренно: на загрузочном
    // уровне персонажа ещё нет, а в новом мире он рождается заново и в BeginPlay сам берёт
    // стартовые значения новой игры — ровно потому, что сохранения больше нет.
    static void DeleteSaveInSlot(const FString& SlotName, int32 UserIndex);
    static void DeleteDefaultSaveGame();

    // Имя и номер слота по умолчанию — для мест, где живой пешки нет. Значения читаются из
    // умолчаний класса, а не пишутся строкой второй раз.
    static FString GetDefaultSaveSlotName();
    static int32 GetDefaultSaveUserIndex();

    // Сохранение У КОСТРА (подход 3 волны меню): обычное сохранение ПЛЮС короткая всплывающая
    // надпись «Прогресс сохранён» тем же тостом, что подсказки обучения (спека
    // glavnoe-menu-spec.md, раздел «Сохранение»). Отдельно от SaveGame(), потому что надпись
    // нужна ИМЕННО у костра: пере-сохранение после смерти игроку в этот момент показывать нечего.
    UFUNCTION(BlueprintCallable, Category = "Save")
    bool SaveGameAtCampfire();

    // Идёт восстановление «Продолжить» (LoadGameForContinue) прямо сейчас. ⛔ ФИКС
    // КРИТИЧЕСКОГО бага сейвов (ADR-076 п.1): восстановление ТЕЛЕПОРТИРУЕТ игрока в зону
    // костра (сейв-точка всегда у костра), телепорт синхронно жмёт триггер костра, и его
    // автосейв ПЕРЕЗАПИСЫВАЛ слот недовосстановленным состоянием — пустой рюкзак/журнал,
    // а флаги интро выживали через CopyRetentionData. Отсюда симптом Рината: первый
    // перезапуск играет по ещё живому слоту (и сам его потрошит), второй — стартует «с
    // нуля, но без интро». Пока флаг поднят, костёр пропускает автосейв (Campfire.cpp),
    // а SaveGame() отказывает второй линией обороны.
    bool IsRestoringSaveState() const { return bRestoringSaveState; }

    // ADR-076 п.2: радиус группового обыска — настройка на BP игрока (поле в Loot-блоке);
    // контроллер берёт значение отсюда.
    float GetCorpseGroupSearchRadius() const { return CorpseGroupSearchRadius; }

    // Есть ли несохранённый прогресс (меню паузы спрашивает подтверждение перед выходом в
    // главное меню — спека: «Возврат в меню из паузы — с подтверждением, если прогресс не
    // сохранён»). Что считается прогрессом — см. FSavedProgressSnapshot ниже.
    UFUNCTION(BlueprintPure, Category = "Save")
    bool IsProgressUnsaved() const;

    // Имя слота сохранения и номер пользователя. Слот — ПАРАМЕТР персонажа, а не константа
    // (архитектурная оговорка спеки: слоты можно будет добавить позже без переделки), поэтому
    // всем, кому нужен слот игрока (например QA-очистка сейва в контроллере), брать его здесь,
    // а не писать имя строкой у себя.
    const FString& GetSaveSlotName() const { return SaveSlotName; }
    int32 GetSaveUserIndex() const { return SaveUserIndex; }

    // Чистое правило вибрации при уроне (решение game-lead 08-09): трясём телефон, только если
    // игрок не выключил вибрацию в настройках И урон реально прошёл (нулевой урон, броня в
    // ноль, god-mode — не повод трястись). Вынесено отдельно, чтобы гоняться автотестом.
    static bool ShouldPlayDamageVibration(bool bVibrationEnabled, float AppliedDamage);

    // Применить громкости с экрана настроек (ADR-062, подход 2) к УЖЕ ИГРАЮЩИМ зацикленным
    // звукам: фоновому эмбиенту (канал музыки) и дыханию при хромоте (канал эффектов).
    // Разовые звуки (шаги, выстрелы, удары) берут громкость сами в момент проигрывания.
    // Зовёт контроллер после каждой правки настройки — звук меняется сразу, без перезапуска.
    void ApplyAudioSettings();

    // --- Этап F: доступ к слоту для полей удержания (ежедневка F2 / подсказки F1) ---

    // Грузит объект сейва из слота либо создаёт свежий (bHasData=false — такой LoadGame
    // игнорирует, позиция/статы не пострадают). Для компонентов удержания, которые правят
    // ТОЛЬКО свои поля и пишут обратно WriteSaveObject.
    UContrarySaveGame* LoadOrCreateSaveObject() const;

    // Пишет объект сейва обратно в слот. true при успехе.
    bool WriteSaveObject(UContrarySaveGame* Save) const;

    // Компонент онбординга (F1) — контроллер дёргает TryShowHint по событиям.
    UFUNCTION(BlueprintPure, Category = "Retention")
    UOnboardingComponent* GetOnboarding() const { return Onboarding; }

    // Компонент ежедневной награды (F2) — контроллер сообщает о закрытии диалога старосты
    // (Build 1: окно награды отложено до конца интро, NotifyElderDialogClosed).
    UFUNCTION(BlueprintPure, Category = "Retention")
    UDailyRewardComponent* GetDailyReward() const { return DailyReward; }

    // --- Тестирование брони без UI (Фаза 4, UI — отдельная волна) ---
    // Консольные команды (открыть консоль `~`, ввести имя). Pawn должен быть под управлением.
    //   EquipTestArmor   — (пере)спавнит и надевает тест-комплект Test*ArmorClass (дефолт — полный Т3).
    //   UnequipTestArmor — снимает броню всех слотов (возврат базовых мешей тела = одежды Т0).
    // Позволяют наблюдать смену модульного меша слота и пересчёт суммарной защиты.

    UFUNCTION(Exec, Category = "Equipment|Armor|Debug")
    void EquipTestArmor();

    UFUNCTION(Exec, Category = "Equipment|Armor|Debug")
    void UnequipTestArmor();

    // --- Действия UI-инвентаря (Фаза 4, GDD §7.4) ---
    // Высокоуровневые операции инвентаря (вызываются из AContrarySurvivorHUD по клику).
    // Знание о Stats/EquipArmor/Inventory сосредоточено здесь, у владельца предметов.

    // Использовать предмет рюкзака по клику: броня -> надеть (EquipArmor + пометить экип);
    // расходник -> применить эффект (еда/вода через Stats) и удалить из рюкзака.
    UFUNCTION(BlueprintCallable, Category = "Inventory")
    void Inv_UseBackpackItem(AMasterInventoryItem* Item);

    // Выбросить предмет рюкзака (удалить из инвентаря). Экипированную броню сперва снимает.
    UFUNCTION(BlueprintCallable, Category = "Inventory")
    void Inv_DropItem(AMasterInventoryItem* Item);

    // Сюжетный предмет (AMasterInventoryItem::bStoryItem: снаряжение учёных главы 2) продать,
    // выбросить и переложить в чужое хранилище нельзя. true — это сюжетный предмет: действие
    // отменяется, игрок видит сообщение [235]. Его зовут все пути выброса и продажи.
    bool RefuseStoryItem(const AMasterInventoryItem* Item) const;

    // Снять броню из слота (клик по слоту paper-doll): UnequipArmor + вернуть предмет в рюкзак
    // (как неэкипированный), чтобы его было видно/можно надеть заново.
    UFUNCTION(BlueprintCallable, Category = "Inventory")
    void Inv_UnequipSlot(EArmorSlot Slot);

    // Положить в рюкзак Count расходников заданного типа (еда/вода/бинт). Один вход для
    // сюжетной выдачи предметов: сам спавнит предмет, проставляет служебный ключ и
    // переводимое название из AConsumableItem и прячет визуал (предмет рюкзака — это
    // данные, а не объект на сцене). Возвращает, сколько штук реально легло в рюкзак.
    int32 GiveConsumableToBackpack(EConsumableType Type, int32 Count = 1);

    // Положить в сумку предмет по строке таблицы предметов (10.10.2026: предметы заданий —
    // ноутбук при взятии, двустволка и патроны в награду). Патроны (класс строки — пачка
    // патронов) приходят числом патронов и доливаются в пачки своего вида; стакаемое — одним
    // предметом со счётчиком; остальное — копиями. Огнестрел кладётся В СУМКУ (в слот его
    // переносит сам игрок, как купленный) и БЕЗ запаса патронов своего класса: сколько
    // патронов положено, задаёт сама награда отдельной строкой. Возвращает, сколько выдано.
    int32 GiveItemFromRow(FName RowName, int32 Count = 1);

    // --- Магазин торговца (Фаза 4, экономика — GDD §7.6) ---
    // Вызываются из AContrarySurvivorHUD по клику в экране магазина.

    // Купить позицию каталога (qty=1). Тонкая обёртка над Shop_BuyEntryQty — сохраняет старые
    // call-site'ы (QA-клавиши/HUD). Возвращает true при успешной покупке.
    bool Shop_BuyEntry(const FShopEntry& Entry);

    // Купить Qty единиц позиции каталога: проверяет деньги на Qty*Price, выдаёт товар (патроны —
    // в рюкзак стаком; предметы — Qty копий в рюкзак) и списывает цену. Слайдер магазина зовёт
    // это с выбранным количеством (Фаза 5, STALKER 2-стиль). Возвращает true при успехе.
    bool Shop_BuyEntryQty(const FShopEntry& Entry, int32 Qty);

    // --- Подготовительный шаг задания: купить предмет и поставить в слот (11.10.2026) ---

    // Цена покупки позиции для этого героя: обычная либо со скидкой по заданию (тогда
    // OutDeal — это задание; у него же подписи для плитки товара).
    float GetShopBuyPrice(const FShopEntry& Entry, const FQuest** OutDeal = nullptr) const;

    // Где у героя предмет такой строки таблицы: в слоте оружия, в сумке или нигде.
    EQuestPrepPossession GetItemPossession(FName ItemRow) const;

    // Тот ли это предмет, что строка таблицы (у вещей без строки — по классу строки).
    static bool DoesItemMatchRow(const AMasterInventoryItem* Item, FName ItemRow);

    // Предмет, который задание сейчас просит поставить в слот (плитка в сумке мигает): купленный
    // по подготовительному шагу либо полученный в награду (FQuest::RewardEquipItemRow).
    bool IsQuestPrepItemToEquip(const AMasterInventoryItem* Item) const;

    // Подсказка задания «что делать с только что купленным предметом» (закрыть торговлю,
    // открыть сумку, поставить в слот): текст из данных задания, пусто — подсказки нет.
    FText GetPrepBoughtHint(FName BoughtItemRow) const;

    // Показать эту подсказку всплывающим сообщением (зовёт покупка у торговца).
    void ShowPrepBoughtHint(FName BoughtItemRow);

    // Сверить шаги заданий (подготовительный шаг и проводник к награде) с сумкой и слотами.
    // Зовёт контроллер каждый кадр; дёшево, пока ни одно задание шагов не ждёт.
    void UpdateQuestPrepSteps();

    // --- Запись хода игры без костра (11.10.2026) ---
    // Журнал заданий, сумка и память баз должны лежать в сохранении согласованно: зачистка
    // базы пишется в сохранение сразу, поэтому и ход задания пишется сразу — при засчитанном
    // убийстве, подобранном предмете задания, взятии и сдаче, а ещё когда приложение уходит
    // в фон или закрывается.

    // Попросить запись при ближайшем удобном кадре (несколько просьб подряд — одна запись).
    void RequestAutoSave(const TCHAR* Reason);
    bool HasPendingAutoSave() const { return bAutoSavePending; }
    // Записать, если просили и сейчас можно. Зовёт контроллер каждый кадр.
    bool FlushAutoSave();
    // Записать прямо сейчас (уход приложения в фон). false — сейчас писать нельзя или нечего.
    bool AutoSaveNow(const TCHAR* Reason);
    // Можно ли сейчас писать: герой жив, не идёт восстановление, игра уже начата.
    bool CanAutoSave() const;

    // После загрузки: база, которую сохранение помнит зачищенной, а идущее задание — нет,
    // взводится заново (страховка для сохранений, записанных до 11.10.2026).
    int32 RepairQuestTargetsAfterLoad();

    UFUNCTION()
    void HandleQuestChangedForAutoSave(const FQuest& Quest);

private:
    bool bAutoSavePending = false;

public:

    // Продать предмет рюкзака за SellPrice (целиком): экип. броню сначала снимает, удаляет
    // предмет, начисляет деньги. Для нестакающихся предметов.
    void Shop_SellItem(AMasterInventoryItem* Item, float SellPrice);

    // Продать Qty единиц из стака патронов (AAmmoItem) за UnitSellPrice за патрон. Уменьшает
    // StackCount; пустую пачку удаляет. Для прочих предметов — продаёт целиком (Qty игнор).
    void Shop_SellItemQty(AMasterInventoryItem* Item, float UnitSellPrice, int32 Qty);

    // --- Патроны как стак-предмет рюкзака (Фаза 5, STALKER 2-стиль) ---

    // ВИД ПАТРОНА (двустволка, 09.10.2026): все три функции ниже работают с пачками ОДНОГО
    // вида — имя строки таблицы предметов (ammo_9mm, ammo_12g; см. ContraryAmmo в AAmmoItem.h).
    // Пустое имя = прежний пистолетный патрон, поэтому старые вызовы без вида не изменились.
    // Вид берут у оружия (ARangedWeapon::GetAmmoType): дробь не заряжается в пистолет.

    // Суммарно патронов этого вида во всех пачках (AAmmoItem) рюкзака.
    UFUNCTION(BlueprintPure, Category = "Inventory|Ammo")
    int32 GetReserveAmmoInInventory(FName AmmoType = NAME_None) const;

    // Добавить патроны этого вида в рюкзак стаком: пополняет первую неполную пачку, остаток —
    // новой пачкой.
    UFUNCTION(BlueprintCallable, Category = "Inventory|Ammo")
    void AddAmmoToInventory(int32 Amount, FName AmmoType = NAME_None);

    // Изъять до Amount патронов этого вида из рюкзака (для перезарядки). Возвращает реально
    // изъятое; опустошённые пачки удаляются.
    UFUNCTION(BlueprintCallable, Category = "Inventory|Ammo")
    int32 TakeAmmoFromInventory(int32 Amount, FName AmmoType = NAME_None);

    // Перезарядка игрока: сперва пополняет резерв оружия из пачки патронов рюкзака, затем —
    // штатный перенос резерв->обойма (база). Переопределяет AMasterHumanoidCharacter.
    virtual void ReloadCurrentWeapon() override;

    // DEBUG-команда наполнения рюкзака тестовыми предметами (консоль `~`, ввести GiveTestItems):
    // пара расходников (еда+вода) + запасная броня головы/торса — чтобы было что
    // надевать/использовать/выбрасывать в Play без редактора и без BP-ассетов.
    UFUNCTION(Exec, Category = "Inventory|Debug")
    void GiveTestItems();

protected:
    // Смерть игрока (привязана к Stats->OnDeath): респаун на последней точке сейва
    // (костёр) + штраф «вне деревни» (ADR-027). Экипировка/оружие/квест-предметы сохраняются.
    virtual void HandleDeath() override;

    // Пересчитывает хромоту по текущему HP (Build 1): HP на пороге и ниже — сниженная скорость
    // ходьбы (+ зацикленный звук дыхания, если задан), выше — обычная. Привязана к
    // UStatsComponent::OnHealthChanged и вызывается один раз в BeginPlay. Сигнатура совпадает
    // с делегатом FOnHealthChanged (NewHealth, MaxHealth).
    UFUNCTION()
    void UpdateLimpState(float NewHealth, float InMaxHealth);

    // Ведёт экранный индикатор хромоты (Build 1, приёмка Рината 07-27): лениво создаёт кодовый
    // виджет (без .uasset), держит его в viewport и ловит момент первого показа развёрнутой
    // подсказки (свободное управление: интро передало управление, модалки закрыты).
    // Зовётся из Tick — дёшево, сплошные ранние выходы. Видимость плашки ведёт сам виджет.
    void UpdateLimpIndicator();

    // Разовая развёрнутая подсказка: показать (по таймеру задержки — поле FirstHintDelay на
    // ULimpIndicatorWidget) и по истечении его же FirstHintDuration вернуть плашке компактный
    // текст индикатора.
    void ShowLimpFirstHint();
    void EndLimpFirstHint();

    // Build 1.2 (заменяет DropConsumablesAsBag из ADR-027): снимает из рюкзака Plan.LostItems
    // расходников (в порядке инвентаря); первые Plan.DroppedItems + Plan.DroppedMoney падают
    // возвращаемым «мешком» (APickup) на месте гибели, остальное уничтожается.
    // Квест-предметы/ресурсы/экипировка не трогаются.
    void DropDeathLoss(const FVector& DeathLoc, const DeathLoss::FPlan& Plan);

    // Build 1.2 (заменяет ApplyMoneyDeathPenalty): выставляет деньги в
    // (MoneyAtDeath - Plan.LostMoney) ПОСЛЕ загрузки сейва (иначе LoadGame перетёр бы
    // баланс) + пере-сохранение (анти-reload-эксплойт, как раньше).
    void ApplyDeathMoneyLoss(const DeathLoss::FPlan& Plan);

    // Применённая из сейва точка обязана быть у костра возрождения. Позицию в слот пишут и
    // автосохранения по ходу задания (точка в поле), поэтому точка дальше
    // RespawnNearCampfireRadius от костра возрождения переставляется к нему (в стороне от
    // огня, лицом к нему, Z по полу). Костёр возрождения — FindRespawnCampfire: последний, у
    // которого герой сохранялся, а не ближайший к точке слота (21.10.2026: ближайшим к
    // автосохранению у логова волков оказывался костёр внутри закрытой базы учёных — герой
    // возрождался запертым). Мир без костра (служебный/тестовый) — точка не меняется. Зовётся из
    // обоих путей применения сейва: Respawn() (решение лида 08-06, вариант 1+3) и
    // LoadGameForContinue() (08-07). ContextTag — префикс строк лога («DEATH RESPAWN» / «CONTINUE»).
    void RelocateToCampfireIfSavedPointFar(const TCHAR* ContextTag);

    // Костёр возрождения: костёр-точка сохранения, ближайший к месту последнего костра, у
    // которого герой сохранялся (LastCampfireLocation); пока такого нет (и в сохранениях
    // старых версий) — ближайший к месту появления героя в начале игры (костёр деревни).
    class ACampfire* FindRespawnCampfire() const;

public:
    // Костёр зовёт перед сохранением у себя: с этого момента возрождение — у него.
    void RememberRespawnCampfire(const class ACampfire* Campfire);

protected:

    // Сброс накопленного игрового времени сессии в сейв (таймер PlaytimeFlushInterval).
    void FlushPlayTime();

    // Применяет загруженный сейв к игроку (статы + телепорт в точку респауна).
    void ApplySaveData(const UContrarySaveGame* Save);

    // Б3 (LoadGameForContinue): спавнит предметы Save->InventoryEntries в рюкзак (скрытые, как
    // остальные предметы-данные); записи с bEquipped=true, кроме этого, надеваются (EquipArmor).
    void RestoreInventoryAndArmor(const UContrarySaveGame* Save);

private:
    // Стартовый трансформ (фолбэк-точка респауна, если сейва ещё нет).
    FTransform InitialSpawnTransform;

    // Последний костёр, у которого герой сохранялся (пишется в слот и читается из него).
    bool bHasLastCampfire = false;
    FVector LastCampfireLocation = FVector::ZeroVector;

    // Поднят на время LoadGameForContinue (см. IsRestoringSaveState — фикс ADR-076 п.1:
    // автосейв костра от телепорта восстановления перезаписывал слот пустым состоянием).
    bool bRestoringSaveState = false;

    // --- Экран смерти (#26): трекинг текущей жизни ---
    // Момент (World time) начала текущей жизни: ставится в BeginPlay и сбрасывается в Respawn.
    float LifeStartTime = 0.0f;

    // Длительность последней жизни (сек) — фиксируется в HandleDeath для экрана смерти.
    float LastLifeDuration = 0.0f;

    // Читаемое имя последнего нанёсшего урон (для «от кого погиб»). Обновляется в TakeDamage.
    // Кто убил — ПЕРЕВОДИМЫЙ текст: игрок читает его на экране смерти каждый раз, когда
    // погибает (ADR-050). Служебное имя объекта сюда НЕ попадает: неизвестный источник
    // урона даёт «Неизвестно», а сам объект уходит в лог (протечка вида BP_..._C_2).
    FText LastDamagerName = NSLOCTEXT("Death", "KillerUnknown", "Неизвестно");

    // Тот же последний нанёсший урон, но типом для статистики (см. GetKillerAnalyticsType).
    // Обновляется и сбрасывается вместе с LastDamagerName.
    FString LastDamagerAnalyticsType = TEXT("other");

    // Счётчик убитых игроком врагов за сессию (инкремент RegisterEnemyKill).
    int32 EnemyKillCount = 0;

    // A4/ADR-027: место гибели (для «мешка» расходников) — снимок в HandleDeath ДО телепорта респауна.
    FVector DeathDropLocation = FVector::ZeroVector;

    // Build 1.2: деньги на момент смерти (снимок HandleDeath) — база плана потерь: превью
    // на экране смерти и фактическое списание считаются от ОДНОГО числа.
    float MoneyAtDeath = 0.0f;

    // Номер смерти за сессию (аналитика ТЗ №1). Инкремент в HandleDeath.
    int32 DeathCountThisSession = 0;

    // Build 1.2.1 (ТЗ Е): анимация смерти запущена (меш ушёл в Single Node) — Respawn
    // обязан вернуть режим AnimationBlueprint, иначе игрок остался бы в позе смерти.
    bool bDeathAnimPlayed = false;

    // --- Build 1.2: накопитель игрового времени (гейт «15 минут без рекламы») ---
    // База из сейва (читается в BeginPlay, обновляется при сбросе) + несброшенный остаток.
    float SavedPlayTimeBase = 0.0f;
    float UnflushedPlayTime = 0.0f;
    FTimerHandle PlaytimeFlushTimer;

    // Оружие игрока: два слота огнестрела (короткое и длинное двуручное, 10.10.2026) и нож
    // (заспавнен в BeginPlay). CurrentWeapon базы указывает на то, что в руках.
    UPROPERTY()
    AMasterWeapon* SidearmWeaponInstance = nullptr;

    UPROPERTY()
    AMasterWeapon* LongWeaponInstance = nullptr;

    // Слот ствола, который был в руках последним: с ножа кнопка смены оружия возвращает к нему.
    EFirearmSlot PreferredFirearmSlot = EFirearmSlot::Sidearm;

    // Ссылка на поле слота (для записи). Неизвестный слот — короткое.
    AMasterWeapon*& FirearmSlotRef(EFirearmSlot Slot);

    // Взять оружие в руки: прежнее прячется, новое крепится и показывается; замах ножом с
    // отдельной кнопки, если шёл, завершается.
    void TakeWeaponInHands(AMasterWeapon* Target);

    // --- Замах ножом с отдельной кнопки при огнестреле в руках ---
    // Ствол, спрятанный на время замаха (нож показан в ладони вместо него). Пусто — замаха нет.
    UPROPERTY()
    AMasterWeapon* QuickMeleeHiddenWeapon = nullptr;

    FTimerHandle QuickMeleeTimerHandle;

    // Вернуть ствол в ладонь и спрятать нож (по таймеру замаха и при любой смене оружия).
    void EndQuickMeleeVisual();

    UPROPERTY()
    AMasterWeapon* MeleeWeaponInstance = nullptr;

    // Кэш инвентаря (UInventoryComponent на базе AMasterHumanoidCharacter, защищён).
    // Доступ к нему — через каст в .cpp (Inventory protected в базе).

    // Альфа арки грейда интро [0..1]: 1 = нормальный грейд (по умолчанию, обычная игра),
    // 0 = старт интро (темнее/обесцвеченнее). Ведёт интро-последовательность (SetIntroGradeAlpha).
    float IntroGradeAlpha = 1.0f;

    // --- Рантайм-состояние процедурных эффектов камеры (#28) ---
    // Накопленное время для синусного «дыхания».
    float CameraBreathingTime = 0.0f;

    // Текущее сглаженное смещение look-ahead/боевого смещения (world XY), интерполируется в Tick.
    FVector CameraLookAheadOffset = FVector::ZeroVector;

    // Идёт возврат камеры из боя: офсет ведём мягкой CombatCameraExitInterpSpeed, пока он не
    // догонит цель исследования (иначе выход из боя дёргался бы на скорости look-ahead).
    bool bCombatCameraRecovering = false;

    // --- Рантайм тряски камеры (D5) ---
    // Текущая «травма» [0..1] (копится AddCameraShake, затухает CameraShakeDecay).
    float CameraShakeTrauma = 0.0f;

    // Накопленное время пробега по шуму Перлина (масштабируется CameraShakeFrequency).
    float CameraShakeTime = 0.0f;

    // --- Несохранённый прогресс (подход 3 волны меню) ---
    //
    // Снимок того, что игрок ЗАРАБОТАЛ, на момент последнего сохранения (или загрузки).
    // Прогрессом считаем ровно три вещи: деньги, содержимое рюкзака и состояние журнала
    // квестов. Постоянно ползущие сами по себе здоровье/голод/жажда и координаты игрока в
    // снимок НЕ входят намеренно: они меняются каждую секунду просто от ходьбы, и вопрос
    // «выйти без сохранения?» выскакивал бы всегда, а значит перестал бы что-либо значить.
    struct FSavedProgressSnapshot
    {
        bool bValid = false;   // снимка ещё не было: сохранения в этой сессии не случилось
        int32 Money = 0;
        int32 ItemUnits = 0;   // суммарное количество предметов в рюкзаке с учётом стаков
        int32 QuestCount = 0;
        int32 TurnedInQuests = 0;
    };

    FSavedProgressSnapshot SavedProgress;

    // Снять снимок текущего состояния (зовётся после успешного сохранения и после загрузки).
    void CaptureProgressSnapshot();

    // Собрать снимок из живого состояния — общий код для съёмки и для сравнения.
    FSavedProgressSnapshot MakeProgressSnapshot() const;

    // Короткий импульс вибрации телефона. Работает через штатный механизм отдачи движка
    // (APlayerController::PlayDynamicForceFeedback): на Android он и крутит вибромотор,
    // на ПК — отдачу геймпада, если он есть. Выключатель игрока проверяется здесь.
    void PlayVibration(float Intensity, float Duration) const;

    // --- Аудио-рантайм (Демо) ---
    // Накопитель времени для интервала шагов.
    float FootstepAccumulator = 0.0f;

    // Активный компонент фонового эмбиента (зациклен, не авто-уничтожается).
    UPROPERTY()
    UAudioComponent* AmbienceComponent = nullptr;

public:
    // Приглушить/вернуть лесной фон на время главного меню (жалоба Рината 08-09: «в меню
    // играет Ambient локации, поют птицы»).
    //
    // ⛔ ПОЧЕМУ НАПРЯМУЮ, А НЕ ОБЩИМ ФИЛЬТРОМ. Фон заводится через SpawnSound2D, а этот путь
    // помечает звук ЗВУКОМ ИНТЕРФЕЙСА (GameplayStatics.cpp:1669). Из-за этого его не глушит
    // ни пауза мира, ни наш общий отбор звуков мира — он интерфейсные пропускает намеренно,
    // иначе онемели бы кнопки и музыка. Живая сессия это и показала: «найдено 1, заглушено 0,
    // пропущено: интерфейсных 1». Поэтому лесной фон глушим ПО ССЫЛКЕ, не полагаясь на признак.
    // Возвращает true, если состояние поменялось (для журнала владельца).
    bool SetAmbienceSilenced(bool bSilenced);

    // Молчит ли сейчас лесной фон (для автотестов и владельца).
    bool IsAmbienceSilenced() const { return bAmbienceSilenced; }

    // Множитель громкости лесного фона на время боя (задача №5, ТЗ 30.08: «звук уровня на
    // время боя приглушается на 30 %, после боя возвращается»). 1 — обычная громкость.
    // Зовёт контроллер игрока из опроса боевой музыки, плавность обеспечивает он же.
    void SetAmbienceCombatDuck(float InMultiplier);

private:
    // Фон приглушён нами на время меню (чтобы не трогать чужую паузу и не гасить дважды).
    bool bAmbienceSilenced = false;

    // Текущий боевой множитель громкости фона [0..1] (см. SetAmbienceCombatDuck). Участвует
    // и в ApplyAudioSettings — смена настроек громкости приглушение не перетирает.
    float AmbienceCombatDuck = 1.0f;

    // --- Хромота (Build 1) ---
    // Хромает ли игрок сейчас (HP на пороге и ниже) — меняем скорость/звук только на смене состояния.
    bool bLimping = false;

    // Активный зациклённый звук тяжёлого дыхания при хромоте (если LimpBreathingSound задан).
    UPROPERTY()
    UAudioComponent* LimpBreathingComponent = nullptr;

    // Экранный индикатор хромоты (кодовый UMG-виджет; создаётся лениво в UpdateLimpIndicator,
    // когда игрок впервые захромал и есть локальный контроллер с вьюпортом).
    UPROPERTY()
    TObjectPtr<ULimpIndicatorWidget> LimpIndicatorWidget;

    // «Раз за сессию» для развёрнутой подсказки — чистая логика (покрыта headless-тестом).
    FLimpFirstHintState LimpFirstHint;

    // Развёрнутая подсказка сейчас на плашке (между Show и End) — чтобы виджет, созданный
    // с опозданием, получил правильный текст.
    bool bLimpHintExpandedActive = false;

    // Один таймер на обе фазы подсказки: задержка показа, затем длительность показа.
    FTimerHandle LimpHintTimer;

    // Староста уже выдал подарок первой встречи (копия признака bElderFirstGiftGiven из
    // сохранения: читается в BeginPlay, ставится NotifyElderGiftGiven, сбрасывается новой
    // игрой). Нужна в памяти, потому что правило хромоты спрашивает её каждый кадр.
    bool bElderGiftGiven = false;

    // Копии признаков сохранения bElderNotebookHintShown и ElderNotebookWaitEndPlayTime
    // (см. MarkElderNotebookHintShown): читаются в BeginPlay и при «Продолжить», сбрасываются
    // новой игрой.
    bool bElderNotebookHintShown = false;
    float ElderNotebookWaitEndPlayTime = -1.0f;

    // Разложить признаки ожидания из объекта сохранения по полям выше.
    void ApplyStoryStateFromSave(const UContrarySaveGame* Save);
};

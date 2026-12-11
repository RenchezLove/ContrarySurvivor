// Fill out your copyright notice in the Description page of Project Settings.


// PlayerCharacter.cpp
// Fill out your copyright notice in the Description page of Project Settings.


#include "PlayerCharacter.h"
#include "ContrarySurvivor/UI/GameScreenLayer.h" // окна — в область игры (сжимается под баннер)
#include "Camera/CameraComponent.h"
#include "Engine/Scene.h" // FPostProcessSettings / AEM_Manual (постобработка камеры, Build 1)
#include "GameFramework/SpringArmComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "EnhancedInputSubsystems.h"
#include "GameFramework/Controller.h" // Enhanced Input
#include "ContrarySurvivor/Components/StatsComponent.h"
#include "ContrarySurvivor/Components/QuestComponent.h"
#include "ContrarySurvivor/Components/MapExplorationComponent.h" // карта КПК открывается по мере исследования
#include "ContrarySurvivor/Chapter2/Chapter2Component.h" // глава 2: аппарат, воздух, образцы, наёмник
#include "ContrarySurvivor/Chapter2/Chapter2Settings.h"  // [235] сюжетный предмет нельзя продать или выбросить
#include "ContrarySurvivor/Components/MeleeSectorIndicatorComponent.h" // Build 1.1: подсветка сектора ножа
#include "ContrarySurvivor/Retention/DailyRewardComponent.h" // Этап F2: ежедневная награда
#include "ContrarySurvivor/Retention/OnboardingComponent.h"  // Этап F1: онбординг-подсказки
#include "ContrarySurvivor/Analytics/AnalyticsSubsystem.h"   // Этап F3: события аналитики
#include "ContrarySurvivor/HUD/ContrarySurvivorHUD.h"         // слот LimpIndicatorWidgetClass (ADR-048)
#include "ContrarySurvivor/Save/ContrarySaveGame.h"
#include "ContrarySurvivor/Subsystems/SpawnPlacementUtils.h"
#include "Components/CapsuleComponent.h"
#include "UInventoryComponent.h"
#include "AMasterInventoryItem.h"
#include "AMeleeWeapon.h"
#include "AHeadArmor.h"
#include "ATorsoArmor.h"
#include "APantsArmor.h"
#include "AArmorTiers.h" // тест-комплект Т3 для QA-клавиши F3 (ADR-042)
#include "Engine/SkeletalMesh.h" // загрузка мешей одежды Т0 (ApplyStartClothing)
#include "Components/SkeletalMeshComponent.h" // Build 1.2.1 (ТЗ Е): возврат AnimBP после анимации смерти
#include "AConsumableItem.h"
#include "AAmmoItem.h" // патроны как стак-предмет рюкзака (Фаза 5)
#include "ARangedWeapon.h"
#include "ContrarySurvivor/Actors/ShopTypes.h" // FShopEntry, EShopEntryKind (A2)
#include "ContrarySurvivor/Data/ContraryItemLibrary.h" // ADR-075: покупка накладывает строку таблицы предметов
#include "ContrarySurvivor/Actors/Pickup.h"    // выброс = мировой пикап (BUG3)
#include "ContrarySurvivor/Actors/Campfire.h"  // смертельное возрождение — всегда у костра (вариант 1+3)
#include "ContrarySurvivor/Actors/MasterEnemyBase.h" // «Новая игра» сбрасывает память баз (баг Рината 23.08)
#include "ContrarySurvivor/Actors/StashChest.h"      // личный сундук: общее хранилище в сохранении
#include "ContrarySurvivor/Actors/LootCrate.h"
#include "ContrarySurvivor/Actors/ElderNPC.h"        // правило ожидания старосты после сценки про ноутбук
#include "ContrarySurvivor/Data/ContraryItemRow.h"   // класс строки предмета подготовительного шага
#include "EngineUtils.h"                        // TActorIterator: поиск костра по классу
#include "ContrarySurvivor/Controllers/ContrarySurvivorPlayerController.h" // CloseAllUI / экран смерти
#include "ContrarySurvivor/Controllers/EnemyAIController.h" // D6: реестр врагов для боевой камеры (ADR-035)
#include "ContrarySurvivor/Characters/WolfCharacter.h"  // #26: читаемое имя «от кого погиб»
#include "ContrarySurvivor/Characters/EnemyCharacter.h" // #26: читаемое имя «от кого погиб»
#include "ContrarySurvivor/ContrarySurvivor.h"  // LogQA
#include "ContrarySurvivor/Ads/AdGatingLogic.h"  // Build 1.2: суточные счётчики/кулдаун рекламы
#include "ContrarySurvivor/Debug/QADebug.h"      // QA god-mode (неуязвимость)
#include "ContrarySurvivor/Settings/ContrarySurvivorGameUserSettings.h" // громкость музыки/эффектов игрока
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundWave.h"
#include "Components/AudioComponent.h"
#include "NavigationInvokerComponent.h" // Navigation Invoker: навмеш следует за игроком
#include "UObject/ConstructorHelpers.h"
#include "TimerManager.h" // таймеры разовой подсказки хромоты (Build 1)

APlayerCharacter::APlayerCharacter()
{
    // Спринт игрока на 25% медленнее исходного; скорость обычной ходьбы сохраняется.
    SprintMultiplier *= 0.75f;

    // Камера в стиле Last Day on Earth (#20): пологий угол сверху, узкий FOV, плавный lag.
    // Конкретные значения берутся из тюнингуемых UPROPERTY (дефолты заданы в заголовке) и
    // применяются здесь + повторно в BeginPlay (ApplyCameraSettings) на случай BP-оверрайда.

    // Create Spring Arm Component
    SpringArmComponent = CreateDefaultSubobject<USpringArmComponent>(TEXT("SpringArm"));
    SpringArmComponent->SetupAttachment(RootComponent); // Attaching to RootComponent (CapsuleComponent)
    SpringArmComponent->TargetArmLength = CameraArmLength;          // Дистанция камеры (LDoE ~1000)
    SpringArmComponent->SetRelativeRotation(CameraBoomRotation);    // Угол LDoE (Pitch ~-55, Yaw 90)

    SpringArmComponent->bDoCollisionTest = false;
    //Disable collision chek for springarm. If true -> When spring arm is overlaped by something -> Camera movese closer to player

    // Камера фиксирована относительно мира (top-down/LDoE): не наследует вращение пешки/контроллера.
    SpringArmComponent->bUsePawnControlRotation = false;
    SpringArmComponent->bInheritPitch = false;
    SpringArmComponent->bInheritYaw   = false;
    SpringArmComponent->bInheritRoll  = false;

    // Плавное отставание (lag) — лёгкое «оживление» движения камеры.
    SpringArmComponent->bEnableCameraLag       = bEnableCameraLag;
    SpringArmComponent->CameraLagSpeed         = CameraLagSpeed;
    SpringArmComponent->CameraLagMaxDistance   = CameraLagMaxDistance;

    // Create Camera Component
    CameraComponent = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
    CameraComponent->SetupAttachment(SpringArmComponent, USpringArmComponent::SocketName); // Attach to   SpringArm
    CameraComponent->bUsePawnControlRotation = false;                                      // Camera not rotates whith character
    CameraComponent->SetProjectionMode(ECameraProjectionMode::Perspective);
    CameraComponent->SetFieldOfView(CameraFieldOfView);                                    // Узкий FOV (LDoE-сжатие)

    
    bUseControllerRotationPitch = false;
    bUseControllerRotationYaw = false;
    bUseControllerRotationRoll = false;

    //Sets that camera is not rotates whith controller

    // Игра ОДИНОЧНАЯ: репликация не нужна. ACharacter по умолчанию реплицируется и сглаживает
    // движение сетевого прокси (NetworkSmoothingMode=Exponential); это сглаживание/коррекция
    // может давать «резиновый» откат локального персонажа на пару см. Глушим репликацию и
    // сетевое сглаживание, чтобы движение было чисто локальным и без коррекций.
    bReplicates = false;
    SetReplicateMovement(false);
    if (UCharacterMovementComponent* MoveComp = GetCharacterMovement())
    {
        MoveComp->NetworkSmoothingMode = ENetworkSmoothingMode::Disabled;
    }

    //Parameters initialasation (устаревшие инлайн-поля, см. заголовок)
    Hunger = 100.0f;
    Thirst = 100.0f;

    // Компонент статов игрока (ADR-015). Источник истины по HP/выживанию.
    Stats = CreateDefaultSubobject<UStatsComponent>(TEXT("StatsComponent"));
    // У игрока (в отличие от врага) деградация голода/жажды включена (GDD §7.3).
    Stats->SetSurvivalDegradationEnabled(true);

    // Журнал квестов (Фаза 5). C++-сабобъект — детерминированно, без BP.
    Quests = CreateDefaultSubobject<UQuestComponent>(TEXT("QuestComponent"));

    // Какую часть карты герой уже видел (КПК, 10.10.2026). C++-сабобъект, как журнал заданий.
    MapExploration = CreateDefaultSubobject<UMapExplorationComponent>(TEXT("MapExplorationComponent"));

    // Глава 2 «Вера» (25.10.2026). C++-сабобъект, как журнал заданий.
    Chapter2 = CreateDefaultSubobject<UChapter2Component>(TEXT("Chapter2Component"));

    // Этап F: удержание — ежедневная награда (F2) и онбординг-подсказки (F1).
    // C++-сабобъекты (как Stats/Quests): работают и без правок BP игрока.
    DailyReward = CreateDefaultSubobject<UDailyRewardComponent>(TEXT("DailyRewardComponent"));
    Onboarding = CreateDefaultSubobject<UOnboardingComponent>(TEXT("OnboardingComponent"));

    // Подсветка сектора ближнего боя (Build 1.1, п.5). Крепится к капсуле — тогда декаль
    // едет и разворачивается вместе с игроком, а её локальная ось «вперёд» совпадает с тем
    // самым GetActorForwardVector(), по которому AMeleeWeapon::Fire отбирает цели в секторе.
    MeleeSectorIndicator = CreateDefaultSubobject<UMeleeSectorIndicatorComponent>(TEXT("MeleeSectorIndicator"));
    MeleeSectorIndicator->SetupAttachment(GetCapsuleComponent());

    // Navigation Invoker (Фаза 5): навмеш генерится локально вокруг игрока и следует за ним.
    // Вместе с bGenerateNavigationOnlyAroundNavigationInvokers=true (DefaultEngine.ini) это
    // гарантирует тайлы навмеша у боевых зон (база бандитов на севере, Логово на западе) в момент, когда
    // игрок туда приходит -> враги получают навигацию (navmesh=yes) и преследуют. Радиусы —
    // через SetGenerationRadii (поля TileGeneration/RemovalRadius protected в компоненте).
    // API сверено по UE 5.5: NavigationInvokerComponent.h:45 SetGenerationRadii(Gen, Removal).
    NavInvoker = CreateDefaultSubobject<UNavigationInvokerComponent>(TEXT("NavInvoker"));
    NavInvoker->SetGenerationRadii(NavInvokerGenerationRadius, NavInvokerRemovalRadius);

    // Нож доступен «из коробки» без нового .uasset: дефолт = конкретный AMeleeWeapon.
    // BP игрока может переопределить (например, на BP_Knife) в дефолтах.
    DefaultMeleeWeaponClass = AMeleeWeapon::StaticClass();

    // Тест-комплект для QA-клавиши F3 (ADR-042: автонадевания при старте больше НЕТ).
    // Дефолт — полный сет Т3 (верх прогрессии, 0.48 суммарной защиты).
    TestHeadArmorClass  = AHeadArmorT3::StaticClass();
    TestTorsoArmorClass = ATorsoArmorT3::StaticClass();
    TestPantsArmorClass = APantsArmorT3::StaticClass();

    // Стартовая одежда Т0 (ADR-042): мягкие ссылки на меши слотов тела. Применяются в
    // PostInitializeComponents (до снимка базовых мешей), защиты не дают, не предмет.
    StartClothHeadMesh  = TSoftObjectPtr<USkeletalMesh>(FSoftObjectPath(TEXT("/Game/Characters/Shared/Clothing/SK_Cloth_T0_Head.SK_Cloth_T0_Head")));
    StartClothTorsoMesh = TSoftObjectPtr<USkeletalMesh>(FSoftObjectPath(TEXT("/Game/Characters/Shared/Clothing/SK_Cloth_T0_Torso.SK_Cloth_T0_Torso")));
    StartClothLegsMesh  = TSoftObjectPtr<USkeletalMesh>(FSoftObjectPath(TEXT("/Game/Characters/Shared/Clothing/SK_Cloth_T0_Legs.SK_Cloth_T0_Legs")));

    // --- Аудио (Демо): шаги + эмбиент. Дефолты из импортированных ассетов. ---
    static ConstructorHelpers::FObjectFinder<USoundBase> Step1(TEXT("/Game/Audio/Demo/footstep_soft_1.footstep_soft_1"));
    if (Step1.Succeeded()) { FootstepSounds.Add(Step1.Object); }
    static ConstructorHelpers::FObjectFinder<USoundBase> Step2(TEXT("/Game/Audio/Demo/footstep_soft_2.footstep_soft_2"));
    if (Step2.Succeeded()) { FootstepSounds.Add(Step2.Object); }
    static ConstructorHelpers::FObjectFinder<USoundBase> Step3(TEXT("/Game/Audio/Demo/footstep_soft_3.footstep_soft_3"));
    if (Step3.Succeeded()) { FootstepSounds.Add(Step3.Object); }
    static ConstructorHelpers::FObjectFinder<USoundBase> Step4(TEXT("/Game/Audio/Demo/footstep_soft_4.footstep_soft_4"));
    if (Step4.Succeeded()) { FootstepSounds.Add(Step4.Object); }

    static ConstructorHelpers::FObjectFinder<USoundBase> Ambience(TEXT("/Game/Audio/Demo/forest_ambience_loop.forest_ambience_loop"));
    if (Ambience.Succeeded()) { AmbienceSound = Ambience.Object; }

    // Build 1.2 п.6: класс пикапа для дропа предмета и мешка смерти — BP_Pickup, если он
    // уже есть на диске (создаётся оператором отдельным шагом); нет — мягкий фолбэк на
    // базовый APickup, чтобы дроп работал и до появления ассета.
    static ConstructorHelpers::FClassFinder<APickup> PickupBP(TEXT("/Game/System/BP_Pickup"));
    PickupSpawnClass = PickupBP.Succeeded()
        ? TSubclassOf<APickup>(PickupBP.Class)
        : TSubclassOf<APickup>(APickup::StaticClass());

    SetUpMovement();
    ApplyMovementResponseSettings();
}

void APlayerCharacter::BeginPlay()
{
    Super::BeginPlay();
    ApplyMovementResponseSettings();

    // Ход задания пишется в сохранение сразу, не дожидаясь костра (11.10.2026).
    if (Quests)
    {
        Quests->OnQuestChanged.AddUniqueDynamic(this, &APlayerCharacter::HandleQuestChangedForAutoSave);
    }

    // Камера НЕ настраивается в BeginPlay: knob-параметры применяются один раз в OnConstruction
    // (см. ApplyCameraSettings). Это убирает анти-паттерн «BeginPlay перетирает правки камеры».

    // Запоминаем стартовый трансформ — фолбэк-точка респауна, если сейва ещё нет.
    // BUG (демка неиграбельна): если игрок появился под картой (Z=-4055 — битый
    // PlayerStart / провал до постройки навмеша), петля "падение -> KillZ -> респавн".
    // Гарантируем, что игрок ВСЕГДА на полу: при битом Z трассируем до пола (не зависит
    // от навмеша) и переставляем. Корректный трансформ запоминаем как фолбэк респауна.
    {
        FVector StartLoc = GetActorLocation();
        const float OldZ = StartLoc.Z;
        const float HalfHeight = GetCapsuleComponent() ? GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 90.0f;
        const float GroundClearance = 10.0f; // зазор над полом, чтобы капсула НЕ пенетрировала

        // BugReport12 ФИНАЛ: капсула спавнилась УТОПЛЕННОЙ в пол (PIE-диаг: floorDist=-34,
        // bStartPenetrating=1, overlap с полом). Penetrating-капсула → горизонтальный свип CMC
        // упирается в depenetration → Velocity гасится в 0 каждый кадр → «accel=2048, но не едет».
        // Корень — РАЗМЕЩЕНИЕ (Z игрока в уровне/PlayerStart не учитывает half-height капсулы),
        // не код движения. Прошлый relocate срабатывал только при Z<-1000 (провал под карту) и
        // НЕ ловил «слегка утоплен». Обобщаем: трассируем пол под (X,Y) и ставим ЦЕНТР капсулы на
        // floor + halfHeight + зазор, если игрок (1) под картой ЛИБО (2) утоплен (Z ниже желаемого
        // центра). Если игрок уже на/над полом — не трогаем (валидное размещение сохраняется).
        float FloorCenterZ = 0.0f; // желаемый Z ЦЕНТРА капсулы (= impact + halfHeight + зазор)
        const bool bFoundFloor = SpawnPlacement::TraceFloorZ(
            GetWorld(), StartLoc.X, StartLoc.Y, HalfHeight + GroundClearance, FloorCenterZ, this, TEXT("Player-start"));

        bool bRelocated = false;
        if (bFoundFloor && (OldZ < SpawnPlacement::BadZThreshold || OldZ < FloorCenterZ - 1.0f))
        {
            StartLoc.Z = FloorCenterZ;
            bRelocated = true;
        }
        else if (!bFoundFloor && OldZ < SpawnPlacement::BadZThreshold)
        {
            // Пол не найден И игрок под картой — безопасный фикс-Z (центр капсулы над SafeDefaultZ).
            StartLoc.Z = SpawnPlacement::SafeDefaultZ + HalfHeight;
            bRelocated = true;
        }

        if (bRelocated)
        {
            if (UCharacterMovementComponent* Move = GetCharacterMovement())
            {
                Move->StopMovementImmediately();
            }
            SetActorLocation(StartLoc, /*bSweep=*/false, nullptr, ETeleportType::TeleportPhysics);
        }
    }
    InitialSpawnTransform = GetActorTransform();

    // #26: засекаем старт текущей жизни (для статистики «сколько прожил» на экране смерти).
    LifeStartTime = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0f;
    LastDamagerName = NSLOCTEXT("Death", "KillerUnknown", "Неизвестно");
    LastDamagerAnalyticsType = TEXT("other");

    // Build 1.2: база суммарного игрового времени — из сейва; остаток сессии копится в Tick
    // и сбрасывается в слот по таймеру (гейт «15 минут без рекламы», ТЗ раздел 0 п.2).
    if (const UContrarySaveGame* PlaySave = LoadOrCreateSaveObject())
    {
        SavedPlayTimeBase = FMath::Max(0.0f, PlaySave->TotalPlayTimeSeconds);
        bElderGiftGiven = PlaySave->bElderFirstGiftGiven; // правило развёрнутой подсказки хромоты
        ApplyStoryStateFromSave(PlaySave);                // ожидание старосты после сценки про ноутбук
        if (MapExploration)
        {
            MapExploration->RestoreFromSave(PlaySave);    // открытая часть карты КПК
        }
        if (Chapter2)
        {
            Chapter2->RestoreFromSave(PlaySave);          // глава 2: аппарат, воздух, образцы, наёмник
        }
    }
    if (UWorld* PlayWorld = GetWorld())
    {
        PlayWorld->GetTimerManager().SetTimer(PlaytimeFlushTimer, this,
            &APlayerCharacter::FlushPlayTime, FMath::Max(5.0f, PlaytimeFlushInterval), /*bLoop=*/true);
    }

    // Инициализируем HP игрока через UStatsComponent (источник истины).
    if (Stats)
    {
        Stats->InitHealth(PlayerMaxHealth, /*bSetToMax=*/true);
        // НОВЫЙ игрок стартует с GDD §7.6 = 50 денег. Делаем это явно в коде (не полагаясь на
        // дефолт компонента/возможный оверрайд в BP), но ТОЛЬКО как стартовое значение нового
        // персонажа: BeginPlay сейв не загружает, загрузка (RestoreState) идёт позже отдельно.
        Stats->InitMoney(StartingMoney);
        // Смерть игрока -> респаун (GDD §7.8).
        Stats->OnDeath.AddDynamic(this, &APlayerCharacter::HandleDeath);
        // Хромота от низкого HP (Build 1): реагируем на любое изменение HP, чтобы после лечения
        // аптечкой скорость восстанавливалась сама.
        Stats->OnHealthChanged.AddDynamic(this, &APlayerCharacter::UpdateLimpState);

        // НОВАЯ игра (сейва ещё нет) — стартуем «примерно на половине» (ТЗ раздел 2): раненый
        // приход + половина голода/жажды (первый урок выживания/экономики). При наличии сейва
        // статы не трогаем — обычный старт (загрузка идёт позже, при смерти/у костра). SetHealth
        // бродкастит OnHealthChanged → хромота включится сама.
        if (!HasSaveGame())
        {
            Stats->SetHealth(Stats->GetMaxHealth() * NewGameHealthFraction);
            Stats->SetHunger(Stats->GetSurvivalMax() * NewGameSurvivalFraction);
            Stats->SetThirst(Stats->GetSurvivalMax() * NewGameSurvivalFraction);
        }

        // Первичный пересчёт хромоты по итоговому стартовому HP (у новой игры — половина, хромает).
        UpdateLimpState(Stats->GetHealth(), Stats->GetMaxHealth());
    }

    // Стартовый огнестрел. Build 1.2.2 (решение Рината 05-08): по умолчанию НЕ выдаётся —
    // игрок начинает с одним ножом, а пистолет копит и покупает у торговца за 150 монет.
    // Патроны отдельной выдачи не имели никогда: они приходили внутри самого пистолета
    // (обойма 12 + резерв 48), поэтому вместе с ним исчезают и они.
    if (bStartWithRangedWeapon)
    {
        EquipDefaultWeapon();
    }

    // Нож держим «в кобуре» (скрыт), переключение по SwitchWeapon (Фаза 3).
    SpawnMeleeWeapon();

    // Снять «огнестрел мимо слота», если его успел экипировать легаси-граф BP на
    // ReceiveBeginPlay (тот отрабатывает в Super::BeginPlay выше). Идёт ПОСЛЕ SpawnMeleeWeapon,
    // чтобы страховке было чем заменить снятый пистолет (нож уже заспавнен).
    ReconcileOutOfSlotRangedWeapon();

    // Без огнестрела в руках не оказалось бы вообще ничего (нож спавнится скрытым и
    // неэкипированным), а безоружный игрок не может ни ударить, ни защититься. Поэтому
    // при пустых руках сразу берём нож — он и есть стартовое оружие новой игры.
    if (!GetCurrentWeapon() && MeleeWeaponInstance)
    {
        EquipWeapon(MeleeWeaponInstance);
        MeleeWeaponInstance->SetActorHiddenInGame(false);
        UE_LOG(LogQA, Display, TEXT("QA: старт без огнестрела — в руках нож"));
    }

    // Итоговое состояние оружия игрока — ОДНОЙ строкой, БЕЗУСЛОВНО (не только в ветке выше),
    // чтобы расследование расхождений между кодом и живой игрой не требовало собирать картину
    // по разрозненным строкам EquipWeapon (те теперь помечены владельцем — MasterHumanoidCharacter.cpp).
    UE_LOG(LogQA, Display,
        TEXT("QA: PLAYER WEAPON STATE at BeginPlay end — sidearm slot %s, long slot %s, in hands %s"),
        SidearmWeaponInstance ? *SidearmWeaponInstance->GetName() : TEXT("empty"),
        LongWeaponInstance ? *LongWeaponInstance->GetName() : TEXT("empty"),
        GetCurrentWeapon() ? *GetCurrentWeapon()->GetName() : TEXT("nothing"));

    // ADR-042: стартовой брони НЕТ — игрок начинает с нулевой защитой (полный урон),
    // первая цель — накопить на первый комплект. Визуально одет в одежду Т0
    // (ApplyStartClothing в PostInitializeComponents), она не предмет и защиты не даёт.

    // Фоновый эмбиент леса (Демо), зациклен и тихо.
    StartAmbience();

    // ЗАЩИТНЫЙ ФИКС движения: NavWalking двигает пешку ТОЛЬКО по навмешу; на участке без
    // навмеш-тайла горизонтальной трансляции нет, при этом orient-to-movement крутит пешку к
    // вводу (симптом «крутится, но не едет»). Walking (физический коллижн-флор) не зависит от
    // навмеша — корректный режим для top-down. Если режим уже Walking — не трогаем.
    if (UCharacterMovementComponent* CM = GetCharacterMovement())
    {
        if (CM->MovementMode == MOVE_NavWalking)
        {
            CM->SetMovementMode(MOVE_Walking);
        }
    }
}

void APlayerCharacter::StartAmbience()
{
    if (!AmbienceSound)
    {
        return;
    }

    // Зацикливание в UE 5.5 — свойство САМОГО ассета (USoundWave::bLooping); у функций
    // SpawnSound2D/PlaySound2D параметра loop нет. Импортированный SoundWave по умолчанию
    // не зациклен, поэтому форсим bLooping на загруженном ассете перед запуском.
    if (USoundWave* Wave = Cast<USoundWave>(AmbienceSound))
    {
        Wave->bLooping = true;
    }

    // bAutoDestroy=false — держим компонент живым (зациклен), храним ссылку.
    // Громкость музыки с экрана настроек (ADR-062): фоновый эмбиент — единственный
    // непрерывный фон игры, он и живёт на канале музыки, пока настоящей музыки нет.
    AmbienceComponent = UGameplayStatics::SpawnSound2D(
        this, AmbienceSound,
        AmbienceVolume * UContrarySurvivorGameUserSettings::GetMusicVolumeSafe(),
        1.0f, 0.0f, nullptr, false, /*bAutoDestroy=*/false);
}

bool APlayerCharacter::SetAmbienceSilenced(bool bSilenced)
{
    if (bSilenced == bAmbienceSilenced)
    {
        return false; // уже в нужном состоянии — молчим и ничего не трогаем
    }
    bAmbienceSilenced = bSilenced;

    if (!AmbienceComponent)
    {
        return false; // фон ещё не заведён (или уже уничтожен) — вернёмся к этому позже
    }

    // Ставим на паузу, а не останавливаем: при возврате лес продолжится с того же места,
    // а не начнётся заново с первой птицы.
    AmbienceComponent->SetPaused(bSilenced);
    return true;
}

void APlayerCharacter::SetAmbienceCombatDuck(float InMultiplier)
{
    // Приглушение фона на время боя (задача №5, ТЗ 30.08). Плавность даёт вызывающий
    // (опрос боевой музыки контроллера) — здесь только применение текущего множителя.
    InMultiplier = FMath::Clamp(InMultiplier, 0.0f, 1.0f);
    if (FMath::IsNearlyEqual(AmbienceCombatDuck, InMultiplier))
    {
        return;
    }
    AmbienceCombatDuck = InMultiplier;

    if (AmbienceComponent)
    {
        AmbienceComponent->SetVolumeMultiplier(
            AmbienceVolume * UContrarySurvivorGameUserSettings::GetMusicVolumeSafe() * AmbienceCombatDuck);
    }
}

void APlayerCharacter::ApplyAudioSettings()
{
    // Зацикленные звуки уже играют — им громкость меняем прямо на компоненте
    // (SetVolumeMultiplier), иначе настройка подействовала бы только после перезапуска звука.
    // Боевой множитель (задача №5) участвует здесь же — смена настроек его не перетирает.
    if (AmbienceComponent)
    {
        AmbienceComponent->SetVolumeMultiplier(
            AmbienceVolume * UContrarySurvivorGameUserSettings::GetMusicVolumeSafe() * AmbienceCombatDuck);
    }
    if (LimpBreathingComponent)
    {
        LimpBreathingComponent->SetVolumeMultiplier(
            UContrarySurvivorGameUserSettings::GetEffectsVolumeSafe());
    }
}

void APlayerCharacter::OnConstruction(const FTransform& Transform)
{
    Super::OnConstruction(Transform);

    // Применяем knob-параметры камеры после сериализации BP-оверрайдов: меняешь CameraArmLength
    // (и др. Camera-поля) в дефолтах BP → значение применяется к SpringArm/Camera здесь, видно
    // в редакторе сразу и в игре, без перетирания в рантайме (BeginPlay/Tick камеру не трогают).
    ApplyCameraSettings();
}

void APlayerCharacter::ApplyCameraSettings()
{
    if (SpringArmComponent)
    {
        SpringArmComponent->TargetArmLength = CameraArmLength;
        SpringArmComponent->SetRelativeRotation(CameraBoomRotation);
        SpringArmComponent->bDoCollisionTest = false;
        SpringArmComponent->bUsePawnControlRotation = false;
        SpringArmComponent->bInheritPitch = false;
        SpringArmComponent->bInheritYaw   = false;
        SpringArmComponent->bInheritRoll  = false;
        SpringArmComponent->bEnableCameraLag     = bEnableCameraLag;
        SpringArmComponent->CameraLagSpeed       = CameraLagSpeed;
        SpringArmComponent->CameraLagMaxDistance = CameraLagMaxDistance;
    }
    if (CameraComponent)
    {
        CameraComponent->SetProjectionMode(ECameraProjectionMode::Perspective);
        CameraComponent->SetFieldOfView(CameraFieldOfView);
    }

    // Постобработка кадра (Build 1) — отдельным шагом, чтобы её же можно было переприменить
    // в рантайме при смене IntroGradeAlpha, не трогая руку/FOV.
    ApplyPostProcessSettings();
}

void APlayerCharacter::ApplyPostProcessSettings()
{
    if (!CameraComponent)
    {
        return;
    }

    FPostProcessSettings& PP = CameraComponent->PostProcessSettings;

    if (!bEnablePostProcess)
    {
        // Снимаем наши оверрайды — камера рисует без нашей постобработки.
        PP.bOverride_VignetteIntensity   = false;
        PP.bOverride_FilmGrainIntensity  = false;
        PP.bOverride_AutoExposureMethod  = false;
        PP.bOverride_AutoExposureBias    = false;
        PP.bOverride_AutoExposureApplyPhysicalCameraExposure = false;
        PP.bOverride_ColorSaturation     = false;
        PP.bOverride_ColorGainHighlights = false;
        PP.bOverride_ColorGainShadows    = false;
        return;
    }

    // Арка интро: экспозиция и насыщенность интерполируются от старта интро (Alpha=0) к норме
    // (Alpha=1). В обычной игре Alpha=1 → берутся базовые значения.
    const float Alpha = FMath::Clamp(IntroGradeAlpha, 0.0f, 1.0f);
    const float Exposure   = FMath::Lerp(PPIntroStartExposure,   PPExposureCompensation, Alpha);
    const float Saturation = FMath::Lerp(PPIntroStartSaturation, PPSaturation,           Alpha);

    // Виньетка.
    PP.bOverride_VignetteIntensity = true;
    PP.VignetteIntensity = PPVignetteIntensity;

    // Лёгкое зерно.
    PP.bOverride_FilmGrainIntensity = true;
    PP.FilmGrainIntensity = PPFilmGrainIntensity;

    // Фиксированная экспозиция (отключить авто-адаптацию глаза): ручной режим + компенсация EV.
    if (bPPFixedExposure)
    {
        PP.bOverride_AutoExposureMethod = true;
        PP.AutoExposureMethod = AEM_Manual;
        PP.bOverride_AutoExposureBias = true;
        PP.AutoExposureBias = Exposure;

        // Ручной режим БЕЗ «физической камеры». Иначе движок в Manual считает яркость кадра по
        // ISO/диафрагме/выдержке (дефолт f/4, 1/60, ISO100 = ~EV100 9.9 = яркий день), белая точка
        // взлетает в сотни раз и игровая сцена, освещённая не в реальных люксах, уходит в ЧЁРНОЕ.
        // Отключаем — тогда фиксированную экспозицию ведёт только AutoExposureBias (0 = норма, <0 = темнее).
        PP.bOverride_AutoExposureApplyPhysicalCameraExposure = true;
        PP.AutoExposureApplyPhysicalCameraExposure = false;
    }
    else
    {
        // Авто-экспозиция включена — свои оверрайды не навязываем.
        PP.bOverride_AutoExposureMethod = false;
        PP.bOverride_AutoExposureBias = false;
        PP.bOverride_AutoExposureApplyPhysicalCameraExposure = false;
    }

    // Насыщенность (лёгкая десатурация); множитель одинаков по RGB, W=1 (мастер).
    PP.bOverride_ColorSaturation = true;
    PP.ColorSaturation = FVector4(Saturation, Saturation, Saturation, 1.0f);

    // Тёплые света: усиление красного, ослабление синего в светах (gain, W=1).
    PP.bOverride_ColorGainHighlights = true;
    PP.ColorGainHighlights = FVector4(1.0f + PPHighlightWarmth, 1.0f, 1.0f - PPHighlightWarmth, 1.0f);

    // Холодные тени: усиление синего, ослабление красного в тенях.
    PP.bOverride_ColorGainShadows = true;
    PP.ColorGainShadows = FVector4(1.0f - PPShadowCoolness, 1.0f, 1.0f + PPShadowCoolness, 1.0f);
}

void APlayerCharacter::SetIntroGradeAlpha(float Alpha)
{
    IntroGradeAlpha = FMath::Clamp(Alpha, 0.0f, 1.0f);
    ApplyPostProcessSettings();
}

void APlayerCharacter::UpdateLimpState(float NewHealth, float InMaxHealth)
{
    // Хромает при HP на пороге и ниже (порог по доле от максимума). «<=» — чтобы старт ровно в
    // половину HP уже читался как «раненый» (издатель: приходит хромая), а любое лечение выше
    // порога — как выздоровление.
    const bool bShouldLimp = (InMaxHealth > 0.0f) && (NewHealth <= InMaxHealth * LimpHealthFraction);
    if (bShouldLimp == bLimping)
    {
        return; // состояние не изменилось — скорость/звук не трогаем
    }
    bLimping = bShouldLimp;

    // Скорость: хромота — сниженный множитель, иначе обычная (учитывается и в спринте).
    SetWalkSpeedMultiplier(bLimping ? LimpSpeedMultiplier : 1.0f);

    // Звук тяжёлого дыхания — пустая точка подключения: играет ТОЛЬКО если Ринат назначил ассет.
    if (bLimping)
    {
        if (LimpBreathingSound && !LimpBreathingComponent)
        {
            if (USoundWave* Wave = Cast<USoundWave>(LimpBreathingSound))
            {
                Wave->bLooping = true; // как эмбиент: зацикливание — свойство самого ассета (UE 5.5)
            }
            LimpBreathingComponent = UGameplayStatics::SpawnSound2D(
                this, LimpBreathingSound,
                UContrarySurvivorGameUserSettings::GetEffectsVolumeSafe(),
                1.0f, 0.0f, nullptr, false, /*bAutoDestroy=*/false);
        }
    }
    else if (LimpBreathingComponent)
    {
        LimpBreathingComponent->Stop();
        LimpBreathingComponent = nullptr;
    }

    UE_LOG(LogTemp, Log, TEXT("Player limp %s (HP %.0f/%.0f)"),
        bLimping ? TEXT("ON") : TEXT("OFF"), NewHealth, InMaxHealth);
}

void APlayerCharacter::UpdateLimpIndicator()
{
    // Виджет создаётся из WBP_LimpIndicator (слот LimpIndicatorWidgetClass на HUD, ссылка есть
    // в BP_ContrarySurvivorHUD); кодовое дерево — только запасной путь, если слот пуст. Владелец —
    // локальный контроллер; без него или без вьюпорта (headless-тесты/коммандлеты) тихо выходим.
    AContrarySurvivorPlayerController* PC = Cast<AContrarySurvivorPlayerController>(GetController());
    UWorld* World = GetWorld();
    if (!PC || !PC->IsLocalController() || !World || !World->GetGameViewport())
    {
        return;
    }

    if (!LimpIndicatorWidget)
    {
        if (!bLimping)
        {
            return; // виджет не нужен, пока игрок ни разу не захромал
        }
        // Слот на HUD назначен (ADR-048) — индикатор из WBP, правится в дизайнере; пусто —
        // кодовое дерево (замечание qa к волне night-0807: слот был объявлен, но не читался).
        TSubclassOf<ULimpIndicatorWidget> LimpClass = ULimpIndicatorWidget::StaticClass();
        if (const AContrarySurvivorHUD* Hud = Cast<AContrarySurvivorHUD>(PC->GetHUD()))
        {
            if (Hud->LimpIndicatorWidgetClass)
            {
                LimpClass = Hud->LimpIndicatorWidgetClass;
            }
        }
        LimpIndicatorWidget = CreateWidget<ULimpIndicatorWidget>(PC, LimpClass);
        if (!LimpIndicatorWidget)
        {
            UE_LOG(LogTemp, Warning, TEXT("LimpIndicator: widget creation failed"));
            return;
        }
        // Стиль виджет раскладывает сам (собственное поле Style, ADR-077 п.0) — снаружи больше
        // не задаётся. Тексты — тоже его: ApplyStateText сам выбирает WoundedText/FirstHintText.
        LimpIndicatorWidget->ApplyStateText(bLimpHintExpandedActive);
    }

    // Постоянные панели живут на ZOrder 5 (как в BeginPlay HUD); интро-экран (50) и модалки (30)
    // выше. Дальше видимость ведёт сам виджет (NativeTick: хромота + отсутствие модалок).
    if (!LimpIndicatorWidget->IsInViewport())
    {
        ContraryUI::AddToGameScreen(LimpIndicatorWidget, /*ZOrder=*/5);
    }

    // Разовая развёрнутая подсказка — при ПЕРВОМ входе в хромоту со свободным управлением:
    // интро уже передало управление игроку (иначе всплыла бы на чёрном экране/на авто-подходе)
    // и не открыт модальный экран (не спорим с диалогом старосты). «Раз за сессию» обеспечивает
    // FLimpFirstHintState; повторные вызовы каждый тик бесплатны.
    // 07.10.2026 (Ринат): пока староста не выдал подарок, развёрнутой подсказки нет — на
    // старте остаётся только короткая строка, а объяснение приходит в надписи о подарке.
    const bool bControlFree = !PC->IsIntroMoveInputLocked() && !PC->IsAnyModalUIOpen();
    if (LimpFirstHint.ShouldTrigger(bLimping,
        FLimpFirstHintState::IsExpandedHintAllowed(bControlFree, bElderGiftGiven)))
    {
        // Задержка — геттер виджета; запасное значение 2.5 (прежний дефолт поля на игроке) на
        // случай, если виджета вдруг нет — поведение не меняется.
        const float HintDelay = LimpIndicatorWidget ? LimpIndicatorWidget->GetFirstHintDelay() : 2.5f;
        GetWorldTimerManager().SetTimer(LimpHintTimer, this, &APlayerCharacter::ShowLimpFirstHint,
            FMath::Max(HintDelay, 0.01f), false);
    }
}

void APlayerCharacter::ShowLimpFirstHint()
{
    if (!bLimping)
    {
        // Вылечился, пока подсказка ждала показа — не тратим её: объяснение пригодится,
        // когда игрок снова захромает и удивится потере скорости.
        LimpFirstHint.Rearm();
        return;
    }
    bLimpHintExpandedActive = true;
    // Длительность — геттер виджета; запасное значение 8.0 (прежний дефолт поля на игроке) на
    // случай, если виджета вдруг нет — поведение не меняется.
    float HintDuration = 8.0f;
    if (LimpIndicatorWidget)
    {
        LimpIndicatorWidget->ApplyStateText(/*bExpandedHint=*/true);
        HintDuration = LimpIndicatorWidget->GetFirstHintDuration();
    }
    GetWorldTimerManager().SetTimer(LimpHintTimer, this, &APlayerCharacter::EndLimpFirstHint,
        FMath::Max(HintDuration, 1.0f), false);
    UE_LOG(LogQA, Display, TEXT("QA: limp first-hint shown (expanded for %.1f s)"), HintDuration);
}

void APlayerCharacter::EndLimpFirstHint()
{
    bLimpHintExpandedActive = false;
    if (LimpIndicatorWidget)
    {
        LimpIndicatorWidget->ApplyStateText(/*bExpandedHint=*/false);
    }
}

void APlayerCharacter::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);

    // Экранный индикатор хромоты (Build 1): лениво создаём/держим в viewport и ловим момент
    // разовой развёрнутой подсказки. СТРОГО до раннего выхода по SpringArm ниже.
    UpdateLimpIndicator();

    // Build 1.2: накопитель суммарного игрового времени (гейт рекламы). Тоже до раннего выхода.
    UnflushedPlayTime += DeltaTime;

    // --- Процедурные эффекты камеры (#28): дыхание + look-ahead ---
    // Оба ЕДВА ЗАМЕТНЫ (запрос «чуть-чуть»). Подмешиваем в SpringArm->TargetOffset (world space),
    // не трогая базовую позицию/поворот руки — управление/прицел не затрагиваются.
    if (!SpringArmComponent)
    {
        return;
    }

    FVector DesiredOffset = FVector::ZeroVector;

    // --- Боевой режим камеры (D6, ADR-035): угрозы = враги, ведущие бой, в радиусе ---
    // Пока угрозы есть, камера НЕ смотрит вперёд (look-ahead выключен), а слегка смещается
    // к центру угроз — «всё, что может стрелять по игроку, в кадре». Без зума.
    bool bCombatMode = false;
    FVector CombatTargetOffset = FVector::ZeroVector;
    if (bEnableCombatCamera)
    {
        FVector ThreatSum = FVector::ZeroVector;
        int32 ThreatCount = 0;
        const float ThreatRadiusSq = CombatCameraThreatRadius * CombatCameraThreatRadius;

        for (const TWeakObjectPtr<AEnemyAIController>& Ptr : AEnemyAIController::GetActiveControllers())
        {
            const AEnemyAIController* Enemy = Ptr.Get();
            if (!Enemy || Enemy->GetWorld() != GetWorld() || !Enemy->IsEngagingPlayer())
            {
                continue;
            }
            const APawn* EnemyPawn = Enemy->GetPawn();
            if (!EnemyPawn)
            {
                continue;
            }
            const FVector EnemyLoc = EnemyPawn->GetActorLocation();
            if (FVector::DistSquared(EnemyLoc, GetActorLocation()) > ThreatRadiusSq)
            {
                continue;
            }
            ThreatSum += EnemyLoc;
            ++ThreatCount;
        }

        if (ThreatCount > 0)
        {
            bCombatMode = true;
            FVector ToThreats = (ThreatSum / ThreatCount) - GetActorLocation();
            ToThreats.Z = 0.0f;
            CombatTargetOffset = (ToThreats * CombatCameraOffsetFactor).GetClampedToMaxSize(CombatCameraMaxOffset);
        }
    }

    if (bCombatMode)
    {
        // Бой: тот же сглаженный офсет ведём к центру угроз (переход из look-ahead бесшовный).
        CameraLookAheadOffset = FMath::VInterpTo(CameraLookAheadOffset, CombatTargetOffset, DeltaTime, CombatCameraInterpSpeed);
        DesiredOffset += CameraLookAheadOffset;
        bCombatCameraRecovering = true; // после боя офсет возвращается мягкой скоростью выхода
    }
    else if (bEnableCameraLookAhead)
    {
        // Исследование: look-ahead по ходу движения (как раньше).
        FVector Velocity = GetVelocity();
        Velocity.Z = 0.0f;
        const float Speed = Velocity.Size();
        FVector TargetLookAhead = FVector::ZeroVector;
        if (Speed > LookAheadSpeedThreshold)
        {
            TargetLookAhead = Velocity.GetSafeNormal() * LookAheadAmount;
        }
        // Выход из боя — отдельной, заметно более мягкой скоростью (фидбек Рината 07-05);
        // когда офсет догнал цель исследования — возвращаемся на обычную скорость look-ahead.
        const float InterpSpeed = bCombatCameraRecovering ? CombatCameraExitInterpSpeed : LookAheadInterpSpeed;
        CameraLookAheadOffset = FMath::VInterpTo(CameraLookAheadOffset, TargetLookAhead, DeltaTime, InterpSpeed);
        if (bCombatCameraRecovering && CameraLookAheadOffset.Equals(TargetLookAhead, 25.0f))
        {
            bCombatCameraRecovering = false;
        }
        DesiredOffset += CameraLookAheadOffset;
    }
    else if (bCombatCameraRecovering)
    {
        // Look-ahead выключен: после боя офсет НЕ сбрасываем скачком — мягко ведём к нулю.
        CameraLookAheadOffset = FMath::VInterpTo(CameraLookAheadOffset, FVector::ZeroVector, DeltaTime, CombatCameraExitInterpSpeed);
        if (CameraLookAheadOffset.IsNearlyZero(1.0f))
        {
            CameraLookAheadOffset = FVector::ZeroVector;
            bCombatCameraRecovering = false;
        }
        DesiredOffset += CameraLookAheadOffset;
    }
    else
    {
        CameraLookAheadOffset = FVector::ZeroVector;
    }

    // «Дыхание»: крошечный вертикальный синусный боб — камера кажется живой.
    if (bEnableCameraBreathing)
    {
        CameraBreathingTime += DeltaTime * BreathingSpeed;
        DesiredOffset.Z += FMath::Sin(CameraBreathingTime) * BreathingAmplitude;
    }

    // --- Тряска камеры (D5): trauma-модель на шуме Перлина ---
    // Амплитуда = Max * травма² (квадрат делает слабые тычки мягкими, сильные — заметными).
    if (bEnableCameraShake && CameraShakeTrauma > 0.0f)
    {
        CameraShakeTrauma = FMath::Max(0.0f, CameraShakeTrauma - CameraShakeDecay * DeltaTime);
        CameraShakeTime += DeltaTime * CameraShakeFrequency;
        const float Amp = CameraShakeMaxAmplitude * CameraShakeTrauma * CameraShakeTrauma;
        // Два независимых канала шума (сдвиг аргумента = второй «сид»).
        DesiredOffset.X += Amp * FMath::PerlinNoise1D(CameraShakeTime);
        DesiredOffset.Y += Amp * FMath::PerlinNoise1D(CameraShakeTime + 49.7f);
    }

    SpringArmComponent->TargetOffset = DesiredOffset;

    // Шаги (Демо): по таймеру при ходьбе по земле (анимаций нет, AnimNotify не используем).
    UpdateFootsteps(DeltaTime);
}

void APlayerCharacter::AddCameraShake(float Trauma)
{
    if (!bEnableCameraShake || Trauma <= 0.0f)
    {
        return;
    }
    // Травма копится (несколько попаданий подряд трясут сильнее), но не выше 1.
    CameraShakeTrauma = FMath::Clamp(CameraShakeTrauma + Trauma, 0.0f, 1.0f);
}

void APlayerCharacter::UpdateFootsteps(float DeltaTime)
{
    if (FootstepSounds.Num() == 0)
    {
        return;
    }

    const UCharacterMovementComponent* Move = GetCharacterMovement();
    const bool bOnGround = Move && Move->IsMovingOnGround();
    const float Speed = GetVelocity().Size2D();

    if (!bOnGround || Speed < FootstepSpeedThreshold)
    {
        // Стоит/в воздухе — сбрасываем накопитель, чтобы первый шаг при старте был не сразу.
        FootstepAccumulator = 0.0f;
        return;
    }

    FootstepAccumulator += DeltaTime;
    if (FootstepAccumulator >= FootstepInterval)
    {
        FootstepAccumulator = 0.0f;
        const int32 Index = FMath::RandRange(0, FootstepSounds.Num() - 1);
        if (USoundBase* Step = FootstepSounds[Index])
        {
            // Громкость эффектов с экрана настроек (ADR-062): разовые звуки берут её в момент
            // проигрывания, поэтому правка ползунка слышна со следующего же шага.
            UGameplayStatics::PlaySoundAtLocation(this, Step, GetActorLocation(),
                FootstepVolume * UContrarySurvivorGameUserSettings::GetEffectsVolumeSafe());
        }
    }
}

float APlayerCharacter::TakeDamage(float DamageAmount, struct FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
    // QA god-mode (клавиша T): игрок неуязвим — весь входящий урон зануляется.
    if (FQADebug::bGodMode)
    {
        return 0.0f;
    }

    // Намеренно НЕ зовём Super (инлайн-Health базы): единственный источник истины по HP
    // игрока — UStatsComponent. Death/респаун повесим на Stats->OnDeath (Пункт 3).
    if (!Stats || Stats->IsDead() || DamageAmount <= 0.0f)
    {
        return 0.0f;
    }

    // GDD §7.2: броня снижает урон. ПРОЦЕНТНАЯ формула (решение Рината):
    // Final = Incoming * (1 - clamp(SumArmorFraction, 0, Cap)). Без min-1 неуязвимости.
    const float Reduced = ComputeArmoredDamage(DamageAmount);

    // #26: запоминаем «от кого погиб» — читаемое имя источника урона. Само-урон (QA-убийство
    // игрока, DamageCauser == this) и безымянный источник не перетирают последнего врага.
    if (DamageCauser && DamageCauser != this)
    {
        LastDamagerAnalyticsType = GetKillerAnalyticsType(DamageCauser);
        if (Cast<AWolfCharacter>(DamageCauser))
        {
            LastDamagerName = NSLOCTEXT("Death", "KillerWolf", "Волк");
        }
        else if (Cast<AEnemyCharacter>(DamageCauser))
        {
            LastDamagerName = NSLOCTEXT("Death", "KillerBandit", "Бандит");
        }
        else
        {
            // Здесь стояло DamageCauser->GetName(), и игрок читал на экране смерти
            // служебное имя объекта вида BP_BanditBase_C_2 (ADR-049). Показываем
            // нейтральное слово, а сам объект уводим в лог для разбора.
            LastDamagerName = NSLOCTEXT("Death", "KillerUnknown", "Неизвестно");
            UE_LOG(LogTemp, Verbose,
                TEXT("APlayerCharacter: урон от источника без понятного имени '%s' — на экране смерти показано «Неизвестно»"),
                *DamageCauser->GetName());
        }
    }

    const float Applied = Stats->ApplyDamage(Reduced);

    // Звук боли (Демо) — только от боевого урона (эта точка), не от голода/жажды.
    if (Applied > 0.0f)
    {
        Stats->PlayHurtSound();
        if (Onboarding && !Onboarding->IsHintShown(EOnboardingHint::Heal) && !Stats->IsDead()
            && Cast<AWolfCharacter>(DamageCauser) && Quests && Inventory)
        {
            const FQuest* FirstHunt = Quests->FindQuest(TEXT("KillWolves"));
            if (FirstHunt && FirstHunt->State == EQuestState::Active)
            {
                for (const AMasterInventoryItem* Item : Inventory->GetInventoryItems())
                {
                    const AConsumableItem* Medicine = Cast<AConsumableItem>(Item);
                    if (IsValid(Medicine) && Medicine->ConsumableType == EConsumableType::Medkit)
                    {
                        Onboarding->TryShowHint(EOnboardingHint::Heal);
                        break;
                    }
                }
            }
        }

        // D5: тряска камеры при получении урона (голод/жажда сюда не приходят — они бьют
        // напрямую в Stats, минуя TakeDamage).
        AddCameraShake(DamageShakeTrauma);

        // Короткий импульс вибрации (решение game-lead 08-09). Гейт вынесен в чистое правило,
        // чтобы автотест мог проверить его без телефона.
        if (ShouldPlayDamageVibration(UContrarySurvivorGameUserSettings::IsVibrationEnabledSafe(), Applied))
        {
            PlayVibration(DamageVibrationIntensity, DamageVibrationDuration);
        }
    }

    UE_LOG(LogTemp, Log, TEXT("Player took %.1f dmg (incoming %.1f, armor frac %.2f cap %.2f). Health: %.1f/%.1f"),
        Applied, DamageAmount, GetTotalArmorProtection(), ArmorReductionCap, Stats->GetHealth(), Stats->GetMaxHealth());

    return Applied;
}

void APlayerCharacter::EquipDefaultWeapon()
{
    if (!DefaultWeaponClass)
    {
        UE_LOG(LogTemp, Warning, TEXT("EquipDefaultWeapon: DefaultWeaponClass not set, skipping"));
        return;
    }

    UWorld* World = GetWorld();
    if (!World)
    {
        return;
    }

    // Спавним оружие. Owner/Instigator — игрок; EquipWeapon довыставит Instigator и прикрепит к сокету.
    FActorSpawnParameters SpawnParams;
    SpawnParams.Owner = this;
    SpawnParams.Instigator = this;
    SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

    AMasterWeapon* SpawnedWeapon = World->SpawnActor<AMasterWeapon>(
        DefaultWeaponClass, GetActorLocation(), GetActorRotation(), SpawnParams);

    if (SpawnedWeapon)
    {
        // Стартовый ствол встаёт в слот своего вида (не огнестрел — в слот короткого, как раньше).
        const ARangedWeapon* SpawnedAsRanged = Cast<ARangedWeapon>(SpawnedWeapon);
        const EFirearmSlot StartSlot = SpawnedAsRanged ? SpawnedAsRanged->GetFirearmSlot() : EFirearmSlot::Sidearm;
        FirearmSlotRef(StartSlot) = SpawnedWeapon;
        PreferredFirearmSlot = StartSlot;
        // EquipWeapon крепит оружие к WeaponSocketName на TorsoMesh и выставляет CurrentWeapon.
        EquipWeapon(SpawnedWeapon);

        // Фикс п.6 отчёта 23.08: и стартовый (отладочный) ствол отдаёт резерв видимой пачкой.
        if (ARangedWeapon* SpawnedRanged = Cast<ARangedWeapon>(SpawnedWeapon))
        {
            if (const int32 Drained = SpawnedRanged->DrainReserveAmmo())
            {
                AddAmmoToInventory(Drained, SpawnedRanged->GetAmmoType());
            }
        }
    }
    else
    {
        UE_LOG(LogTemp, Warning, TEXT("EquipDefaultWeapon: failed to spawn DefaultWeaponClass"));
    }
}

void APlayerCharacter::ReconcileOutOfSlotRangedWeapon()
{
    // Дальнобой в руках обязан быть ИМЕННО стволом одного из слотов: все штатные пути
    // (EquipDefaultWeapon, TryAdoptRangedWeapon -> SwitchWeapon) ставят слот ДО экипировки.
    // Несовпадение — артефакт обхода слота (см. комментарий в заголовке).
    ARangedWeapon* Ranged = Cast<ARangedWeapon>(GetCurrentWeapon());
    if (!Ranged || IsSlotFirearm(Ranged))
    {
        return;
    }

    UE_LOG(LogQA, Warning,
        TEXT("QA: огнестрел '%s' экипирован МИМО слотов (короткое: '%s', длинное: '%s') — снят и уничтожен, это артефакт обхода слотов"),
        *Ranged->GetName(),
        SidearmWeaponInstance ? *SidearmWeaponInstance->GetName() : TEXT("пусто"),
        LongWeaponInstance ? *LongWeaponInstance->GetName() : TEXT("пусто"));

    UnequipWeapon(); // CurrentWeapon -> null, мировая коллизия оружию возвращена
    Ranged->Destroy();

    // Руки не оставляем пустыми: нож — стартовое оружие (тот же ход, что фолбэк BeginPlay).
    if (!GetCurrentWeapon() && MeleeWeaponInstance)
    {
        EquipWeapon(MeleeWeaponInstance);
        MeleeWeaponInstance->SetActorHiddenInGame(false);
    }
}

bool APlayerCharacter::HasTurnedInFirstQuest() const
{
    // ADR-063: единое квестовое условие порога рекламы (РИ-29) и приглушения истощения.
    return Quests && Quests->GetTurnedInQuestCount() > 0;
}

bool APlayerCharacter::TryAdoptRangedWeapon(AMasterInventoryItem* Item)
{
    ARangedWeapon* Ranged = Cast<ARangedWeapon>(Item);
    if (!Ranged || GetFirearmInSlot(Ranged->GetFirearmSlot()) || IsSlotFirearm(Ranged))
    {
        return false; // не огнестрел либо слот его вида уже занят — вещь остаётся в рюкзаке
    }

    // Оружие в слоте — это не содержимое рюкзака: нож и прежний стартовый пистолет тоже
    // живут отдельно от него. Иначе один и тот же ствол показывался бы и слотом оружия,
    // и плиткой рюкзака, и его можно было бы продать прямо из рук.
    if (Inventory)
    {
        Inventory->RemoveItem(Ranged);
    }

    // Был ли до этого у героя хоть один огнестрел в слотах (11.10.2026, слова Рината: «Если в
    // любом из слотов огнестрельного оружия есть оружие, то кнопка выстрела должна работать и
    // в ней должно быть изображено оружие» — без лишнего нажатия кнопки смены оружия).
    const bool bFirstFirearm = !SidearmWeaponInstance && !LongWeaponInstance;

    FirearmSlotRef(Ranged->GetFirearmSlot()) = Ranged;
    Ranged->SetOwner(this);
    Ranged->SetInstigator(this);
    // «В кобуре», как нож: в руки берёт сам игрок кнопкой «Оружие» (SwitchWeapon).
    Ranged->SetActorHiddenInGame(true);
    Ranged->SetActorEnableCollision(false);

    // Фикс п.6 отчёта 23.08: резерв взятого ствола — видимой пачкой в рюкзак (единая
    // бухгалтерия; «пистолет приходит с патронами» остаётся, но патроны теперь видно).
    if (const int32 Drained = Ranged->DrainReserveAmmo())
    {
        AddAmmoToInventory(Drained, Ranged->GetAmmoType());
    }

    UE_LOG(LogQA, Display, TEXT("QA: огнестрел '%s' занял пустой слот оружия %d (%s)"),
        *Ranged->GetItemDisplayText().ToString(), static_cast<int32>(Ranged->GetFirearmSlot()),
        bFirstFirearm ? TEXT("сразу в руки") : TEXT("в кобуре"));

    // Единственный огнестрел сразу берётся в руки; второй ствол рук не меняет — между двумя
    // выбирает игрок кнопкой смены оружия.
    if (bFirstFirearm)
    {
        TakeWeaponInHands(Ranged);
    }
    return true;
}

bool APlayerCharacter::SwapRangedWeaponFromBackpack(AMasterInventoryItem* Item)
{
    ARangedWeapon* NewRanged = Cast<ARangedWeapon>(Item);
    // Меняется ствол в слоте ТОГО ЖЕ вида, что новый: пистолет на пистолет, длинное на длинное.
    const EFirearmSlot Slot = NewRanged ? NewRanged->GetFirearmSlot() : EFirearmSlot::Sidearm;
    AMasterWeapon* OldRanged = GetFirearmInSlot(Slot);
    if (!NewRanged || !OldRanged || NewRanged == OldRanged || !Inventory
        || !Inventory->GetInventoryItems().Contains(NewRanged))
    {
        return false; // менять не на что либо слот пуст (пустой слот — путь TryAdoptRangedWeapon)
    }

    // Прежний ствол — из рук и из слота «в кобуру», как при обычной смене оружия.
    const bool bWasInHands = (GetCurrentWeapon() == OldRanged);
    if (bWasInHands)
    {
        EndQuickMeleeVisual();
        UnequipWeapon();
    }
    OldRanged->SetActorHiddenInGame(true);
    OldRanged->SetActorEnableCollision(false);
    FirearmSlotRef(Slot) = nullptr;

    if (!TryAdoptRangedWeapon(NewRanged))
    {
        // Новый ствол в слот не встал — возвращаем всё как было, вещь не теряется.
        FirearmSlotRef(Slot) = OldRanged;
        if (bWasInHands)
        {
            EquipWeapon(OldRanged);
            OldRanged->SetActorHiddenInGame(false);
        }
        return false;
    }

    // Прежний ствол теперь обычная вещь рюкзака (патроны в его магазине остаются при нём).
    Inventory->AddItem(OldRanged);

    if (bWasInHands)
    {
        EquipWeapon(NewRanged);
        NewRanged->SetActorHiddenInGame(false);
    }

    UE_LOG(LogQA, Display, TEXT("QA: огнестрел в слоте заменён: '%s' -> '%s' (прежний в рюкзаке)"),
        *OldRanged->GetItemDisplayText().ToString(), *NewRanged->GetItemDisplayText().ToString());
    return true;
}

void APlayerCharacter::SpawnMeleeWeapon()
{
    if (!DefaultMeleeWeaponClass)
    {
        return;
    }

    UWorld* World = GetWorld();
    if (!World)
    {
        return;
    }

    FActorSpawnParameters SpawnParams;
    SpawnParams.Owner = this;
    SpawnParams.Instigator = this;
    SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

    AMasterWeapon* Knife = World->SpawnActor<AMasterWeapon>(
        DefaultMeleeWeaponClass, GetActorLocation(), GetActorRotation(), SpawnParams);

    if (Knife)
    {
        MeleeWeaponInstance = Knife;
        // Нож нужен для урона (Instigator), но не активен: гасим видимость/коллизию.
        Knife->SetInstigator(this);
        Knife->SetActorHiddenInGame(true);
        Knife->SetActorEnableCollision(false);
    }
    else
    {
        UE_LOG(LogTemp, Warning, TEXT("SpawnMeleeWeapon: failed to spawn DefaultMeleeWeaponClass"));
    }
}

void APlayerCharacter::PostInitializeComponents()
{
    Super::PostInitializeComponents();

    // Одежда Т0 (ADR-042) ставится ДО BeginPlay базы: CacheBaseSlotMeshes там снимет
    // именно её как «базовые меши слотов» -> снятие брони возвращает Т0, не белое тело.
    ApplyStartClothing();
}

void APlayerCharacter::ApplyStartClothing()
{
    auto ApplyToSlot = [&](const TSoftObjectPtr<USkeletalMesh>& SoftMesh, EArmorSlot Slot)
    {
        if (SoftMesh.IsNull())
        {
            return; // ссылка не задана — слот остаётся с мешем из BP (осознанный фолбэк)
        }

        USkeletalMesh* ClothMesh = SoftMesh.LoadSynchronous();
        if (!ClothMesh)
        {
            UE_LOG(LogTemp, Warning, TEXT("ApplyStartClothing: mesh '%s' failed to load, slot %d keeps BP mesh"),
                *SoftMesh.ToSoftObjectPath().ToString(), (int32)Slot);
            return;
        }

        if (USkeletalMeshComponent* SlotComp = GetMeshComponentForSlot(Slot))
        {
            SlotComp->SetSkeletalMeshAsset(ClothMesh);
            // После подмены меша follower-слоты заново привязываются к Leader Pose (Head — no-op).
            RelinkSlotToLeaderPose(Slot);
        }
    };

    ApplyToSlot(StartClothHeadMesh,  EArmorSlot::Head);
    ApplyToSlot(StartClothTorsoMesh, EArmorSlot::Torso);
    ApplyToSlot(StartClothLegsMesh,  EArmorSlot::Legs);
}

void APlayerCharacter::EquipTestArmor()
{
    // Консольная команда / QA-клавиша F3: (пере)надеть тест-комплект Test*ArmorClass
    // (дефолт — полный сет Т3). Тест-броня НЕ кладётся в рюкзак и не помечается equipped —
    // как и прежний автоэкип; при надевании покупной брони поверх вернётся в рюкзак
    // штатным путём Inv_UseBackpackItem.
    UWorld* World = GetWorld();
    if (!World)
    {
        return;
    }

    FActorSpawnParameters SpawnParams;
    SpawnParams.Owner = this;
    SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

    auto SpawnAndEquip = [&](TSubclassOf<AArmor> ArmorClass)
    {
        if (!ArmorClass)
        {
            return;
        }
        AArmor* Armor = World->SpawnActor<AArmor>(ArmorClass, GetActorLocation(), GetActorRotation(), SpawnParams);
        if (Armor)
        {
            // Предмет брони — данные, не объект сцены: прячем визуал/коллизию.
            Armor->SetActorHiddenInGame(true);
            Armor->SetActorEnableCollision(false);
            EquipArmor(Armor);
        }
    };

    SpawnAndEquip(TestHeadArmorClass);
    SpawnAndEquip(TestTorsoArmorClass);
    SpawnAndEquip(TestPantsArmorClass);

    UE_LOG(LogTemp, Log, TEXT("EquipTestArmor: equipped test set (default T3). Total armor %.2f"),
        GetTotalArmorProtection());
}

void APlayerCharacter::UnequipTestArmor()
{
    // Консольная команда: снять броню всех слотов (возврат базовых мешей тела).
    UnequipArmor(EArmorSlot::Head);
    UnequipArmor(EArmorSlot::Torso);
    UnequipArmor(EArmorSlot::Legs);
    UE_LOG(LogTemp, Log, TEXT("UnequipTestArmor: all slots cleared. Total armor %.2f"),
        GetTotalArmorProtection());
}

// ---------------------------------------------------------------------------
// Действия UI-инвентаря (Фаза 4) — вызываются из AContrarySurvivorHUD по клику
// ---------------------------------------------------------------------------

void APlayerCharacter::Inv_UseBackpackItem(AMasterInventoryItem* Item)
{
    if (!Item || !Inventory)
    {
        return;
    }

    switch (Item->GetItemCategory())
    {
        case EItemCategory::Armor:
        {
            // Броня -> надеть в её слот (подмена меша) и пометить экипированной
            // (чтобы не теряться при смерти и не дублироваться в списке рюкзака).
            if (AArmor* Armor = Cast<AArmor>(Item))
            {
                // Слот уже занят? Любую находящуюся там броню сперва снимаем обратно в рюкзак
                // ТЕМ ЖЕ путём, что и ручное снятие (Inv_UnequipSlot), и только потом надеваем
                // новую. Иначе EquipArmor перезапишет ссылку слота, и старый предмет станет
                // «сиротой»: исчезнет и из paper-doll, и из списка рюкзака (баг: «старая броня
                // пропадает, а не перемещается в инвентарь»).
                // Возвращаем ЛЮБУЮ реальную броню, в т.ч. тест-комплект с QA-клавиши F3
                // (EquipTestArmor): он не помечен экипированным и не лежит в рюкзаке, но
                // Inv_UnequipSlot корректно добавит его (внутри guard от дублирования).
                // Стартовая одежда Т0 (ADR-042) отдельным предметом брони НЕ является — это
                // базовый меш тела, восстанавливаемый UnequipArmor, — поэтому в этот путь как
                // PrevArmor не попадает и спец-исключения не требует.
                const EArmorSlot TargetSlot = Armor->GetArmorSlot();
                if (AArmor* PrevArmor = GetEquippedArmor(TargetSlot))
                {
                    if (PrevArmor != Armor)
                    {
                        Inv_UnequipSlot(TargetSlot);
                    }
                }

                EquipArmor(Armor);
                Inventory->SetItemEquipped(Armor, true);
                UE_LOG(LogTemp, Log, TEXT("Inv: equipped %s"), *Armor->GetName());
            }
            break;
        }
        case EItemCategory::Consumable:
        {
            // Расходник -> применить эффект (еда +Hunger / вода +Thirst) и израсходовать.
            if (AConsumableItem* Cons = Cast<AConsumableItem>(Item))
            {
                if (Cons->ApplyConsumeEffect(Stats))
                {
                    Inventory->RemoveItem(Item);
                    Item->Destroy();
                    UE_LOG(LogTemp, Log, TEXT("Inv: consumed %s"), *Cons->GetName());
                }
            }
            break;
        }
        default:
            UE_LOG(LogTemp, Log, TEXT("Inv: item %s has no use action (category %d)"),
                *Item->GetName(), (int32)Item->GetItemCategory());
            break;
    }
}

bool APlayerCharacter::RefuseStoryItem(const AMasterInventoryItem* Item) const
{
    if (!Item || !Item->bStoryItem)
    {
        return false;
    }
    const FText& Message = UChapter2Settings::StoryItemLockedTextFor(Item->ItemName);
    UE_LOG(LogQA, Display, TEXT("QA: story item '%s' - продать или выбросить нельзя"), *Item->ItemName);
    if (Onboarding)
    {
        Onboarding->ShowTransientHint(Message);
    }
    return true;
}

void APlayerCharacter::Inv_DropItem(AMasterInventoryItem* Item)
{
    if (!Item || !Inventory)
    {
        return;
    }

    // Снаряжение учёных и прочие сюжетные предметы не выбрасываются (правка Рината 25.10).
    if (RefuseStoryItem(Item))
    {
        return;
    }

    // Если выбрасываем экипированную броню — сперва снять (вернуть меш слота к базовому).
    if (AArmor* Armor = Cast<AArmor>(Item))
    {
        if (Inventory->IsItemEquipped(Armor))
        {
            UnequipArmor(Armor->GetArmorSlot());
        }
    }

    Inventory->RemoveItem(Item);

    // BUG3-фикс (решение Рината/game-lead): выброс = заспавнить предмет МИРОВЫМ пикапом
    // у ног игрока (НЕ Destroy). Подобрать обратно можно клавишей E. Предмет остаётся
    // скрытым/без коллизии и переносится пикапом как данные (его визуал — меш пикапа).
    UWorld* World = GetWorld();
    if (!World)
    {
        Item->Destroy(); // нет мира — фолбэк, не оставляем висящий предмет
        return;
    }

    Item->SetActorHiddenInGame(true);
    Item->SetActorEnableCollision(false);

    // Чуть впереди игрока и ниже (примерно к ногам), чтобы мешок был виден.
    const FVector DropLoc = GetActorLocation()
        + GetActorForwardVector() * DropForwardOffset
        + FVector(0.0f, 0.0f, -DropDownOffset);

    FActorSpawnParameters Sp;
    Sp.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

    // Build 1.2 п.6: класс пикапа настраиваемый (BP_Pickup с настройками Рината); пустое
    // поле в BP-оверрайде — фолбэк на базовый класс, дроп не ломается.
    UClass* DropClass = PickupSpawnClass ? *PickupSpawnClass : APickup::StaticClass();
    APickup* Dropped = World->SpawnActor<APickup>(DropClass, DropLoc, FRotator::ZeroRotator, Sp);
    if (Dropped)
    {
        Dropped->InitLoot(0.0f, Item);
        UE_LOG(LogTemp, Log, TEXT("Inv: dropped %s as world pickup at %s"), *Item->GetName(), *DropLoc.ToString());
        UE_LOG(LogQA, Display, TEXT("QA: DROP '%s' at feet (world pickup spawned) at %s"), *Item->GetName(), *DropLoc.ToString());
    }
    else
    {
        // Пикап не заспавнился — не оставляем висящий предмет.
        Item->Destroy();
        UE_LOG(LogTemp, Warning, TEXT("Inv: drop failed to spawn pickup for %s (destroyed item)"), *Item->GetName());
    }
}

void APlayerCharacter::Inv_UnequipSlot(EArmorSlot Slot)
{
    AArmor* Armor = GetEquippedArmor(Slot);
    UnequipArmor(Slot);

    if (Armor && Inventory)
    {
        Inventory->SetItemEquipped(Armor, false);
        // Вернуть в рюкзак как неэкипированный (без дублирования).
        if (!Inventory->GetInventoryItems().Contains(Armor))
        {
            Inventory->AddItem(Armor);
        }
        UE_LOG(LogTemp, Log, TEXT("Inv: unequipped slot %d (%s -> backpack)"),
            (int32)Slot, *Armor->GetName());
    }
}

int32 APlayerCharacter::GiveConsumableToBackpack(EConsumableType Type, int32 Count)
{
    UWorld* World = GetWorld();
    if (!World || !Inventory || Count <= 0)
    {
        return 0;
    }

    const FTransform SpawnTM(GetActorRotation(), GetActorLocation());
    int32 Given = 0;
    for (int32 i = 0; i < Count; ++i)
    {
        // ADR-088: тип и ключ — ДО появления предмета, строку таблицы он наложит сам.
        AMasterInventoryItem* Item = ContraryItems::SpawnItem(World, AConsumableItem::StaticClass(), SpawnTM, this,
            [Type](AMasterInventoryItem& It)
            {
                CastChecked<AConsumableItem>(&It)->ConsumableType = Type;
                // Служебный ключ (по нему сходится логика квестов) и переводимое название —
                // оба из одного источника, как при покупке и отладочной выдаче (ADR-050, порция 0).
                It.ItemName = AConsumableItem::GetDefaultDisplayName(Type);
                It.ItemDisplayText = AConsumableItem::GetDefaultDisplayText(Type);
            });
        if (!Item)
        {
            continue;
        }

        // Предмет рюкзака — не объект на сцене: прячем визуал/коллизию, держим как данные.
        Item->SetActorHiddenInGame(true);
        Item->SetActorEnableCollision(false);

        if (Inventory->AddItem(Item))
        {
            ++Given;
        }
        else
        {
            Item->Destroy();
        }
    }

    return Given;
}

int32 APlayerCharacter::GiveItemFromRow(FName RowName, int32 Count)
{
    UWorld* World = GetWorld();
    if (!World || !Inventory || RowName.IsNone() || Count <= 0)
    {
        return 0;
    }
    const FContraryItemRow* Row = ContraryItems::FindRow(RowName);
    if (!Row)
    {
        UE_LOG(LogQA, Warning, TEXT("QA: GiveItemFromRow - строки '%s' нет в таблице предметов, предмет не выдан"),
            *RowName.ToString());
        return 0;
    }

    // Патроны — не предмет, а пополнение пачек своего вида (вид патрона = имя строки).
    const UClass* RowClass = Row->ItemClass.LoadSynchronous();
    if (RowClass && RowClass->IsChildOf(AAmmoItem::StaticClass()))
    {
        AddAmmoToInventory(Count, RowName);
        return Count;
    }

    const FTransform SpawnTM(GetActorRotation(), GetActorLocation());
    int32 Given = 0;
    while (Given < Count)
    {
        // Стакаемое ляжет одним предметом со счётчиком (обрежется лимитом строки), нестакаемое — по штуке.
        AMasterInventoryItem* Item = ContraryItems::SpawnItemFromRow(World, RowName, Count - Given, SpawnTM, this);
        if (!Item)
        {
            break;
        }
        const int32 Portion = Item->IsStackable() ? FMath::Max(1, Item->GetStackCount()) : 1;

        // Предмет рюкзака — данные, не объект сцены.
        Item->SetActorHiddenInGame(true);
        Item->SetActorEnableCollision(false);

        // Запас патронов класса у выданного ствола выбрасываем: сколько патронов положено,
        // решает тот, кто выдаёт (награда перечисляет их отдельной строкой).
        if (ARangedWeapon* Ranged = Cast<ARangedWeapon>(Item))
        {
            Ranged->DrainReserveAmmo();
        }

        Inventory->AddItem(Item);
        Given += Portion;
    }
    return Given;
}

// ---------------------------------------------------------------------------
// Магазин торговца (Фаза 4, экономика) — вызываются из HUD по клику
// ---------------------------------------------------------------------------

// ---------------------------------------------------------------------------
// Подготовительный шаг задания: купить предмет и поставить в слот (11.10.2026)
// ---------------------------------------------------------------------------

float APlayerCharacter::GetShopBuyPrice(const FShopEntry& Entry, const FQuest** OutDeal) const
{
    const FQuest* Deal = (Quests && Entry.Kind == EShopEntryKind::Item) ? Quests->FindPrepDeal(Entry.ItemRow) : nullptr;
    if (Deal && Deal->PrepDealPrice >= Entry.Price)
    {
        Deal = nullptr; // «скидка» не дешевле обычной цены — её нет
    }
    if (OutDeal)
    {
        *OutDeal = Deal;
    }
    return Deal ? Deal->PrepDealPrice : Entry.Price;
}

bool APlayerCharacter::DoesItemMatchRow(const AMasterInventoryItem* Item, FName ItemRow)
{
    if (!Item || ItemRow.IsNone())
    {
        return false;
    }
    if (!Item->SourceItemRow.IsNone())
    {
        return Item->SourceItemRow == ItemRow;
    }
    // Вещь без строки (выдана по-старому): сверяем по классу строки таблицы.
    const FContraryItemRow* Row = ContraryItems::FindRow(ItemRow);
    const UClass* RowClass = Row ? Row->ItemClass.LoadSynchronous() : nullptr;
    return RowClass && (Item->IsA(RowClass) || RowClass->IsChildOf(Item->GetClass()));
}

EQuestPrepPossession APlayerCharacter::GetItemPossession(FName ItemRow) const
{
    for (const EFirearmSlot Slot : { EFirearmSlot::Sidearm, EFirearmSlot::Long })
    {
        if (DoesItemMatchRow(GetFirearmInSlot(Slot), ItemRow))
        {
            return EQuestPrepPossession::InSlot;
        }
    }
    if (Inventory)
    {
        for (const AMasterInventoryItem* Item : Inventory->GetInventoryItems())
        {
            if (DoesItemMatchRow(Item, ItemRow))
            {
                return EQuestPrepPossession::InBag;
            }
        }
    }
    return EQuestPrepPossession::None;
}

bool APlayerCharacter::IsQuestPrepItemToEquip(const AMasterInventoryItem* Item) const
{
    if (!Quests || !Item)
    {
        return false;
    }
    for (const FQuest& Quest : Quests->GetQuests())
    {
        if (UQuestComponent::IsPrepStepShown(Quest) && Quest.PrepStep == EQuestPrepStep::Equip
            && DoesItemMatchRow(Item, Quest.PrepItemRow))
        {
            return true;
        }
        // Награда задания, которую игроку помогают поставить в слот (двустволка охранника).
        if (Quest.RewardGuideStep == EQuestRewardGuideStep::Equip
            && DoesItemMatchRow(Item, Quest.RewardEquipItemRow))
        {
            return true;
        }
    }
    return false;
}

FText APlayerCharacter::GetPrepBoughtHint(FName BoughtItemRow) const
{
    if (Quests && !BoughtItemRow.IsNone())
    {
        for (const FQuest& Quest : Quests->GetQuests())
        {
            if (UQuestComponent::IsPrepStepShown(Quest) && Quest.PrepStep == EQuestPrepStep::Equip
                && Quest.PrepItemRow == BoughtItemRow)
            {
                return Quest.PrepBoughtHintText;
            }
        }
    }
    return FText::GetEmpty();
}

void APlayerCharacter::ShowPrepBoughtHint(FName BoughtItemRow)
{
    // Шаг задания сверяем сразу: предмет мог быть куплен и без скидки задания.
    UpdateQuestPrepSteps();
    const FText Hint = GetPrepBoughtHint(BoughtItemRow);
    if (!Hint.IsEmpty() && Onboarding)
    {
        Onboarding->ShowTransientHint(Hint);
        UE_LOG(LogQA, Display, TEXT("QA: prep bought hint shown - %s"), *Hint.ToString());
    }
}

void APlayerCharacter::UpdateQuestPrepSteps()
{
    if (!Quests)
    {
        return;
    }
    // Проводник к предмету-награде: в слоте ли он уже и есть ли что менять кнопкой смены оружия.
    if (Quests->IsAnyRewardGuideStep(EQuestRewardGuideStep::Equip))
    {
        Quests->UpdateRewardGuides([this](FName ItemRow) { return GetItemPossession(ItemRow); },
            GetEquippedFirearmCount() >= 2);
    }
    if (!Quests->HasPendingPrep())
    {
        return;
    }
    // Задание из сохранения, записанного до 11.10.2026, описания шага не несёт — его знает
    // тот, кто задание выдал (староста).
    if (Quests->HasUncheckedPrep())
    {
        if (UWorld* World = GetWorld())
        {
            for (TActorIterator<AElderNPC> It(World); It; ++It)
            {
                Quests->MergePrepDefinition(It->GetOfferedQuest());
                Quests->MergePrepDefinition(It->GetSecondQuest());
                Quests->MergePrepDefinition(It->GetThirdQuest());
            }
        }
    }
    Quests->UpdatePrepSteps([this](FName ItemRow) { return GetItemPossession(ItemRow); });
}

// ---------------------------------------------------------------------------
// Запись хода игры без костра и страховка после загрузки (11.10.2026)
// ---------------------------------------------------------------------------

bool APlayerCharacter::CanAutoSave() const
{
    if (!Stats || Stats->IsDead() || bRestoringSaveState)
    {
        return false; // на экране смерти пишет сам Respawn, при восстановлении писать нельзя
    }
    const UWorld* World = GetWorld();
    if (!World || !World->IsGameWorld())
    {
        return false;
    }
    if (const AContrarySurvivorPlayerController* PC = Cast<AContrarySurvivorPlayerController>(GetController()))
    {
        if (PC->IsIntroMoveInputLocked())
        {
            return false; // вступление ещё идёт — игра не начата
        }
    }
    // Свежая игра без единого задания и без сохранения: писать нечего, а слот с данными
    // включил бы в меню «Продолжить» у игрока, который ещё не играл.
    const bool bHasJournal = Quests && Quests->GetQuests().Num() > 0;
    return bHasJournal || HasSaveGame();
}

void APlayerCharacter::RequestAutoSave(const TCHAR* Reason)
{
    if (!bAutoSavePending)
    {
        UE_LOG(LogQA, Verbose, TEXT("QA: autosave requested (%s)"), Reason);
    }
    bAutoSavePending = true;
}

bool APlayerCharacter::FlushAutoSave()
{
    if (!bAutoSavePending || !CanAutoSave())
    {
        return false; // просьба остаётся в силе до удобного кадра
    }
    bAutoSavePending = false;
    return SaveGame();
}

bool APlayerCharacter::AutoSaveNow(const TCHAR* Reason)
{
    if (!CanAutoSave())
    {
        return false;
    }
    bAutoSavePending = false;
    const bool bOk = SaveGame();
    UE_LOG(LogQA, Display, TEXT("QA: autosave (%s): %s"), Reason, bOk ? TEXT("OK") : TEXT("FAIL"));
    return bOk;
}

void APlayerCharacter::HandleQuestChangedForAutoSave(const FQuest& Quest)
{
    RequestAutoSave(TEXT("quest changed"));
}

int32 APlayerCharacter::RepairQuestTargetsAfterLoad()
{
    UWorld* World = GetWorld();
    if (!World || !Quests)
    {
        return 0;
    }
    Quests->SyncInventoryQuests(Inventory); // счёт предметов — по сумке из сохранения
    int32 Rearmed = 0;
    for (const FQuest& Quest : Quests->GetQuests())
    {
        if (Quest.State != EQuestState::Active || Quest.MapMarkerTag.IsNone())
        {
            continue;
        }
        const bool bKillsLeft = Quest.TargetCount > 0 && Quest.Progress < Quest.TargetCount;
        const bool bItemsLeft = Quest.RequiredItemCount > 0 && Quest.ItemProgress < Quest.RequiredItemCount;
        for (TActorIterator<AMasterEnemyBase> It(World); It; ++It)
        {
            if (It->GetQuestMarkerTag() != Quest.MapMarkerTag)
            {
                continue;
            }
            // Предмет, который база кладёт сама (ноутбук), вернётся и на пустую базу; врагов
            // и добычу с них (шкуры) возвращает только новая зачистка.
            if (bKillsLeft || (bItemsLeft && !It->LaysQuestItem(Quest.RequiredItemName)))
            {
                Rearmed += It->RearmForQuestRetry() ? 1 : 0;
            }
        }
    }
    return Rearmed;
}

bool APlayerCharacter::Shop_BuyEntry(const FShopEntry& Entry)
{
    return Shop_BuyEntryQty(Entry, 1);
}

bool APlayerCharacter::Shop_BuyEntryQty(const FShopEntry& Entry, int32 Qty)
{
    if (!Stats)
    {
        return false;
    }

    Qty = FMath::Max(1, Qty);

    // Скидка по заданию (11.10.2026): первая штука — по цене задания; не хватает монет на
    // одну такую покупку — торговец отдаёт в долг, остаток спишется с награды за задание.
    const FQuest* Deal = nullptr;
    const float FirstUnitPrice = GetShopBuyPrice(Entry, &Deal);
    const FName DealQuestId = Deal ? Deal->QuestId : NAME_None;
    const float TotalPrice = FirstUnitPrice + Entry.Price * static_cast<float>(Qty - 1);
    const bool bOnCredit = Deal && Qty == 1 && Stats->GetMoney() < TotalPrice;
    const float DealDebt = bOnCredit ? TotalPrice - Stats->GetMoney() : 0.0f;

    // Проверяем платёжеспособность ДО выдачи товара (clamp >=0: нельзя купить без денег).
    if (!bOnCredit && Stats->GetMoney() < TotalPrice)
    {
        UE_LOG(LogTemp, Log, TEXT("Shop: not enough money for '%s' x%d (%.0f < %.0f)"),
            *Entry.DisplayName, Qty, Stats->GetMoney(), TotalPrice);
        return false;
    }

    if (Entry.Kind == EShopEntryKind::Ammo)
    {
        // Патроны -> в рюкзак СТАКОМ (Фаза 5). Qty единиц * AmmoAmount патронов в каждой.
        // Вид патрона — строка таблицы позиции (ammo_9mm, ammo_12g); позиция без строки
        // (старый зашитый прайс) — прежний пистолетный патрон.
        const int32 RoundsBought = FMath::Max(0, Entry.AmmoAmount) * Qty;
        AddAmmoToInventory(RoundsBought, Entry.ItemRow);
        UE_LOG(LogQA, Display, TEXT("QA: BUY %d ammo (x%d) -> backpack now %d rounds"),
            RoundsBought, Qty, GetReserveAmmoInInventory(Entry.ItemRow));
    }
    else
    {
        // Предмет -> в рюкзак (скрытый, как тестовые/лут-предметы). Qty копий.
        if (!Entry.ItemClass)
        {
            return false;
        }
        UWorld* World = GetWorld();
        if (!World || !Inventory)
        {
            return false;
        }

        const FTransform SpawnTM(GetActorRotation(), GetActorLocation());
        for (int32 i = 0; i < Qty; ++i)
        {
            // ADR-088: идентичность позиции (строка таблицы, а для позиций без строки — ключ,
            // название и тип расходника) передаётся ДО появления предмета; всю строку
            // (ключ/название/иконку/меш/стак/броню) предмет накладывает на себя сам, один раз.
            AMasterInventoryItem* Bought = ContraryItems::SpawnItem(World, Entry.ItemClass, SpawnTM, this,
                [&Entry](AMasterInventoryItem& Item)
                {
                    Item.SourceItemRow = Entry.ItemRow;
                    // Если это расходник и задан тип — выставляем (еда/вода/аптечка).
                    if (Entry.bApplyConsumableType)
                    {
                        if (AConsumableItem* Cons = Cast<AConsumableItem>(&Item))
                        {
                            Cons->ConsumableType = Entry.ConsumableType;
                        }
                    }
                    if (Item.ItemName.IsEmpty())
                    {
                        Item.ItemName = Entry.DisplayName;
                    }
                    // Переводимое название с позиции каталога: один класс AConsumableItem стоит в
                    // каталоге трижды (вода/консервы/бинт), поэтому имя класса их не различает.
                    if (Item.ItemDisplayText.IsEmpty() && !Entry.DisplayText.IsEmpty())
                    {
                        Item.ItemDisplayText = Entry.DisplayText;
                    }
                });
            if (!Bought)
            {
                continue;
            }

            Bought->SetActorHiddenInGame(true);
            Bought->SetActorEnableCollision(false);
            Inventory->AddItem(Bought);

            // Фикс п.6 отчёта 23.08: купленный огнестрел приходит с патронами — но ВИДИМОЙ
            // пачкой в рюкзаке, а не невидимым резервом ствола (единая бухгалтерия).
            if (ARangedWeapon* BoughtRanged = Cast<ARangedWeapon>(Bought))
            {
                if (const int32 Drained = BoughtRanged->DrainReserveAmmo())
                {
                    AddAmmoToInventory(Drained, BoughtRanged->GetAmmoType());
                    UE_LOG(LogQA, Display, TEXT("QA: BUY firearm came with %d rounds -> backpack pack"), Drained);
                }
            }

            // ТЗ Рината 08-08 (STALKER-поток): купленный огнестрел попадает В РЮКЗАК и остаётся
            // там. Автоэкип в слот оружия убран — в слот его переносит сам игрок тапом по плитке
            // в окне инвентаря (UInventoryScreenWidget::HandleTileUse -> TryAdoptRangedWeapon).
        }
    }

    // Списываем итоговую цену (SpendMoney clamp >=0 + бродкаст HUD); взятое в долг — за заданием.
    Stats->SpendMoney(TotalPrice - DealDebt);
    if (!DealQuestId.IsNone() && Quests)
    {
        Quests->NotePrepPurchase(DealQuestId, DealDebt);
    }
    ShowPrepBoughtHint(Entry.ItemRow);
    UE_LOG(LogTemp, Log, TEXT("Shop: bought '%s' x%d for %.0f. Money left %.0f"),
        *Entry.DisplayName, Qty, TotalPrice, Stats->GetMoney());
    UE_LOG(LogQA, Display, TEXT("QA: BUY '%s' x%d for %.0f, balance %.0f"),
        *Entry.DisplayName, Qty, TotalPrice, Stats->GetMoney());

    // F3 (ADR-038): событие аналитики «покупка» (предмет + итоговая цена). Без ключей — no-op.
    // В событие идёт латинский AnalyticsId (DisplayName теперь русский и после санитайза
    // слепился бы в подчёркивания); пустой id — фолбэк на DisplayName (старое поведение).
    if (UAnalyticsSubsystem* Analytics = UAnalyticsSubsystem::Get(this))
    {
        Analytics->RecordPurchase(
            Entry.AnalyticsId.IsEmpty() ? Entry.DisplayName : Entry.AnalyticsId, TotalPrice);
    }
    return true;
}

// ---------------------------------------------------------------------------
// Патроны как стак-предмет рюкзака (Фаза 5, STALKER 2-стиль)
// ---------------------------------------------------------------------------

namespace
{
    // Пачка патронов нужного вида (двустволка, 09.10.2026): дробь и пистолетные патроны
    // лежат в рюкзаке одним классом предмета и различаются только видом.
    AAmmoItem* AsAmmoOfType(AMasterInventoryItem* Item, FName AmmoType)
    {
        AAmmoItem* Ammo = Cast<AAmmoItem>(Item);
        return (Ammo && Ammo->GetAmmoType() == AmmoType) ? Ammo : nullptr;
    }
}

int32 APlayerCharacter::GetReserveAmmoInInventory(FName AmmoType) const
{
    if (!Inventory)
    {
        return 0;
    }
    const FName Type = ContraryAmmo::Normalize(AmmoType);
    int32 Total = 0;
    for (AMasterInventoryItem* It : Inventory->GetInventoryItems())
    {
        if (AAmmoItem* Ammo = AsAmmoOfType(It, Type))
        {
            Total += FMath::Max(0, Ammo->StackCount);
        }
    }
    return Total;
}

void APlayerCharacter::AddAmmoToInventory(int32 Amount, FName AmmoType)
{
    if (Amount <= 0 || !Inventory)
    {
        return;
    }
    const FName Type = ContraryAmmo::Normalize(AmmoType);

    // 1) Дозаполняем существующие пачки (стак) этого вида, пока есть место.
    for (AMasterInventoryItem* It : Inventory->GetInventoryItems())
    {
        if (Amount <= 0)
        {
            break;
        }
        if (AAmmoItem* Ammo = AsAmmoOfType(It, Type))
        {
            const int32 Space = Ammo->GetStackSpace();
            if (Space > 0)
            {
                const int32 Add = FMath::Min(Space, Amount);
                Ammo->StackCount += Add;
                Amount -= Add;
            }
        }
    }

    // 2) Остаток — в новые пачки (если за раз купили больше MaxStackCount).
    UWorld* World = GetWorld();
    while (Amount > 0 && World)
    {
        FActorSpawnParameters Sp;
        Sp.Owner = this;
        Sp.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

        AAmmoItem* NewPack = nullptr;
        if (Type == ContraryAmmo::DefaultType())
        {
            // Пистолетный патрон. Класс пачки — из строки таблицы, как у патронов с трупа и у
            // торговца (11.10.2026): в сумке лежит одна и та же пачка, каким бы путём патроны
            // ни пришли. Ключ пачка берёт из строки сама. Строки или её класса нет (игра без
            // таблиц) — прежняя пачка класса кода.
            const FContraryItemRow* Row = ContraryItems::FindRow(Type);
            UClass* RowClass = Row ? Row->ItemClass.LoadSynchronous() : nullptr;
            if (RowClass && RowClass->IsChildOf(AAmmoItem::StaticClass()))
            {
                NewPack = Cast<AAmmoItem>(ContraryItems::SpawnItem(World, RowClass,
                    FTransform(GetActorRotation(), GetActorLocation()), this,
                    [Type](AMasterInventoryItem& Item) { Item.SourceItemRow = Type; }));
            }
            else
            {
                NewPack = World->SpawnActor<AAmmoItem>(
                    AAmmoItem::StaticClass(), GetActorLocation(), GetActorRotation(), Sp);
            }
        }
        else
        {
            // Другой вид патрона: класс пачки — из строки таблицы этого вида (та же пачка,
            // что лежит в луте и у торговца, поэтому они сливаются в одну стопку). Строки
            // или её класса нет — запасной класс кода; вид и ключ пачка получает ДО
            // появления (ADR-088), чтобы строку таблицы она наложила на себя сама.
            UClass* PackClass = (Type == ContraryAmmo::Shotgun12gType())
                ? AShotgunAmmoItem::StaticClass() : AAmmoItem::StaticClass();
            if (const FContraryItemRow* Row = ContraryItems::FindRow(Type))
            {
                UClass* RowClass = Row->ItemClass.LoadSynchronous();
                if (RowClass && RowClass->IsChildOf(AAmmoItem::StaticClass()))
                {
                    PackClass = RowClass;
                }
            }
            NewPack = Cast<AAmmoItem>(ContraryItems::SpawnItem(World, PackClass,
                FTransform(GetActorRotation(), GetActorLocation()), this,
                [Type](AMasterInventoryItem& Item)
                {
                    Item.SourceItemRow = Type;
                    Item.ItemName = Type.ToString();
                }));
        }
        if (!NewPack)
        {
            break;
        }
        const int32 Add = FMath::Min(NewPack->MaxStackCount, Amount);
        NewPack->StackCount = Add;
        Amount -= Add;
        NewPack->SetActorHiddenInGame(true);
        NewPack->SetActorEnableCollision(false);
        Inventory->AddItem(NewPack);
    }
}

int32 APlayerCharacter::TakeAmmoFromInventory(int32 Amount, FName AmmoType)
{
    if (Amount <= 0 || !Inventory)
    {
        return 0;
    }
    const FName Type = ContraryAmmo::Normalize(AmmoType);

    int32 Taken = 0;
    // Копия списка: при опустошении пачки удаляем её из инвентаря (модификация коллекции).
    TArray<AMasterInventoryItem*> Items = Inventory->GetInventoryItems();
    for (AMasterInventoryItem* It : Items)
    {
        if (Taken >= Amount)
        {
            break;
        }
        AAmmoItem* Ammo = AsAmmoOfType(It, Type);
        if (!Ammo || Ammo->StackCount <= 0)
        {
            continue;
        }
        const int32 Pull = FMath::Min(Ammo->StackCount, Amount - Taken);
        Ammo->StackCount -= Pull;
        Taken += Pull;
        if (Ammo->StackCount <= 0)
        {
            Inventory->RemoveItem(Ammo);
            Ammo->Destroy();
        }
    }
    return Taken;
}

void APlayerCharacter::ReloadCurrentWeapon()
{
    // Фикс п.6 отчёта 23.08 (единая бухгалтерия — «в инвентаре 3, а HUD 12/51»): патроны
    // живут В РЮКЗАКЕ, видимые игроку. Перезарядка тянет из пачки ровно НЕДОСТАЮЩЕЕ В
    // ОБОЙМУ (раньше — полный резерв 48, который копился невидимым), а остаток резерва
    // после перезарядки сливается обратно в рюкзак (лениво чистит и стволы, купленные до
    // фикса). Между перезарядками резерв пуст — плитка рюкзака и счётчик HUD сходятся.
    ARangedWeapon* Ranged = Cast<ARangedWeapon>(GetCurrentWeapon());
    if (Ranged)
    {
        const int32 NeedInClip = FMath::Max(0, Ranged->GetMaxAmmoInClip() - Ranged->GetCurrentAmmoInClip());
        const int32 MissingInReserve = FMath::Max(0, NeedInClip - Ranged->GetCurrentAmmoReserve());
        if (MissingInReserve > 0)
        {
            // Только патроны вида этого оружия: дробь в пистолет не заряжается, и наоборот.
            const int32 Pulled = TakeAmmoFromInventory(MissingInReserve, Ranged->GetAmmoType());
            if (Pulled > 0)
            {
                Ranged->AddReserveAmmo(Pulled);
                UE_LOG(LogQA, Display, TEXT("QA: RELOAD pulled %d ammo from backpack (need-in-clip %d, backpack left %d)"),
                    Pulled, NeedInClip, GetReserveAmmoInInventory(Ranged->GetAmmoType()));
            }
        }
    }

    // Штатный перенос резерв -> обойма (база).
    Super::ReloadCurrentWeapon();

    // Остаток резерва (стволы, взятые до фикса) — видимой пачкой в рюкзак.
    if (Ranged)
    {
        const int32 Leftover = Ranged->DrainReserveAmmo();
        if (Leftover > 0)
        {
            AddAmmoToInventory(Leftover, Ranged->GetAmmoType());
            UE_LOG(LogQA, Display, TEXT("QA: RELOAD leftover reserve %d -> backpack (now %d)"),
                Leftover, GetReserveAmmoInInventory(Ranged->GetAmmoType()));
        }
    }
}

void APlayerCharacter::Shop_SellItemQty(AMasterInventoryItem* Item, float UnitSellPrice, int32 Qty)
{
    if (!Item || !Inventory || !Stats)
    {
        return;
    }
    if (RefuseStoryItem(Item))
    {
        return; // сюжетный предмет торговцу не продаётся (окно торговли проверяет раньше)
    }

    // Build 1.2.1 (блок Г, патч cpp): ЛЮБОЙ стак-предмет (патроны, шкуры, тушёнка,
    // аптечки — поля стака в базе AMasterInventoryItem с a4252ba) продаётся по Qty штук
    // за UnitSellPrice/штуку. Поведение патронов не изменилось — тот же путь.
    if (Item->IsStackable())
    {
        const int32 SellCount = FMath::Clamp(Qty, 1, Item->StackCount);
        if (SellCount <= 0)
        {
            return;
        }
        const float Gain = UnitSellPrice * static_cast<float>(SellCount);
        Item->StackCount -= SellCount;
        Stats->AddMoney(Gain);
        if (Item->StackCount <= 0)
        {
            Inventory->RemoveItem(Item);
            Item->Destroy();
        }
        UE_LOG(LogQA, Display, TEXT("QA: SELL %d x '%s' for %.0f, balance %.0f"),
            SellCount, *Item->ItemName, Gain, Stats->GetMoney());
        // Build 1.2 (ТЗ №2 п.6): shop_sell_completed для ВСЕХ продаж (value = сумма).
        if (UAnalyticsSubsystem* Analytics = UAnalyticsSubsystem::Get(this))
        {
            Analytics->RecordShopSellCompleted(Gain);
        }
        return;
    }

    // Нестакающийся предмет — продаём целиком (UnitSellPrice = полная цена выкупа).
    Shop_SellItem(Item, UnitSellPrice);
}

void APlayerCharacter::Shop_SellItem(AMasterInventoryItem* Item, float SellPrice)
{
    if (!Item || !Inventory || !Stats)
    {
        return;
    }
    if (RefuseStoryItem(Item))
    {
        return;
    }

    // Если продаём экипированную броню — сперва снять (вернуть меш слота к базовому).
    if (AArmor* Armor = Cast<AArmor>(Item))
    {
        if (Inventory->IsItemEquipped(Armor))
        {
            UnequipArmor(Armor->GetArmorSlot());
            Inventory->SetItemEquipped(Armor, false);
        }
    }

    const FString SoldName = Item->GetName();
    Inventory->RemoveItem(Item);
    Stats->AddMoney(SellPrice);
    UE_LOG(LogTemp, Log, TEXT("Shop: sold %s for %.0f. Money now %.0f"),
        *SoldName, SellPrice, Stats->GetMoney());
    UE_LOG(LogQA, Display, TEXT("QA: SELL '%s' for %.0f, balance %.0f"),
        *SoldName, SellPrice, Stats->GetMoney());

    // Build 1.2 (ТЗ №2 п.6): shop_sell_completed для ВСЕХ продаж (value = сумма).
    if (UAnalyticsSubsystem* Analytics = UAnalyticsSubsystem::Get(this))
    {
        Analytics->RecordShopSellCompleted(SellPrice);
    }

    Item->Destroy();
}

void APlayerCharacter::GiveTestItems()
{
    UWorld* World = GetWorld();
    if (!World || !Inventory)
    {
        return;
    }

    // Предметы рюкзака — не объекты на сцене: прячем визуал/коллизию, держим как данные.
    auto AddHidden = [&](AMasterInventoryItem* It)
    {
        if (!It)
        {
            return;
        }
        It->SetActorHiddenInGame(true);
        It->SetActorEnableCollision(false);
        Inventory->AddItem(It);
    };

    // ADR-088: ключ/тип — ДО появления предмета (строку таблицы он наложит сам).
    const FTransform SpawnTM(GetActorRotation(), GetActorLocation());
    auto SpawnNamed = [&](UClass* Cls, const FString& Key, const FText& Text, EConsumableType Type)
    {
        return ContraryItems::SpawnItem(World, Cls, SpawnTM, this, [&](AMasterInventoryItem& It)
        {
            if (AConsumableItem* Cons = Cast<AConsumableItem>(&It))
            {
                Cons->ConsumableType = Type;
            }
            It.ItemName = Key;
            It.ItemDisplayText = Text;
        });
    };

    // Расходники: еда (+Hunger) и вода (+Thirst).
    AddHidden(SpawnNamed(AConsumableItem::StaticClass(),
        AConsumableItem::GetDefaultDisplayName(EConsumableType::Food),
        AConsumableItem::GetDefaultDisplayText(EConsumableType::Food), EConsumableType::Food));
    AddHidden(SpawnNamed(AConsumableItem::StaticClass(),
        AConsumableItem::GetDefaultDisplayName(EConsumableType::Water),
        AConsumableItem::GetDefaultDisplayText(EConsumableType::Water), EConsumableType::Water));

    // Запасная броня (Head_02 / Torso_02) — лежит в рюкзаке неэкипированной,
    // чтобы было что надеть через paper-doll.
    AddHidden(SpawnNamed(AHeadArmor::StaticClass(), TEXT("Spare Head Armor (Head_02)"),
        NSLOCTEXT("Items", "SpareHeadArmor", "Броня — голова (запасная)"), EConsumableType::Food));
    AddHidden(SpawnNamed(ATorsoArmor::StaticClass(), TEXT("Spare Torso Armor (Torso_02)"),
        NSLOCTEXT("Items", "SpareTorsoArmor", "Броня — торс (запасная)"), EConsumableType::Food));

    UE_LOG(LogTemp, Log, TEXT("GiveTestItems: added 2 consumables + 2 spare armor pieces. Backpack size now %d"),
        Inventory->GetInventoryItems().Num());
}

AMasterWeapon*& APlayerCharacter::FirearmSlotRef(EFirearmSlot Slot)
{
    return (Slot == EFirearmSlot::Long) ? LongWeaponInstance : SidearmWeaponInstance;
}

ARangedWeapon* APlayerCharacter::GetFirearmInSlot(EFirearmSlot Slot) const
{
    return Cast<ARangedWeapon>((Slot == EFirearmSlot::Long) ? LongWeaponInstance : SidearmWeaponInstance);
}

bool APlayerCharacter::IsSlotFirearm(const AMasterWeapon* Weapon) const
{
    return Weapon && (Weapon == SidearmWeaponInstance || Weapon == LongWeaponInstance);
}

int32 APlayerCharacter::GetEquippedFirearmCount() const
{
    return (SidearmWeaponInstance ? 1 : 0) + (LongWeaponInstance ? 1 : 0);
}

AMasterWeapon* APlayerCharacter::GetRangedWeaponInstance() const
{
    AMasterWeapon* InHands = GetCurrentWeapon();
    if (IsSlotFirearm(InHands))
    {
        return InHands;
    }
    if (AMasterWeapon* Preferred = GetFirearmInSlot(PreferredFirearmSlot))
    {
        return Preferred;
    }
    return SidearmWeaponInstance ? SidearmWeaponInstance : LongWeaponInstance;
}

void APlayerCharacter::TakeWeaponInHands(AMasterWeapon* Target)
{
    AMasterWeapon* Active = GetCurrentWeapon();
    if (!Target || Target == Active)
    {
        return;
    }

    // Шёл замах ножом с отдельной кнопки — сначала возвращаем руки в обычный вид.
    EndQuickMeleeVisual();

    // Прячем снимаемое, показываем экипируемое (EquipWeapon снимет текущее и прикрепит новое).
    if (Active)
    {
        Active->SetActorHiddenInGame(true);
        Active->SetActorEnableCollision(false);
    }

    EquipWeapon(Target);
    Target->SetActorHiddenInGame(false);

    if (const ARangedWeapon* Ranged = Cast<ARangedWeapon>(Target))
    {
        PreferredFirearmSlot = Ranged->GetFirearmSlot();
    }

    UE_LOG(LogTemp, Log, TEXT("SwitchWeapon: now wielding %s"), *Target->GetName());
}

void APlayerCharacter::SwitchWeapon()
{
    AMasterWeapon* Active = GetCurrentWeapon();
    AMasterWeapon* Target = nullptr;

    if (SidearmWeaponInstance && LongWeaponInstance)
    {
        // Оба ствола: короткое <-> длинное, нож в цикл не входит (у него своя кнопка). С ножа
        // в руках (так бывает сразу после экипировки второго ствола) — к последнему стволу.
        if (Active == SidearmWeaponInstance)
        {
            Target = LongWeaponInstance;
        }
        else if (Active == LongWeaponInstance)
        {
            Target = SidearmWeaponInstance;
        }
        else
        {
            Target = GetFirearmInSlot(PreferredFirearmSlot);
        }
    }
    else if (AMasterWeapon* OnlyFirearm = SidearmWeaponInstance ? SidearmWeaponInstance : LongWeaponInstance)
    {
        // Один ствол: кнопка переключает его и нож, как раньше, — в тупик игрок не попадает.
        Target = (Active == OnlyFirearm) ? MeleeWeaponInstance : OnlyFirearm;
    }
    else
    {
        // Стволов нет: в руках нож (он же стартовое оружие).
        Target = MeleeWeaponInstance;
    }

    if (!Target || Target == Active)
    {
        UE_LOG(LogTemp, Log, TEXT("SwitchWeapon: no alternate weapon to switch to"));
        return;
    }
    TakeWeaponInHands(Target);
}

bool APlayerCharacter::SelectFirearmSlot(EFirearmSlot Slot)
{
    AMasterWeapon* Target = GetFirearmInSlot(Slot);
    if (!Target)
    {
        return false;
    }
    TakeWeaponInHands(Target);
    return true;
}

bool APlayerCharacter::TakeKnifeInHands()
{
    if (!MeleeWeaponInstance)
    {
        return false;
    }
    TakeWeaponInHands(MeleeWeaponInstance);
    return true;
}

bool APlayerCharacter::UnequipFirearmToBackpack(EFirearmSlot Slot)
{
    AMasterWeapon* Weapon = GetFirearmInSlot(Slot);
    if (!Weapon || !Inventory)
    {
        return false;
    }

    const bool bWasInHands = (GetCurrentWeapon() == Weapon);
    if (bWasInHands)
    {
        EndQuickMeleeVisual();
        UnequipWeapon();
    }
    Weapon->SetActorHiddenInGame(true);
    Weapon->SetActorEnableCollision(false);
    FirearmSlotRef(Slot) = nullptr;

    // Снятый ствол — обычная вещь рюкзака (патроны в его магазине остаются при нём).
    Inventory->AddItem(Weapon);

    // Руки пустыми не оставляем: второй ствол, а без него нож.
    if (bWasInHands)
    {
        AMasterWeapon* Next = SidearmWeaponInstance ? SidearmWeaponInstance : LongWeaponInstance;
        TakeWeaponInHands(Next ? Next : MeleeWeaponInstance);
    }

    UE_LOG(LogQA, Display, TEXT("QA: огнестрел '%s' снят из слота оружия %d в рюкзак"),
        *Weapon->GetItemDisplayText().ToString(), static_cast<int32>(Slot));
    return true;
}

bool APlayerCharacter::QuickMeleeAttack()
{
    AMeleeWeapon* Knife = Cast<AMeleeWeapon>(MeleeWeaponInstance);
    if (!Knife || (Stats && Stats->IsDead()))
    {
        return false;
    }

    // Сам удар — целиком нож: кулдаун, звук, доворот к ближайшему врагу, сектор, урон по кадру
    // анимации. Здесь только то, чего нет у ножа в руках: показать его в ладони и запереть огонь.
    if (!Knife->StartSwing())
    {
        return false; // кулдаун прошлого замаха ещё не прошёл
    }

    AMasterWeapon* InHands = GetCurrentWeapon();
    if (InHands && InHands != Knife)
    {
        // Повторный замах до конца прошлого просто продлевает показ ножа.
        if (!QuickMeleeHiddenWeapon)
        {
            QuickMeleeHiddenWeapon = InHands;
            InHands->SetActorHiddenInGame(true);
            AttachWeaponToHand(Knife);
            Knife->SetActorHiddenInGame(false);
        }
        if (UWorld* World = GetWorld())
        {
            World->GetTimerManager().SetTimer(QuickMeleeTimerHandle, this,
                &APlayerCharacter::EndQuickMeleeVisual, FMath::Max(0.05f, QuickMeleeLockTime), /*bLoop=*/false);
        }
    }
    return true;
}

void APlayerCharacter::EndQuickMeleeVisual()
{
    if (UWorld* World = GetWorld())
    {
        World->GetTimerManager().ClearTimer(QuickMeleeTimerHandle);
    }
    AMasterWeapon* Hidden = QuickMeleeHiddenWeapon;
    if (!Hidden)
    {
        return;
    }
    QuickMeleeHiddenWeapon = nullptr;

    // Нож обратно «в ножны», ствол — на вид, если он всё ещё в руках.
    if (MeleeWeaponInstance && MeleeWeaponInstance != GetCurrentWeapon())
    {
        MeleeWeaponInstance->SetActorHiddenInGame(true);
    }
    if (IsValid(Hidden) && Hidden == GetCurrentWeapon())
    {
        Hidden->SetActorHiddenInGame(false);
    }
}

bool APlayerCharacter::IsQuickMeleeInProgress() const
{
    if (QuickMeleeHiddenWeapon)
    {
        return true;
    }
    // Время показа вышло, а кадр удара ещё не наступил (длинная анимация) — выстрел сейчас
    // сорвал бы замах до удара, поэтому огонь заперт до него.
    const AMeleeWeapon* Knife = Cast<AMeleeWeapon>(MeleeWeaponInstance);
    return Knife && Knife != GetCurrentWeapon() && Knife->IsSwingAwaitingHit();
}

void APlayerCharacter::FireCurrentWeapon(AActor* Target)
{
    if (IsQuickMeleeInProgress())
    {
        return;
    }
    Super::FireCurrentWeapon(Target);
    const ARangedWeapon* Gun = Cast<ARangedWeapon>(GetCurrentWeapon());
    if (Gun && Gun->GetCurrentAmmoInClip() == 0
        && (Gun->GetCurrentAmmoReserve() > 0 || GetReserveAmmoInInventory(Gun->GetAmmoType()) > 0))
    {
        ReloadCurrentWeapon();
    }
}

AMeleeWeapon* APlayerCharacter::GetSwingMeleeWeapon() const
{
    return Cast<AMeleeWeapon>(MeleeWeaponInstance);
}


// ---------------------------------------------------------------------------
// Сейв / смерть / респаун (GDD §7.8)
// ---------------------------------------------------------------------------

bool APlayerCharacter::SaveGame()
{
    if (!Stats)
    {
        return false;
    }

    // ⛔ Вторая линия фикса ADR-076 п.1: пока идёт восстановление «Продолжить», писать слот
    // НЕЛЬЗЯ — в память ещё не всё вернулось, запись перезаписала бы сохранение
    // недовосстановленным состоянием (первую линию держит сам костёр, Campfire.cpp).
    if (bRestoringSaveState)
    {
        UE_LOG(LogQA, Warning,
            TEXT("QA: SaveGame ОТКЛОНЁН — идёт восстановление «Продолжить», запись затёрла бы слот (ADR-076 п.1)"));
        return false;
    }

    UContrarySaveGame* Save = Cast<UContrarySaveGame>(
        UGameplayStatics::CreateSaveGameObject(UContrarySaveGame::StaticClass()));
    if (!Save)
    {
        return false;
    }

    Save->bHasData = true;
    Save->Health = Stats->GetHealth();
    Save->MaxHealth = Stats->GetMaxHealth();
    Save->Hunger = Stats->GetHunger();
    Save->Thirst = Stats->GetThirst();
    Save->Money = Stats->GetMoney();
    Save->PlayerLocation = GetActorLocation();
    Save->PlayerRotation = GetActorRotation();
    Save->bHasLastCampfire = bHasLastCampfire;
    Save->LastCampfireLocation = LastCampfireLocation;

    // Б3: рюкзак + экипированная броня — единый список (FSavedInventoryEntry), см. комментарий
    // в ContrarySaveGame.h. GetInventoryItems() уже включает экипированные предметы (Фаза 4:
    // «предмет может лежать в InventoryItems и быть экипированным одновременно») — отдельно
    // спрашивать GetEquippedArmor по слотам не нужно, IsItemEquipped на том же предмете хватает.
    Save->InventoryEntries.Reset();
    Save->bIndependentRoadFormationInventory = true;
    if (Inventory)
    {
        for (const AMasterInventoryItem* Item : Inventory->GetInventoryItems())
        {
            if (!Item)
            {
                continue;
            }
            FSavedInventoryEntry Entry;
            Entry.ClassPath = Item->GetClass()->GetPathName();
            Entry.ItemName = Item->ItemName;
            // Строка таблицы предметов: у брони именно в ней живут слот, защита и меш
            // экипировки — класс BP_ArmorBase один на все девять броней (баг 24.08).
            Entry.ItemRow = Item->SourceItemRow;
            Entry.ItemDisplayText = Item->ItemDisplayText;
            Entry.StackCount = Item->GetStackCount();
            Entry.bEquipped = Inventory->IsItemEquipped(Item);
            // AConsumableItem: один класс обслуживает еду/воду/аптечку, тип — на экземпляре,
            // классом (Entry.ClassPath) не определяется — без него восстановленный расходник
            // всегда откатывался бы на дефолт Food (вода лечила бы голод вместо жажды).
            if (const AConsumableItem* Cons = Cast<const AConsumableItem>(Item))
            {
                Entry.ConsumableType = Cons->ConsumableType;
            }
            // Запас при стволе пишем как есть (обычно ноль: при взятии в слот и при покупке он
            // уже перелит пачкой в сумку) — восстановление вернёт ровно его, а не запас класса.
            if (const ARangedWeapon* RangedItem = Cast<const ARangedWeapon>(Item))
            {
                Entry.WeaponReserveAmmo = FMath::Max(0, RangedItem->GetCurrentAmmoReserve());
            }
            Save->InventoryEntries.Add(Entry);
        }
    }

    // Фикс 23.08 (находка при разборе п.6, решение лида: «та же категория, что критбаг
    // сейвов»): ствол В СЛОТЕ ОРУЖИЯ в рюкзаке НЕ лежит (взятие снимает его оттуда —
    // TryAdoptRangedWeapon), поэтому в сейв он раньше не попадал ВООБЩЕ и терялся при
    // перезапуске. Пишем его отдельной записью с признаком bEquipped (образец надетой
    // брони); восстановление узнаёт огнестрел с этим признаком и возвращает В СЛОТ.
    // Обойма не сохраняется и раньше не сохранялась: восстановленный ствол приходит с
    // полной обоймой конструктора (патроны запаса — видимой пачкой, единая бухгалтерия).
    // 10.10.2026: слотов огнестрела два — пишем оба тем же способом. Какой слот занять,
    // запись не хранит: при восстановлении ствол сам встаёт в слот своего вида, поэтому
    // сохранения с одним слотом читаются без переделки.
    for (const AMasterWeapon* SlotWeapon : { SidearmWeaponInstance, LongWeaponInstance })
    {
        if (!SlotWeapon)
        {
            continue;
        }
        FSavedInventoryEntry SlotEntry;
        SlotEntry.ClassPath = SlotWeapon->GetClass()->GetPathName();
        SlotEntry.ItemName = SlotWeapon->ItemName;
        SlotEntry.ItemRow = SlotWeapon->SourceItemRow;
        SlotEntry.ItemDisplayText = SlotWeapon->ItemDisplayText;
        SlotEntry.StackCount = 1;
        SlotEntry.bEquipped = true;
        SlotEntry.WeaponReserveAmmo = FMath::Max(0, SlotWeapon->GetCurrentAmmoReserve());
        Save->InventoryEntries.Add(SlotEntry);
    }

    // Что в руках: нож или ствол какого слота. Ствол мимо слотов сюда не попадает (нож).
    {
        const AMasterWeapon* InHands = GetCurrentWeapon();
        Save->WeaponInHands = (InHands && InHands == LongWeaponInstance) ? ESavedWeaponInHands::Long
            : (InHands && InHands == SidearmWeaponInstance) ? ESavedWeaponInHands::Sidearm
            : ESavedWeaponInHands::Knife;
    }

    // Личный сундук (Ринат 09.10.2026): общее хранилище пишется тем же снимком, что рюкзак.
    APersonalStashStorage::WriteToSave(GetWorld(), Save);
    ALootCrate::WriteToSave(GetWorld(), Save);

    // Б3: журнал квестов — полный снимок (см. комментарий у поля Quests в ContrarySaveGame.h).
    Save->Quests.Reset();
    Save->TrackedQuestId = NAME_None;
    if (Quests)
    {
        Save->Quests = Quests->GetQuests();
        Save->TrackedQuestId = Quests->GetTrackedQuestId(); // какое задание отслеживалось
    }

    // Открытая часть карты КПК.
    if (MapExploration)
    {
        MapExploration->WriteToSave(Save);
    }
    if (Chapter2)
    {
        Chapter2->WriteToSave(Save);
    }

    // Этап F: поля удержания (серия ежедневной награды + флаги подсказок) живут в ЭТОМ ЖЕ
    // слоте, но заполняются компонентами удержания, а не здесь. Объект Save создан свежим —
    // переносим их из прежнего сейва, иначе каждый автосейв костра обнулял бы серию и подсказки.
    if (UGameplayStatics::DoesSaveGameExist(SaveSlotName, SaveUserIndex))
    {
        if (const UContrarySaveGame* Prev = Cast<UContrarySaveGame>(
            UGameplayStatics::LoadGameFromSlot(SaveSlotName, SaveUserIndex)))
        {
            UContrarySaveGame::CopyRetentionData(Prev, Save);
        }
    }

    const bool bOk = UGameplayStatics::SaveGameToSlot(Save, SaveSlotName, SaveUserIndex);
    // Успешную запись не логируем — она идёт при каждом автосейве костра (Ринат 26.09: мусор в журнале).
    if (!bOk)
    {
        UE_LOG(LogTemp, Warning, TEXT("APlayerCharacter::SaveGame -> slot '%s' : FAIL"), *SaveSlotName);
    }

    // Записалось — значит заработанное на диске: с этой секунды несохранённого прогресса нет.
    if (bOk)
    {
        CaptureProgressSnapshot();
    }
    return bOk;
}

bool APlayerCharacter::SaveGameAtCampfire()
{
    const bool bOk = SaveGame();
    if (!bOk)
    {
        // Соврать «сохранено», когда запись не прошла, нельзя — игрок понадеется и потеряет игру.
        UE_LOG(LogQA, Warning, TEXT("QA: campfire save FAILED — надпись игроку не показываем"));
        return false;
    }

    // Тот же тост, что у подсказок обучения (второй механизм всплывашек не заводим).
    if (Onboarding)
    {
        Onboarding->ShowTransientHint(ProgressSavedMessage);
    }
    return true;
}

APlayerCharacter::FSavedProgressSnapshot APlayerCharacter::MakeProgressSnapshot() const
{
    FSavedProgressSnapshot Snapshot;
    Snapshot.bValid = true;
    Snapshot.Money = Stats ? Stats->GetMoney() : 0;

    if (Inventory)
    {
        for (const AMasterInventoryItem* Item : Inventory->GetInventoryItems())
        {
            if (Item)
            {
                // Считаем ШТУКИ, а не строки списка: съеденная консерва из стака «3 шт»
                // меняет количество, но не длину списка — иначе такую трату мы бы не заметили.
                Snapshot.ItemUnits += FMath::Max(1, Item->GetStackCount());
            }
        }
    }

    if (Quests)
    {
        Snapshot.QuestCount = Quests->GetQuests().Num();
        Snapshot.TurnedInQuests = Quests->GetTurnedInQuestCount();
    }
    return Snapshot;
}

void APlayerCharacter::CaptureProgressSnapshot()
{
    SavedProgress = MakeProgressSnapshot();
}

bool APlayerCharacter::IsProgressUnsaved() const
{
    // Снимка нет — в этой сессии игрок ещё ни разу не сохранялся и не загружался: считаем,
    // что терять есть что. Ошибиться безопаснее в эту сторону: лишний вопрос стоит одного
    // касания, а молчание стоит игроку прохождения.
    if (!SavedProgress.bValid)
    {
        return true;
    }

    const FSavedProgressSnapshot Now = MakeProgressSnapshot();
    return Now.Money != SavedProgress.Money
        || Now.ItemUnits != SavedProgress.ItemUnits
        || Now.QuestCount != SavedProgress.QuestCount
        || Now.TurnedInQuests != SavedProgress.TurnedInQuests;
}

bool APlayerCharacter::ShouldPlayDamageVibration(bool bVibrationEnabled, float AppliedDamage)
{
    return bVibrationEnabled && AppliedDamage > 0.0f;
}

void APlayerCharacter::PlayVibration(float Intensity, float Duration) const
{
    if (!UContrarySurvivorGameUserSettings::IsVibrationEnabledSafe())
    {
        return;
    }
    if (Intensity <= 0.0f || Duration <= 0.0f)
    {
        return;
    }
    APlayerController* PC = Cast<APlayerController>(GetController());
    if (!PC)
    {
        return;
    }
    // Все четыре канала разом: у телефона мотор один, движок берёт наибольшее значение
    // каналов (AndroidInputInterface.cpp: UpdateVibeMotors) — так импульс не зависит от того,
    // какой канал платформа считает «своим».
    PC->PlayDynamicForceFeedback(Intensity, Duration,
        /*bAffectsLeftLarge=*/true, /*bAffectsLeftSmall=*/true,
        /*bAffectsRightLarge=*/true, /*bAffectsRightSmall=*/true,
        EDynamicForceFeedbackAction::Start);
}

bool APlayerCharacter::HasSaveGame() const
{
    // Одно место правды на всю игру: статическая проверка ниже. Живому персонажу остаётся
    // только подставить СВОЙ слот (слот — параметр персонажа, а не константа).
    return HasSaveGameInSlot(SaveSlotName, SaveUserIndex);
}

bool APlayerCharacter::HasSaveGameInSlot(const FString& SlotName, int32 UserIndex)
{
    // Б3: файл слота — это ещё не «есть что продолжать». FlushPlayTime создаёт файл уже через
    // минуту игры (пишет ТОЛЬКО накопитель времени через LoadOrCreateSaveObject/WriteSaveObject,
    // bHasData у такого объекта остаётся false), поэтому смотрим на признак РЕАЛЬНЫХ данных
    // (bHasData=true ставит только настоящий SaveGame(), т.е. автосейв костра/пере-сейв смерти),
    // а не на голый факт существования файла.
    if (!UGameplayStatics::DoesSaveGameExist(SlotName, UserIndex))
    {
        return false;
    }
    const UContrarySaveGame* Save = Cast<UContrarySaveGame>(
        UGameplayStatics::LoadGameFromSlot(SlotName, UserIndex));
    return Save && Save->bHasData;
}

FString APlayerCharacter::GetDefaultSaveSlotName()
{
    // Значение из умолчаний класса — второй раз строкой имя слота не пишем.
    const APlayerCharacter* Defaults = GetDefault<APlayerCharacter>();
    return Defaults ? Defaults->SaveSlotName : FString(TEXT("ContrarySave"));
}

int32 APlayerCharacter::GetDefaultSaveUserIndex()
{
    const APlayerCharacter* Defaults = GetDefault<APlayerCharacter>();
    return Defaults ? Defaults->SaveUserIndex : 0;
}

bool APlayerCharacter::HasDefaultSaveGame()
{
    return HasSaveGameInSlot(GetDefaultSaveSlotName(), GetDefaultSaveUserIndex());
}

void APlayerCharacter::DeleteSaveInSlot(const FString& SlotName, int32 UserIndex)
{
    UGameplayStatics::DeleteGameInSlot(SlotName, UserIndex);
    UE_LOG(LogQA, Display, TEXT("QA: слот сохранения '%s' стёрт"), *SlotName);
}

void APlayerCharacter::DeleteDefaultSaveGame()
{
    DeleteSaveInSlot(GetDefaultSaveSlotName(), GetDefaultSaveUserIndex());
}

UContrarySaveGame* APlayerCharacter::LoadOrCreateSaveObject() const
{
    // Этап F: компоненты удержания правят СВОИ поля слота и пишут обратно WriteSaveObject.
    // Существующий сейв возвращаем как есть (позиция/статы не теряются при перезаписи);
    // нет сейва — свежий объект с bHasData=false (LoadGame такой игнорирует).
    if (UGameplayStatics::DoesSaveGameExist(SaveSlotName, SaveUserIndex))
    {
        if (UContrarySaveGame* Loaded = Cast<UContrarySaveGame>(
            UGameplayStatics::LoadGameFromSlot(SaveSlotName, SaveUserIndex)))
        {
            Loaded->MigrateRoadFormationInventory();
            return Loaded;
        }
    }
    return Cast<UContrarySaveGame>(
        UGameplayStatics::CreateSaveGameObject(UContrarySaveGame::StaticClass()));
}

bool APlayerCharacter::WriteSaveObject(UContrarySaveGame* Save) const
{
    return Save && UGameplayStatics::SaveGameToSlot(Save, SaveSlotName, SaveUserIndex);
}

bool APlayerCharacter::LoadGame()
{
    if (!HasSaveGame())
    {
        return false;
    }

    UContrarySaveGame* Save = Cast<UContrarySaveGame>(
        UGameplayStatics::LoadGameFromSlot(SaveSlotName, SaveUserIndex));
    if (!Save || !Save->bHasData)
    {
        return false;
    }

    ApplySaveData(Save);
    return true;
}

bool APlayerCharacter::LoadGameForContinue()
{
    // Б3 («Продолжить» на стартовом экране): полное восстановление прогресса — статы+позиция
    // (как LoadGame), плюс содержимое рюкзака, экипированная броня, журнал квестов и накопитель
    // игрового времени. Respawn() эту функцию НЕ зовёт (см. комментарий у LoadGame в заголовке) —
    // смерть по-прежнему откатывает только статы/позицию, инвентарь между чекпоинтами не трогает.
    if (!HasSaveGame())
    {
        return false;
    }

    UContrarySaveGame* Save = Cast<UContrarySaveGame>(
        UGameplayStatics::LoadGameFromSlot(SaveSlotName, SaveUserIndex));
    if (!Save || !Save->bHasData)
    {
        return false;
    }

    // ⛔ ФИКС КРИТИЧЕСКОГО бага сейвов (ADR-076 п.1, живой тест Рината «второй перезапуск
    // стирает сохранение»). КОРЕНЬ: ниже ApplySaveData/Relocate ТЕЛЕПОРТИРУЮТ игрока в зону
    // костра (сейв-точка всегда у костра), телепорт СИНХРОННО жмёт триггер костра
    // (OnSafeZoneBeginOverlap срабатывает прямо внутри SetActorLocationAndRotation), и его
    // автосейв перезаписывал слот тем, что есть В ПАМЯТИ НА ЭТОТ МОМЕНТ. Раньше рюкзак и
    // журнал восстанавливались ПОСЛЕ телепорта — в слот уезжало пустое состояние, а флаги
    // интро выживали (SaveGame переносит их из прежнего слота через CopyRetentionData).
    // Первый перезапуск играл по ещё живому слоту и сам его потрошил, второй читал
    // выпотрошенный — ровно симптом. Лечение двойное:
    //  1) замок bRestoringSaveState — костёр пропускает автосейв от телепорта восстановления
    //     (Campfire.cpp), SaveGame() отказывает второй линией;
    //  2) порядок: рюкзак/журнал/время восстанавливаются ДО телепорта — даже если какой-то
    //     новый путь запишет слот в этот момент, туда уедет уже полное состояние.
    bRestoringSaveState = true;

    Save->MigrateRoadFormationInventory();
    RestoreInventoryAndArmor(Save);

    // Личный сундук: содержимое общего хранилища — из того же сохранения, что рюкзак
    // (сохранение, записанное до сундука, даёт пустой сундук).
    APersonalStashStorage::RestoreFromSave(GetWorld(), Save);
    ALootCrate::RestoreFromSave(GetWorld(), Save);

    if (Quests)
    {
        Quests->RestoreQuests(Save->Quests, Save->TrackedQuestId);
    }

    // BeginPlay уже прочитал накопитель времени в SavedPlayTimeBase; переприменяем явно —
    // идемпотентно, но не оставляет скрытую зависимость от порядка BeginPlay/выбора игрока.
    SavedPlayTimeBase = FMath::Max(0.0f, Save->TotalPlayTimeSeconds);
    UnflushedPlayTime = 0.0f;

    // Ожидание старосты после сценки про ноутбук — из того же сохранения (отметка считается
    // от накопителя игрового времени, который только что переприменён).
    ApplyStoryStateFromSave(Save);

    // Статы + телепорт в сейв-точку (зона костра) — теперь, когда память уже полная.
    ApplySaveData(Save);

    // 08-07 (жалоба Рината «стартую хуй пойми где»): позицию в слот пишут только автосейв
    // костра и пере-сейв смерти (после перестановки к костру), поэтому точка вдали от костров —
    // всегда испорченный слот старой сборки (петля смерти ADR-061 закрепила точку поля).
    // Смертельный путь лечится в Respawn(); «Продолжить» обязан лечиться так же, иначе
    // игрок продолжает игру посреди поля рядом с врагами. С 11.10 точку в поле пишут и
    // автосохранения по ходу задания; костёр — последний, у которого герой сохранялся (21.10).
    RelocateToCampfireIfSavedPointFar(TEXT("CONTINUE"));

    // Открытая часть карты КПК — после переноса героя: старое сохранение без этих данных
    // читается как «деревня и место, где герой стоит сейчас».
    if (MapExploration)
    {
        MapExploration->RestoreFromSave(Save);
    }
    if (Chapter2)
    {
        Chapter2->RestoreFromSave(Save);
    }

    bRestoringSaveState = false;

    // Сохранение, записанное до 11.10.2026, могло помнить зачищенную базу при несделанном
    // задании — такую базу взводим заново, иначе задание не пройти.
    RepairQuestTargetsAfterLoad();

    // Живое состояние теперь совпадает с содержимым слота: сразу после «Продолжить»
    // несохранённого прогресса нет, и меню паузы не должно спрашивать лишнего.
    CaptureProgressSnapshot();

    UE_LOG(LogQA, Display, TEXT("QA: CONTINUE - loaded save (money %.0f, backpack %d item(s), quests %d)"),
        Save->Money, Save->InventoryEntries.Num(), Save->Quests.Num());
    return true;
}

void APlayerCharacter::ResetToNewGame()
{
    // Б3 («Новая игра» поверх существующего сейва, ТЗ издателя п.4 «честно стирает прогресс»):
    // удаляем слот целиком (иначе получится каша из старых и новых данных) и приводим ЖИВЫЕ
    // статы к стартовым значениям новой игры. Отдельная функция нужна потому, что BeginPlay уже
    // отработал раньше решения игрока: HasSaveGame() тогда была true (сейв ещё существовал), и
    // ветка «новая игра» (половина HP/голода/жажды) в BeginPlay не сработала.
    DeleteSaveInSlot(SaveSlotName, SaveUserIndex);

    // Баг Рината 23.08 («после новой игры волки в логове не заспавнились»): базы врагов
    // прочитали СТАРЫЙ сейв ещё в своём BeginPlay — стирание слота их память не трогает,
    // логово стояло бы «зачищено, пауза тикает». Возвращаем каждой размещённой базе исходное
    // состояние (первое логово снова занято волками — иначе квест Q1 невыполним). Смерть и
    // «Продолжить» базы НЕ сбрасывают (ТЗ издателя 22.08 §1) — только явная «Новая игра».
    if (UWorld* World = GetWorld())
    {
        for (TActorIterator<AMasterEnemyBase> It(World); It; ++It)
        {
            It->ResetForNewGame();
        }

        // Личный сундук новой игры пуст: вещи прошлой игры в нём остаться не должны.
        APersonalStashStorage::ClearInWorld(World);
        ALootCrate::ResetForNewGame(World);
    }

    if (Stats)
    {
        Stats->InitHealth(PlayerMaxHealth, /*bSetToMax=*/true);
        Stats->InitMoney(StartingMoney);
        Stats->SetHealth(Stats->GetMaxHealth() * NewGameHealthFraction);
        Stats->SetHunger(Stats->GetSurvivalMax() * NewGameSurvivalFraction);
        Stats->SetThirst(Stats->GetSurvivalMax() * NewGameSurvivalFraction);
        UpdateLimpState(Stats->GetHealth(), Stats->GetMaxHealth());
    }

    // Подарок старосты в новой игре ещё не выдан — развёрнутая подсказка хромоты снова ждёт его.
    bElderGiftGiven = false;

    // Накопитель игрового времени — заново (гейт рекламы 15 минут не наследует чужой прогресс).
    SavedPlayTimeBase = 0.0f;
    UnflushedPlayTime = 0.0f;

    // Сценки про ноутбук в новой игре ещё не было — ожидания старосты тоже нет.
    bElderNotebookHintShown = false;
    ElderNotebookWaitEndPlayTime = -1.0f;

    // Карта КПК новой игры: открыта одна деревня.
    if (MapExploration)
    {
        MapExploration->ResetToVillage();
    }
    if (Chapter2)
    {
        Chapter2->ResetForNewGame();
    }

    // Костра возрождения в новой игре ещё нет — до первого сохранения у костра это костёр старта.
    bHasLastCampfire = false;
    LastCampfireLocation = FVector::ZeroVector;

    // Позиция — стартовый спавн (сейв в живого персонажа ещё не грузился, откатывать нечего).
    if (UCharacterMovementComponent* Move = GetCharacterMovement())
    {
        Move->StopMovementImmediately();
    }
    SetActorTransform(InitialSpawnTransform, /*bSweep=*/false, nullptr, ETeleportType::TeleportPhysics);

    UE_LOG(LogQA, Display, TEXT("QA: NEW GAME chosen over existing save - save wiped, stats reset to fresh start"));
}

void APlayerCharacter::ApplySaveData(const UContrarySaveGame* Save)
{
    if (!Save)
    {
        return;
    }

    if (Stats)
    {
        Stats->RestoreState(Save->Health, Save->Hunger, Save->Thirst, Save->Money);
    }

    // Костёр возрождения — ДО телепорта: телепорт в зону костра синхронно зовёт его сохранение,
    // и оно должно перекрыть значение слота, а не наоборот.
    bHasLastCampfire = Save->bHasLastCampfire;
    LastCampfireLocation = Save->LastCampfireLocation;

    // Телепорт в точку респауна (последний костёр/сейв). Гасим скорость.
    if (UCharacterMovementComponent* Move = GetCharacterMovement())
    {
        Move->StopMovementImmediately();
    }

    // BUG-кламп: сейв прошлой сломанной сессии мог сохранить Z под картой (-4055).
    // Если так — заменяем высоту трассировкой до пола, чтобы не возрождать петлю падения.
    FVector TargetLoc = Save->PlayerLocation;
    if (TargetLoc.Z < SpawnPlacement::BadZThreshold)
    {
        const float HalfHeight = GetCapsuleComponent() ? GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 90.0f;
        TargetLoc.Z = SpawnPlacement::ResolveSpawnZ(GetWorld(), TargetLoc.X, TargetLoc.Y, HalfHeight + 10.0f, TEXT("Player-load"), this);
        UE_LOG(LogTemp, Warning, TEXT("QA: loaded save Z was under map -> clamped to floor Z=%.1f"), TargetLoc.Z);
    }

    SetActorLocationAndRotation(TargetLoc, Save->PlayerRotation,
        /*bSweep=*/false, nullptr, ETeleportType::TeleportPhysics);
}

void APlayerCharacter::RestoreInventoryAndArmor(const UContrarySaveGame* Save)
{
    if (!Save || !Inventory)
    {
        return;
    }
    UWorld* World = GetWorld();
    if (!World)
    {
        return;
    }

    const FTransform SpawnTM(GetActorRotation(), GetActorLocation());
    int32 Restored = 0;
    int32 MigratedByKey = 0; // записей старого формата, которым строку нашли по служебному ключу
    for (const FSavedInventoryEntry& Entry : Save->InventoryEntries)
    {
        UClass* ItemClass = StaticLoadClass(AMasterInventoryItem::StaticClass(), nullptr, *Entry.ClassPath);
        if (!ItemClass)
        {
            UE_LOG(LogTemp, Warning,
                TEXT("LoadGameForContinue: inventory class '%s' not found - entry skipped"), *Entry.ClassPath);
            continue;
        }

        // ⛔ КОРЕНЬ БАГА 24.08 «после сохранения пропала броня торса и штанов»: со времён
        // ADR-075 идентичность предмета живёт в СТРОКЕ DT_Items, а не в классе — все девять
        // броней собраны из одной BP_ArmorBase, и слот, защита и меш экипировки приходят
        // строкой. Восстановление же поднимало только класс, поэтому обе надетые брони
        // возвращались заготовкой BP_ArmorBase: слот «торс», меш SK_Cloth_T0_Torso, защита 0 —
        // штаны садились поверх торса, вещь пропадала молча.
        // ADR-088: всё записанное в сейве (строка, ключ, название, стак, тип расходника)
        // передаётся ДО появления предмета, и строку он накладывает на себя сам — до AddItem
        // (слияние стаков сверяет ItemName, а его тоже задаёт строка). МИГРАЦИЯ старых сейвов
        // (магазинная 0.1.0, телефонный сейв Рината): имени строки в них нет, но есть
        // служебный ключ ADR-050 из колонки LegacyKey той же строки («Броня Т2 — штаны» ->
        // armor_t2_pants) — единая точка находит строку по нему.
        AMasterInventoryItem* Item = ContraryItems::SpawnItem(World, ItemClass, SpawnTM, this,
            [&Entry](AMasterInventoryItem& It)
            {
                It.SourceItemRow = Entry.ItemRow;
                if (!Entry.ItemName.IsEmpty())
                {
                    It.ItemName = Entry.ItemName;
                }
                if (!Entry.ItemDisplayText.IsEmpty())
                {
                    It.ItemDisplayText = Entry.ItemDisplayText;
                }
                // Лимитом стака (строки или класса) счётчик обрежет единая точка.
                It.StackCount = FMath::Max(0, Entry.StackCount);

                // AConsumableItem: тип (еда/вода/аптечка) — на экземпляре, класс его не определяет.
                if (AConsumableItem* Cons = Cast<AConsumableItem>(&It))
                {
                    Cons->ConsumableType = Entry.ConsumableType;

                    // Лечение сейвов, записанных ДО фикса 08-07 (лут лагеря спавнился без имён и в
                    // таком виде уезжал в сейв): запись без ключа и названия получает штатные имена
                    // своего типа — иначе «Предмет» пережил бы фикс через старый сейв.
                    if (Cons->ItemName.IsEmpty())
                    {
                        Cons->ItemName = AConsumableItem::GetDefaultDisplayName(Cons->ConsumableType);
                    }
                    if (Cons->ItemDisplayText.IsEmpty())
                    {
                        Cons->ItemDisplayText = AConsumableItem::GetDefaultDisplayText(Cons->ConsumableType);
                    }
                }
            });
        if (!Item)
        {
            continue;
        }

        // Предмет рюкзака — данные, не объект сцены (как везде: GiveTestItems и т.п.).
        Item->SetActorHiddenInGame(true);
        Item->SetActorEnableCollision(false);

        if (Entry.ItemRow.IsNone() && !Item->SourceItemRow.IsNone())
        {
            ++MigratedByKey;
        }
        if (Item->SourceItemRow.IsNone() && Item->IsA(AArmor::StaticClass()))
        {
            // Молчать здесь нельзя: без строки у брони остались дефолты класса, и игрок
            // недосчитается защиты. У брони старых тиров (AHeadArmorT1…) дефолты честные,
            // у общей BP_ArmorBase — пустые.
            UE_LOG(LogQA, Warning,
                TEXT("QA: CONTINUE - для брони '%s' (класс '%s') строка DT_Items не найдена: слот и защита взяты из класса"),
                *Entry.ItemName, *Entry.ClassPath);
        }

        Inventory->AddItem(Item);
        ++Restored;

        // МИГРАЦИЯ сейва (фикс п.6 отчёта 23.08, добавление лида): сейв резерв оружия не
        // хранит вовсе — восстановленный ствол получает КОНСТРУКТОРНЫЕ 48 заново, и «12/51»
        // Рината пережил бы фикс через старый сейв. Сливаем резерв видимой пачкой сразу при
        // восстановлении; пачка патронов из того же сейва сольётся с ней штатным стеком.
        // 10.10.2026: этот перенос срабатывал при КАЖДОМ «Продолжить» и каждый раз дарил запас
        // класса заново (у двустволки это заметно). Теперь запас при стволе пишется в запись
        // (WeaponReserveAmmo): записанное значение возвращается стволу как есть, без подарка в
        // сумку. Прежний перенос остался только для записей старых сохранений (значение
        // меньше нуля) и срабатывает для них один раз — следующая запись уже несёт число.
        if (ARangedWeapon* RestoredRanged = Cast<ARangedWeapon>(Item))
        {
            const int32 ClassReserve = RestoredRanged->DrainReserveAmmo();
            if (Entry.WeaponReserveAmmo >= 0)
            {
                RestoredRanged->AddReserveAmmo(Entry.WeaponReserveAmmo);
            }
            else if (ClassReserve > 0)
            {
                AddAmmoToInventory(ClassReserve, RestoredRanged->GetAmmoType());
                UE_LOG(LogQA, Display,
                    TEXT("QA: CONTINUE - restored firearm reserve %d migrated to backpack pack (старая запись)"), ClassReserve);
            }
        }

        // Броня, надетая на момент сохранения, — надеваем заново (подмена меша слота + защита).
        if (Entry.bEquipped)
        {
            if (AArmor* Armor = Cast<AArmor>(Item))
            {
                // Страховка на случай, если слот брони всё-таки окажется неверным (строки
                // не нашлось, данные строки битые): надеть вторую броню в занятый слот
                // значит потерять первую молча — именно так и выглядел баг 24.08. Тогда
                // вещь честно остаётся в рюкзаке, и об этом есть строка в журнале.
                const EArmorSlot Slot = Armor->GetArmorSlot();
                if (const AArmor* Occupied = GetEquippedArmor(Slot))
                {
                    UE_LOG(LogQA, Warning,
                        TEXT("QA: CONTINUE - слот брони %d уже занят '%s': '%s' оставлена в рюкзаке, надеть её поверх значило бы потерять первую"),
                        (int32)Slot, *Occupied->GetItemDisplayText().ToString(),
                        *Armor->GetItemDisplayText().ToString());
                }
                else
                {
                    EquipArmor(Armor);
                    Inventory->SetItemEquipped(Armor, true);
                }
            }
            // Фикс 23.08: огнестрел с признаком bEquipped — это ствол ИЗ СЛОТА ОРУЖИЯ
            // (см. SaveGame): возвращаем в слот тем же путём, что клик по плитке. Слот
            // занят (двойная запись битого сейва) — ствол честно остаётся в рюкзаке.
            else if (Cast<ARangedWeapon>(Item))
            {
                if (TryAdoptRangedWeapon(Item))
                {
                    UE_LOG(LogQA, Display,
                        TEXT("QA: CONTINUE - restored slot firearm '%s' back to weapon slot"),
                        *Item->GetItemDisplayText().ToString());
                }
            }
        }
    }

    // Оружие в руках — как было при записи (10.10.2026). Сохранения, записанные раньше, этого
    // не знают (Unknown): для них в руках остаётся то, что есть, — нож, как и было до двух слотов.
    switch (Save->WeaponInHands)
    {
        // Записанный слот оказался пуст (ствол убрали, а запись старая) — берём занятый.
        case ESavedWeaponInHands::Sidearm:
            if (!SelectFirearmSlot(EFirearmSlot::Sidearm)) { SelectFirearmSlot(EFirearmSlot::Long); }
            break;
        case ESavedWeaponInHands::Long:
            if (!SelectFirearmSlot(EFirearmSlot::Long)) { SelectFirearmSlot(EFirearmSlot::Sidearm); }
            break;
        case ESavedWeaponInHands::Knife:   TakeKnifeInHands(); break;
        default: break;
    }

    UE_LOG(LogQA, Display, TEXT("QA: CONTINUE - restored %d/%d backpack item(s), %d entry(ies) matched to DT_Items by legacy key, total armor %.2f"),
        Restored, Save->InventoryEntries.Num(), MigratedByKey, GetTotalArmorProtection());
}

TArray<AMasterInventoryItem*> APlayerCharacter::GetDeathLossCandidates() const
{
    // Порядок инвентаря — общий для превью экрана смерти и применения плана (DropDeathLoss):
    // теряются ПЕРВЫЕ Plan.LostItems, из них первые Plan.DroppedItems падают мешком.
    return Inventory
        ? Inventory->GetUnequippedItemsOfCategory(EItemCategory::Consumable)
        : TArray<AMasterInventoryItem*>();
}

DeathLoss::FPlan APlayerCharacter::ComputeDeathLossPlan(bool bBackpackRescued) const
{
    const float ItemFrac = bBackpackRescued ? DeathRescuedLossFraction : DeathConsumableLossFraction;
    const float MoneyFrac = bBackpackRescued ? DeathRescuedLossFraction : DeathMoneyLossFraction;

    // Build 1.2.1 (блок Г, стаки): база плана — сумма ШТУК по стакам, а не число акторов,
    // иначе «70% расходников» превратилось бы в «70% стаков» и стак терялся бы целиком.
    int32 TotalPieces = 0;
    for (const AMasterInventoryItem* Item : GetDeathLossCandidates())
    {
        if (IsValid(Item))
        {
            TotalPieces += FMath::Max(1, Item->GetStackCount());
        }
    }
    return DeathLoss::Compute(TotalPieces, MoneyAtDeath,
        ItemFrac, MoneyFrac, DeathDropShareFraction);
}

void APlayerCharacter::DropDeathLoss(const FVector& DeathLoc, const DeathLoss::FPlan& Plan)
{
    // Build 1.2 (переопределение Рината поверх ADR-027): теряется ДОЛЯ расходников, из
    // потерянных половина падает возвращаемым «мешком» (APickup) на месте гибели вместе с
    // долей потерянных денег, остальное исчезает. Квест-предметы, ресурсы, надетая броня
    // и оружие в руках НЕ трогаются.
    UWorld* World = GetWorld();
    if (!World)
    {
        return;
    }

    TArray<AMasterInventoryItem*> Candidates = GetDeathLossCandidates();
    const int32 LostCount = FMath::Min(Plan.LostItems, Candidates.Num());

    TArray<AMasterInventoryItem*> BagItems;
    int32 DestroyedCount = 0;
    for (int32 Index = 0; Index < LostCount; ++Index)
    {
        AMasterInventoryItem* Item = Candidates[Index];
        if (!IsValid(Item))
        {
            continue;
        }
        if (Inventory)
        {
            Inventory->RemoveItem(Item);
        }
        if (BagItems.Num() < Plan.DroppedItems)
        {
            // В мешок (данные, как при обычном Inv_DropItem: скрыт, без коллизии).
            Item->SetActorHiddenInGame(true);
            Item->SetActorEnableCollision(false);
            BagItems.Add(Item);
        }
        else
        {
            Item->Destroy(); // потерян безвозвратно
            ++DestroyedCount;
        }
    }

    const float BagMoney = FMath::Max(0.0f, Plan.DroppedMoney);
    if (BagItems.Num() == 0 && BagMoney <= 0.0f)
    {
        UE_LOG(LogTemp, Log, TEXT("Death loss: nothing to drop as bag (lost %d destroyed)."), DestroyedCount);
        return;
    }

    FActorSpawnParameters Sp;
    Sp.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    // Build 1.2 п.6: мешок смерти — тем же настраиваемым классом пикапа, что и дроп
    // предмета (BP_Pickup Рината); пустое поле — фолбэк на базовый класс.
    UClass* BagClass = PickupSpawnClass ? *PickupSpawnClass : APickup::StaticClass();
    APickup* Bag = World->SpawnActor<APickup>(BagClass, DeathLoc, FRotator::ZeroRotator, Sp);
    if (Bag)
    {
        Bag->InitLootBag(BagItems, BagMoney);
        UE_LOG(LogQA, Display, TEXT("QA: DEATH-DROP bag at %s - %d of %d lost consumables + %.0f money (destroyed %d)"),
            *DeathLoc.ToCompactString(), BagItems.Num(), LostCount, BagMoney, DestroyedCount);
    }
    else
    {
        // Мешок не заспавнился — не оставляем висящие предметы в мире.
        for (AMasterInventoryItem* Item : BagItems)
        {
            if (IsValid(Item)) { Item->Destroy(); }
        }
        UE_LOG(LogTemp, Warning, TEXT("Death loss: failed to spawn loot bag; dropped items destroyed."));
    }
}

void APlayerCharacter::ApplyDeathMoneyLoss(const DeathLoss::FPlan& Plan)
{
    // Build 1.2: деньги после смерти = (деньги НА МОМЕНТ СМЕРТИ − потеря по плану) — ровно
    // то число, что игрок видел в превью экрана смерти. Применяется ПОСЛЕ загрузки сейва
    // (LoadGame перетирает баланс значением слота), затем пере-сохранение — анти-эксплойт
    // «quit/reload вернёт деньги» (как прежний ApplyMoneyDeathPenalty).
    if (!Stats)
    {
        return;
    }
    const float Target = FMath::Max(0.0f, MoneyAtDeath - Plan.LostMoney);
    const float Current = Stats->GetMoney();
    if (Current > Target)
    {
        Stats->SpendMoney(Current - Target); // clamp >=0 + бродкаст HUD (OnMoneyChanged)
    }
    else if (Current < Target)
    {
        Stats->AddMoney(Target - Current);
    }
    SaveGame(); // пере-сохраняем итоговый баланс (+ текущую точку костра)
    UE_LOG(LogQA, Display, TEXT("QA: DEATH-MONEY at death %.0f, lost %.0f (dropped in bag %.0f), now %.0f"),
        MoneyAtDeath, Plan.LostMoney, Plan.DroppedMoney, Stats->GetMoney());
}

void APlayerCharacter::RememberRespawnCampfire(const ACampfire* Campfire)
{
    if (!Campfire || !Campfire->IsSavePoint())
    {
        return;
    }
    bHasLastCampfire = true;
    LastCampfireLocation = Campfire->GetActorLocation();
}

ACampfire* APlayerCharacter::FindRespawnCampfire() const
{
    UWorld* World = GetWorld();
    if (!World)
    {
        return nullptr;
    }

    // 21.10.2026 (отзыв игрока на 0.4.0): раньше брался костёр, ближайший к точке из слота. Но
    // точку в слот пишут и автосохранения по ходу задания (ae36e06, 11.10) — у логова волков
    // первого задания ближайшим оказывался костёр ВНУТРИ базы учёных, куда до задания про
    // ноутбук не пускает шлагбаум: герой возрождался запертым. Теперь — последний костёр, у
    // которого герой сохранялся (GDD §7.8), а до первого такого — костёр у места старта.
    const FVector Anchor = bHasLastCampfire ? LastCampfireLocation : InitialSpawnTransform.GetLocation();

    // Костёр ищется по классу и месту: имя экземпляра в уровне может уехать при пересохранении.
    ACampfire* Best = nullptr;
    float BestDistSq = TNumericLimits<float>::Max();
    for (TActorIterator<ACampfire> It(World); It; ++It)
    {
        // Костёр без галочки «Точка сохранения» (у автобусной остановки) точкой возрождения
        // не служит: возле него не возрождаем и сохранённую точку рядом с ним не узакониваем.
        if (!It->IsSavePoint())
        {
            continue;
        }
        const float DistSq = FVector::DistSquared2D(It->GetActorLocation(), Anchor);
        if (DistSq < BestDistSq)
        {
            BestDistSq = DistSq;
            Best = *It;
        }
    }
    return Best;
}

void APlayerCharacter::RelocateToCampfireIfSavedPointFar(const TCHAR* ContextTag)
{
    UWorld* World = GetWorld();
    if (!World)
    {
        return;
    }

    ACampfire* NearestCampfire = FindRespawnCampfire();
    if (!NearestCampfire)
    {
        // Мир без костра-точки сохранения (служебный/тестовый) — переставлять некуда, точка
        // остаётся прежней.
        UE_LOG(LogTemp, Warning, TEXT("%s: no save-point ACampfire in world - loaded spawn point left as is."), ContextTag);
        return;
    }

    const float BestDistSq = FVector::DistSquared2D(NearestCampfire->GetActorLocation(), GetActorLocation());
    if (BestDistSq <= FMath::Square(RespawnNearCampfireRadius))
    {
        return; // точка настоящего сейва у костра возрождения — валидна, не трогаем
    }

    // Точка «у костра, но не в огне»: полрадиуса зоны вперёд от костра, лицом к огню, Z по полу.
    const FVector FireLoc = NearestCampfire->GetActorLocation();
    FVector Target = FireLoc + NearestCampfire->GetActorForwardVector() * (NearestCampfire->GetSafeZoneRadius() * 0.5f);
    const float HalfHeight = GetCapsuleComponent() ? GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 90.0f;
    Target.Z = SpawnPlacement::ResolveSpawnZ(World, Target.X, Target.Y, HalfHeight + 10.0f,
        TEXT("Player-load-relocate"), this);

    if (UCharacterMovementComponent* Move = GetCharacterMovement())
    {
        Move->StopMovementImmediately();
    }
    const FRotator FaceFire = (FireLoc - Target).GetSafeNormal2D().Rotation();
    SetActorLocationAndRotation(Target, FaceFire, /*bSweep=*/false, nullptr, ETeleportType::TeleportPhysics);

    UE_LOG(LogQA, Display, TEXT("QA: %s moved to campfire '%s' (saved point was %.0f cm away, limit %.0f)"),
        ContextTag, *NearestCampfire->GetName(), FMath::Sqrt(BestDistSq), RespawnNearCampfireRadius);
}

void APlayerCharacter::FlushPlayTime()
{
    if (UnflushedPlayTime <= 0.0f)
    {
        return;
    }
    if (UContrarySaveGame* Save = LoadOrCreateSaveObject())
    {
        Save->TotalPlayTimeSeconds = FMath::Max(0.0f, Save->TotalPlayTimeSeconds) + UnflushedPlayTime;
        if (WriteSaveObject(Save))
        {
            SavedPlayTimeBase = Save->TotalPlayTimeSeconds;
            UnflushedPlayTime = 0.0f;
        }
    }
}

void APlayerCharacter::ApplyStoryStateFromSave(const UContrarySaveGame* Save)
{
    bElderNotebookHintShown = Save && Save->bElderNotebookHintShown;
    ElderNotebookWaitEndPlayTime = Save ? Save->ElderNotebookWaitEndPlayTime : -1.0f;
}

void APlayerCharacter::ReloadStoryStateFromSave()
{
    ApplyStoryStateFromSave(LoadOrCreateSaveObject());
}

float APlayerCharacter::GetElderNotebookWaitRemaining() const
{
    return AElderNPC::GetNotebookWaitRemaining(ElderNotebookWaitEndPlayTime, GetTotalPlayTimeSeconds());
}

void APlayerCharacter::MarkElderNotebookHintShown(float WaitSeconds)
{
    if (bElderNotebookHintShown)
    {
        return; // сценка уже отмечена — таймер заново не заводим
    }

    // Сначала сбрасываем в сохранение накопленное игровое время: отметка конца ожидания
    // считается от накопителя, и после перезапуска игры остаток должен сойтись.
    FlushPlayTime();

    UContrarySaveGame* Save = LoadOrCreateSaveObject();
    if (!Save)
    {
        UE_LOG(LogQA, Warning, TEXT("QA: сценка про ноутбук не отмечена — сохранение не открылось"));
        return;
    }
    Save->bElderNotebookHintShown = true;
    Save->ElderNotebookWaitEndPlayTime = GetTotalPlayTimeSeconds() + FMath::Max(0.0f, WaitSeconds);
    WriteSaveObject(Save);
    ApplyStoryStateFromSave(Save);

    UE_LOG(LogQA, Display, TEXT("QA: elder notebook wait started (%.0f s)"), GetElderNotebookWaitRemaining());
}

bool APlayerCharacter::SkipElderNotebookWait()
{
    if (!bElderNotebookHintShown || GetElderNotebookWaitRemaining() <= 0.0f)
    {
        return false;
    }
    UContrarySaveGame* Save = LoadOrCreateSaveObject();
    if (!Save)
    {
        return false;
    }
    Save->ElderNotebookWaitEndPlayTime = 0.0f; // отметка в прошлом: ожидание было и кончилось
    WriteSaveObject(Save);
    ApplyStoryStateFromSave(Save);
    UE_LOG(LogQA, Display, TEXT("QA: elder notebook wait skipped"));
    return true;
}

int32 APlayerCharacter::GetBackpackAdUsesToday() const
{
    const UContrarySaveGame* Save = LoadOrCreateSaveObject();
    return Save ? AdGating::UsesToday(FDateTime::Now(),
        Save->BackpackAdCounterDate, Save->BackpackAdUsesOnDate) : 0;
}

void APlayerCharacter::RegisterBackpackAdUse()
{
    if (UContrarySaveGame* Save = LoadOrCreateSaveObject())
    {
        const FDateTime Now = FDateTime::Now();
        Save->BackpackAdUsesOnDate = AdGating::UsesToday(Now,
            Save->BackpackAdCounterDate, Save->BackpackAdUsesOnDate) + 1;
        Save->BackpackAdCounterDate = Now.GetDate();
        WriteSaveObject(Save);
        UE_LOG(LogQA, Display, TEXT("QA: AD backpack use registered (%d today)"), Save->BackpackAdUsesOnDate);
    }
}

int32 APlayerCharacter::GetShopAdUsesToday() const
{
    const UContrarySaveGame* Save = LoadOrCreateSaveObject();
    return Save ? AdGating::UsesToday(FDateTime::Now(),
        Save->ShopAdCounterDate, Save->ShopAdUsesOnDate) : 0;
}

bool APlayerCharacter::IsShopAdCooldownPassed(float CooldownSeconds) const
{
    const UContrarySaveGame* Save = LoadOrCreateSaveObject();
    return !Save || AdGating::IsCooldownPassed(FDateTime::Now(),
        Save->LastShopAdTime, CooldownSeconds);
}

void APlayerCharacter::RegisterShopAdUse()
{
    if (UContrarySaveGame* Save = LoadOrCreateSaveObject())
    {
        const FDateTime Now = FDateTime::Now();
        Save->ShopAdUsesOnDate = AdGating::UsesToday(Now,
            Save->ShopAdCounterDate, Save->ShopAdUsesOnDate) + 1;
        Save->ShopAdCounterDate = Now.GetDate();
        Save->LastShopAdTime = Now;
        WriteSaveObject(Save);
        UE_LOG(LogQA, Display, TEXT("QA: AD shop use registered (%d today)"), Save->ShopAdUsesOnDate);
    }
}

void APlayerCharacter::HandleDeath()
{
    // #26: смерть НЕ возрождает сразу — показываем экран смерти, респаун по кнопке/клавише (Respawn()).

    // Фиксируем длительность жизни для экрана смерти.
    const float Now = GetWorld() ? GetWorld()->GetTimeSeconds() : LifeStartTime;
    LastLifeDuration = FMath::Max(0.0f, Now - LifeStartTime);

    // A4/ADR-027 (правка Рината): штраф БЕЗУСЛОВНЫЙ при ЛЮБОЙ смерти — гейт «вне деревни» убран.
    // Фиксируем место гибели для «мешка» расходников (используется в Respawn до телепорта).
    DeathDropLocation = GetActorLocation();

    // Build 1.2: снимок денег на момент смерти — база плана потерь (превью «Будет потеряно»
    // на экране смерти и фактическое списание в Respawn считаются от этого числа).
    MoneyAtDeath = Stats ? Stats->GetMoney() : 0.0f;
    ++DeathCountThisSession;

    UE_LOG(LogTemp, Warning, TEXT("APlayerCharacter: death -> death screen (lived %.1fs, killer '%s', kills %d)"),
        LastLifeDuration, *LastDamagerName.ToString(), EnemyKillCount);

    // Вибрация смерти — подлиннее и сильнее, чем при уроне (решение game-lead 08-09).
    PlayVibration(DeathVibrationIntensity, DeathVibrationDuration);

    // Останавливаем персонажа (гасим движение; тело остаётся на месте).
    if (UCharacterMovementComponent* Move = GetCharacterMovement())
    {
        Move->StopMovementImmediately();
    }

    // Build 1.2.1 (ТЗ Е): анимация смерти «ложится на спину» — ДО показа экрана смерти.
    // Поле DeathAnimation уже в мастер-базе гуманоидов (MasterHumanoidCharacter.h:100);
    // ассета нет — false, прежнее поведение (тело просто замирает). true — меш ушёл в
    // Single Node, флаг напоминает Respawn вернуть AnimationBlueprint.
    bDeathAnimPlayed = PlayDeathAnimationIfSet();

    AContrarySurvivorPlayerController* PC = Cast<AContrarySurvivorPlayerController>(GetController());
    if (PC)
    {
        // Закрываем открытые окна (инвентарь/магазин/диалог) — UI не должен висеть под экраном смерти.
        PC->CloseAllUI();
        // Показываем экран смерти и выключаем геймплей-ввод (InputMode UI + гейт движения/огня).
        PC->ShowDeathScreen();
    }

    const float Money = Stats ? Stats->GetMoney() : 0.0f;
    const int32 QuestsDone = Quests ? Quests->GetTurnedInQuestCount() : 0;
    UE_LOG(LogQA, Display, TEXT("QA: DEATH SCREEN shown - lived %.0fs, killer '%s', money %.0f, quests %d, kills %d"),
        LastLifeDuration, *LastDamagerName.ToString(), Money, QuestsDone, EnemyKillCount);

    // F3 (ADR-038): событие аналитики «смерть игрока». Без ключей — no-op.
    if (UAnalyticsSubsystem* Analytics = UAnalyticsSubsystem::Get(this))
    {
        Analytics->RecordPlayerDeath(LastDamagerAnalyticsType);
    }
}

bool APlayerCharacter::HasAnyArmor() const
{
    for (const EArmorSlot Slot : { EArmorSlot::Head, EArmorSlot::Torso, EArmorSlot::Legs })
    {
        const AArmor* Worn = GetEquippedArmor(Slot);
        if (Worn && Worn->GetArmorProtection() > 0.0f)
        {
            return true;
        }
    }
    if (const UInventoryComponent* Inv = GetInventory())
    {
        for (const AMasterInventoryItem* Item : Inv->GetInventoryItems())
        {
            // Одежда без защиты (заготовка с нулевой бронёй) бронёй не считается.
            const AArmor* Armor = Cast<AArmor>(Item);
            if (Armor && Armor->GetArmorProtection() > 0.0f)
            {
                return true;
            }
        }
    }
    return false;
}

FString APlayerCharacter::GetKillerAnalyticsType(const AActor* DamageCauser)
{
    if (Cast<AWolfCharacter>(DamageCauser))
    {
        return TEXT("wolf");
    }
    if (Cast<AEnemyCharacter>(DamageCauser))
    {
        return TEXT("bandit");
    }
    return TEXT("other");
}

void APlayerCharacter::RegisterEnemyKill(const FString& EnemyType)
{
    ++EnemyKillCount;
    UE_LOG(LogQA, Display, TEXT("QA: enemy kill counted -> total %d"), EnemyKillCount);

    // F3 (ADR-038): событие аналитики «убийство врага» с типом (Wolf/Bandit). Без ключей — no-op.
    if (UAnalyticsSubsystem* Analytics = UAnalyticsSubsystem::Get(this))
    {
        Analytics->RecordEnemyKill(EnemyType);
    }
}

void APlayerCharacter::Respawn(bool bBackpackRescued)
{
    UE_LOG(LogTemp, Warning, TEXT("APlayerCharacter: respawn (from death screen, rescued=%s)"),
        bBackpackRescued ? TEXT("yes") : TEXT("no"));

    // Build 1.2: план потерь — от состояния на момент смерти. Без рекламы: 70% расходников
    // и 50% денег; после досмотра «Спасти рюкзак»: по 10%. Из потерянного половина падает
    // мешком, остальное исчезает. Пока экран смерти был открыт — ничего списано не было.
    const DeathLoss::FPlan Plan = ComputeDeathLossPlan(bBackpackRescued);

    // 1) Часть 1: снятие расходников + «мешок» НА МЕСТЕ ГИБЕЛИ — ДО телепорта респауна
    //    (снимок DeathDropLocation из HandleDeath).
    DropDeathLoss(DeathDropLocation, Plan);

    // 2) Респаун: восстановление из последнего сейва (костёр). Если сейва нет —
    //    фолбэк на стартовый трансформ + полные статы.
    if (!LoadGame())
    {
        if (Stats)
        {
            Stats->RestoreState(Stats->GetMaxHealth(), Stats->GetSurvivalMax(),
                Stats->GetSurvivalMax(), Stats->GetMoney());
        }
        if (UCharacterMovementComponent* Move = GetCharacterMovement())
        {
            Move->StopMovementImmediately();
        }
        SetActorTransform(InitialSpawnTransform, /*bSweep=*/false, nullptr, ETeleportType::TeleportPhysics);
        UE_LOG(LogTemp, Warning, TEXT("Respawn: no save found, used initial spawn transform."));
    }

    // 2а) Смертельное возрождение всегда заканчивается у костра (решение лида 08-06, вариант
    //     1+3, петля смерти дистрибуционной сборки): и когда сейва не было (фолбэк выше
    //     поставил на стартовое поле, где мог дежурить волк-убийца), и когда в слоте
    //     закреплена точка вне костра (пере-сейв смерти прошлых версий). Стоит ДО шага 2b:
    //     пере-сохранение там пишет уже точку у костра — петля не закрепляется в сейве.
    RelocateToCampfireIfSavedPointFar(TEXT("DEATH RESPAWN"));

    // 2b) Часть 2: деньги = (на момент смерти − потеря по плану) ПОСЛЕ загрузки (LoadGame
    //     перезаписал баланс из сейва) + пере-сохранение (анти-эксплойт quit/reload).
    ApplyDeathMoneyLoss(Plan);

    // 3) Death-респаун = полные HP/Голод/Жажда (решение game-lead). Деньги — из сейва (шаг 2).
    //    Автосейв костра пишет ЖИВЫЕ значения голода/жажды (жажда деградирует быстрее),
    //    поэтому при загрузке они «нестабильны» по таймингу — форсим в максимум здесь.
    //    ВАЖНО: только в death-ветке; обычный quit->reload (ApplySaveData) значения НЕ трогает.
    if (Stats)
    {
        Stats->SetHealth(Stats->GetMaxHealth() * RespawnHealthFraction);
        Stats->SetHunger(Stats->GetSurvivalMax() * RespawnSurvivalFraction);
        Stats->SetThirst(Stats->GetSurvivalMax() * RespawnSurvivalFraction);
        UE_LOG(LogTemp, Warning, TEXT("Respawn stats: HP %.1f/%.1f, Hunger %.1f, Thirst %.1f (frac HP %.2f / Surv %.2f)"),
            Stats->GetHealth(), Stats->GetMaxHealth(), Stats->GetHunger(), Stats->GetThirst(),
            RespawnHealthFraction, RespawnSurvivalFraction);
    }

    // 3б) Build 1.2.1 (ТЗ Е): вернуть меш из Single Node (анимация смерти) в штатный AnimBP.
    //     SetAnimationMode при смене режима переинициализирует AnimInstance
    //     (SkeletalMeshComponent.cpp, UE 5.5) — игрок снова в живой позе.
    if (bDeathAnimPlayed)
    {
        if (USkeletalMeshComponent* MeshComp = GetMesh())
        {
            MeshComp->SetAnimationMode(EAnimationMode::AnimationBlueprint);
        }
        bDeathAnimPlayed = false;
    }

    // 4) Сбрасываем трекинг жизни и врага-убийцу для следующей жизни.
    LifeStartTime = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0f;
    LastDamagerName = NSLOCTEXT("Death", "KillerUnknown", "Неизвестно");
    LastDamagerAnalyticsType = TEXT("other");

    // 5) Возвращаем управление и убираем экран смерти.
    if (AContrarySurvivorPlayerController* PC = Cast<AContrarySurvivorPlayerController>(GetController()))
    {
        PC->HideDeathScreen();
    }

    UE_LOG(LogQA, Display, TEXT("QA: RESPAWN done - HP %.0f, money %.0f"),
        Stats ? Stats->GetHealth() : 0.0f, Stats ? Stats->GetMoney() : 0.0f);
}

void APlayerCharacter::SetUpMovement()
{
    // Configure character movement
    GetCharacterMovement()->bOrientRotationToMovement = false; // Character moves in the direction of input...
    GetCharacterMovement()->RotationRate = FRotator(0.0f, 380.0f, 0.0f); // ...at this rotation rate
    GetCharacterMovement()->bUseControllerDesiredRotation = false;
}

void APlayerCharacter::ApplyMovementResponseSettings()
{
    if (UCharacterMovementComponent* MoveComp = GetCharacterMovement())
    {
        MoveComp->MaxAcceleration = FMath::Max(1.0f, MovementResponseAcceleration);
        MoveComp->BrakingDecelerationWalking = FMath::Max(1.0f, MovementResponseBraking);
        MoveComp->RotationRate.Yaw = FMath::Max(1.0f, MovementResponseTurnRate);
    }
}

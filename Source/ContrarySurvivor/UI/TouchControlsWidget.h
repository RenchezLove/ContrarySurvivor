// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Widgets/Layout/Anchors.h"
#include "ContrarySurvivor/UI/TouchControlsTypes.h"
#include "TouchControlsWidget.generated.h"

class UCanvasPanel;
class UImage;
class UButton;
class UTextBlock;
class UTexture2D;
class AMasterWeapon;
class UInputAction;
class UEnhancedInputLocalPlayerSubsystem;
class AContrarySurvivorPlayerController;

/**
 * Настройки тач-слоя. Значения живут UPROPERTY на контроллере (Ринат тюнит на контроллере),
 * сюда копируются при создании виджета. Стилевые поля действуют ТОЛЬКО для дерева, построенного
 * кодом; у WBP-дерева стиль целиком в дизайнере (см. класс-коммент). Функциональные поля
 * (StickDeadZone, bSprintToggle) действуют в обоих режимах.
 * Plain-структура: в reflection не участвует (reflected-часть — FTouchButtonSettings).
 */
struct FTouchControlsConfig
{
	float StickRadius = 110.0f;       // радиус подложки стика, px
	float StickThumbRadius = 45.0f;   // радиус «шляпки», px
	FVector2D StickMargin = FVector2D(160.0f, 160.0f); // отступ центра стика от левого-нижнего угла
	float StickDeadZone = 0.08f;      // мёртвая зона (доля радиуса), внутри неё ввод = 0
	float IdleOpacity = 0.5f;         // прозрачность слоя в покое
	float ActiveOpacity = 0.85f;      // прозрачность активного элемента (стик/кнопка под пальцем)

	// Цвета стика (настройка Рината 07-18; дефолты = прежние зашитые).
	FLinearColor StickBaseColor = FLinearColor(1.0f, 1.0f, 1.0f, 0.25f);
	FLinearColor StickThumbColor = FLinearColor(1.0f, 1.0f, 1.0f, 0.6f);

	// Кнопки (шаг 2). Угол привязки каждой задаёт код виджета (см. BuildButtons).
	FTouchButtonSettings FireButton;      // ОГОНЬ — правый-нижний угол
	FTouchButtonSettings ReloadButton;    // ПЕРЕЗАРЯДКА — правый-нижний (над огнём)
	FTouchButtonSettings InteractButton;  // ДЕЙСТВИЕ (E) — правый-нижний (левее огня)
	FTouchButtonSettings SprintButton;    // БЕГ — правый-нижний (диагональ от огня)
	FTouchButtonSettings WeaponButton;    // ОРУЖИЕ (смена) — правый-нижний (над перезарядкой)
	FTouchButtonSettings MeleeButton;     // НОЖ (удар при огнестреле в руках) — рядом с огнём
	FTouchButtonSettings InventoryButton; // СУМКА — правый-верхний
	FTouchButtonSettings PauseButton;     // ПАУЗА — левый-верхний (малозаметная)

	// true: бег — переключатель (тап вкл/выкл, кнопка подсвечена); false: держать кнопку.
	bool bSprintToggle = true;
};

/**
 * Экранное тач-управление (этап G, GDD ч.9: «Android: виртуальные стики/кнопки», ADR-017).
 * Стик движения + кнопки огонь/перезарядка/действие/бег/оружие/сумка/пауза.
 *
 * ДВА РЕЖИМА ДЕРЕВА (ADR-048, команда Рината 07-18 «менять интерфейс мышкой»):
 *  - слот Touch Controls Widget Class на контроллере ПУСТ -> дерево строится кодом
 *    (WidgetTree в NativeOnInitialized + BuildButtons), стиль — из настроек контроллера;
 *  - в слоте WBP_TouchControls (родитель этот класс) -> кубики приходят из дизайнера по
 *    BindWidgetOptional-именам (StickBase/StickThumb — Image; FireButton/ReloadButton/
 *    InteractButton/SprintButton/WeaponButton/InventoryButton/PauseButton — Button; подписи
 *    FireText/... — Text внутри кнопок, код их не трогает). Раскладку/цвет/размер/шрифт
 *    Ринат правит мышкой с живым превью; код НЕ трогает стиль WBP-кубиков — только
 *    функциональное состояние (видимость боевой группы, ход «шляпки» через Render Translation,
 *    подсветка переключателя БЕГ). Недостающий кубик -> Warning в лог, остальное работает.
 *
 * Архитектура ввода (одинакова в обоих режимах): слой НЕ изобретает свой ввод — всё уходит
 * в СУЩЕСТВУЮЩИЕ пути:
 *  - стик и боевые кнопки каждый кадр ИНЖЕКТИРУЮТСЯ в Enhanced Input-экшены контроллера
 *    (InjectInputVectorForAction / InjectInputForAction, EnhancedInputSubsystemInterface.h:148,160)
 *    — тот же путь, что WASD/ЛКМ/Shift/R, обработчики игры не тронуты;
 *  - кнопки легаси-действий (ДЕЙСТВИЕ/СУМКА/ОРУЖИЕ/ПАУЗА) зовут публичные Touch*-входы
 *    контроллера, которые дёргают ТЕ ЖЕ обработчики, что клавиши E/Tab/Q/Esc.
 *
 * Мышь и тач — единый путь (ADR-017: «клик = имитация тапа»): Pointer-события на ПК приходят
 * от мыши, на Android — от пальца; тач-обработчики делегируют в те же функции.
 *
 * Хит-зоны — ТОЛЬКО подложка стика и кнопки (корневая канва SelfHitTestInvisible; жест стика
 * начинается только если точка нажатия внутри StickBase): тапы по остальному экрану проходят
 * в мир (выбор цели/клики Canvas-HUD через ScreenTap, ADR-017).
 *
 * Пока открыто модальное окно (инвентарь/магазин/диалог/смерть/пауза) БОЕВАЯ группа
 * (стик+огонь+перезарядка+действие+бег+оружие) прячется и её инжекция глушится — иначе
 * нажатие «ОГОНЬ» при открытом инвентаре превратилось бы в клик по инвентарю в точке кнопки.
 * СУМКА и ПАУЗА остаются видимыми (повторный тап СУМКИ закрывает инвентарь — на телефоне
 * другого способа нет; ПАУЗУ прячет целиком контроллер через SetLayerEnabled).
 */
UCLASS()
class CONTRARYSURVIVOR_API UTouchControlsWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	// Передаёт настройки и экшены контроллера (protected-поля — передаёт сам контроллер).
	// Звать сразу после CreateWidget, до AddToViewport.
	void InitTouch(AContrarySurvivorPlayerController* InController,
		const UInputAction* InMoveAction, const UInputAction* InFireAction,
		const UInputAction* InReloadAction, const UInputAction* InSprintAction,
		const FTouchControlsConfig& InConfig);

	// Прячет/показывает слой ЦЕЛИКОМ (контроллер зовёт при открытии/закрытии меню паузы).
	// Выключение сбрасывает зажатый стик и кнопки; Collapsed останавливает и NativeTick (инжекцию).
	void SetLayerEnabled(bool bEnabled);

	// Отпустить то, что держат пальцы прямо сейчас: стик (герой встаёт), огонь и очередь
	// перезарядки. Слой остаётся на экране. Зовёт контроллер, когда касание тремя пальцами
	// открывает меню отладки: первые два пальца жеста могли попасть на стик или огонь.
	// Бег-переключатель не трогаем — это выбор игрока, а не зажатая кнопка.
	void CancelHeldPointerInput();

	// Настройки игрока (экран настроек, ADR-062): прозрачность экранных кнопок и
	// чувствительность управления. Зовёт контроллер — при создании слоя и после каждой правки
	// на экране настроек (спека: «применяется СРАЗУ, без перезапуска игры»).
	// Прозрачность ползунка — это прозрачность слоя В ПОКОЕ; прозрачность элемента под пальцем
	// поднимается пропорционально (прежнее соотношение 0.5 / 0.85 сохраняется при значении 50%).
	void ApplyPlayerSettings();

	// --- Глава 2 (правки Рината 25.10.2026 вечер) ---

	// Детектор-локатор на месте стика: «левый стик превращался в некое подобие локатора… сам стик
	// чернел… Сам стик на время поисков сделай чуть больше». Подложка стика прячется (под ней
	// рисует локатор слой главы 2), стик и «шляпка» увеличиваются в Scale раз, компас на стике
	// на это время прячется. Управление движением не меняется: ход «шляпки» растёт вместе со
	// стиком. Повторный вызов с теми же значениями ничего не делает.
	void SetLocatorMode(bool bOn, float Scale);
	bool IsLocatorMode() const { return bLocatorMode; }

	// Где стик на экране прямо сейчас (с увеличением): центр и радиус в абсолютных точках.
	// false — подложки стика нет либо она ещё не разложена.
	bool GetStickCircleAbsolute(FVector2D& OutCenter, float& OutRadius) const;

	// Стекло маски на экране: «Сделай так, что бы кнопки проглядывали сквозь эту маску». Под
	// стеклом прозрачность кнопок в покое не ниже UnderMaskMinOpacity — тёмный край стекла их
	// не гасит. Сняли маску — возвращается прозрачность из настроек игрока.
	void SetUnderMaskGlass(bool bOn);
	bool IsUnderMaskGlass() const { return bUnderMaskGlass; }

	// Прозрачность кнопок в покое, пока надета маска (не ниже настройки игрока).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Touch Controls|Chapter2", meta = (ClampMin = "0.0", ClampMax = "1.0",
		DisplayName = "Прозрачность кнопок под стеклом маски"))
	float UnderMaskMinOpacity = 0.9f;


	// Во сколько раз кнопка СУМКА вырастает на пике мигания-подсказки (1 — не растёт).
	float GetInventoryBlinkScale() const { return FMath::Max(1.0f, InventoryBlinkScale); }

	// --- Иконка текущего оружия (запрос Рината 07-19: «игрок не понимает какое оружие
	// в руках»). Мягкие ссылки — паттерн иконок брони HUD: текстуры может не быть,
	// тогда иконка не показывается, без крашей. Правится в Class Defaults WBP. ---

	// Build 1.2.2 (приёмка Рината: «поменяй иконки оружия в главном интерфейсе на наши
	// новые»): рендеры моделей из /Game/UI/Icons/Items — те же картинки, что у пистолета и
	// ножа в инвентаре (APistol.cpp / AMeleeWeapon.cpp), вместо старых рисованных значков.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Touch Controls|Weapon Icon", meta = (DisplayPriority = "1",
		DisplayName = "Иконка пистолета"))
	TSoftObjectPtr<UTexture2D> PistolIconTexture =
		TSoftObjectPtr<UTexture2D>(FSoftObjectPath(TEXT("/Game/UI/Icons/Items/T_Item_Pistol.T_Item_Pistol")));

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Touch Controls|Weapon Icon", meta = (DisplayPriority = "2",
		DisplayName = "Иконка ножа"))
	TSoftObjectPtr<UTexture2D> KnifeIconTexture =
		TSoftObjectPtr<UTexture2D>(FSoftObjectPath(TEXT("/Game/UI/Icons/Items/T_Item_Knife.T_Item_Knife")));

	// --- Позиция стика (правка 07-08 по жалобе Рината: «стик уехал в угол... будет меняться
	// разрешение экрана (в настройках игры) и возможно стик будет уезжать»). Код держит центр
	// стика на ФИКСИРОВАННОМ ВИЗУАЛЬНОМ отступе от левого-нижнего угла: отступ задан в
	// пикселях эталонного экрана высотой 1080 и на любом холсте пересчитывается от фактической
	// высоты. Это закрывает и зону клампа кривой DPI движка (ниже 480 px высоты кривая
	// UIScaleCurve перестаёт быть пропорциональной — BaseEngine.ini:1369), и любые будущие
	// настройки разрешения. Работает только для дерева из WBP; выключить — галочкой ниже,
	// тогда стик стоит ровно там, куда его поставили в дизайнере. ---

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Touch Controls|Stick", meta = (DisplayPriority = "1",
		DisplayName = "Держать стик на фиксированном отступе от угла"))
	bool bLockStickCorner = true;

	// Отступ ЦЕНТРА стика от левого-нижнего угла, px эталонного экрана высотой 1080:
	// X — от левого края, Y — от нижнего.
	// Живой осмотр 08-09: «поднять стик вверх, чтобы он был отдалён от нижнего края так же
	// сильно, как от левого» — отступ снизу приравнен отступу слева (было 160 снизу).
	// Оба числа держать равными: разъедутся — стик снова прижмётся к низу.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Touch Controls|Stick", meta = (DisplayPriority = "2",
		DisplayName = "Отступ центра стика от угла (эталон 1080p)", EditCondition = "bLockStickCorner"))
	FVector2D StickCornerOffsetRef = FVector2D(240.0f, 240.0f);

	// --- Число кадров рядом с кнопкой ПАУЗА (Build 1, Блок E). Настраивается прямо здесь, в том
	// же виджете, где кнопка паузы (директива Рината). Значение берётся из GetCurrentFPS. ---

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Touch Controls|FPS", meta = (DisplayPriority = "1"))
	bool bShowFps = true;

	// Кегль числа кадров.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Touch Controls|FPS", meta = (ClampMin = "6", DisplayPriority = "2"))
	int32 FpsFontSize = 20;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Touch Controls|FPS", meta = (DisplayPriority = "3"))
	FLinearColor FpsTextColor = FLinearColor(0.6f, 1.0f, 0.6f, 1.0f);

	// Приписка после числа (например « FPS»). Пусто — только число.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Touch Controls|FPS", meta = (DisplayPriority = "4"))
	FText FpsSuffix = NSLOCTEXT("Touch", "FpsSuffix", " FPS");

	// Отступ числа от левого-верхнего угла экрана, px (рядом с кнопкой ПАУЗА).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Touch Controls|FPS", meta = (DisplayPriority = "5"))
	FVector2D FpsMargin = FVector2D(120.0f, 40.0f);

	// --- Времена кадра под числом кадров (Build 1.2.2, задача лида 05-08: понять, во что
	// упирается телефон — в процессор или в видеочип). Показываются ТОЛЬКО вместе со счётчиком
	// кадров: выключили счётчик — пропали и они. В публикационной сборке не появляются вовсе,
	// даже если галочки включены (требование издателя убрать счётчик с экрана релиза). ---

	// Показывать ли времена кадра. Работает, только когда включён сам счётчик кадров.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Touch Controls|FPS", meta = (DisplayPriority = "6",
		DisplayName = "Показывать времена кадра (мс)"))
	bool bShowFrameTimings = true;

	// Кегль строки времён. Мельче числа кадров: строка длинная, на телефоне должна помещаться.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Touch Controls|FPS", meta = (ClampMin = "6", DisplayPriority = "7",
		DisplayName = "Кегль строки времён"))
	int32 FrameTimeFontSize = 14;

	// Как часто перерисовывать строку времён, сек. Сам замер идёт каждый кадр (он копеечный),
	// а вот сборка текста раз в кадр — лишняя работа на ровном месте. 0.25 с читается глазами
	// и не мельтешит.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Touch Controls|FPS", meta = (ClampMin = "0.05", DisplayPriority = "8",
		DisplayName = "Период обновления строки времён, сек"))
	float FrameTimeUpdateInterval = 0.25f;

	// --- Подсветка кнопки БЕГ при активном беге (Build 1, Блок D; уточнено в Build 1.1):
	// кнопка горит синим и плавно пульсирует, пока включён режим бега. Все четыре настройки —
	// обычный цвет, активный цвет, период и глубина пульсации — правятся здесь (директива Рината). ---

	// По умолчанию цвет кнопки в покое берётся с самой кнопки, как её нарисовал Ринат в
	// дизайнере: после выключения бега вернётся ровно её вид. Включить — задать цвет покоя
	// вручную полем ниже.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Touch Controls|Sprint", meta = (DisplayPriority = "1"))
	bool bUseCustomSprintIdleColor = false;

	// Обычный цвет кнопки БЕГ (когда бег выключен). Действует при bUseCustomSprintIdleColor = true.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Touch Controls|Sprint", meta = (EditCondition = "bUseCustomSprintIdleColor", DisplayPriority = "2"))
	FLinearColor SprintIdleColorCustom = FLinearColor::White;

	// Цвет кнопки БЕГ, когда бег включён (синий).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Touch Controls|Sprint", meta = (DisplayPriority = "3"))
	FLinearColor SprintActiveColor = FLinearColor(0.2f, 0.5f, 1.0f, 1.0f);

	// Период пульсации: сколько секунд занимает один полный цикл «пригасла — разгорелась».
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Touch Controls|Sprint", meta = (ClampMin = "0.05", DisplayPriority = "4"))
	float SprintPulsePeriod = 1.5f;

	// Глубина пульсации: насколько кнопка пригасает в нижней точке цикла. 0 — не пульсирует
	// совсем (ровный синий), 1 — в нижней точке гаснет полностью. Цвет остаётся тем же,
	// меняется только яркость, поэтому синий не уходит в белый.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Touch Controls|Sprint", meta = (ClampMin = "0.0", ClampMax = "1.0", DisplayPriority = "5"))
	float SprintPulseDepth = 0.4f;

	// --- Мигание кнопки ПЕРЕЗАРЯДКА при малом магазине (директива Рината 08-29): «когда в
	// магазине оружия остаётся 1 патрон и меньше — мигала кнопка перезарядки (также как мигает
	// кнопка бега при включённом режиме бега)». Настройки — здесь же, в том WBP, где кнопка
	// (тот же приём, что подсветка кнопки БЕГ выше). ---

	// Включает мигание кнопки ПЕРЕЗАРЯДКА при малом магазине.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Touch Controls|Reload", meta = (DisplayPriority = "1",
		DisplayName = "Мигать кнопкой перезарядки при малом магазине"))
	bool bBlinkReloadOnLowAmmo = true;

	// Порог мигания: мигает, когда патронов в магазине не больше этого числа. 1 (по умолчанию) —
	// мигает при одном патроне и меньше (включая ноль).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Touch Controls|Reload", meta = (ClampMin = "0", DisplayPriority = "2",
		DisplayName = "Мигать, когда патронов в магазине не больше, шт"))
	int32 LowAmmoBlinkThreshold = 1;

	// Цвет мигания (тревожный красный).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Touch Controls|Reload", meta = (DisplayPriority = "3",
		DisplayName = "Цвет мигания"))
	FLinearColor ReloadBlinkColor = FLinearColor(1.0f, 0.15f, 0.1f, 1.0f);

	// Период мигания: сколько секунд занимает один полный цикл «пригасла — разгорелась».
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Touch Controls|Reload", meta = (ClampMin = "0.05", DisplayPriority = "4",
		DisplayName = "Период мигания, сек"))
	float ReloadBlinkPeriod = 1.0f;

	// Глубина мигания: насколько кнопка пригасает в нижней точке цикла. 0 — не мигает совсем
	// (ровный цвет), 1 — в нижней точке гаснет полностью.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Touch Controls|Reload", meta = (ClampMin = "0.0", ClampMax = "1.0", DisplayPriority = "5",
		DisplayName = "Глубина мигания (0 — ровный цвет, 1 — гаснет полностью)"))
	float ReloadBlinkDepth = 0.6f;

	// По умолчанию цвет кнопки в покое берётся с самой кнопки, как её нарисовал владелец в
	// дизайнере (тот же приём, что у кнопки БЕГ выше). Включить — задать цвет покоя вручную
	// полем ниже.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Touch Controls|Reload", meta = (DisplayPriority = "6"))
	bool bUseCustomReloadIdleColor = false;

	// Обычный цвет кнопки ПЕРЕЗАРЯДКА (когда мигание не активно). Действует при
	// bUseCustomReloadIdleColor = true.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Touch Controls|Reload", meta = (EditCondition = "bUseCustomReloadIdleColor", DisplayPriority = "7"))
	FLinearColor ReloadIdleColorCustom = FLinearColor::White;

	// Мигать только когда есть чем перезарядиться (патроны в запасе/рюкзаке). При false (по
	// умолчанию) мигает всегда при пустом/малом магазине, даже если перезаряжаться нечем —
	// буквальное требование владельца.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Touch Controls|Reload", meta = (DisplayPriority = "8",
		DisplayName = "Мигать только когда есть чем перезарядиться"))
	bool bBlinkOnlyWhenHasAmmoToReload = false;

	// --- Мигание кнопки СУМКА после подарка (решение Рината 05–06.10.2026: аптечка от
	// старосты малозаметна — после диалога кнопка мигает несколько секунд). Отдельной кнопки
	// аптечки на экране нет: аптечка лежит в рюкзаке, поэтому мигает кнопка, которая его
	// открывает. Тот же приём, что мигание перезарядки выше. Гаснет раньше срока, если игрок
	// открыл любое окно. ---

	// Сколько секунд мигает кнопка СУМКА. 0 — мигание выключено.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Touch Controls|Inventory", meta = (ClampMin = "0.0", DisplayPriority = "1",
		DisplayName = "Мигание кнопки сумки после подарка, сек"))
	float InventoryBlinkDuration = 10.0f;

	// Цвет мигания (зелёный — «получено», в отличие от тревожного красного перезарядки).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Touch Controls|Inventory", meta = (DisplayPriority = "2",
		DisplayName = "Цвет мигания"))
	FLinearColor InventoryBlinkColor = FLinearColor(0.25f, 1.0f, 0.35f, 1.0f);

	// Период мигания: сколько секунд занимает один полный цикл «пригасла — разгорелась».
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Touch Controls|Inventory", meta = (ClampMin = "0.05", DisplayPriority = "3",
		DisplayName = "Период мигания, сек"))
	float InventoryBlinkPeriod = 0.5f;

	// Глубина мигания: 0 — ровный цвет, 1 — в нижней точке гаснет полностью.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Touch Controls|Inventory", meta = (ClampMin = "0.0", ClampMax = "1.0", DisplayPriority = "4",
		DisplayName = "Глубина мигания (0 — ровный цвет, 1 — гаснет полностью)"))
	float InventoryBlinkDepth = 0.85f;

	// Во сколько раз кнопка увеличивается на пике мигания. 1 — размер не меняется.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Touch Controls|Inventory", meta = (ClampMin = "1.0", ClampMax = "2.0", DisplayPriority = "5",
		DisplayName = "Увеличение кнопки на пике мигания (1 — без увеличения)"))
	float InventoryBlinkScale = 1.35f;

	// Запустить мигание кнопки СУМКА на InventoryBlinkDuration секунд (зовёт контроллер,
	// когда игрок получил подарок). Повторный вызов начинает отсчёт заново.
	void StartInventoryAttentionBlink();

	// Мигает ли кнопка СУМКА прямо сейчас.
	bool IsInventoryAttentionBlinking() const { return InventoryBlinkRemaining > 0.0f; }

	// Мигает ли сейчас кнопка СМАРТФОН (на карте отмечен район поиска, а игрок смартфон ещё не
	// открывал — Ринат 11.10.2026: «После диалога начинает мигать иконка смартфона»).
	bool IsPdaAttentionBlinking() const { return bPdaVisualActive; }

	// Мигание кнопки смены оружия (11.10.2026, слова Рината: «когда игрок закрыл инвентарь -
	// мигает кнопка смены оружия»): тем же миганием и с теми же настройками цвета, периода,
	// глубины и увеличения, что кнопка СУМКА. Срока нет — включает и гасит контроллер (гасит
	// после первого нажатия кнопки). Под открытым окном кнопка спрятана, мигание ждёт.
	void SetWeaponAttentionBlink(bool bOn) { bWeaponAttentionBlink = bOn; }
	bool IsWeaponAttentionBlinking() const { return bWeaponAttentionBlink; }

	// Яркость мигающей кнопки в момент Time: ходит по синусу между (1 - Depth) и 1. Общая
	// формула миганий слоя, вынесена чистой функцией для автотеста.
	static float ComputeBlinkBrightness(float Time, float Period, float Depth);

	// --- Компас на стике (ADR-076 п.5). П.0 отчёта Рината 23.08 (ADR-077): кубики компаса
	// живут В АССЕТЕ WBP_TouchControls (добавляет -augment генератора) — видны и двигаются
	// в дизайнере, стиль (кегли/цвета/тексты/размер стрелки) правится там же. Код НЕ трогает
	// их слоты: только видимость (галка ниже), поворот стрелки на север и Render Translation
	// вслед за стиком (тот же приём, что ход «шляпки»), когда замок фикс-отступа двигает
	// стик при смене разрешения. ---

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Touch Controls|Compass", meta = (DisplayPriority = "1",
		DisplayName = "Показывать компас на стике"))
	bool bShowCompass = true;

	// Мировое направление СЕВЕРА в плане (XY). Дефолт +Y — из конвенции «верх кадра = север»
	// при штатной камере (рыскание 90). Если на живой карте север окажется в другой стороне —
	// правится этим полем без пересборки.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Touch Controls|Compass", meta = (DisplayPriority = "2",
		DisplayName = "Мировое направление севера (XY)"))
	FVector2D NorthWorldDirection = FVector2D(0.0f, 1.0f);

	// Чистая математика угла компаса — открыта для headless-теста. Вход: экранное направление
	// севера (пиксели, Y растёт вниз), выход: угол в градусах для Render Transform Angle,
	// где 0° = «вверх кадра», по часовой. (0,-1)->0, (1,0)->90, (0,1)->180, (-1,0)->-90.
	static float ComputeCompassScreenAngleDeg(const FVector2D& ScreenDirOfNorth)
	{
		return FMath::RadiansToDegrees(FMath::Atan2(ScreenDirOfNorth.X, -ScreenDirOfNorth.Y));
	}

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

	virtual FReply NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual FReply NativeOnMouseMove(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual FReply NativeOnMouseButtonUp(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual FReply NativeOnTouchStarted(const FGeometry& InGeometry, const FPointerEvent& InGestureEvent) override;
	virtual FReply NativeOnTouchMoved(const FGeometry& InGeometry, const FPointerEvent& InGestureEvent) override;
	virtual FReply NativeOnTouchEnded(const FGeometry& InGeometry, const FPointerEvent& InGestureEvent) override;

	// --- Обработчики кнопок (AddDynamic требует UFUNCTION) ---

	UFUNCTION() void HandleFirePressed();
	UFUNCTION() void HandleFireReleased();
	UFUNCTION() void HandleReloadPressed();
	UFUNCTION() void HandleSprintPressed();
	UFUNCTION() void HandleSprintReleased();
	UFUNCTION() void HandleInteractPressed();
	UFUNCTION() void HandleMeleePressed();
	UFUNCTION() void HandleWeaponPressed();
	UFUNCTION() void HandleInventoryPressed();
	UFUNCTION() void HandlePdaClicked();
	UFUNCTION() void HandlePausePressed();

	// --- Кубики WBP_TouchControls (имена ТОЧНЫЕ — см. umg-layout-guide.md).
	// При дереве из кода эти же поля заполняет BuildButtons — вся логика ниже общая. ---

	// Подложка стика (хит-зона жеста; центр и радиус стика в WBP-режиме берутся из её геометрии).
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> StickBase;

	// «Шляпка» стика; в WBP-режиме ходит за пальцем через Render Translation.
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> StickThumb;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UButton> FireButton;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UButton> ReloadButton;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UButton> InteractButton;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UButton> SprintButton;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UButton> WeaponButton;

	// НОЖ — удар ножом при огнестреле в руках (Ринат 10.10.2026). Показывает и прячет кнопку
	// КОД (UpdateMeleeButton): с ножом в руках удар и так на кнопке ОГОНЬ. Место, размер и вид —
	// в дизайнере; спрятана там — код её не показывает.
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UButton> MeleeButton;

	// Подпись кнопки НОЖ в дереве, построенном кодом (в готовом файле на кнопке значок).
	UPROPERTY()
	TObjectPtr<UTextBlock> MeleeText;

	// СМАРТФОН — открывает и закрывает окно смартфона (карта и задания). Обычная кнопка слоя
	// (Ринат 11.10.2026: «Перенести её в WBP touch controls. Я хочу настраивать размер, иконку,
	// размер иконки»): место, размер, значок PdaButtonIcon, его размер и цвет — в дизайнере,
	// код из этого ничего не ставит. В старом файле без кнопки она просто не работает.
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UButton> PdaButton;

	// Подпись кнопки СМАРТФОН в дереве, построенном кодом (в готовом файле на кнопке значок).
	UPROPERTY()
	TObjectPtr<UTextBlock> PdaText;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UButton> InventoryButton;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UButton> PauseButton;

	// Иконка текущего оружия (пистолет/нож). Текстуру и видимость ставит КОД по
	// экипированному оружию (UpdateWeaponIcon); позицию/размер Ринат двигает в дизайнере.
	// Кубика нет в WBP — виджет создаёт иконку сам (fallback, позиция кодовая).
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> WeaponIconImage;

	// Подписи кнопок (Text внутри соответствующей кнопки). В WBP-режиме код их НЕ трогает
	// (текст/шрифт/цвет — Рината в дизайнере), привязка — задел под будущие динамические
	// подписи (например патроны на ПЕРЕЗАРЯДЕ). В кодовом режиме создаёт MakeTouchButton.
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> FireText;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> ReloadText;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> InteractText;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> SprintText;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> WeaponText;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> InventoryText;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> PauseText;

	// Число кадров рядом с ПАУЗА (Build 1). Есть в WBP — код обновляет его; нет — код создаёт сам.
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> FpsText;

	// --- Кубики компаса — ИЗ АССЕТА (-augment; П.0 ADR-077: код их не создаёт и слоты не
	// двигает — Ринат раскладывает и стилизует в дизайнере). Нет в ассете — предупреждение
	// в лог, компаса не будет до прогона генератора. ---

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> CompassNText;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> CompassEText;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> CompassSText;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> CompassWText;

	// Тонкая красная стрелка на север в самом стике (из центра подложки).
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> CompassArrowImage;

	// Строка времён кадра под числом кадров (замер «во что упираемся»). Живёт по тем же
	// правилам: есть кубик в WBP — обновляем его, нет — создаём кодом.
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> FrameTimeText;

private:
	// Угол экрана, к которому прижата кнопка (Margin отсчитывается от него).
	enum class ETouchCorner : uint8
	{
		BottomRight,
		TopRight,
		TopLeft
	};

	// Общая логика для мыши и тача (единый путь ADR-017).
	FReply HandlePointerDown(const FGeometry& Geo, const FPointerEvent& Ev);
	FReply HandlePointerMove(const FGeometry& Geo, const FPointerEvent& Ev);
	FReply HandlePointerUp(const FGeometry& Geo, const FPointerEvent& Ev);

	// Центр стика в локальных координатах виджета: кодовое дерево — низ-лево + StickMargin,
	// WBP — центр StickBase из его отрисованной геометрии.
	FVector2D GetStickCenterLocal(const FGeometry& Geo) const;

	// Радиус стика, px: кодовое дерево — Config.StickRadius, WBP — полширины StickBase.
	float GetStickRadiusPx() const;

	// Пересчитывает вектор стика из позиции указателя и двигает «шляпку».
	void UpdateStickFromPointer(const FGeometry& Geo, const FPointerEvent& Ev);

	// Возвращает «шляпку» в центр, вектор в ноль.
	void ResetStick();
	void SetStickThumbOpacity(float NormalOpacity);

	// Строит кнопки по конфигу — только для кодового дерева (зовётся из InitTouch).
	void BuildButtons();

	// Круглая кнопка с подписью, прижатая к углу Corner; добавляет в RootCanvas. null, если
	// S.bEnabled=false. Подпись/цвета/шрифт — из S (EditAnywhere-настройки контроллера);
	// созданный Text подписи кладётся в OutLabel (тот же член, что биндится из WBP).
	UButton* MakeTouchButton(const FTouchButtonSettings& S, ETouchCorner Corner,
		const FName& WidgetName, TObjectPtr<UTextBlock>& OutLabel);

	// Подписка обработчиков на непустые кнопки (общая для обоих режимов; зовётся из InitTouch).
	void BindButtonHandlers();

	// Сбор боевой группы (стик + огонь/перезаряд/действие/бег/оружие) с запоминанием
	// «показанной» видимости каждого кубика — для восстановления после модалок.
	void CollectCombatGroup();

	// Показ/скрытие боевой группы (модальное окно открыто -> прячем) + сброс зажатий.
	void SetCombatGroupVisible(bool bVisible);

	// Сброс зажатых кнопок (огонь/бег) с восстановлением визуала.
	void ResetHeldButtons();

	// --- Иконка текущего оружия ---

	// Состояние иконки (обновление ТОЛЬКО на смене — без загрузок/SetBrush каждый кадр).
	enum class EWeaponIconState : uint8 { Unknown, NoWeapon, Pistol, Knife };

	// Создаёт кубик WeaponIconImage кодом в канву Canvas (кодовое дерево или fallback
	// для WBP без кубика): 48x48 над кнопкой ОРУЖИЕ (позиция из Config).
	void CreateWeaponIconInCanvas(UCanvasPanel* Canvas);

	// Создаёт кубик FpsText кодом в канву Canvas (кодовое дерево или fallback для WBP без кубика):
	// верх-лево, рядом с ПАУЗА, стиль из FpsFontSize/FpsTextColor.
	void CreateFpsTextInCanvas(UCanvasPanel* Canvas);

	// Создаёт кубик FrameTimeText кодом — строкой ниже числа кадров, тем же способом.
	void CreateFrameTimeTextInCanvas(UCanvasPanel* Canvas);

	// Компас (П.0 ADR-077 — слоты дизайнера НЕ трогаются): видимость по bShowCompass и
	// поворот стрелки на север (угол — проекцией NorthWorldDirection через камеру).
	// Зовётся каждый кадр вне модалок; поворот применяется только при заметной смене угла.
	void UpdateCompass();

	// Глава 2: стик-локатор и стекло маски (см. SetLocatorMode / SetUnderMaskGlass).
	bool bLocatorMode = false;
	float LocatorScale = 1.0f;
	float StickThumbNormalOpacity = 1.0f;
	bool bUnderMaskGlass = false;
	TArray<ESlateVisibility> CompassVisibilityBeforeLocator;

	// Прозрачность подложки стика в покое с учётом локатора (под локатором её не видно).
	float GetStickBaseIdleOpacity() const { return bLocatorMode ? 0.0f : Config.IdleOpacity; }

	// Гейт поворота стрелки (1e6 = угол ещё не считался).
	float LastCompassAngleDeg = 1.0e6f;

	// Компас скрыт галкой bShowCompass (гейт, чтобы не дёргать видимость каждый кадр).
	bool bCompassHiddenBySetting = false;

	// Дизайнерская позиция слота подложки стика — снимок ДО первой правки замком фикс-отступа
	// (ApplyStickCornerLock): по ней считается Render Translation компаса вслед за стиком.
	FVector2D DesignerStickPos = FVector2D::ZeroVector;
	bool bDesignerStickPosCached = false;

	// Обновляет строку времён кадра (замер идёт каждый кадр, текст — раз в интервал).
	void UpdateFrameTimeText(float DeltaTime);

	// Накопитель времени до следующей перерисовки строки времён, сек.
	float FrameTimeAccumulator = 0.0f;

	// Держит центр стика на фиксированном визуальном отступе от левого-нижнего угла
	// (bLockStickCorner, только WBP-дерево). Зовётся каждый кадр, пересчёт — только при
	// смене размера холста (смена разрешения/масштаба DPI).
	void ApplyStickCornerLock(const FGeometry& MyGeometry);

	// Размер холста, под который слоты стика уже выставлены (гейт пересчёта ApplyStickCornerLock).
	FVector2D LastStickLockSize = FVector2D::ZeroVector;

	// Слот стика оказался не канвас-слотом (стик переложили в другой контейнер) — предупредить
	// один раз и больше не пытаться.
	bool bStickLockSlotWarned = false;

	// Флаг «Warning рассинхрона оружия уже написан» (WeaponUiSyncLog::ShouldLogDesyncOnce):
	// одна строка на эпизод рассинхрона вместо спама каждый вызов UpdateWeaponIcon.
	bool bWeaponDesyncLogged = false;

	// Обновляет число кадров из GetCurrentFPS (зовётся каждый кадр, до гейта модалки — ПАУЗА видна).
	void UpdateFpsText();

	// Подсветка+пульсация кнопки БЕГ при включённом беге (Блок D). Зовётся каждый кадр вне модалок.
	void UpdateSprintVisual(float DeltaTime);

	// Обычный цвет кнопки БЕГ: заданный Ринатом полем или снятый с кнопки в дизайнере.
	FLinearColor GetSprintIdleColor() const;

	// Мигание кнопки ПЕРЕЗАРЯДКА при малом магазине (директива владельца 08-29). Зовётся
	// каждый кадр вне модалок, тем же приёмом, что UpdateSprintVisual.
	void UpdateReloadVisual(float DeltaTime);

	// Обычный цвет кнопки ПЕРЕЗАРЯДКА: заданный полем или снятый с кнопки в дизайнере.
	FLinearColor GetReloadIdleColor() const;

	// Мигание кнопки СУМКА после подарка (см. StartInventoryAttentionBlink). Зовётся каждый
	// кадр; bModal — открыто окно: мигание гаснет досрочно, кнопка возвращается к покою.
	void UpdateInventoryAttentionVisual(float DeltaTime, bool bModal);

	// Мигание кнопки СМАРТФОН, пока герой не открыл смартфон с отмеченным районом поиска
	// (состояние — UMapExplorationComponent). Вид мигания — тот же, что у кнопки СУМКА.
	void UpdatePdaAttentionVisual(float DeltaTime);

	// Мигание кнопки смены оружия (см. SetWeaponAttentionBlink). Зовётся каждый кадр;
	// bModal — открыто окно: кнопка возвращается к покою, мигание продолжится после него.
	void UpdateWeaponAttentionVisual(float DeltaTime, bool bModal);

	// Сверяет оружие пешки контроллера с показанным и применяет смену (текстура+видимость).
	// bForceHide: модальное окно открыто — иконка прячется вместе с боевой группой.
	void UpdateWeaponIcon(bool bForceHide);

	// Кнопка НОЖ видна только с огнестрелом в руках и вне окон (bForceHide — окно открыто).
	void UpdateMeleeButton(bool bForceHide);

	// Видимость кнопки НОЖ «как в дизайнере», снятая при первом обновлении, и её текущее
	// состояние (-1 — ещё не считалось, 0 — спрятана, 1 — показана).
	ESlateVisibility MeleeButtonShownVisibility = ESlateVisibility::Visible;
	int8 MeleeButtonState = -1;

	// Оружие, чей значок сейчас показан (у каждого ствола значок свой).
	TWeakObjectPtr<const AMasterWeapon> IconWeapon;

	// Сабсистема Enhanced Input локального игрока (null, если игрока нет).
	UEnhancedInputLocalPlayerSubsystem* GetInputSubsystem() const;

	// Корень кодового дерева (в WBP-режиме null — корень там строит Ринат).
	UPROPERTY()
	TObjectPtr<UCanvasPanel> RootCanvas;

	// Боевая группа: корневые виджеты элементов, прячущихся при модальном окне.
	UPROPERTY()
	TArray<TObjectPtr<UWidget>> CombatGroupWidgets;

	// Видимость каждого кубика боевой группы в «показанном» состоянии (параллелен
	// CombatGroupWidgets): у WBP-кубиков восстанавливаем выставленное Ринатом, не жёсткое Visible.
	TArray<ESlateVisibility> CombatGroupShownVisibility;

	UPROPERTY()
	TObjectPtr<AContrarySurvivorPlayerController> OwnerPC;

	// Экшены контроллера (те же, что у клавиатуры/мыши) — цели инжекции.
	UPROPERTY()
	TObjectPtr<const UInputAction> MoveActionRef;

	UPROPERTY()
	TObjectPtr<const UInputAction> FireActionRef;

	UPROPERTY()
	TObjectPtr<const UInputAction> ReloadActionRef;

	UPROPERTY()
	TObjectPtr<const UInputAction> SprintActionRef;

	FTouchControlsConfig Config;

	// true = дерево пришло из WBP (Ринат), false = построено кодом. Ставится в NativeOnInitialized.
	bool bDesignerTree = false;

	// Цвет кнопки БЕГ в покое, снятый при создании виджета: белый у кодового дерева, у WBP —
	// тот, что выставил Ринат в дизайнере. Используется, пока bUseCustomSprintIdleColor выключен
	// (см. GetSprintIdleColor): кнопка возвращается к нему, когда бег выключается.
	FLinearColor SprintIdleColor = FLinearColor::White;

	// Цвет кнопки ПЕРЕЗАРЯДКА в покое, снятый при создании виджета — тот же приём, что
	// SprintIdleColor выше. Используется, пока bUseCustomReloadIdleColor выключен (см.
	// GetReloadIdleColor): кнопка возвращается к нему, когда мигание гаснет.
	FLinearColor ReloadIdleColor = FLinearColor::White;

	bool bStickActive = false;
	int32 StickPointerIndex = INDEX_NONE;              // какой палец/кнопка держит стик
	// Палец, у которого стик отобрал CancelHeldPointerInput: он ещё на экране, подложка его
	// захватила — при отпускании захват снимаем (иначе стик ждал бы этот палец).
	int32 CancelledStickPointerIndex = INDEX_NONE;
	FVector2D StickVector = FVector2D::ZeroVector;     // нормализованный вектор [-1..1] (X вправо, Y вперёд)

	// Кэш загруженных текстур иконки (LoadSynchronous один раз на смену оружия).
	UPROPERTY()
	TObjectPtr<UTexture2D> ResolvedPistolIcon;

	UPROPERTY()
	TObjectPtr<UTexture2D> ResolvedKnifeIcon;

	EWeaponIconState WeaponIconState = EWeaponIconState::Unknown;

	bool bFireHeld = false;      // кнопка ОГОНЬ зажата -> инжекция IA_Fire каждый кадр (автоогонь)
	bool bSprintOn = false;      // бег активен (переключатель или удержание) -> инжекция IA_Sprint
	bool bReloadQueued = false;  // одноразовая инжекция IA_Reload на следующем кадре
	bool bCombatGroupVisible = true; // текущее состояние боевой группы (чтобы не дёргать каждый кадр)

	// --- Пульсация кнопки БЕГ (Блок D) ---
	float SprintPulseTime = 0.0f;      // накопитель фазы синуса пульсации
	bool bSprintVisualActive = false;  // сейчас показана подсветка бега (для сброса к покою один раз)

	// --- Мигание кнопки ПЕРЕЗАРЯДКА при малом магазине (директива владельца 08-29) ---
	float ReloadBlinkTime = 0.0f;      // накопитель фазы синуса мигания
	bool bReloadVisualActive = false;  // сейчас показано мигание (для сброса к покою один раз)

	// --- Мигание кнопки СУМКА после подарка (06.10.2026) ---
	float InventoryBlinkRemaining = 0.0f; // сколько секунд мигания осталось (0 — не мигает)
	float InventoryBlinkTime = 0.0f;      // накопитель фазы синуса мигания
	bool bInventoryVisualActive = false;  // цвет кнопки сейчас подменён миганием
	FLinearColor InventoryIdleColor = FLinearColor::White; // цвет кнопки, снятый перед миганием

	// --- Мигание кнопки СМАРТФОН при отмеченном районе поиска (11.10.2026) ---
	float PdaBlinkTime = 0.0f;       // накопитель фазы синуса мигания
	bool bPdaVisualActive = false;   // цвет кнопки сейчас подменён миганием
	FLinearColor PdaIdleColor = FLinearColor::White; // цвет кнопки, снятый перед миганием

	// --- Мигание кнопки смены оружия (11.10.2026) ---
	bool bWeaponAttentionBlink = false;   // мигание заказано контроллером
	float WeaponBlinkTime = 0.0f;         // накопитель фазы синуса мигания
	bool bWeaponVisualActive = false;     // цвет кнопки сейчас подменён миганием
	FLinearColor WeaponIdleColor = FLinearColor::White; // цвет кнопки, снятый перед миганием
};

// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Engine/TimerHandle.h"
#include "StatsComponent.generated.h"

class USoundBase;

// --- Делегаты для привязки HUD/реакций (ADR-015: делегаты на изменение статов) ---

// Срабатывает при любом изменении здоровья. NewHealth — текущее, MaxHealth — максимум.
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnHealthChanged, float, NewHealth, float, MaxHealth);

// Срабатывает один раз при переходе здоровья в 0.
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnDeath);

// Изменение голода. NewHunger — текущее, MaxValue — максимум (для HUD).
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnHungerChanged, float, NewHunger, float, MaxValue);

// Изменение жажды. NewThirst — текущее, MaxValue — максимум (для HUD).
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnThirstChanged, float, NewThirst, float, MaxValue);

// Изменение денег. NewMoney — текущее значение (для HUD).
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnMoneyChanged, float, NewMoney);

/**
 * Тип операции модификатора стата (ADR-015: структура аддитив/мультипликатив).
 * ЗАДЕЛ: в Фазе 1 не применяется к логике, только хранится. Полноценная система — Фаза 2+.
 */
UENUM(BlueprintType)
enum class EStatModifierOp : uint8
{
	Additive       UMETA(DisplayName = "Additive"),       // прибавка/убавка (например, +20 к MaxHealth)
	Multiplicative UMETA(DisplayName = "Multiplicative")   // множитель (например, x1.2 к MoveSpeed)
};

/**
 * Модификатор одного стата (ЗАДЕЛ под броню/баффы по ADR-015).
 * В Фазе 1 хранится как структура-задел; применение/пересчёт — Фаза 2+.
 */
USTRUCT(BlueprintType)
struct FStatModifier
{
	GENERATED_BODY()

	// Источник модификатора (для удаления при снятии брони и т.п.)
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stats|Modifier")
	FName SourceTag = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stats|Modifier")
	EStatModifierOp Op = EStatModifierOp::Additive;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stats|Modifier")
	float Value = 0.0f;
};

/**
 * Лёгкий кастомный компонент статов (ADR-015: GAS НЕ используем, на float).
 * Фаза 1: Health + смерть. Фаза 2 (GDD §7.3): голод/жажда/деньги, деградация по таймеру,
 * критический порог -> падение HP, методы восстановления (еда/вода).
 * Расширяемость под модификаторы (FStatModifier) сохранена.
 */
UCLASS(ClassGroup = (Stats), meta = (BlueprintSpawnableComponent))
class CONTRARYSURVIVOR_API UStatsComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UStatsComponent();

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// --- Health (активно в Фазе 1) ---

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Stats|Health")
	float MaxHealth = 100.0f;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Stats|Health")
	float Health = 100.0f;

	// Флаг чтобы OnDeath не вызвался дважды
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Stats|Health")
	bool bIsDead = false;

	// --- Выживание (Фаза 2, GDD §7.3) ---

	// Максимум голода/жажды (GDD §7.3: макс 100).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stats|Survival")
	float SurvivalMax = 100.0f;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Stats|Survival")
	float Hunger = 100.0f;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Stats|Survival")
	float Thirst = 100.0f;

	// Деньги. Стартовое значение по GDD §7.6 = 50.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Stats|Survival")
	float Money = 50.0f;

	// Включать ли деградацию голода/жажды по таймеру (для врага — выкл, для игрока — вкл).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stats|Survival")
	bool bEnableSurvivalDegradation = false;

	// --- Тюнинг деградации (GDD §7.3; интервалы обновлены ADR-063) ---

	// Жажда -1 / 16 c (ADR-063 п.1: замедление вдвое, было 8 — новичок не должен умирать
	// от нужды в первые 15 минут; до критики ~21 мин шагом, смерть ~25 мин).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stats|Survival|Tuning")
	float ThirstDrainInterval = 16.0f;

	// Голод -1 / 24 c (ADR-063 п.1: замедление вдвое, было 12; до критики ~32 мин).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stats|Survival|Tuning")
	float HungerDrainInterval = 24.0f;

	// Шаг убыли голода/жажды за тик таймера.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stats|Survival|Tuning")
	float SurvivalDrainStep = 1.0f;

	// DRAFT (#2): множитель расхода голода/жажды, пока владелец спринтит (GetIsSprinting()).
	// Применяется к шагу убыли в TickHunger/ThirstDrain (бОльший декремент при той же
	// каденции таймера = быстрее убывает). Дефолт 1.8 — на тюнинг Рината.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stats|Survival|Tuning", meta = (ClampMin = "1.0"))
	float SprintDrainMultiplier = 1.8f;

	// Критический порог для остальных персонажей с включённым выживанием.
	// У игрока урон начинается строго ниже 3% от максимума шкалы.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stats|Survival|Tuning")
	float CriticalThreshold = 20.0f;

	// От голода: -1 HP / 3 c (период тика урона от голода).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stats|Survival|Tuning")
	float HungerHealthDrainInterval = 3.0f;

	// От жажды: -1 HP / 2 c (период тика урона от жажды).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stats|Survival|Tuning")
	float ThirstHealthDrainInterval = 2.0f;

	// Сколько HP снимается за один критический тик голода/жажды (суммируются, если оба критичны).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stats|Survival|Tuning")
	float CriticalHealthDrainStep = 1.0f;

	// --- Приглушение урона истощения на обучении (ADR-063 п.1). Шкалы голода/жажды убывают
	// как обычно (игрок видит механику), но HP от истощения НЕ падает, пока игрок-новичок не
	// сдал первый квест ИЛИ не наиграл StarvationGraceMinutes суммарно (страховка от вечного
	// бессмертия). Действует ТОЛЬКО на владельце-игроке (см. IsStarvationDamageSuppressed);
	// у врагов деградация выключена вовсе (bEnableSurvivalDegradation). ---

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stats|Survival|Tuning",
		meta = (DisplayName = "Приглушать урон истощения на обучении", DisplayPriority = "1"))
	bool bStarvationGraceEnabled = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stats|Survival|Tuning",
		meta = (ClampMin = "0.0", DisplayName = "Приглушение: минут игры до начала урона", DisplayPriority = "2"))
	float StarvationGraceMinutes = 15.0f;

	// Восстановление едой (+Hunger) — GDD §7.3.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stats|Survival|Tuning")
	float FoodRestoreAmount = 30.0f;

	// Восстановление водой (+Thirst) — GDD §7.3.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stats|Survival|Tuning")
	float WaterRestoreAmount = 40.0f;

	// DRAFT (запрос Рината, Фаза 4): еда дополнительно чуть лечит HP (clamp до MaxHealth).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stats|Survival|Tuning")
	float FoodHealthRestoreAmount = 5.0f;

	// DRAFT (запрос Рината, Фаза 4): вода дополнительно чуть лечит HP (clamp до MaxHealth).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stats|Survival|Tuning")
	float WaterHealthRestoreAmount = 3.0f;

	// --- Авто-реген HP при сытости (Report1 п.10, решение Рината 23.08: «хотя бы на 50
	// процентов сыт и на 50 процентов не хочет пить — хп должны восстанавливаться»;
	// прежние пороги DRAFT Фазы 4 были 80). Настройки крутятся на компоненте Stats
	// в BP игрока, этот раздел. ---

	// Включать ли авто-реген HP (только для игрока; для врага — выкл, как и деградация).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stats|Survival|Regen")
	bool bEnableHealthRegen = true;

	// Реген идёт, только если Hunger >= порога. Порог — по шкале голода (максимум 100),
	// 50 = «хотя бы наполовину сыт» (Ринат, п.10).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stats|Survival|Regen")
	float RegenHungerThreshold = 50.0f;

	// Реген идёт, только если Thirst >= порога (50 = «наполовину не хочет пить»).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stats|Survival|Regen")
	float RegenThirstThreshold = 50.0f;

	// Скорость восстановления: сколько HP за один тик регена…
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stats|Survival|Regen")
	float HealthRegenAmount = 2.0f;

	// …и период тика, c (вместе: «1-3 пункта за 30-50 c»).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stats|Survival|Regen")
	float HealthRegenInterval = 40.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Stats|Movement")
	float MoveSpeed = 600.0f;

	// --- Звук получения урона (Демо) ---
	// Единая точка для игрока и врагов: PlayHurtSound() зовётся из боевого TakeDamage
	// каждого персонажа (НЕ из ApplyDamage — иначе бы звучал и на тик голода/жажды).
	// Дефолт грузится из /Game/Audio/Demo/death_pain_grunts в конструкторе.
	// Ассет — ДЛИННЫЙ файл со многими стонами подряд, поэтому на попадание играется
	// СЛУЧАЙНЫЙ короткий кусок (HurtSoundSliceDuration), а не файл целиком, с анти-спамом
	// HurtSoundMinInterval (фикс «бесконечных охов», Ринат 07-17).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stats|Audio")
	USoundBase* HurtSound;

	// Громкость звука боли. Тюнингуется.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stats|Audio", meta = (ClampMin = "0.0", DisplayPriority = "1"))
	float HurtSoundVolume = 0.6f;

	// Длина проигрываемого куска файла боли, с (примерно один стон). Тюнингуется.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stats|Audio", meta = (ClampMin = "0.1", DisplayPriority = "2"))
	float HurtSoundSliceDuration = 0.7f;

	// Анти-спам: новый стон не раньше, чем через столько секунд после предыдущего
	// (на этом же персонаже). 0 = без ограничения.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stats|Audio", meta = (ClampMin = "0.0", DisplayPriority = "3"))
	float HurtSoundMinInterval = 0.5f;

	// Мировое время старта последнего стона (анти-спам). Рантайм-состояние, не настройка.
	float LastHurtSoundTime = -1.0f;

	// Строка «урон истощения приглушён» уже писалась в журнал (один раз за компонент;
	// mutable — ставится из const-запроса IsStarvationDamageSuppressed). Рантайм-состояние.
	mutable bool bStarvationGraceLogged = false;

	// Задел: список активных модификаторов статов (ADR-015). В Фазе 1 не применяется.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Stats|Modifier")
	TArray<FStatModifier> ActiveModifiers;

public:
	// --- Делегаты ---

	UPROPERTY(BlueprintAssignable, Category = "Stats|Events")
	FOnHealthChanged OnHealthChanged;

	UPROPERTY(BlueprintAssignable, Category = "Stats|Events")
	FOnDeath OnDeath;

	UPROPERTY(BlueprintAssignable, Category = "Stats|Events")
	FOnHungerChanged OnHungerChanged;

	UPROPERTY(BlueprintAssignable, Category = "Stats|Events")
	FOnThirstChanged OnThirstChanged;

	UPROPERTY(BlueprintAssignable, Category = "Stats|Events")
	FOnMoneyChanged OnMoneyChanged;

	// --- API ---

	// Наносит урон (>0). Возвращает фактически снятое здоровье. Триггерит OnHealthChanged и (при 0) OnDeath.
	UFUNCTION(BlueprintCallable, Category = "Stats|Health")
	float ApplyDamage(float DamageAmount);

	// Лечит (>0). Не превышает MaxHealth. Не лечит мёртвых.
	UFUNCTION(BlueprintCallable, Category = "Stats|Health")
	float Heal(float HealAmount);

	// Проигрывает звук получения урона (Демо) в позиции владельца. Зовётся из боевого
	// TakeDamage персонажа (игрок/бандит/волк), чтобы боль звучала только от боя.
	UFUNCTION(BlueprintCallable, Category = "Stats|Audio")
	void PlayHurtSound();

	// Жёстко выставляет здоровье (clamp 0..MaxHealth), пересчитывает bIsDead и бродкастит.
	// В отличие от Heal — работает и на «мёртвом» компоненте (нужно для респауна).
	UFUNCTION(BlueprintCallable, Category = "Stats|Health")
	void SetHealth(float NewHealth);

	UFUNCTION(BlueprintPure, Category = "Stats|Health")
	FORCEINLINE bool IsDead() const { return bIsDead; }

	UFUNCTION(BlueprintPure, Category = "Stats|Health")
	FORCEINLINE float GetHealth() const { return Health; }

	UFUNCTION(BlueprintPure, Category = "Stats|Health")
	FORCEINLINE float GetMaxHealth() const { return MaxHealth; }

	UFUNCTION(BlueprintPure, Category = "Stats|Health")
	float GetHealthPercent() const;

	// Задаёт MaxHealth и при желании выставляет Health в максимум (для инициализации врага).
	UFUNCTION(BlueprintCallable, Category = "Stats|Health")
	void InitHealth(float InMaxHealth, bool bSetToMax = true);

	// Включает/выключает деградацию голода/жажды. Если вызвано в игре (есть World) —
	// сразу запускает/останавливает таймеры. Для игрока ставится в конструкторе.
	UFUNCTION(BlueprintCallable, Category = "Stats|Survival")
	void SetSurvivalDegradationEnabled(bool bEnabled);

	// --- Выживание: геттеры (для HUD/сейва) ---

	UFUNCTION(BlueprintPure, Category = "Stats|Survival")
	FORCEINLINE float GetHunger() const { return Hunger; }

	UFUNCTION(BlueprintPure, Category = "Stats|Survival")
	FORCEINLINE float GetThirst() const { return Thirst; }

	UFUNCTION(BlueprintPure, Category = "Stats|Survival")
	FORCEINLINE float GetMoney() const { return Money; }

	UFUNCTION(BlueprintPure, Category = "Stats|Survival")
	FORCEINLINE float GetSurvivalMax() const { return SurvivalMax; }

	// Урон от истощения сейчас приглушён (ADR-063 п.1: обучение)? Расчёт живой при каждом
	// вызове, без кеша: «Новая игра» обнуляет наигранное время — приглушение честно
	// возвращается новичку; сдача первого квеста и порог времени снимают его навсегда.
	UFUNCTION(BlueprintPure, Category = "Stats|Survival")
	bool IsStarvationDamageSuppressed() const;

	// Голод/жажда в критической зоне — для HUD-индикаторов и логики.
	UFUNCTION(BlueprintPure, Category = "Stats|Survival")
	bool IsHungerCritical() const { return IsSurvivalLevelCritical(Hunger); }

	UFUNCTION(BlueprintPure, Category = "Stats|Survival")
	bool IsThirstCritical() const { return IsSurvivalLevelCritical(Thirst); }

	// Число тиков каждого источника, действительно снявших здоровье. Для вспышек HUD.
	uint32 GetHungerDamageCount() const { return HungerDamageCount; }
	uint32 GetThirstDamageCount() const { return ThirstDamageCount; }

	// --- Выживание: восстановление (задел под предметы, GDD §7.3) ---

	// Еда: +FoodRestoreAmount к голоду (clamp 0..SurvivalMax).
	UFUNCTION(BlueprintCallable, Category = "Stats|Survival")
	void ConsumeFood();

	// Вода: +WaterRestoreAmount к жажде (clamp 0..SurvivalMax).
	UFUNCTION(BlueprintCallable, Category = "Stats|Survival")
	void DrinkWater();

	// Прямое добавление к голоду/жажде (универсально под предметы). Может быть отрицательным.
	UFUNCTION(BlueprintCallable, Category = "Stats|Survival")
	void ModifyHunger(float Delta);

	UFUNCTION(BlueprintCallable, Category = "Stats|Survival")
	void ModifyThirst(float Delta);

	// Жёстко выставляет голод/жажду (clamp 0..SurvivalMax) и бродкастит. По образцу SetHealth —
	// нужно для death-респауна (форс полных значений независимо от сейва).
	UFUNCTION(BlueprintCallable, Category = "Stats|Survival")
	void SetHunger(float NewHunger);

	UFUNCTION(BlueprintCallable, Category = "Stats|Survival")
	void SetThirst(float NewThirst);

	// --- Деньги ---

	// Инициализирует деньги для НОВОГО персонажа (стартовое значение, GDD §7.6 = 50).
	// НЕ для загрузки сейва (для сейва — RestoreState). clamp >=0 + бродкаст HUD.
	UFUNCTION(BlueprintCallable, Category = "Stats|Survival")
	void InitMoney(float StartingAmount);

	UFUNCTION(BlueprintCallable, Category = "Stats|Survival")
	void AddMoney(float Amount);

	// Списывает деньги, если хватает. Возвращает true при успехе.
	UFUNCTION(BlueprintCallable, Category = "Stats|Survival")
	bool SpendMoney(float Amount);

	// --- Сейв/респаун: восстановление состояния (Фаза 2, GDD §7.8) ---

	// Полностью восстанавливает состояние статов из сейва: снимает флаг смерти,
	// выставляет значения и бродкастит делегаты. Перезапускает таймеры деградации.
	UFUNCTION(BlueprintCallable, Category = "Stats|Survival")
	void RestoreState(float InHealth, float InHunger, float InThirst, float InMoney);

	// --- ЗАДЕЛ-API под модификаторы (ADR-015), без сложной системы ---

	// Добавить модификатор в список. В Фазе 1 НЕ пересчитывает статы (только хранит). Расширяемость.
	UFUNCTION(BlueprintCallable, Category = "Stats|Modifier")
	void AddModifier(const FStatModifier& Modifier);

	// Удалить все модификаторы по тегу-источнику (например, при снятии брони).
	UFUNCTION(BlueprintCallable, Category = "Stats|Modifier")
	void RemoveModifiersBySource(FName SourceTag);

private:
	uint32 HungerDamageCount = 0;
	uint32 ThirstDamageCount = 0;
	bool IsSurvivalLevelCritical(float Level) const;

	// --- Таймеры деградации (запускаются в BeginPlay, если bEnableSurvivalDegradation) ---
	FTimerHandle ThirstDrainTimer;
	FTimerHandle HungerDrainTimer;
	FTimerHandle HungerHealthTimer;
	FTimerHandle ThirstHealthTimer;
	// Авто-реген HP при сытости (DRAFT, Фаза 4). Логически независим от деградации.
	FTimerHandle HealthRegenTimer;

	// Запуск/останов таймеров деградации.
	void StartSurvivalTimers();
	void StopSurvivalTimers();

	// Колбэки таймеров.
	void TickThirstDrain();
	void TickHungerDrain();
	void TickHungerHealthDrain();
	void TickThirstHealthDrain();
	// Колбэк авто-регена HP: лечит, только если сыт И не испытывает жажды И HP < Max И жив.
	void TickHealthRegen();
};

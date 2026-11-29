#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "ContrarySurvivor/Actors/MasterEnemyBase.h"
#include "ContrarySurvivor/Characters/PlayerCharacter.h"
#include "ContrarySurvivor/Characters/WolfCharacter.h"
#include "ContrarySurvivor/Controllers/ContrarySurvivorPlayerController.h"
#include "ContrarySurvivor/Controllers/EnemyAIController.h"
#include "ContrarySurvivor/Controllers/WolfAIController.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"

static constexpr EAutomationTestFlags PublisherPolishFlags =
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter;

// Мир намеренно не начинает игру: нет загрузки/записи сохранений, автоспавна и AI tick.
namespace PublisherPolishTests
{
	struct FWorldScope
	{
		UWorld* World = nullptr;
		FWorldScope()
		{
			if (GEngine)
			{
				World = UWorld::CreateWorld(EWorldType::Game, false);
				if (World) GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
			}
		}
		~FWorldScope()
		{
			if (World && GEngine)
			{
				GEngine->DestroyWorldContext(World);
				World->DestroyWorld(false);
			}
		}
		template <typename T> T* Spawn()
		{
			if (!World) return nullptr;
			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			return World->SpawnActor<T>(T::StaticClass(), FVector(0, 0, 500), FRotator::ZeroRotator, Params);
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPublisherMovementInputTest,
	"ContrarySurvivor.PublisherPolish.MovementInput", PublisherPolishFlags)

bool FPublisherMovementInputTest::RunTest(const FString& Parameters)
{
	using PC = AContrarySurvivorPlayerController;
	const FVector Up = PC::BuildMovementInput(FVector2D(0, 1), 90);
	const FVector Right = PC::BuildMovementInput(FVector2D(1, 0), 90);
	TestTrue(TEXT("Вверх по экрану сохраняет исходный мировой базис"), Up.Equals(FVector(0, 1, 0), 0.0001));
	TestTrue(TEXT("Вправо перпендикулярно движению вверх"), Right.Equals(FVector(-1, 0, 0), 0.0001));
	TestEqual(TEXT("Диагональ не даёт прибавку скорости"), PC::BuildMovementInput(FVector2D(1, 1), 90).Size(), 1.0, 0.0001);
	TestEqual(TEXT("Малый аналоговый ввод не превращается в полный ход"), PC::BuildMovementInput(FVector2D(0, 0.2), 90).Size(), 0.2, 0.0001);
	TestTrue(TEXT("Отпуск пальца немедленно даёт нулевой ввод"), PC::BuildMovementInput(FVector2D::ZeroVector, 90).IsZero());
	TestTrue(TEXT("Смена направления не смешивает прошлый вектор"), PC::BuildMovementInput(FVector2D(0, -1), 90).Equals(-Up, 0.0001));
	TestTrue(TEXT("После повторного отпускания движения нет"), PC::BuildMovementInput(FVector2D::ZeroVector, 90).IsZero());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPublisherMovementProfileTest,
	"ContrarySurvivor.PublisherPolish.MovementProfile", PublisherPolishFlags)

bool FPublisherMovementProfileTest::RunTest(const FString& Parameters)
{
	PublisherPolishTests::FWorldScope Scope;
	APlayerCharacter* Player = Scope.Spawn<APlayerCharacter>();
	if (!TestNotNull(TEXT("Игрок создан без BeginPlay и записи сейва"), Player)) return false;
	UCharacterMovementComponent* Move = Player->GetCharacterMovement();
	if (!TestNotNull(TEXT("Компонент движения существует"), Move)) return false;
	Move->MaxWalkSpeed = 731.0f;
	Move->bOrientRotationToMovement = true;
	Player->ApplyMovementResponseSettings();
	TestEqual(TEXT("Быстрый разгон"), Move->MaxAcceleration, 8192.0f);
	TestEqual(TEXT("Быстрая остановка"), Move->BrakingDecelerationWalking, 8192.0f);
	TestEqual(TEXT("Ускоренный поворот"), Move->RotationRate.Yaw, 1080.0);
	TestEqual(TEXT("Скорость, заданная BP/спринтом, сохранена"), Move->MaxWalkSpeed, 731.0f);
	TestTrue(TEXT("Ориентация при ходьбе сохранена"), Move->bOrientRotationToMovement);
	Move->bOrientRotationToMovement = false;
	Player->ApplyMovementResponseSettings();
	TestFalse(TEXT("Профиль не включает ориентацию поверх боевого прицеливания"), Move->bOrientRotationToMovement);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPublisherFirstEncounterScopeTest,
	"ContrarySurvivor.PublisherPolish.FirstEncounterScope", PublisherPolishFlags)

bool FPublisherFirstEncounterScopeTest::RunTest(const FString& Parameters)
{
	TestTrue(TEXT("Первое логово подходит"), AMasterEnemyBase::IsFirstStoryEncounter(TEXT("WolfDen"), 1, 0));
	TestTrue(TEXT("Первая база бандитов подходит"), AMasterEnemyBase::IsFirstStoryEncounter(TEXT("BanditBase"), 1, 0));
	TestFalse(TEXT("Поздняя ступень волков не меняется"), AMasterEnemyBase::IsFirstStoryEncounter(TEXT("WolfDen"), 2, 1));
	TestFalse(TEXT("Повтор первого задания после зачистки не получает скидку заново"), AMasterEnemyBase::IsFirstStoryEncounter(TEXT("BanditBase"), 1, 1));
	TestFalse(TEXT("Другие базы не меняются"), AMasterEnemyBase::IsFirstStoryEncounter(TEXT("OtherBase"), 1, 0));
	TestFalse(TEXT("Без сюжетного маркера изменений нет"), AMasterEnemyBase::IsFirstStoryEncounter(NAME_None, 1, 0));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPublisherFirstEncounterMultipliersTest,
	"ContrarySurvivor.PublisherPolish.FirstEncounterMultipliers", PublisherPolishFlags)

bool FPublisherFirstEncounterMultipliersTest::RunTest(const FString& Parameters)
{
	PublisherPolishTests::FWorldScope Scope;
	AWolfCharacter* Wolf = Scope.Spawn<AWolfCharacter>();
	AWolfAIController* WolfAI = Scope.Spawn<AWolfAIController>();
	AEnemyAIController* BanditAI = Scope.Spawn<AEnemyAIController>();
	if (!TestNotNull(TEXT("Волк создан"), Wolf) || !TestNotNull(TEXT("Контроллер укусов создан"), WolfAI)
		|| !TestNotNull(TEXT("Контроллер стрельбы создан"), BanditAI)) return false;
	const float PreviousSpeed = Wolf->GetChaseSpeedForFirstFight(false);
	Wolf->SetEncounterSpeedMultiplier(0.65f);
	TestEqual(TEXT("Скорость снижена на 35% относительно прежнего первого боя"), Wolf->GetChaseSpeedForFirstFight(false), PreviousSpeed * 0.65f, 0.001f);
	Wolf->SetEncounterSpeedMultiplier(0.65f);
	TestEqual(TEXT("Повторное назначение скорости не накапливает снижение"), Wolf->GetChaseSpeedForFirstFight(false), PreviousSpeed * 0.65f, 0.001f);
	Wolf->SetEncounterSpeedMultiplier(1.0f);
	TestEqual(TEXT("У позднего волка сохраняется прежняя скорость"), Wolf->GetChaseSpeedForFirstFight(false), PreviousSpeed, 0.001f);
	const float PreviousBite = WolfAI->GetEffectiveMeleeDamage();
	WolfAI->SetEncounterDamageMultipliers(0.8f, 1.0f);
	TestEqual(TEXT("Каждый укус снижен на 20%"), WolfAI->GetEffectiveMeleeDamage(), PreviousBite * 0.8f, 0.001f);
	WolfAI->SetEncounterDamageMultipliers(0.8f, 1.0f);
	TestEqual(TEXT("Назначение укуса не накапливается"), WolfAI->GetEffectiveMeleeDamage(), PreviousBite * 0.8f, 0.001f);
	const float PreviousShot = BanditAI->GetEffectiveRangedDamage();
	const float PreviousMelee = BanditAI->GetEffectiveMeleeDamage();
	BanditAI->SetEncounterDamageMultipliers(1.0f, 0.6f);
	TestEqual(TEXT("Выстрел бандита наносит 60% базового урона"), BanditAI->GetEffectiveRangedDamage(), PreviousShot * 0.6f, 0.001f);
	TestEqual(TEXT("Ближний удар бандита не изменён"), BanditAI->GetEffectiveMeleeDamage(), PreviousMelee, 0.001f);
	BanditAI->ApplyCombatOverride(25.0f, 30.0f, 1.0f);
	TestEqual(TEXT("Особые исходные значения BP учитываются без постоянного изменения"), BanditAI->GetEffectiveRangedDamage(), 18.0f, 0.001f);
	BanditAI->SetEncounterDamageMultipliers(1.0f, 1.0f);
	TestEqual(TEXT("Поздний бандит сохраняет исходный урон"), BanditAI->GetEffectiveRangedDamage(), 30.0f, 0.001f);
	return true;
}

#endif

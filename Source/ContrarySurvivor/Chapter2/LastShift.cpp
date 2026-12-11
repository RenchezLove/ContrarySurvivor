#include "ContrarySurvivor/Chapter2/LastShift.h"
#include "ContrarySurvivor/Chapter2/Chapter2Rules.h"

namespace LastShift
{
	FQuest MakeQuest()
	{
		FQuest Quest;
		Quest.QuestId = QuestId;
		Quest.Title = NSLOCTEXT("LastShift", "Title", "Последняя смена");
		Quest.Description = NSLOCTEXT("LastShift", "Description", "Вера узнала на фотографии старую насосную. Со склада там пропали три ящика с образцами. Я вернулся узнать, кто их забрал. Нужно прослушать запись переговоров. Насосная западнее базы бандитов, к северу от волчьего логова.");
		Quest.Kind = EQuestKind::Main;
		Quest.Type = EQuestType::Deliver;
		Quest.KillTargetTag = Generator;
		Quest.TargetCount = 1;
		Quest.RequiredItemCount = 0;
		Quest.GiverNpcTag = Chapter2Ids::VeraTag;
		Quest.MapMarkerTag = Generator;
		Quest.TurnInNpcTag = Radio;
		Quest.KillObjectiveLabel = NSLOCTEXT("LastShift", "PowerObjective", "Включить резервное питание на насосной");
		Quest.ObjectiveFormatOverride = Quest.KillObjectiveLabel;
		Quest.TurnInHintText = NSLOCTEXT("LastShift", "RadioObjective", "Прослушать последнюю запись в радиоузле");
		Quest.RewardMoney = 0.f;
		return Quest;
	}

	FQuest MakeInvitation()
	{
		FQuest Quest = MakeQuest();
		Quest.QuestId = Invitation;
		Quest.Title = NSLOCTEXT("LastShift", "Invitation", "Расспросить Веру о фотографии");
		Quest.Description = Quest.Title;
		Quest.KillObjectiveLabel = Quest.Title;
		Quest.ObjectiveFormatOverride = Quest.Title;
		Quest.KillTargetTag = Invitation;
		Quest.MapMarkerTag = Chapter2Ids::VeraTag;
		Quest.TurnInNpcTag = Chapter2Ids::VeraTag;
		Quest.TurnInHintText = FText::GetEmpty();
		return Quest;
	}

	FText StartupObjective(int32 Seconds)
	{
		return FText::Format(NSLOCTEXT("LastShift", "StartingGenerator", "Запуск генератора — {0} с"), FText::AsNumber(Seconds));
	}

	FText ActionText(bool bRadio)
	{
		return bRadio ? NSLOCTEXT("LastShift", "RadioAction", "Прослушать запись")
			: NSLOCTEXT("LastShift", "PowerAction", "Включить резервное питание");
	}

	FText Transmission()
	{
		return NSLOCTEXT("LastShift", "Transmission", "«Вера вышла из низины. Третий ящик оставил под настилом у старой переправы. Если не вернусь, ищите там».\n\nЯ узнал свой голос.");
	}
}

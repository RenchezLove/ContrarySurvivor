#include "ContrarySurvivor/Chapter2/LastShift.h"
#include "ContrarySurvivor/Chapter2/Chapter2Rules.h"

namespace LastShift
{
	FQuest MakeQuest()
	{
		FQuest Quest;
		Quest.QuestId = QuestId;
		Quest.Title = NSLOCTEXT("LastShift", "Title", "Последняя смена");
		Quest.Description = NSLOCTEXT("LastShift", "Description", "Со склада лаборатории Веры пропали три ящика с образцами. Сыч вернулся на насосную узнать, кто их забрал, и исчез. В дежурном радиоузле мог сохраниться его последний сеанс связи. Насосная стоит западнее базы бандитов, к северу от волчьего логова.");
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

	FText ActionText(bool bRadio)
	{
		return bRadio ? NSLOCTEXT("LastShift", "RadioAction", "Прослушать запись")
			: NSLOCTEXT("LastShift", "PowerAction", "Включить резервное питание");
	}

	FText Transmission()
	{
		return NSLOCTEXT("LastShift", "Transmission", "«Это Сыч. Вера вышла из низины. Третий ящик оставил под настилом у старой переправы. Если не вернусь, ищите там».\n\nЯ узнал свой голос.");
	}
}

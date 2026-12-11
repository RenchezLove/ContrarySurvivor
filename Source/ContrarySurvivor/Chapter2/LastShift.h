#pragma once

#include "ContrarySurvivor/Components/QuestComponent.h"

namespace LastShift
{
	inline const FName QuestId(TEXT("LastShift"));
	inline const FName Invitation(TEXT("LastShiftTalkToVera"));
	inline const FName Generator(TEXT("MarevoPumpGenerator"));
	inline const FName Radio(TEXT("MarevoPumpRadio"));
	inline const FName RoadHazard(TEXT("MarevoPumpRoadHazard"));
	inline const FName Recording(TEXT("SychRadioRecording"));

	FQuest MakeQuest();
	FQuest MakeInvitation();
	FText Transmission();
	FText ActionText(bool bRadio);
	inline constexpr float StartupDuration = 7.f;
	FText StartupObjective(int32 Seconds);
}

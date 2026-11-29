#pragma once

#include "CoreMinimal.h"
#include "Styling/SlateTypes.h"

class UUserWidget;

// Original, programmatically drawn field-equipment UI. Geometry, text content and
// semantic warning/health/rarity colours remain owned by their existing widgets.
namespace ContraryPostapoUI
{
    CONTRARYSURVIVOR_API FLinearColor TextColor();
    CONTRARYSURVIVOR_API FLinearColor AccentColor();
    CONTRARYSURVIVOR_API FLinearColor MutedColor();
    CONTRARYSURVIVOR_API FButtonStyle ButtonStyle(bool bTouch = false);
    CONTRARYSURVIVOR_API void Apply(UUserWidget* Screen, bool bTouch = false);
}

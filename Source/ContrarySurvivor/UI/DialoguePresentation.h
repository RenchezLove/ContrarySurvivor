#pragma once
#include "CoreMinimal.h"
namespace ContraryDialogue
{
    CONTRARYSURVIVOR_API FString WithShortDashes(FString Text);
    CONTRARYSURVIVOR_API FText WithShortDashes(const FText& Text);
    CONTRARYSURVIVOR_API FString Compact(const FString& Source);
    CONTRARYSURVIVOR_API TArray<FString> Pages(const FString& Source);
}

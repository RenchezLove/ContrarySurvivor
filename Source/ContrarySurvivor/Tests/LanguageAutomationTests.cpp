#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "ContrarySurvivor/UI/GameLanguage.h"
#include "HAL/FileManager.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMarevoLanguageRouting, "ContrarySurvivor.Localization.SystemAndOverride",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FMarevoLanguageRouting::RunTest(const FString& Parameters)
{
    TestEqual(TEXT("Russian device"), UGameLanguage::Resolve(TEXT("auto"), TEXT("ru-RU")), FString(TEXT("ru")));
    TestEqual(TEXT("Chinese device"), UGameLanguage::Resolve(TEXT("auto"), TEXT("zh_TW")), FString(TEXT("zh-Hans")));
    TestEqual(TEXT("Other device"), UGameLanguage::Resolve(TEXT("auto"), TEXT("es-ES")), FString(TEXT("en")));
    TestEqual(TEXT("Invalid preference"), UGameLanguage::Resolve(TEXT("broken"), TEXT("zh-HK")), FString(TEXT("zh-Hans")));
    TestEqual(TEXT("Manual English on Russian device"), UGameLanguage::Resolve(TEXT("en"), TEXT("ru")), FString(TEXT("en")));
    TestEqual(TEXT("Manual Russian on Chinese device"), UGameLanguage::Resolve(TEXT("ru"), TEXT("zh")), FString(TEXT("ru")));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMarevoLanguagePersistence, "ContrarySurvivor.Localization.SavesSelectedLanguage",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FMarevoLanguagePersistence::RunTest(const FString& Parameters)
{
    const FString OriginalChoice = UGameLanguage::Preference();
    const FString File = FPaths::CreateTempFilename(*FPaths::ProjectSavedDir(), TEXT("MarevoLanguage"), TEXT(".ini"));
    {
        TGuardValue<FString> Guard(GGameUserSettingsIni, File);
        // File is unique to this test. Never read or overwrite the player's settings.
        FFileHelper::SaveStringToFile(TEXT("[Marevo.Language]\nPreference=auto\n"), *File);
        GConfig->LoadFile(File);
        TestEqual(TEXT("Fresh install follows device"), UGameLanguage::Preference(), FString(TEXT("auto")));
        UGameLanguage::Select(TEXT("zh-Hans"));
        FString Contents;
        FFileHelper::LoadFileToString(Contents, *File);
        TestTrue(TEXT("Saved in a real file"), Contents.Contains(TEXT("Preference=zh-Hans")));
        GConfig->UnloadFile(File);
        GConfig->LoadFile(File);
        TestEqual(TEXT("Reloaded choice"), UGameLanguage::Preference(), FString(TEXT("zh-Hans")));
        UGameLanguage::Select(TEXT("auto"));
        TestEqual(TEXT("Automatic selection is available again"), UGameLanguage::Preference(), FString(TEXT("auto")));
        UGameLanguage::Select(OriginalChoice);
        GConfig->UnloadFile(File);
    }
    IFileManager::Get().Delete(*File);
    return true;
}

#endif

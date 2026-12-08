#include "ContrarySurvivor/UI/GameLanguage.h"
#include "Blueprint/WidgetTree.h"
#include "Brushes/SlateColorBrush.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/VerticalBox.h"
#include "HAL/PlatformMisc.h"
#include "Engine/Font.h"
#include "Fonts/FontCache.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/SlateRenderer.h"
#include "Internationalization/Internationalization.h"
#include "Internationalization/TextLocalizationManager.h"
#include "Misc/ConfigCacheIni.h"
#include "Styling/CoreStyle.h"

namespace
{
    const TCHAR* Section = TEXT("Marevo.Language");
    // Endonyms keep the selector usable after choosing an unfamiliar language.
    const TCHAR* const MenuOptions[] = { TEXT("Language / Язык / 语言 · Auto"), TEXT("Язык · Русский"), TEXT("Language · English"), TEXT("语言 · 简体中文") };
    const TCHAR* const Codes[] = { TEXT("auto"), TEXT("ru"), TEXT("en"), TEXT("zh-Hans") };
}

FString UGameLanguage::Resolve(const FString& Choice, const FString& SystemLanguage)
{
    if (Choice == TEXT("en") || Choice == TEXT("ru") || Choice == TEXT("zh-Hans"))
        return Choice;
    FString Tag = SystemLanguage.ToLower().Replace(TEXT("_"), TEXT("-"));
    if (Tag == TEXT("ru") || Tag.StartsWith(TEXT("ru-"))) return TEXT("ru");
    if (Tag == TEXT("zh") || Tag.StartsWith(TEXT("zh-"))) return TEXT("zh-Hans");
    return TEXT("en");
}

FString UGameLanguage::Preference()
{
    FString Value;
    GConfig->GetString(Section, TEXT("Preference"), Value, GGameUserSettingsIni);
    for (const TCHAR* Code : Codes)
        if (Value == Code) return Value;
    return TEXT("auto");
}

FSimpleMulticastDelegate UGameLanguage::OnChanged;

FString UGameLanguage::Current()
{
    return Resolve(Preference(), FPlatformMisc::GetDefaultLanguage());
}

void UGameLanguage::Apply(const FString& Choice)
{
    const FString Language = Resolve(Choice, FPlatformMisc::GetDefaultLanguage());
#if WITH_EDITOR
    if (GIsEditor)
    {
        FTextLocalizationManager::Get().EnableGameLocalizationPreview(Language);
        return;
    }
#endif
    FInternationalization::Get().SetCurrentLanguageAndLocale(Language);
}

void UGameLanguage::Initialize(FSubsystemCollectionBase& Collection)
{
    Super::Initialize(Collection);
    // Designer widgets use a custom typeface containing only Latin and Cyrillic. Share
    // Slate's shipped CJK face, keeping the designer's typeface for its supported glyphs.
    MenuFont = LoadObject<UFont>(nullptr, TEXT("/Game/UI/Theme/Marevo/Fonts/F_MarevoText.F_MarevoText"));
    if (MenuFont)
    {
        MenuFont->CompositeFont.FallbackTypeface = FCoreStyle::GetDefaultFont()->FallbackTypeface;
        if (FSlateApplication::IsInitialized() && FSlateApplication::Get().GetRenderer())
            FSlateApplication::Get().GetRenderer()->GetFontCache()->FlushCompositeFont(MenuFont->CompositeFont);
    }
    Apply(Preference());
}

void UGameLanguage::Select(const FString& Choice)
{
    for (const TCHAR* Code : Codes)
    {
        if (Choice == Code)
        {
            Apply(Choice);
            GConfig->SetString(Section, TEXT("Preference"), Code, GGameUserSettingsIni);
            GConfig->Flush(false, GGameUserSettingsIni);
            OnChanged.Broadcast();
            return;
        }
    }
}

UMenuLanguagePicker::UMenuLanguagePicker(const FObjectInitializer& Initializer)
    : Super(Initializer)
{
    InitFont(FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), 18));
    InitForegroundColor(FSlateColor(FLinearColor::White));
    const FSlateColorBrush Background(FLinearColor(0.045f, 0.035f, 0.025f));
    const FSlateColorBrush Selected(FLinearColor(0.22f, 0.145f, 0.055f));
    FComboBoxStyle Menu = GetWidgetStyle();
    Menu.SetMenuRowPadding(FMargin(12.f, 12.f));
    Menu.ComboButtonStyle.SetMenuBorderBrush(Background);
    Menu.ComboButtonStyle.ButtonStyle.SetNormal(Background).SetHovered(Selected).SetPressed(Selected);
    SetWidgetStyle(Menu);
    FTableRowStyle Rows = GetItemStyle();
    Rows.SetEvenRowBackgroundBrush(Background).SetOddRowBackgroundBrush(Background);
    Rows.SetActiveBrush(Selected).SetInactiveBrush(Selected);
    Rows.SetActiveHoveredBrush(Selected).SetInactiveHoveredBrush(Selected);
    Rows.SetEvenRowBackgroundHoveredBrush(Selected).SetOddRowBackgroundHoveredBrush(Selected);
    Rows.SetTextColor(FLinearColor::White).SetSelectedTextColor(FLinearColor::White);
    SetItemStyle(Rows);
}

void UMenuLanguagePicker::Attach(UWidgetTree* Tree)
{
    if (!Tree || !Tree->RootWidget || Tree->FindWidget(TEXT("MenuLanguagePicker"))) return;
    auto* Picker = Tree->ConstructWidget<UMenuLanguagePicker>(StaticClass(), TEXT("MenuLanguagePicker"));
    auto* Canvas = Cast<UCanvasPanel>(Tree->RootWidget);
    if (Canvas)
    {
        UCanvasPanelSlot* Slot = Canvas->AddChildToCanvas(Picker);
        Slot->SetAnchors(FAnchors(0.f, 0.f));
        Slot->SetOffsets(FMargin(36.f, 24.f, 288.f, 54.f));
        Slot->SetZOrder(20);
    }
    else if (auto* Column = Cast<UVerticalBox>(Tree->RootWidget))
        Column->AddChild(Picker);
    else
        return;

    const FString Current = UGameLanguage::Preference();
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(MenuOptions); ++Index)
    {
        Picker->AddOption(MenuOptions[Index]);
        if (Current == Codes[Index]) Picker->SetSelectedOption(MenuOptions[Index]);
    }
    Picker->OnSelectionChanged.AddDynamic(Picker, &UMenuLanguagePicker::SelectLanguage);
}

void UMenuLanguagePicker::SelectLanguage(FString Option, ESelectInfo::Type Reason)
{
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(MenuOptions); ++Index)
        if (Option == MenuOptions[Index])
        {
            UGameLanguage::Select(Codes[Index]);
            return;
        }
}

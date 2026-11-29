#include "ContrarySurvivor/UI/PostapoUITheme.h"
#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Image.h"
#include "Components/TextBlock.h"
#include "Engine/Texture2D.h"
#include "Styling/CoreStyle.h"

namespace ContraryPostapoUI
{
    FLinearColor TextColor() { return FLinearColor::FromSRGBColor(FColor(216, 213, 197)); }
    FLinearColor AccentColor() { return FLinearColor::FromSRGBColor(FColor(183, 139, 67)); }
    FLinearColor MutedColor() { return FLinearColor::FromSRGBColor(FColor(148, 154, 137)); }

    static UTexture2D* Texture(const FString& Name)
    {
        const FString Path = FString::Printf(TEXT("/Game/UI/Postapo/%s.%s"), *Name, *Name);
        return LoadObject<UTexture2D>(nullptr, *Path);
    }

    static FSlateBrush Brush(const TCHAR* Name, const FMargin& Margin, bool bSlice = true)
    {
        FSlateBrush Result;
        if (UTexture2D* Image = Texture(Name))
        {
            Result.SetResourceObject(Image);
            Result.ImageSize = FVector2D(Image->GetSizeX(), Image->GetSizeY());
            Result.DrawAs = bSlice ? ESlateBrushDrawType::Box : ESlateBrushDrawType::Image;
            Result.Margin = Margin;
            Result.TintColor = FSlateColor(FLinearColor::White);
        }
        else
        {
            Result.DrawAs = ESlateBrushDrawType::Box;
            Result.TintColor = FSlateColor(FLinearColor::FromSRGBColor(FColor(53, 60, 46)));
        }
        return Result;
    }

    FButtonStyle ButtonStyle(bool bTouch)
    {
        FButtonStyle Style;
        if (bTouch)
        {
            Style.Normal = Brush(TEXT("T_UI_TouchNormal"), FMargin(0), false);
            Style.Hovered = Brush(TEXT("T_UI_TouchPressed"), FMargin(0), false);
            Style.Pressed = Style.Hovered;
            Style.Disabled = Style.Normal;
            Style.Disabled.TintColor = FSlateColor(FLinearColor(0.45f, 0.45f, 0.45f, 0.6f));
        }
        else
        {
            const FMargin Margin(0.09375f, 0.25f, 0.09375f, 0.25f);
            Style.Normal = Brush(TEXT("T_UI_ButtonNormal"), Margin);
            Style.Hovered = Brush(TEXT("T_UI_ButtonHover"), Margin);
            Style.Pressed = Brush(TEXT("T_UI_ButtonPressed"), Margin);
            Style.Disabled = Brush(TEXT("T_UI_ButtonDisabled"), Margin);
        }
        Style.NormalPadding = FMargin(0);
        Style.PressedPadding = FMargin(0);
        return Style;
    }

    static const TCHAR* IconForName(const FString& Name)
    {
        // Exact visual widget names only. Item/map/photo images are never replaced.
        static const TMap<FString, FString> Icons = {
            {TEXT("FireIcon"), TEXT("Fire")}, {TEXT("FireImage"), TEXT("Fire")},
            {TEXT("ReloadIcon"), TEXT("Reload")}, {TEXT("ReloadImage"), TEXT("Reload")},
            {TEXT("InteractIcon"), TEXT("Interact")}, {TEXT("SprintIcon"), TEXT("Sprint")},
            {TEXT("WeaponIcon"), TEXT("Weapon")}, {TEXT("InventoryIcon"), TEXT("Inventory")},
            {TEXT("PauseIcon"), TEXT("Pause")}, {TEXT("PdaIcon"), TEXT("Map")},
            {TEXT("HealthIcon"), TEXT("Health")}, {TEXT("HungerIcon"), TEXT("Hunger")},
            {TEXT("ThirstIcon"), TEXT("Thirst")}, {TEXT("StaminaIcon"), TEXT("Stamina")},
            {TEXT("ArmorIcon"), TEXT("Armor")}, {TEXT("MoneyIcon"), TEXT("Money")},
            {TEXT("SignalIcon"), TEXT("Signal")}, {TEXT("BatteryIcon"), TEXT("Battery")}
        };
        const FString* Found = Icons.Find(Name);
        return Found ? **Found : nullptr;
    }

    void Apply(UUserWidget* Screen, bool bTouch)
    {
        if (!Screen || !Screen->WidgetTree) return;
        TArray<UWidget*> Widgets;
        Screen->WidgetTree->GetAllWidgets(Widgets);
        for (UWidget* Widget : Widgets)
        {
            const FString Name = Widget->GetName();
            if (UButton* Button = Cast<UButton>(Widget))
            {
                // Preserve owner-authored padding and enabled/visibility/input state.
                FButtonStyle Style = ButtonStyle(bTouch);
                Style.NormalPadding = Button->GetStyle().NormalPadding;
                Style.PressedPadding = Button->GetStyle().PressedPadding;
                Button->SetStyle(Style);
                Button->SetBackgroundColor(FLinearColor::White);
                Button->SetColorAndOpacity(FLinearColor::White);
                if (bTouch && Name == TEXT("PauseButton"))
                {
                    if (UCanvasPanelSlot* CanvasSlot = Cast<UCanvasPanelSlot>(Button->Slot))
                    {
                        // Clear of left-side vitals and below the right-side bag/map.
                        CanvasSlot->SetAnchors(FAnchors(1.0f, 0.0f));
                        CanvasSlot->SetAlignment(FVector2D(0.5f, 0.5f));
                        CanvasSlot->SetPosition(FVector2D(-70.0f, 200.0f));
                    }
                }
            }
            else if (UBorder* Border = Cast<UBorder>(Widget))
            {
                const bool bSemantic = Name.Contains(TEXT("Health")) || Name.Contains(TEXT("Rarity"))
                    || Name.Contains(TEXT("Quality")) || Name.Contains(TEXT("Highlight"))
                    || Name.Contains(TEXT("Selected")) || Name.Contains(TEXT("Warning"));
                const bool bBackdrop = Name.Contains(TEXT("Dim")) || Name.Contains(TEXT("Backdrop"))
                    || Name.Contains(TEXT("Darken")) || Name.Contains(TEXT("Shadow"));
                if (!bSemantic && !bBackdrop)
                {
                    const bool bSlot = Name.Contains(TEXT("Slot")) || Name.Contains(TEXT("Tile"));
                    const bool bDialogue = Screen->GetClass()->GetName().Contains(TEXT("Dialog"));
                    Border->SetBrush(Brush(bSlot ? TEXT("T_UI_Slot") : (bDialogue ? TEXT("T_UI_DialogFrame") : TEXT("T_UI_Panel")), FMargin(0.09375f)));
                    Border->SetBrushColor(FLinearColor::White);
                }
            }
            else if (UTextBlock* Text = Cast<UTextBlock>(Widget))
            {
                const bool bTitle = Name.Contains(TEXT("Title")) || Name.Contains(TEXT("NPCName"));
                FSlateFontInfo Font = Text->GetFont();
                Text->SetFont(FCoreStyle::GetDefaultFontStyle(bTitle ? "Bold" : "Regular", Font.Size));
                const bool bSemantic = Name.Contains(TEXT("Health")) || Name.Contains(TEXT("Hunger"))
                    || Name.Contains(TEXT("Thirst")) || Name.Contains(TEXT("Warning")) || Name.Contains(TEXT("Error"))
                    || Name.Contains(TEXT("Reward")) || Name.Contains(TEXT("Quest")) || Name.Contains(TEXT("Status"))
                    || Name.Contains(TEXT("Quality")) || Name.Contains(TEXT("Rarity"));
                if (!bSemantic) Text->SetColorAndOpacity(FSlateColor(bTitle ? AccentColor() : TextColor()));
            }
            else if (UImage* Image = Cast<UImage>(Widget))
            {
                const TCHAR* Icon = IconForName(Name);
                if (!Icon && bTouch)
                {
                    static const TMap<FString, FString> ButtonIcons = {
                        {TEXT("FireButton"), TEXT("Fire")}, {TEXT("ReloadButton"), TEXT("Reload")},
                        {TEXT("InteractButton"), TEXT("Interact")}, {TEXT("SprintButton"), TEXT("Sprint")},
                        {TEXT("WeaponButton"), TEXT("Weapon")}, {TEXT("MeleeButton"), TEXT("Knife")},
                        {TEXT("InventoryButton"), TEXT("Inventory")}, {TEXT("PauseButton"), TEXT("Pause")},
                        {TEXT("PdaButton"), TEXT("Map")}
                    };
                    for (UWidget* Parent = Image->GetParent(); Parent; Parent = Parent->GetParent())
                    {
                        if (const FString* Found = ButtonIcons.Find(Parent->GetName())) { Icon = **Found; break; }
                    }
                }
                if (Icon)
                {
                    if (UTexture2D* Asset = Texture(FString(TEXT("T_Icon_")) + Icon))
                    {
                        Image->SetBrushFromTexture(Asset, false);
                        Image->SetColorAndOpacity(FLinearColor::White);
                    }
                }
                else if (bTouch && (Name == TEXT("StickBase") || Name == TEXT("StickThumb")))
                {
                    Image->SetBrush(Brush(Name == TEXT("StickBase") ? TEXT("T_UI_StickBase") : TEXT("T_UI_StickThumb"), FMargin(0), false));
                }
            }
        }
    }
}

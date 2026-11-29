#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "ContrarySurvivor/UI/DialoguePresentation.h"
#include "ContrarySurvivor/UI/PostapoUITheme.h"
#include "ContrarySurvivor/UI/DialogScreenWidget.h"
#include "ContrarySurvivor/Actors/ElderNPC.h"
#include "ContrarySurvivor/Characters/PlayerCharacter.h"
#include "Engine/World.h"
#include "UObject/UnrealType.h"
#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Components/CanvasPanel.h"
#include "Components/Button.h"
#include "Components/TextBlock.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPublisherDialogueCompact,
    "ContrarySurvivor.PublisherPolish.DialogueKnownRevisionKeepsQuestFacts",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FPublisherDialogueCompact::RunTest(const FString& Parameters)
{
    const FString Source = TEXT("Но имей в виду: чужих у нас не любят. Едоков в деревне хватает, а работать некому. Хочешь остаться — докажи, что от тебя есть польза.<br>Волки подходят к самой деревне, люди боятся выйти за дровами и за водой, а мужчин у меня почти не осталось. Уничтожь волчье логово на западе и принеси мне три шкуры. Тогда и поговорим как следует.");
    const FString Result = ContraryDialogue::Compact(Source);
    TestTrue(TEXT("Known old BP override is shorter"), Result.Len() < Source.Len());
    TestTrue(TEXT("West den remains the objective"), Result.Contains(TEXT("логово на западе")));
    TestTrue(TEXT("Three hides remain required"), Result.Contains(TEXT("три шкуры")));
    TestTrue(TEXT("Compacted speech uses short dashes"), Result.Contains(TEXT("остаться – помоги")));
    TestFalse(TEXT("Compacted speech omits long dashes"), Result.Contains(TEXT("—")));
    const FString Bandits = ContraryDialogue::Compact(GetDefault<AElderNPC>()->GetSecondQuest().Description.ToString());
    TestTrue(TEXT("Pistol cost comes out of the player reward"), Bandits.Contains(TEXT("вычту из твоей награды")));
    const FString SerializedHook = TEXT("И ещё одно. Позавчера здесь ходили чужие люди и расспрашивали про человека, который пришёл из столицы. Они не из нашей деревни и не из соседних. Я им ничего не сказал. А ты будь осторожен и почаще оглядывайся. Теперь иди.");
    TestTrue(TEXT("Existing serialized hook uses approved amnesia story"), ContraryDialogue::Compact(SerializedHook).Contains(TEXT("похожем на тебя")));
    const FString OwnerLine = TEXT("Особая реплика владельца. В ней нет утверждённой замены.");
    TestEqual(TEXT("Unrecognised author text stays intact"), ContraryDialogue::Compact(OwnerLine), OwnerLine);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPublisherDialoguePages,
    "ContrarySurvivor.PublisherPolish.DialoguePagesKeepAllWords",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FPublisherDialoguePages::RunTest(const FString& Parameters)
{
    const FString Source = TEXT("Первая фраза. Вторая фраза! Третья фраза? Четвёртая фраза. Пятая фраза без точки");
    const TArray<FString> Pages = ContraryDialogue::Pages(Source);
    TestEqual(TEXT("Five sentences need two short pages"), Pages.Num(), 2);
    TestEqual(TEXT("Paging neither loses nor repeats words"), FString::Join(Pages, TEXT(" ")), Source);
    TestEqual(TEXT("Short line needs no additional click"), ContraryDialogue::Pages(TEXT("Короткий ответ.")).Num(), 1);
    TestEqual(TEXT("Unrecognised NPC speech uses a short dash"),
        FString::Join(ContraryDialogue::Pages(TEXT("Пойдёшь сам — или тебя донести?")), TEXT(" ")),
        FString(TEXT("Пойдёшь сам – или тебя донести?")));
    TestEqual(TEXT("Short dash on a reply preserves the hyphen in a word"),
        ContraryDialogue::WithShortDashes(FText::FromString(TEXT("Как-нибудь — попробую."))).ToString(),
        FString(TEXT("Как-нибудь – попробую.")));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPublisherThemeSemantics,
    "ContrarySurvivor.PublisherPolish.ThemeResourcesAndSemanticColours",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FPublisherThemeSemantics::RunTest(const FString& Parameters)
{
    const FButtonStyle Style = ContraryPostapoUI::ButtonStyle();
    TestNotNull(TEXT("Normal skin imported"), Style.Normal.GetResourceObject());
    TestNotNull(TEXT("Pressed skin imported"), Style.Pressed.GetResourceObject());
    TestNotEqual(TEXT("Disabled skin differs from enabled"), Style.Normal.GetResourceObject(), Style.Disabled.GetResourceObject());
    UDialogScreenWidget* Screen = NewObject<UDialogScreenWidget>();
    Screen->WidgetTree = NewObject<UWidgetTree>(Screen);
    UCanvasPanel* Canvas = Screen->WidgetTree->ConstructWidget<UCanvasPanel>();
    Screen->WidgetTree->RootWidget = Canvas;
    UTextBlock* Health = Screen->WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("HealthText"));
    const FLinearColor HealthColour(0.8f, 0.1f, 0.05f);
    Health->SetColorAndOpacity(FSlateColor(HealthColour));
    Canvas->AddChild(Health);
    UTextBlock* Title = Screen->WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("TitleText"));
    Canvas->AddChild(Title);
    ContraryPostapoUI::Apply(Screen);
    TestEqual(TEXT("Semantic health tint preserved"), Health->GetColorAndOpacity().GetSpecifiedColor(), HealthColour);
    TestEqual(TEXT("Title uses shared accent"), Title->GetColorAndOpacity().GetSpecifiedColor(), ContraryPostapoUI::AccentColor());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPublisherDialogueActions,
    "ContrarySurvivor.PublisherPolish.DialoguePageTurnsDeferQuestActions",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FPublisherDialogueActions::RunTest(const FString& Parameters)
{
    // Do not begin play: no player save/load, AI, analytics game instance or
    // gameplay timers are started. Only the real quest component and handlers run.
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
    if (!TestNotNull(TEXT("Transient world"), World)) return false;
    APlayerCharacter* Player = World->SpawnActor<APlayerCharacter>();
    AElderNPC* Elder = World->SpawnActor<AElderNPC>();
    if (!Player || !Elder) { World->DestroyWorld(false); return false; }
    UDialogScreenWidget* Dialog = NewObject<UDialogScreenWidget>();
    auto SetObject = [Dialog](const TCHAR* Name, UObject* Value)
    {
        FObjectProperty* Property = FindFProperty<FObjectProperty>(Dialog->GetClass(), Name);
        check(Property);
        Property->SetObjectPropertyValue_InContainer(Dialog, Value);
    };
    UButton* Accept = NewObject<UButton>(Dialog);
    UButton* Decline = NewObject<UButton>(Dialog);
    UButton* TurnIn = NewObject<UButton>(Dialog);
    UButton* Close = NewObject<UButton>(Dialog);
    UTextBlock* AcceptLabel = NewObject<UTextBlock>(Dialog);
    AcceptLabel->SetText(FText::FromString(TEXT("Принять")));
    SetObject(TEXT("AcceptButton"), Accept); SetObject(TEXT("DeclineButton"), Decline);
    SetObject(TEXT("TurnInButton"), TurnIn); SetObject(TEXT("CloseButton"), Close);
    SetObject(TEXT("AcceptText"), AcceptLabel);
    SetObject(TEXT("ReplicaText"), NewObject<UTextBlock>(Dialog));
    SetObject(TEXT("Player"), Player); SetObject(TEXT("Elder"), Elder);
    const FText LongLine = FText::FromString(TEXT("Первая фраза. Вторая фраза. Третья фраза. Четвёртая фраза."));
    FQuest Definition = Elder->GetOfferedQuest();
    if (!TestFalse(TEXT("Fixture quest has an ID"), Definition.QuestId.IsNone())) { World->DestroyWorld(false); return false; }
    Definition.State = EQuestState::NotStarted;
    Player->GetQuests()->RestoreQuests({Definition});
    if (!TestNotNull(TEXT("Fixture quest restored"), Player->GetQuests()->FindQuest(Definition.QuestId))) { World->DestroyWorld(false); return false; }
    Accept->SetVisibility(ESlateVisibility::Visible);
    Decline->SetVisibility(ESlateVisibility::Visible);
    TurnIn->SetVisibility(ESlateVisibility::Collapsed);
    Close->SetVisibility(ESlateVisibility::Collapsed);
    Dialog->PresentReplicaForQA(LongLine);
    TestEqual(TEXT("Only Next is shown while reading"), Decline->GetVisibility(), ESlateVisibility::Collapsed);
    Dialog->PressPrimaryForQA();
    TestEqual(TEXT("Next does not accept quest"), Player->GetQuests()->FindQuest(Definition.QuestId)->State, EQuestState::NotStarted);
    TestEqual(TEXT("Final accept label restored"), AcceptLabel->GetText().ToString(), FString(TEXT("Принять")));
    TestEqual(TEXT("Final decline choice restored"), Decline->GetVisibility(), ESlateVisibility::Visible);
    Dialog->PressPrimaryForQA();
    TestEqual(TEXT("Actual final action accepts quest"), Player->GetQuests()->FindQuest(Definition.QuestId)->State, EQuestState::Active);

    Definition.State = EQuestState::Completed;
    Player->GetQuests()->RestoreQuests({Definition});
    if (!TestNotNull(TEXT("Completed fixture quest restored"), Player->GetQuests()->FindQuest(Definition.QuestId))) { World->DestroyWorld(false); return false; }
    Accept->SetVisibility(ESlateVisibility::Collapsed);
    Decline->SetVisibility(ESlateVisibility::Collapsed);
    TurnIn->SetVisibility(ESlateVisibility::Visible);
    Close->SetVisibility(ESlateVisibility::Collapsed);
    Dialog->PresentReplicaForQA(FText::FromString(LongLine.ToString() + TEXT(" Пятая фраза.")));
    Dialog->PressTurnInForQA();
    TestEqual(TEXT("Next does not hand in completed quest"), Player->GetQuests()->FindQuest(Definition.QuestId)->State, EQuestState::Completed);
    TestEqual(TEXT("Final hand-in choice restored"), TurnIn->GetVisibility(), ESlateVisibility::Visible);
    TestEqual(TEXT("Unrelated accept choice stays hidden"), Accept->GetVisibility(), ESlateVisibility::Collapsed);
    World->DestroyWorld(false);
    return true;
}
#endif

// Fill out your copyright notice in the Description page of Project Settings.

#include "ContrarySurvivor/UI/DialogScreenWidget.h"
#include "ContrarySurvivor/UI/DialoguePresentation.h"
#include "ContrarySurvivor/Actors/ElderNPC.h"
#include "ContrarySurvivor/Characters/PlayerCharacter.h"
#include "ContrarySurvivor/ContrarySurvivor.h" // LogQA
#include "ContrarySurvivor/UI/QuestObjectiveText.h"
#include "ContrarySurvivor/UI/OwnerTextGuard.h" // подписи владельца код не перезаписывает
#include "ContrarySurvivor/Save/ContrarySaveGame.h" // признак «крючок показан» (bElderHookShown)
#include "ContrarySurvivor/HUD/ContrarySurvivorHUD.h" // Build 1.2: запуск сообщения конца сюжета
#include "Components/TextBlock.h"
#include "ContrarySurvivor/Chapter2/VeraNPC.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"     // корневая канва — крестик закрытия кодом (ADR-076 п.3)
#include "Components/CanvasPanelSlot.h" // геометрия кнопок: размер/позиция/Size to content
#include "Components/ScrollBox.h"       // длинная реплика прокручивается (23.10.2026)
#include "Components/PanelWidget.h"     // подложка окна для фотографии главы 2
#include "Blueprint/WidgetTree.h"       // ConstructWidget (крестик без правки ассета)
#include "Styling/CoreStyle.h"          // шрифт знака крестика

UWidget* UDialogScreenWidget::FindMainPanel() const
{
	const UWidget* Root = WidgetTree ? WidgetTree->RootWidget.Get() : nullptr;
	UWidget* Panel = ReplicaText ? static_cast<UWidget*>(ReplicaText.Get())
		: (AcceptButton ? static_cast<UWidget*>(AcceptButton.Get()) : nullptr);
	if (!Panel || !Root || Panel == Root)
	{
		return nullptr;
	}
	while (Panel->GetParent() && Panel->GetParent() != Root)
	{
		Panel = Panel->GetParent();
	}
	return Panel->GetParent() == Root ? Panel : nullptr;
}

namespace
{
	// Верх и низ панели в холсте-родителе высотой ParentH по месту и размеру из файла.
	bool PanelLocalSpan(const UCanvasPanelSlot* PanelSlot, const FVector2D& Position, const FVector2D& Size,
		double ParentH, double& OutTop, double& OutBottom)
	{
		const FAnchors Anchors = PanelSlot->GetAnchors();
		if (!FMath::IsNearlyEqual(Anchors.Minimum.Y, Anchors.Maximum.Y) || PanelSlot->GetAutoSize())
		{
			return false; // растянута якорями или по содержимому — поджимать нечего
		}
		OutTop = Anchors.Minimum.Y * ParentH + Position.Y - PanelSlot->GetAlignment().Y * Size.Y;
		OutBottom = OutTop + Size.Y;
		return true;
	}
}

bool UDialogScreenWidget::GetPanelFileBoxAbsolute(FBox2D& OutBox) const
{
	const UWidget* Panel = FindMainPanel();
	const UCanvasPanelSlot* PanelSlot = Panel ? Cast<UCanvasPanelSlot>(Panel->Slot) : nullptr;
	const UWidget* Parent = Panel ? Panel->GetParent() : nullptr;
	if (!PanelSlot || !Parent)
	{
		return false;
	}
	const FGeometry& ParentGeometry = Parent->GetCachedGeometry();
	const FVector2D ParentSize = ParentGeometry.GetLocalSize();
	if (ParentSize.Y < 1.0)
	{
		return false;
	}
	const FVector2D Position = bPhotoSqueezed ? SqueezeFilePosition : PanelSlot->GetPosition();
	const FVector2D Size = bPhotoSqueezed ? SqueezeFileSize : PanelSlot->GetSize();
	double Top = 0.0;
	double Bottom = 0.0;
	if (!PanelLocalSpan(PanelSlot, Position, Size, ParentSize.Y, Top, Bottom))
	{
		return false;
	}
	const FAnchors Anchors = PanelSlot->GetAnchors();
	const double Left = Anchors.Minimum.X * ParentSize.X + Position.X - PanelSlot->GetAlignment().X * Size.X;
	OutBox = FBox2D(ForceInit);
	OutBox += ParentGeometry.LocalToAbsolute(FVector2D(Left, Top));
	OutBox += ParentGeometry.LocalToAbsolute(FVector2D(Left + Size.X, Bottom));
	return true;
}

void UDialogScreenWidget::SetPhotoSqueezeTop(double AbsTop)
{
	UWidget* Panel = SqueezedPanel.IsValid() ? SqueezedPanel.Get() : FindMainPanel();
	UCanvasPanelSlot* PanelSlot = Panel ? Cast<UCanvasPanelSlot>(Panel->Slot) : nullptr;
	const UWidget* Parent = Panel ? Panel->GetParent() : nullptr;
	if (!PanelSlot || !Parent)
	{
		return;
	}
	auto Restore = [this, PanelSlot]()
	{
		if (bPhotoSqueezed)
		{
			PanelSlot->SetPosition(SqueezeFilePosition);
			PanelSlot->SetSize(SqueezeFileSize);
			bPhotoSqueezed = false;
			SqueezedPanel.Reset();
			UE_LOG(LogQA, Display, TEXT("QA: dialog окно разговора снова как в файле (фотография убрана)"));
		}
	};
	const FGeometry& ParentGeometry = Parent->GetCachedGeometry();
	const double ParentH = ParentGeometry.GetLocalSize().Y;
	if (AbsTop <= 0.0 || ParentH < 1.0)
	{
		Restore();
		return;
	}

	const FVector2D FilePosition = bPhotoSqueezed ? SqueezeFilePosition : PanelSlot->GetPosition();
	const FVector2D FileSize = bPhotoSqueezed ? SqueezeFileSize : PanelSlot->GetSize();
	double Top = 0.0;
	double Bottom = 0.0;
	if (!PanelLocalSpan(PanelSlot, FilePosition, FileSize, ParentH, Top, Bottom))
	{
		Restore();
		return;
	}
	const double LimitTop = ParentGeometry.AbsoluteToLocal(FVector2D(0.0, AbsTop)).Y;
	// Ниже какой-то высоты окно не сжимается: имя, строка реплики и кнопки должны остаться.
	const double MinHeight = FMath::Min(static_cast<double>(FileSize.Y), 260.0);
	const double Shift = FMath::Clamp(LimitTop - Top, 0.0, FMath::Max(0.0, FileSize.Y - MinHeight));
	if (Shift < 0.5)
	{
		Restore();
		return;
	}
	// Верх опускается на Shift, низ остаётся на месте (при любом выравнивании панели).
	const double AlignY = PanelSlot->GetAlignment().Y;
	const FVector2D NewSize(FileSize.X, FileSize.Y - Shift);
	const FVector2D NewPosition(FilePosition.X, FilePosition.Y + (1.0 - AlignY) * Shift);
	if (!bPhotoSqueezed)
	{
		bPhotoSqueezed = true;
		SqueezeFilePosition = FilePosition;
		SqueezeFileSize = FileSize;
		SqueezedPanel = Panel;
		UE_LOG(LogQA, Display, TEXT("QA: dialog окно разговора ниже на %.0f под фотографию"), Shift);
	}
	if (!PanelSlot->GetSize().Equals(NewSize, 0.5) || !PanelSlot->GetPosition().Equals(NewPosition, 0.5))
	{
		PanelSlot->SetSize(NewSize);
		PanelSlot->SetPosition(NewPosition);
	}
}

FBox2D UDialogScreenWidget::GetOccupiedAbsoluteBox() const
{
	FBox2D Box(ForceInit);
	const UWidget* Root = WidgetTree ? WidgetTree->RootWidget.Get() : nullptr;
	const FVector2D Screen = GetCachedGeometry().GetAbsoluteSize();
	const double ScreenArea = FMath::Max(1.0, Screen.X * Screen.Y);

	auto RectOf = [](const UWidget* Widget, FSlateRect& OutRect) -> bool
	{
		if (!Widget || !Widget->IsVisible())
		{
			return false;
		}
		OutRect = Widget->GetCachedGeometry().GetRenderBoundingRect();
		return OutRect.GetSize().X >= 1.0f && OutRect.GetSize().Y >= 1.0f;
	};
	auto AddRect = [&Box](const FSlateRect& Rect)
	{
		Box += FVector2D(Rect.Left, Rect.Top);
		Box += FVector2D(Rect.Right, Rect.Bottom);
	};

	const UWidget* Elements[] = { NPCNameText.Get(), ReplicaText.Get(), AcceptButton.Get(), DeclineButton.Get(),
		TurnInButton.Get(), CloseButton.Get(), DialogCloseCrossButton.Get() };
	for (const UWidget* Element : Elements)
	{
		FSlateRect Rect;
		if (!RectOf(Element, Rect))
		{
			continue;
		}
		AddRect(Rect);

		// Панель, в которой элемент лежит (подложка окна): верхний предок под корнем окна.
		// Панель на весь экран не считается — иначе фотографии негде было бы встать.
		const UWidget* Panel = Element;
		while (Panel->GetParent() && Panel->GetParent() != Root)
		{
			Panel = Panel->GetParent();
		}
		FSlateRect PanelRect;
		if (Panel != Element && RectOf(Panel, PanelRect)
			&& static_cast<double>(PanelRect.GetArea()) < 0.9 * ScreenArea)
		{
			AddRect(PanelRect);
		}
	}
	return Box;
}

void UDialogScreenWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	if (AcceptButton)
	{
		AcceptButton->OnClicked.AddDynamic(this, &UDialogScreenWidget::HandleAcceptClicked);
	}
	if (DeclineButton)
	{
		DeclineButton->OnClicked.AddDynamic(this, &UDialogScreenWidget::HandleDeclineClicked);
	}
	if (TurnInButton)
	{
		TurnInButton->OnClicked.AddDynamic(this, &UDialogScreenWidget::HandleTurnInClicked);
	}
	if (CloseButton)
	{
		CloseButton->OnClicked.AddDynamic(this, &UDialogScreenWidget::HandleCloseClicked);
	}
	if (!AcceptButton || !CloseButton)
	{
		// Без этих кнопок диалог не пройти мышью/пальцем (остаются QA-клавиши J/H и клавиша E).
		UE_LOG(LogQA, Warning,
			TEXT("DialogScreenWidget: не найдены кубики %s%s в WBP_Dialog — часть ответов недоступна"),
			!AcceptButton ? TEXT("AcceptButton ") : TEXT(""),
			!CloseButton ? TEXT("CloseButton") : TEXT(""));
	}

	// ⛔ ПОДПИСИ КНОПОК — ПРАВДА В АССЕТЕ (решение лида 24.08.2026, ADR-077 п.0). Реплики героя
	// приходят ДАННЫМИ из квеста и их ставит код — это законно; но когда в квесте реплики нет,
	// вернуть надо подпись ВЛАДЕЛЬЦА из WBP_Dialog, а не значение из C++. Снимаем авторские
	// подписи один раз, до первой подмены (UI/OwnerTextGuard.h).
	ContraryOwnerText::Remember(AcceptText, OwnerAcceptText);
	ContraryOwnerText::Remember(DeclineText, OwnerDeclineText);
	ContraryOwnerText::Remember(TurnInText, OwnerTurnInText);
	ContraryOwnerText::Remember(CloseText, OwnerCloseText);

	// ADR-076 п.3 + П.0 ADR-077: крестик — кубик ИЗ АССЕТА, код только вешает обработчик.
	BindCloseCross();
}

void UDialogScreenWidget::BindCloseCross()
{
	// П.0 отчёта 23.08 (ADR-077): кодовое СОЗДАНИЕ крестика удалено — кубики добавляет
	// -augment генератора, Ринат двигает их в дизайнере. Код: обработчик, знак, видимость.
	if (!DialogCloseCrossButton)
	{
		UE_LOG(LogQA, Warning,
			TEXT("DialogScreenWidget: кубика DialogCloseCrossButton нет в WBP_Dialog — крестика закрытия не будет; прогоните генератор в режиме дополнения"));
		return;
	}

	DialogCloseCrossButton->OnClicked.AddDynamic(this, &UDialogScreenWidget::HandleCloseClicked);
	DialogCloseCrossButton->SetVisibility(bShowCloseCross
		? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	// Знак крестика — подпись владельца: свой значок он ставит в дизайнере, код только заполняет
	// пустой кубик. Кодового дерева у этого окна нет вовсе, поэтому признак «наше дерево» здесь
	// всегда ложь (UI/OwnerTextGuard.h).
	if (!CloseCrossLabel.IsEmpty())
	{
		ContraryOwnerText::SetIfCodeOwns(DialogCloseCrossText, CloseCrossLabel, /*bCodeTreeBuilt=*/false);
	}
}

void UDialogScreenWidget::SetSpeakerPortrait(bool bElder, bool bVera)
{
    if (UWidget* Icon = GetWidgetFromName(TEXT("ElderPortrait")))
    {
        Icon->SetVisibility(bElder ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
    }
    if (UWidget* Icon = GetWidgetFromName(TEXT("VeraPortrait")))
    {
        Icon->SetVisibility(bVera ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
    }
}

void UDialogScreenWidget::InitDialog(AElderNPC* InElder, APlayerCharacter* InPlayer)
{
	LastReplicaSource.Reset();
	ReplicaPages.Reset();
	ReplicaPage = 0;
	SetPhotoSqueezeTop(0.0); // окно открывается таким, как в файле
	Elder = InElder;
	SetSpeakerPortrait(InElder != nullptr, false);
	Talker = nullptr; // окно одно на всех: прошлый разговор мог быть с собеседником базы учёных
	Player = InPlayer;
	bEverRefreshed = false; // форс-обновление на первом тике/сразу

	// Решаем ОДИН раз на всю сессию диалога: играть ли скриптовое интро первой встречи. Дальше
	// поток ведётся по IntroStep и НЕ переоценивается по состоянию квеста — иначе после «Взяться
	// за дело» квест стал бы Active и последняя реплика-крючок не показалась бы в этой же сессии.
	bInIntroSequence = ShouldPlayIntro();
	IntroStep = 0;
	LastShownIntroStep = INDEX_NONE;

	// Build 1: сценка-намёк после сдачи кв.2 (замена формального кв.3). Здесь ловится случай
	// «кв.2 сдан раньше, намёк недосмотрен» (закрыл диалог на середине); случай «сдал только
	// что» включает HandleTurnInClicked в той же сессии диалога.
	bInNotebookHintSequence = !bInIntroSequence && ShouldPlayNotebookHint();
	NotebookHintStep = 0;
	LastShownNotebookHintStep = INDEX_NONE;

	RefreshDialog();
}

void UDialogScreenWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	RefreshDialog(); // внутри diff: перестраивает только при смене квеста/состояния
	UpdateReplicaPresentation();
}

// Кодовый СТЕК кнопок (FixButtonsGeometry) УДАЛЁН — П.0 отчёта Рината 23.08 (ADR-077):
// именно он двигал кнопки в игре мимо дизайнера («в WBP всё по-старому, а в игре
// поехали» — кадр). Раскладка кнопок теперь ЦЕЛИКОМ дизайнерская; перенос длинных
// реплик — свойством переноса у кубиков подписи в ассете (ставит -augment генератора).

void UDialogScreenWidget::InitTalk(ATalkerNPC* InTalker, APlayerCharacter* InPlayer)
{
	LastReplicaSource.Reset();
	ReplicaPages.Reset();
	ReplicaPage = 0;
	SetPhotoSqueezeTop(0.0); // окно открывается таким, как в файле
	Talker = InTalker;
	SetSpeakerPortrait(false, IsValid(Cast<AVeraNPC>(InTalker)));
	Elder = nullptr;
	Player = InPlayer;

	// Сценки старосты к этому разговору не относятся.
	bInIntroSequence = false;
	bInNotebookHintSequence = false;
	bEverRefreshed = false;
	bTalkEverRefreshed = false;

	RefreshDialog();
}

void UDialogScreenWidget::RefreshTalk()
{
	if (!Talker || !Player)
	{
		return;
	}

	FNpcTalkView View;
	Talker->BuildTalkView(Player, View);
	if (bTalkEverRefreshed && View.IsSameAs(LastTalkView))
	{
		return; // на экране уже это — тексты каждый кадр не трогаем
	}
	bTalkEverRefreshed = true;
	LastTalkView = View;
	bCaptureReplicaButtons = true;

	if (NPCNameText)
	{
		NPCNameText->SetText(View.SpeakerName);
	}
	if (ReplicaText)
	{
		SetReplica(View.Replica);
	}

	// Есть основной ответ — две кнопки (ответ и «уйти»), нет — одна («уйти»).
	const bool bHasPrimary = !View.PrimaryLabel.IsEmpty();
	auto SetShown = [](UButton* Button, bool bShown)
	{
		if (Button)
		{
			Button->SetVisibility(bShown ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
		}
	};
	SetShown(AcceptButton,  bHasPrimary);
	SetShown(DeclineButton, bHasPrimary);
	SetShown(TurnInButton,  false);
	SetShown(CloseButton,   !bHasPrimary);

	if (bHasPrimary && AcceptText)
	{
		AcceptText->SetText(View.PrimaryLabel);
	}

	// «Уйти»: реплика собеседника — данные; её нет — подпись владельца окна (пустую не ставим).
	UTextBlock* LeaveBlock = bHasPrimary ? DeclineText : CloseText;
	const FText& OwnerLeaveText = bHasPrimary ? OwnerDeclineText : OwnerCloseText;
	if (LeaveBlock)
	{
		if (!View.CloseLabel.IsEmpty())
		{
			LeaveBlock->SetText(View.CloseLabel);
		}
		else if (!OwnerLeaveText.IsEmpty())
		{
			LeaveBlock->SetText(OwnerLeaveText);
		}
	}
}

void UDialogScreenWidget::RefreshDialog()
{
	// Разговор с собеседником базы учёных — своя отрисовка (InitTalk).
	if (Talker)
	{
		RefreshTalk();
		return;
	}

	if (!Elder || !Player)
	{
		return;
	}

	// Build 1: пока идёт скриптовое интро первой встречи — реплики по очереди, обычный поток по
	// состоянию квеста отключён (см. RefreshIntroLine/AdvanceIntro).
	if (bInIntroSequence)
	{
		RefreshIntroLine();
		return;
	}

	// Build 1: сценка-намёк после сдачи кв.2 — тоже реплики по очереди вместо потока состояний.
	if (bInNotebookHintSequence)
	{
		RefreshNotebookHintLine();
		return;
	}

	UQuestComponent* Quests = Player->GetQuests();

	// Актуальный квест старосты по порядку + синхронизация журнала КАЖДОЕ обновление
	// (идемпотентно): сдали кв.1 в этой же сессии диалога — тут же предлагается кв.2,
	// и [Принять] работает без переоткрытия (перенос поведения Canvas DrawDialog).
	const FQuest& Offered = Elder->GetQuestForPlayer(Quests);
	if (Quests)
	{
		Quests->OfferQuest(Offered);
	}
	const FQuest* InLog = Quests ? Quests->FindQuest(Offered.QuestId) : nullptr;
	// Готовое задание, которое сдаётся не старосте (ноутбук — учёным, 10.10.2026), для него
	// остаётся «взято, не закончено»: кнопки сдачи у старосты нет.
	const EQuestState State = InLog ? AElderNPC::GetElderDialogState(*InLog) : EQuestState::NotStarted;
	const FQuest& QData = InLog ? *InLog : Offered;

	// Diff: тексты и видимость кнопок трогаем только при реальной смене.
	if (bEverRefreshed && LastQuestId == QData.QuestId && LastState == State)
	{
		return;
	}
	bEverRefreshed = true;
	bCaptureReplicaButtons = true;
	LastQuestId = QData.QuestId;
	LastState = State;

	if (NPCNameText)
	{
		NPCNameText->SetText(Elder->GetDialogueDisplayName());
	}

	// Реплика по состоянию: сами фразы — редактируемые поля старосты, сборка строки с
	// числами — формат этой панели (ADR-050).
	FText NPCText;
	switch (State)
	{
		case EQuestState::NotStarted:
		{
			// Только предложение квеста. Прощальная фраза-крючок сюда БОЛЬШЕ НЕ ПОПАДАЕТ:
			// по замыслу она говорится вслед, после согласия, а вместе с предложением
			// превращала разговор в простыню (баг владельца 2026-07-20).
			NPCText = Offered.Description;
			// Сколько заплатят — берём из поля награды квеста, а не из текста описания:
			// поменяется баланс — строка поменяется сама.
			if (!RewardLineFormat.IsEmpty() && Offered.RewardMoney > 0.0f)
			{
				FFormatNamedArguments RewardArgs;
				RewardArgs.Add(TEXT("Reward"), FText::AsNumber(FMath::RoundToInt32(Offered.RewardMoney)));
				NPCText = FText::Join(RewardLineSeparator,
					NPCText, FText::Format(RewardLineFormat, RewardArgs));
			}
			break;
		}
		case EQuestState::Active:
		{
			// Задание сдаётся другому собеседнику — староста просто напоминает, куда нести
			// (строка целей «Отнести ноутбук 1 из 1» здесь бессмысленна).
			if (!QData.TurnInNpcTag.IsNone() && !Elder->GetThirdQuestCarryText().IsEmpty())
			{
				NPCText = Elder->GetThirdQuestCarryText();
				break;
			}

			// Цели — общий сборщик (тот же, что у трекера квеста): человеческие подписи
			// вместо служебных тегов, единый формат в одном месте.
			FFormatNamedArguments Args;
			Args.Add(TEXT("Prefix"), Elder->GetDialogueActivePrefix());
			Args.Add(TEXT("Title"), QData.Title);
			Args.Add(TEXT("Objectives"),
				QuestObjectiveText::BuildObjectives(QData, ObjectiveFormat, ObjectiveSeparator));
			NPCText = FText::Format(ActiveReplicaFormat, Args);

			// Build 1: крючок «кто-то гонит чужаков» БОЛЬШЕ не дописывается сюда. Раньше он
			// добавлялся к реплике активного квеста и потому повторялся при каждом повторном
			// разговоре (баг издателя). Теперь крючок — последняя реплика скриптового интро и
			// показывается ОДИН раз (признак bElderHookShown в сейве).
			break;
		}
		case EQuestState::Completed:
			// ADR-065: у первого квеста своя реплика — вместе с наградой староста советует
			// заглянуть к торговцу. Выбор делает сам староста (одно место правды на оба
			// пути отрисовки диалога — UMG и запасной Canvas).
			NPCText = Elder->GetCompletedTextForQuest(QData.QuestId);
			break;
		case EQuestState::TurnedIn:
			// Build 1: TurnedIn здесь = сдан ТЕРМИНАЛЬНЫЙ квест (кв.2 — ноутбук; промежуточные
			// состояния GetQuestForPlayer перескакивает на следующий квест). Сценка-намёк уже
			// показана (иначе шла бы она) — повторные разговоры получают короткое напоминание
			// про ноутбук и волков; поле пустое — прежняя «Спасибо…». Эта же реплика звучит,
			// пока идёт ожидание (10.10.2026): третье задание до конца таймера не открывается.
			NPCText = !Elder->GetNotebookHintRepeatText().IsEmpty()
				? Elder->GetNotebookHintRepeatText() : Elder->GetDialogueTurnedInText();
			// Третье задание сдано учёным (10.10.2026): «копаюсь в ноутбуке» уже неправда.
			if (QData.QuestId == Elder->GetThirdQuest().QuestId && !Elder->GetThirdQuestDoneText().IsEmpty())
			{
				NPCText = Elder->GetThirdQuestDoneText();
			}
			break;
		default:
			break;
	}
	if (ReplicaText)
	{
		SetReplica(NPCText);
	}

	// Видимость кнопок по состоянию (как набор кнопок Canvas DrawDialog).
	auto SetShown = [](UButton* Button, bool bShown)
	{
		if (Button)
		{
			Button->SetVisibility(bShown ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
		}
	};
	SetShown(AcceptButton,  State == EQuestState::NotStarted);
	SetShown(DeclineButton, State == EQuestState::NotStarted);
	SetShown(TurnInButton,  State == EQuestState::Completed);
	SetShown(CloseButton,   State == EQuestState::Active || State == EQuestState::TurnedIn);

	// Подписи кнопок — реплики героя из самого квеста (Build 1, решение Рината 07-24: игрок
	// отвечает старосте нормально, а не жмёт служебное «Принять»). Поле квеста пустое — фолбэк
	// на прежние подписи (AcceptButtonLabel / формат «Сдать (+N)» / статичный текст WBP).
	if (AcceptText && State == EQuestState::NotStarted)
	{
		// Реплика из квеста — данные; её нет — подпись владельца окна (запаска из C++ идёт
		// только если в ассете подпись пуста).
		if (QData.AcceptReplyText.IsEmpty())
		{
			ContraryOwnerText::Restore(AcceptText, OwnerAcceptText, AcceptButtonLabel, /*bCodeTreeBuilt=*/false);
		}
		else
		{
			AcceptText->SetText(QData.AcceptReplyText);
		}
	}

	if (TurnInText && State == EQuestState::Completed)
	{
		// {Reward} подставляется и в реплику героя, если Ринат впишет его в текст; без
		// плейсхолдера Format просто вернёт текст как есть. Реплики в квесте нет — берём
		// формулировку владельца из ассета, и только за её отсутствием формат из C++.
		FFormatNamedArguments Args;
		Args.Add(TEXT("Reward"), FText::AsNumber(FMath::RoundToInt32(QData.GetPayoutMoney()))); // за вычетом долга
		const FText OwnerFallback = OwnerTurnInText.IsEmpty() ? TurnInFormat : OwnerTurnInText;
		TurnInText->SetText(FText::Format(
			!QData.TurnInReplyText.IsEmpty() ? QData.TurnInReplyText : OwnerFallback, Args));
	}

	// «Мне пора.» — и на [Отказаться] (отказ = уйти из диалога), и на [Закрыть]. Реплики в
	// квесте нет — в кубике обязана остаться подпись владельца, а не реплика прошлого квеста.
	if (DeclineText && State == EQuestState::NotStarted)
	{
		// Пустую подпись не ставим никогда: владелец не подписал кубик — пусть остаётся как есть.
		if (!QData.CloseReplyText.IsEmpty())
		{
			DeclineText->SetText(QData.CloseReplyText);
		}
		else if (!OwnerDeclineText.IsEmpty())
		{
			DeclineText->SetText(OwnerDeclineText);
		}
	}
	if (CloseText && (State == EQuestState::Active || State == EQuestState::TurnedIn))
	{
		if (!QData.CloseReplyText.IsEmpty())
		{
			CloseText->SetText(QData.CloseReplyText);
		}
		else if (!OwnerCloseText.IsEmpty())
		{
			CloseText->SetText(OwnerCloseText);
		}
	}
}

void UDialogScreenWidget::HandleAcceptClicked()
{
	if (AdvanceReplicaPage()) return;
	// Разговор с собеседником базы учёных: AcceptButton — его основной ответ.
	if (Talker)
	{
		UE_LOG(LogQA, Display, TEXT("QA: talk choice PRIMARY (UMG)"));
		if (!Player || Talker->HandleTalkPrimary(Player))
		{
			OnCloseRequested.Broadcast();
		}
		else
		{
			RefreshTalk();
		}
		return;
	}

	// В скриптовом интро AcceptButton — единственная кнопка-ответ: она ведёт диалог по репликам.
	if (bInIntroSequence)
	{
		AdvanceIntro();
		return;
	}

	// В сценке-намёке (после сдачи кв.2) AcceptButton так же ведёт реплики по очереди.
	if (bInNotebookHintSequence)
	{
		AdvanceNotebookHint();
		return;
	}

	UE_LOG(LogQA, Display, TEXT("QA: dialog choice ACCEPT (UMG)"));
	if (Player && Elder)
	{
		if (UQuestComponent* Quests = Player->GetQuests())
		{
			// Журнал синхронизирован в RefreshDialog (OfferQuest идемпотентен) — принимаем.
			Quests->AcceptQuest(Elder->GetQuestForPlayer(Quests).QuestId);
		}
	}
}

void UDialogScreenWidget::HandleDeclineClicked()
{
	UE_LOG(LogQA, Display, TEXT("QA: dialog choice DECLINE (UMG)"));
	OnCloseRequested.Broadcast();
}

void UDialogScreenWidget::HandleTurnInClicked()
{
	if (AdvanceReplicaPage()) return;
	UE_LOG(LogQA, Display, TEXT("QA: dialog choice TURN IN (UMG)"));
	if (Player && Elder)
	{
		if (UQuestComponent* Quests = Player->GetQuests())
		{
			const bool bTurnedIn = Quests->TurnInQuest(Elder->GetQuestForPlayer(Quests).QuestId);

			// Build 1: сдали кв.2 (ноутбук) — сразу, в этой же сессии диалога, начинается
			// сценка-намёк (раньше на этом месте предлагался формальный кв.3). Внутри проверки:
			// сдан именно кв.2 и намёк ещё не показывался.
			if (bTurnedIn && ShouldPlayNotebookHint())
			{
				bInNotebookHintSequence = true;
				NotebookHintStep = 0;
				LastShownNotebookHintStep = INDEX_NONE;
			}
		}
	}
}

void UDialogScreenWidget::HandleCloseClicked()
{
	UE_LOG(LogQA, Display, TEXT("QA: dialog choice CLOSE (UMG)"));
	OnCloseRequested.Broadcast();
}

// ---------------------------------------------------------------------------
// Скриптовое интро первой встречи (Build 1, ТЗ издателя раздел 3)
// ---------------------------------------------------------------------------

bool UDialogScreenWidget::ShouldPlayIntro() const
{
	if (!Elder || !Player)
	{
		return false;
	}
	if (Elder->GetIntroLines().Num() == 0)
	{
		return false; // у старосты нет реплик интро — работает обычный диалог
	}

	UQuestComponent* Quests = Player->GetQuests();
	if (!Quests)
	{
		return false;
	}

	// Интро — только ПЕРВАЯ встреча: первый квест уже предложен журналу (OfferQuest на открытии
	// диалога), но ещё не принят. Принял/сдал — интро не повторяем, идёт обычный поток по состоянию.
	const FQuest* Q1 = Quests->FindQuest(Elder->GetOfferedQuest().QuestId);
	if (!Q1 || Q1->State != EQuestState::NotStarted)
	{
		return false;
	}

	// Крючок этого профиля уже показан — интро больше не играем (страховка от повтора крючка).
	if (const UContrarySaveGame* Save = Player->LoadOrCreateSaveObject())
	{
		if (Save->bElderHookShown)
		{
			return false;
		}
	}
	return true;
}

void UDialogScreenWidget::RefreshIntroLine()
{
	const TArray<FElderIntroLine>& Lines = Elder->GetIntroLines();
	if (!Lines.IsValidIndex(IntroStep))
	{
		// Реплик не осталось — закрываем (обычно закрытие происходит в AdvanceIntro).
		OnCloseRequested.Broadcast();
		return;
	}
	if (LastShownIntroStep == IntroStep)
	{
		return; // эта реплика уже на экране — не трогаем текст каждый кадр
	}
	LastShownIntroStep = IntroStep;

	const FElderIntroLine& Line = Lines[IntroStep];

	if (NPCNameText)
	{
		NPCNameText->SetText(Elder->GetDialogueDisplayName());
	}
	if (ReplicaText)
	{
		SetReplica(Line.NPCText);
	}
	if (AcceptText)
	{
		AcceptText->SetText(Line.ButtonLabel);
	}

	// Ровно ОДНА кнопка-ответ (AcceptButton); остальные кнопки на время интро скрыты.
	auto SetShown = [](UButton* Button, bool bShown)
	{
		if (Button)
		{
			Button->SetVisibility(bShown ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
		}
	};
	SetShown(AcceptButton,  true);
	SetShown(DeclineButton, false);
	SetShown(TurnInButton,  false);
	SetShown(CloseButton,   false);

	// Последняя реплика интро — сюжетный крючок. Помечаем «показан» в сейве, чтобы при повторном
	// разговоре он не повторялся (баг издателя). Пишем один раз за профиль.
	if (IntroStep == Lines.Num() - 1)
	{
		if (UContrarySaveGame* Save = Player->LoadOrCreateSaveObject())
		{
			if (!Save->bElderHookShown)
			{
				Save->bElderHookShown = true;
				Player->WriteSaveObject(Save);
			}
		}
	}
}

void UDialogScreenWidget::AdvanceIntro()
{
	if (!Elder || !Player)
	{
		OnCloseRequested.Broadcast();
		return;
	}

	const TArray<FElderIntroLine>& Lines = Elder->GetIntroLines();
	if (!Lines.IsValidIndex(IntroStep))
	{
		OnCloseRequested.Broadcast();
		return;
	}

	// Эффект текущей реплики срабатывает по нажатию её кнопки (действие игрока).
	switch (Lines[IntroStep].Action)
	{
		case EElderIntroAction::GiveGift:
			// Аптечка кладётся в рюкзак тем же путём, что покупки магазина (внутри —
			// GiveConsumableToBackpack), признак «уже выдал» в сейве — повторно не выдаётся.
			Elder->TryGiveFirstMeetingGift(Player);
			break;
		case EElderIntroAction::StartQuest:
			if (UQuestComponent* Quests = Player->GetQuests())
			{
				// Кв.1 уже в журнале (OfferQuest на открытии диалога) — принимаем «Шкуры волков».
				Quests->AcceptQuest(Elder->GetOfferedQuest().QuestId);
				UE_LOG(LogQA, Display, TEXT("QA: dialog intro START QUEST (UMG)"));
			}
			break;
		default:
			break;
	}

	++IntroStep;
	if (!Lines.IsValidIndex(IntroStep))
	{
		// Реплики кончились (последняя кнопка = «Закрыть») — закрываем диалог.
		OnCloseRequested.Broadcast();
		return;
	}
	RefreshIntroLine();
}

// ---------------------------------------------------------------------------
// Сценка-намёк после сдачи кв.2 (Build 1: замена формального кв.3 намёком в диалоге)
// ---------------------------------------------------------------------------

bool UDialogScreenWidget::ShouldPlayNotebookHint() const
{
	if (!Elder || !Player)
	{
		return false;
	}
	if (Elder->GetNotebookHintLines().Num() == 0)
	{
		return false; // реплик сценки нет — работает обычный поток состояний
	}

	UQuestComponent* Quests = Player->GetQuests();
	if (!Quests)
	{
		return false;
	}

	// Сценка — только когда кв.2 (ноутбук) сдан.
	const FQuest* Q2 = Quests->FindQuest(Elder->GetSecondQuest().QuestId);
	if (!Q2 || Q2->State != EQuestState::TurnedIn)
	{
		return false;
	}

	// Намёк в этом профиле уже показан — повторные разговоры идут коротким напоминанием
	// (NotebookHintRepeatText в ветке TurnedIn RefreshDialog).
	return !Player->IsElderNotebookHintShown();
}

void UDialogScreenWidget::RefreshNotebookHintLine()
{
	const TArray<FElderIntroLine>& Lines = Elder->GetNotebookHintLines();
	if (!Lines.IsValidIndex(NotebookHintStep))
	{
		// Реплик не осталось — закрываем (обычно закрытие происходит в AdvanceNotebookHint).
		OnCloseRequested.Broadcast();
		return;
	}
	if (LastShownNotebookHintStep == NotebookHintStep)
	{
		return; // эта реплика уже на экране — не трогаем текст каждый кадр
	}
	LastShownNotebookHintStep = NotebookHintStep;

	const FElderIntroLine& Line = Lines[NotebookHintStep];

	if (NPCNameText)
	{
		NPCNameText->SetText(Elder->GetDialogueDisplayName());
	}
	if (ReplicaText)
	{
		SetReplica(Line.NPCText);
	}
	if (AcceptText)
	{
		AcceptText->SetText(Line.ButtonLabel);
	}

	// Ровно ОДНА кнопка-ответ (AcceptButton), как в интро; остальные кнопки скрыты.
	auto SetShown = [](UButton* Button, bool bShown)
	{
		if (Button)
		{
			Button->SetVisibility(bShown ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
		}
	};
	SetShown(AcceptButton,  true);
	SetShown(DeclineButton, false);
	SetShown(TurnInButton,  false);
	SetShown(CloseButton,   false);

	// Последняя реплика сценки на экране — помечаем «намёк показан» в сейве (один раз за
	// профиль), чтобы при повторных разговорах шло короткое напоминание, а не вся сценка.
	// С этой же минуты идёт ожидание: староста «разбирается с ноутбуком» (10.10.2026).
	if (NotebookHintStep == Lines.Num() - 1)
	{
		Player->MarkElderNotebookHintShown(Elder->GetNotebookWaitSeconds());
	}
}

void UDialogScreenWidget::AdvanceNotebookHint()
{
	if (!Elder || !Player)
	{
		OnCloseRequested.Broadcast();
		return;
	}

	// Эффектов у реплик сценки нет (Action игнорируется сознательно: намёк только говорит,
	// ничего не выдаёт и не запускает).
	const TArray<FElderIntroLine>& Lines = Elder->GetNotebookHintLines();
	++NotebookHintStep;
	if (!Lines.IsValidIndex(NotebookHintStep))
	{
		// Реплики кончились — закрываем диалог.
		UE_LOG(LogQA, Display, TEXT("QA: dialog notebook hint finished (UMG)"));

		// 10.10.2026 (решение лида): сообщение о конце сюжета отсюда УБРАНО — сюжет теперь
		// продолжается третьим заданием. Его планирует квестовый учёный, когда закрывается
		// разговор, в котором он принял ноутбук (AQuestGiverNPC::OnTalkClosed).

		OnCloseRequested.Broadcast();
		return;
	}
	RefreshNotebookHintLine();
}

void UDialogScreenWidget::SetReplica(const FText& Text)
{
	const FString Source = Text.ToString();
	if (LastReplicaSource != Source || ReplicaPages.IsEmpty())
	{
		LastReplicaSource = Source;
		ReplicaPages = ContraryDialogue::Pages(Source);
		ReplicaPage = 0;
		bCaptureReplicaButtons = true;
	}
	if (ReplicaText && ReplicaPages.IsValidIndex(ReplicaPage))
	{
		ReplicaText->SetText(FText::FromString(ReplicaPages[ReplicaPage]));
		if (UScrollBox* Scroll = Cast<UScrollBox>(ReplicaText->GetParent())) Scroll->ScrollToStart();
	}
}

void UDialogScreenWidget::UpdateReplicaPresentation()
{
	UButton* Buttons[] = {AcceptButton, DeclineButton, TurnInButton, CloseButton};
	if (bCaptureReplicaButtons)
	{
		ReplicaFinalVisibility.Reset();
		for (UButton* Button : Buttons)
			ReplicaFinalVisibility.Add(Button ? Button->GetVisibility() : ESlateVisibility::Collapsed);
		UTextBlock* Replies[] = {AcceptText, DeclineText, TurnInText, CloseText};
		for (UTextBlock* Reply : Replies)
		{
			if (Reply)
			{
				Reply->SetText(ContraryDialogue::WithShortDashes(Reply->GetText()));
			}
		}
		ReplicaFinalAcceptLabel = AcceptText ? AcceptText->GetText() : FText::GetEmpty();
		bCaptureReplicaButtons = false;
	}
	const bool bMore = ReplicaPages.IsValidIndex(ReplicaPage + 1);
	if (bMore)
	{
		for (UButton* Button : Buttons) if (Button) Button->SetVisibility(ESlateVisibility::Collapsed);
		if (AcceptButton) AcceptButton->SetVisibility(ESlateVisibility::Visible);
		if (AcceptText) AcceptText->SetText(NSLOCTEXT("Dialog", "NextPage", "Дальше"));
	}
	else if (ReplicaFinalVisibility.Num() == UE_ARRAY_COUNT(Buttons))
	{
		for (int32 Index = 0; Index < UE_ARRAY_COUNT(Buttons); ++Index)
			if (Buttons[Index]) Buttons[Index]->SetVisibility(ReplicaFinalVisibility[Index]);
		if (AcceptText) AcceptText->SetText(ReplicaFinalAcceptLabel);
	}
}

bool UDialogScreenWidget::AdvanceReplicaPage()
{
	UpdateReplicaPresentation();
	if (!ReplicaPages.IsValidIndex(ReplicaPage + 1)) return false;
	++ReplicaPage;
	if (ReplicaText)
	{
		ReplicaText->SetText(FText::FromString(ReplicaPages[ReplicaPage]));
		if (UScrollBox* Scroll = Cast<UScrollBox>(ReplicaText->GetParent())) Scroll->ScrollToStart();
	}
	UpdateReplicaPresentation();
	return true;
}

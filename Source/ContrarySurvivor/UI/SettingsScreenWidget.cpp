// Fill out your copyright notice in the Description page of Project Settings.

#include "ContrarySurvivor/UI/SettingsScreenWidget.h"
#include "ContrarySurvivor/ContrarySurvivor.h" // LogQA
#include "ContrarySurvivor/UI/StartScreenWidget.h" // UMainMenuSettings: адрес «Сообщить об ошибке»
#include "ContrarySurvivor/UI/OwnerTextGuard.h" // подписи владельца код не перезаписывает
#include "ContrarySurvivor/Analytics/DataConsentSubsystem.h" // номер версии сборки для отчёта
#include "Blueprint/WidgetTree.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/ScrollBox.h"
#include "Components/SizeBox.h"
#include "Components/Slider.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "HAL/PlatformProcess.h" // FPlatformProcess::LaunchURL («Сообщить об ошибке»)
#include "Styling/CoreStyle.h"

#define LOCTEXT_NAMESPACE "SettingsScreenWidget"

namespace
{
	// Вид кодового дерева-фолбэка. Живой вид экрана правится мышкой в WBP_Settings (ADR-048),
	// поэтому отдельной настраиваемой структуры стиля здесь нет — только разумные значения,
	// повторяющие палитру остальных модальных окон (главное меню, меню паузы).
	const FLinearColor DimColor(0.0f, 0.0f, 0.0f, 0.7f);
	const FLinearColor FrameColor(0.8f, 0.65f, 0.25f, 0.9f);
	const FLinearColor PanelColor(0.06f, 0.07f, 0.09f, 0.97f);
	const FLinearColor TitleColor(1.0f, 0.85f, 0.2f, 1.0f);
	const FLinearColor LabelColor(0.85f, 0.85f, 0.85f, 1.0f);
	const FLinearColor ValueColor(1.0f, 0.97f, 0.7f, 1.0f);
	const FLinearColor ButtonTextColor(0.05f, 0.05f, 0.05f, 1.0f);

}

// ---------------------------------------------------------------------------
// Чистые правила
// ---------------------------------------------------------------------------

ESlateVisibility USettingsScreenWidget::ReportBugVisibilityFor(const FString& BugReportUrl)
{
	return BugReportUrl.TrimStartAndEnd().IsEmpty()
		? ESlateVisibility::Collapsed : ESlateVisibility::Visible;
}

int32 USettingsScreenWidget::SliderValueToResolutionPercent(float SliderValue)
{
	const float Clamped = FMath::Clamp(SliderValue, 0.0f, 1.0f);
	const float Percent = FMath::Lerp(
		static_cast<float>(UContrarySurvivorGameUserSettings::MinResolutionScalePercent),
		static_cast<float>(UContrarySurvivorGameUserSettings::MaxResolutionScalePercent),
		Clamped);
	// Шаг 10 — правило одно на весь проект, живёт в настройках (спека: «с шагом 10»).
	return UContrarySurvivorGameUserSettings::SnapResolutionScalePercent(FMath::RoundToInt32(Percent));
}

float USettingsScreenWidget::ResolutionPercentToSliderValue(int32 Percent)
{
	const int32 Snapped = UContrarySurvivorGameUserSettings::SnapResolutionScalePercent(Percent);
	const int32 Span = UContrarySurvivorGameUserSettings::MaxResolutionScalePercent
		- UContrarySurvivorGameUserSettings::MinResolutionScalePercent;
	return static_cast<float>(Snapped - UContrarySurvivorGameUserSettings::MinResolutionScalePercent)
		/ static_cast<float>(Span);
}

// ---------------------------------------------------------------------------
// Жизненный цикл
// ---------------------------------------------------------------------------

void USettingsScreenWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	if (!WidgetTree)
	{
		return;
	}

	// Дерево владельца из WBP уже построено (детект как в StartScreenWidget/EndOfStoryWidget).
	bDesignerTree = (WidgetTree->RootWidget != nullptr);
	if (bDesignerTree)
	{
		struct { const UWidget* W; const TCHAR* Name; } Expected[] =
		{
			{ TitleText, TEXT("TitleText") },
			{ PresetValueText, TEXT("PresetValueText") },
			{ PresetLowButton, TEXT("PresetLowButton") }, { PresetMediumButton, TEXT("PresetMediumButton") },
			{ PresetHighButton, TEXT("PresetHighButton") }, { PresetAutoButton, TEXT("PresetAutoButton") },
			{ ResolutionSlider, TEXT("ResolutionSlider") }, { ResolutionValueText, TEXT("ResolutionValueText") },
			{ ResolutionMinusButton, TEXT("ResolutionMinusButton") },
			{ ResolutionPlusButton, TEXT("ResolutionPlusButton") },
			{ FrameLimitButton, TEXT("FrameLimitButton") }, { FrameLimitText, TEXT("FrameLimitText") },
			{ FpsCounterButton, TEXT("FpsCounterButton") }, { FpsCounterText, TEXT("FpsCounterText") },
			{ MusicSlider, TEXT("MusicSlider") }, { MusicValueText, TEXT("MusicValueText") },
			{ EffectsSlider, TEXT("EffectsSlider") }, { EffectsValueText, TEXT("EffectsValueText") },
			{ SensitivitySlider, TEXT("SensitivitySlider") }, { SensitivityValueText, TEXT("SensitivityValueText") },
			{ OpacitySlider, TEXT("OpacitySlider") }, { OpacityValueText, TEXT("OpacityValueText") },
			{ VibrationButton, TEXT("VibrationButton") }, { VibrationText, TEXT("VibrationText") },
			{ ReportBugButton, TEXT("ReportBugButton") }, { ReportBugText, TEXT("ReportBugText") },
			{ ResetProgressButton, TEXT("ResetProgressButton") }, { ResetProgressText, TEXT("ResetProgressText") },
			{ CloseButton, TEXT("CloseButton") }, { CloseText, TEXT("CloseText") },
			{ ConfirmPanel, TEXT("ConfirmPanel") }, { ConfirmTitleText, TEXT("ConfirmTitleText") },
			{ ConfirmYesButton, TEXT("ConfirmYesButton") }, { ConfirmNoButton, TEXT("ConfirmNoButton") },
		};
		int32 MissingCount = 0;
		for (const auto& Entry : Expected)
		{
			if (!Entry.W)
			{
				++MissingCount;
				UE_LOG(LogQA, Warning,
					TEXT("SettingsScreenWidget: кубик %s не найден в WBP_Settings — элемент отключён"),
					Entry.Name);
			}
		}
		// Однозначный ответ на вопрос «а что игрок вообще видит»: строка в журнал живой сессии.
		// Кодовое дерево-запаска при заполненном слоте НЕ участвует ВООБЩЕ — BuildCodeTree
		// стоит в ветке else ниже и сюда не попадает. Признак честный: движок строит дерево
		// владельца ДО этого места (UUserWidget::Initialize зовёт InitializeWidget блюпринт-
		// класса раньше, чем NativeOnInitialized — UserWidget.cpp:136-163, UE 5.5), поэтому
		// корень уже не пуст. Правит Ринат мышкой именно это окно.
		UE_LOG(LogQA, Display,
			TEXT("QA: SETTINGS-TREE окно настроек взято ИЗ АССЕТА WBP_Settings (кодовая запаска не строилась), недостающих кубиков %d. [settings: tree=asset missing=%d]"),
			MissingCount, MissingCount);
	}
	else
	{
		BuildCodeTree();
		UE_LOG(LogQA, Display,
			TEXT("QA: SETTINGS-TREE слот окна настроек ПУСТ — построено кодовое дерево-запаска (с прокруткой). [settings: tree=code]"));
	}

	// Клики и ползунки — в обоих путях: из WBP приходят сами кубики, обработчики всё равно наши.
	if (PresetLowButton)    { PresetLowButton->OnClicked.AddDynamic(this, &USettingsScreenWidget::HandlePresetLowClicked); }
	if (PresetMediumButton) { PresetMediumButton->OnClicked.AddDynamic(this, &USettingsScreenWidget::HandlePresetMediumClicked); }
	if (PresetHighButton)   { PresetHighButton->OnClicked.AddDynamic(this, &USettingsScreenWidget::HandlePresetHighClicked); }
	if (PresetAutoButton)   { PresetAutoButton->OnClicked.AddDynamic(this, &USettingsScreenWidget::HandlePresetAutoClicked); }
	if (ResolutionMinusButton) { ResolutionMinusButton->OnClicked.AddDynamic(this, &USettingsScreenWidget::HandleResolutionMinusClicked); }
	if (ResolutionPlusButton)  { ResolutionPlusButton->OnClicked.AddDynamic(this, &USettingsScreenWidget::HandleResolutionPlusClicked); }
	if (FrameLimitButton)   { FrameLimitButton->OnClicked.AddDynamic(this, &USettingsScreenWidget::HandleFrameLimitClicked); }
	if (FpsCounterButton)   { FpsCounterButton->OnClicked.AddDynamic(this, &USettingsScreenWidget::HandleFpsCounterClicked); }
	if (VibrationButton)    { VibrationButton->OnClicked.AddDynamic(this, &USettingsScreenWidget::HandleVibrationClicked); }
	if (ReportBugButton)    { ReportBugButton->OnClicked.AddDynamic(this, &USettingsScreenWidget::HandleReportBugClicked); }
	if (ResetProgressButton) { ResetProgressButton->OnClicked.AddDynamic(this, &USettingsScreenWidget::HandleResetProgressClicked); }
	if (ConfirmYesButton)   { ConfirmYesButton->OnClicked.AddDynamic(this, &USettingsScreenWidget::HandleConfirmYesClicked); }
	if (ConfirmNoButton)    { ConfirmNoButton->OnClicked.AddDynamic(this, &USettingsScreenWidget::HandleConfirmNoClicked); }
	if (CloseButton)        { CloseButton->OnClicked.AddDynamic(this, &USettingsScreenWidget::HandleCloseClicked); }

	if (ResolutionSlider)  { ResolutionSlider->OnValueChanged.AddDynamic(this, &USettingsScreenWidget::HandleResolutionSliderChanged); }
	if (MusicSlider)       { MusicSlider->OnValueChanged.AddDynamic(this, &USettingsScreenWidget::HandleMusicSliderChanged); }
	if (EffectsSlider)     { EffectsSlider->OnValueChanged.AddDynamic(this, &USettingsScreenWidget::HandleEffectsSliderChanged); }
	if (SensitivitySlider) { SensitivitySlider->OnValueChanged.AddDynamic(this, &USettingsScreenWidget::HandleSensitivitySliderChanged); }
	if (OpacitySlider)     { OpacitySlider->OnValueChanged.AddDynamic(this, &USettingsScreenWidget::HandleOpacitySliderChanged); }
}

void USettingsScreenWidget::NativeConstruct()
{
	Super::NativeConstruct();

	// Экран может открываться не один раз за сессию — значения и подписи освежаются при
	// каждом появлении (паттерн меню паузы и главного меню).
	RefreshFromSettings();
}

void USettingsScreenWidget::RefreshFromSettings()
{
	// Переспрос сброса не должен «переживать» закрытие экрана: открылись заново — обычный вид.
	ResetConfirmStage = EResetConfirmStage::None;

	const UContrarySurvivorGameUserSettings* Settings = UContrarySurvivorGameUserSettings::Get();
	if (Settings)
	{
		if (ResolutionSlider)
		{
			ResolutionSlider->SetValue(ResolutionPercentToSliderValue(Settings->GetResolutionScalePercent()));
		}
		if (MusicSlider)       { MusicSlider->SetValue(Settings->GetMusicVolume()); }
		if (EffectsSlider)     { EffectsSlider->SetValue(Settings->GetEffectsVolume()); }
		if (SensitivitySlider)
		{
			const float Span = UContrarySurvivorGameUserSettings::MaxControlSensitivity
				- UContrarySurvivorGameUserSettings::MinControlSensitivity;
			SensitivitySlider->SetValue((Settings->GetControlSensitivity()
				- UContrarySurvivorGameUserSettings::MinControlSensitivity) / Span);
		}
		if (OpacitySlider)
		{
			const float Span = UContrarySurvivorGameUserSettings::MaxTouchButtonsOpacity
				- UContrarySurvivorGameUserSettings::MinTouchButtonsOpacity;
			OpacitySlider->SetValue((Settings->GetTouchButtonsOpacity()
				- UContrarySurvivorGameUserSettings::MinTouchButtonsOpacity) / Span);
		}
	}

	RefreshLabels();
	RefreshConfirmPanel();
}

// ---------------------------------------------------------------------------
// Подписи
// ---------------------------------------------------------------------------

FIntPoint USettingsScreenWidget::GetViewportPixelSize() const
{
	// Спека требует показать «итоговые пиксели на этом экране» — берём реальный размер
	// вьюпорта. Его может не быть (headless/тест) — тогда подпись честно остаётся без пикселей.
	if (GEngine && GEngine->GameViewport)
	{
		FVector2D Size = FVector2D::ZeroVector;
		GEngine->GameViewport->GetViewportSize(Size);
		return FIntPoint(FMath::RoundToInt32(Size.X), FMath::RoundToInt32(Size.Y));
	}
	return FIntPoint::ZeroValue;
}

void USettingsScreenWidget::RefreshLabels()
{
	// ⛔ ПОДПИСИ ЭКРАНА — ПРАВДА В АССЕТЕ (решение лида 24.08.2026, ADR-077 п.0). Прежняя версия
	// ставила все заголовки и подписи кнопок жёстко зашитыми строками при каждом обновлении, и
	// правки владельца в WBP_Settings не доживали до экрана. Теперь код заполняет только пустой
	// кубик и своё кодовое дерево-запаску (UI/OwnerTextGuard.h).
	//
	// ⚠ Разделение здесь такое: неизменные подписи — владельца; строки со значением настройки —
	// живые данные, их ставит код; смешанные строки («Качество картинки: высокое») собираются
	// по шаблону, и владелец может задать СВОЮ формулировку, поставив в кубик {Value}.
	const UContrarySurvivorGameUserSettings* Settings = UContrarySurvivorGameUserSettings::Get();

	CaptureOwnerRowFormats();

	ContraryOwnerText::SetIfCodeOwns(TitleText, LOCTEXT("Title", "НАСТРОЙКИ"), bCodeTreeBuilt);
	ContraryOwnerText::SetIfCodeOwns(GraphicsHeaderText, LOCTEXT("GraphicsHeader", "Картинка"), bCodeTreeBuilt);
	ContraryOwnerText::SetIfCodeOwns(SoundHeaderText, LOCTEXT("SoundHeader", "Звук"), bCodeTreeBuilt);
	ContraryOwnerText::SetIfCodeOwns(ControlsHeaderText, LOCTEXT("ControlsHeader", "Управление"), bCodeTreeBuilt);
	ContraryOwnerText::SetIfCodeOwns(MiscHeaderText, LOCTEXT("MiscHeader", "Прочее"), bCodeTreeBuilt);

	// Названия ступеней качества — тоже подписи кнопок: владелец вправе назвать их по-своему.
	ContraryOwnerText::SetIfCodeOwns(PresetLowText,
		UContrarySurvivorGameUserSettings::MakePresetName(EContraryGraphicsPreset::Low), bCodeTreeBuilt);
	ContraryOwnerText::SetIfCodeOwns(PresetMediumText,
		UContrarySurvivorGameUserSettings::MakePresetName(EContraryGraphicsPreset::Medium), bCodeTreeBuilt);
	ContraryOwnerText::SetIfCodeOwns(PresetHighText,
		UContrarySurvivorGameUserSettings::MakePresetName(EContraryGraphicsPreset::High), bCodeTreeBuilt);
	ContraryOwnerText::SetIfCodeOwns(PresetAutoText,
		UContrarySurvivorGameUserSettings::MakePresetName(EContraryGraphicsPreset::Auto), bCodeTreeBuilt);

	if (PresetValueText)
	{
		// Спека: при «Авто» игрок обязан видеть, какой пресет выбран за него.
		const FText Value = Settings
			? UContrarySurvivorGameUserSettings::MakePresetLabel(Settings->GetQualityPreset(), Settings->GetEffectivePreset())
			: UContrarySurvivorGameUserSettings::MakePresetName(EContraryGraphicsPreset::Auto);
		FFormatNamedArguments Args;
		Args.Add(TEXT("Value"), Value);
		PresetValueText->SetText(FText::Format(
			ContraryOwnerText::FormatOwned(OwnerPresetRowFormat,
				LOCTEXT("PresetRow", "Качество картинки: {Value}"), bCodeTreeBuilt), Args));
	}

	ContraryOwnerText::SetIfCodeOwns(ResolutionLabelText,
		LOCTEXT("ResolutionRow", "Масштаб разрешения"), bCodeTreeBuilt);
	if (ResolutionValueText)
	{
		// Живые данные: проценты и реальные пиксели этого экрана. Подписи владельца тут нет.
		const int32 Percent = Settings ? Settings->GetResolutionScalePercent()
			: UContrarySurvivorGameUserSettings::DefaultResolutionScalePercent;
		ResolutionValueText->SetText(
			UContrarySurvivorGameUserSettings::MakeResolutionScaleLabel(Percent, GetViewportPixelSize()));
	}
	// Знаки «минус» и «плюс» на кнопках — подписи: владелец мог поставить свои значки.
	ContraryOwnerText::SetIfCodeOwns(ResolutionMinusText, LOCTEXT("Minus", "−"), bCodeTreeBuilt);
	ContraryOwnerText::SetIfCodeOwns(ResolutionPlusText, LOCTEXT("Plus", "+"), bCodeTreeBuilt);

	if (FrameLimitText)
	{
		const float Limit = Settings ? Settings->GetFrameRateLimit() : 0.0f;
		FText Value = LOCTEXT("FrameLimitOff", "без ограничений");
		if (Limit == 30.0f)
		{
			Value = LOCTEXT("FrameLimit30", "30 кадров");
		}
		else if (Limit == 60.0f)
		{
			Value = LOCTEXT("FrameLimit60", "60 кадров");
		}
		FFormatNamedArguments Args;
		Args.Add(TEXT("Value"), Value);
		FrameLimitText->SetText(FText::Format(
			ContraryOwnerText::FormatOwned(OwnerFrameLimitRowFormat,
				LOCTEXT("FrameLimitRow", "Ограничение кадров: {Value}"), bCodeTreeBuilt), Args));
	}
	if (FpsCounterText)
	{
		const bool bShown = Settings ? Settings->IsFpsCounterShown() : false;
		FFormatNamedArguments Args;
		Args.Add(TEXT("Value"), bShown ? LOCTEXT("On", "включён") : LOCTEXT("Off", "выключен"));
		FpsCounterText->SetText(FText::Format(
			ContraryOwnerText::FormatOwned(OwnerFpsCounterRowFormat,
				LOCTEXT("FpsCounterRow", "Счётчик кадров: {Value}"), bCodeTreeBuilt), Args));
	}

	ContraryOwnerText::SetIfCodeOwns(MusicLabelText, LOCTEXT("MusicRow", "Громкость музыки"), bCodeTreeBuilt);
	ContraryOwnerText::SetIfCodeOwns(EffectsLabelText, LOCTEXT("EffectsRow", "Громкость эффектов"), bCodeTreeBuilt);
	if (MusicValueText)
	{
		MusicValueText->SetText(UContrarySurvivorGameUserSettings::MakePercentLabel(
			Settings ? Settings->GetMusicVolume() : UContrarySurvivorGameUserSettings::DefaultVolume));
	}
	if (EffectsValueText)
	{
		EffectsValueText->SetText(UContrarySurvivorGameUserSettings::MakePercentLabel(
			Settings ? Settings->GetEffectsVolume() : UContrarySurvivorGameUserSettings::DefaultVolume));
	}

	ContraryOwnerText::SetIfCodeOwns(SensitivityLabelText,
		LOCTEXT("SensitivityRow", "Чувствительность управления"), bCodeTreeBuilt);
	ContraryOwnerText::SetIfCodeOwns(OpacityLabelText,
		LOCTEXT("OpacityRow", "Прозрачность экранных кнопок"), bCodeTreeBuilt);
	if (SensitivityValueText)
	{
		SensitivityValueText->SetText(UContrarySurvivorGameUserSettings::MakePercentLabel(
			Settings ? Settings->GetControlSensitivity() : UContrarySurvivorGameUserSettings::DefaultControlSensitivity));
	}
	if (OpacityValueText)
	{
		OpacityValueText->SetText(UContrarySurvivorGameUserSettings::MakePercentLabel(
			Settings ? Settings->GetTouchButtonsOpacity() : UContrarySurvivorGameUserSettings::DefaultTouchButtonsOpacity));
	}
	if (VibrationText)
	{
		const bool bOn = Settings ? Settings->IsVibrationEnabled() : true;
		FFormatNamedArguments Args;
		Args.Add(TEXT("Value"), bOn ? LOCTEXT("VibrationOn", "включена") : LOCTEXT("VibrationOff", "выключена"));
		VibrationText->SetText(FText::Format(
			ContraryOwnerText::FormatOwned(OwnerVibrationRowFormat,
				LOCTEXT("VibrationRow", "Вибрация: {Value}"), bCodeTreeBuilt), Args));
	}

	ContraryOwnerText::SetIfCodeOwns(ReportBugText, LOCTEXT("ReportBug", "Сообщить об ошибке"), bCodeTreeBuilt);
	ContraryOwnerText::SetIfCodeOwns(ResetProgressText, LOCTEXT("ResetProgress", "Сбросить прогресс"), bCodeTreeBuilt);
	ContraryOwnerText::SetIfCodeOwns(CloseText, LOCTEXT("Close", "Назад"), bCodeTreeBuilt);

	// Спека: «Сообщить об ошибке» ведёт в Telegram «с просьбой указать номер версии сборки».
	// Номер берём из того же места, что меню паузы и главное меню (UDataConsentSubsystem).
	if (ReportBugHintText)
	{
		const UDataConsentSubsystem* Consent = UDataConsentSubsystem::Get(this);
		FFormatNamedArguments Args;
		Args.Add(TEXT("Version"), Consent ? Consent->GetBuildVersionText() : FText::GetEmpty());
		ReportBugHintText->SetText(FText::Format(
			LOCTEXT("ReportBugHint", "В сообщении укажите номер сборки: {Version}"), Args));
	}

	// Пункт «Сообщить об ошибке» без адреса в конфиге спрятан целиком — то же правило,
	// что у «Сообщества» главного меню (ADR-062).
	const ESlateVisibility BugVisibility = ReportBugVisibilityFor(UMainMenuSettings::GetEffectiveBugReportUrl());
	SetRowVisibility(ReportBugButton, BugVisibility);
	SetRowVisibility(ReportBugHintText, BugVisibility);
}

void USettingsScreenWidget::RefreshConfirmPanel()
{
	const bool bAsking = ResetConfirmStage != EResetConfirmStage::None;

	if (ConfirmPanel)
	{
		ConfirmPanel->SetVisibility(bAsking ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	}
	if (!bAsking)
	{
		return;
	}

	// Двойной переспрос: два РАЗНЫХ вопроса подряд, второй прямо говорит о необратимости.
	//
	// ⚠ ЗДЕСЬ ТЕКСТ ОСТАЁТСЯ ЗА КОДОМ, и это осознанно (правило владельца из UI/OwnerTextGuard.h
	// на него не распространяется): вопрос и подпись согласия МЕНЯЮТСЯ между первой и второй
	// ступенью, то есть это состояние окна, а не постоянная подпись. Панель вне вопроса
	// спрятана целиком, так что подписи владельца игрок в этих кубиках не видит никогда.
	// Кнопка отказа — наоборот, всегда одна и та же, поэтому она ниже идёт как подпись владельца.
	if (ConfirmTitleText)
	{
		ConfirmTitleText->SetText(ResetConfirmStage == EResetConfirmStage::First
			? LOCTEXT("ResetAsk1", "Сбросить весь прогресс?")
			: LOCTEXT("ResetAsk2", "Точно стереть? Вернуть прогресс будет нельзя."));
	}
	if (ConfirmYesText)
	{
		ConfirmYesText->SetText(ResetConfirmStage == EResetConfirmStage::First
			? LOCTEXT("ResetYes1", "Да, сбросить")
			: LOCTEXT("ResetYes2", "Да, стереть навсегда"));
	}
	ContraryOwnerText::SetIfCodeOwns(ConfirmNoText, LOCTEXT("ResetNo", "Отмена"), bCodeTreeBuilt);
}

void USettingsScreenWidget::CaptureOwnerRowFormats()
{
	// Один раз и ДО первой записи: после неё в кубике лежит уже собранная строка со значением,
	// и шаблон владельца из неё не достать.
	if (bOwnerRowFormatsSaved)
	{
		return;
	}
	bOwnerRowFormatsSaved = true;
	ContraryOwnerText::Remember(PresetValueText, OwnerPresetRowFormat);
	ContraryOwnerText::Remember(FrameLimitText, OwnerFrameLimitRowFormat);
	ContraryOwnerText::Remember(FpsCounterText, OwnerFpsCounterRowFormat);
	ContraryOwnerText::Remember(VibrationText, OwnerVibrationRowFormat);
}

void USettingsScreenWidget::NotifyChanged()
{
	RefreshLabels();
	OnSettingsChanged.Broadcast();
}

// ---------------------------------------------------------------------------
// Обработчики
// ---------------------------------------------------------------------------

void USettingsScreenWidget::HandlePresetLowClicked()
{
	if (UContrarySurvivorGameUserSettings* Settings = UContrarySurvivorGameUserSettings::Get())
	{
		Settings->SetQualityPreset(EContraryGraphicsPreset::Low);
	}
	NotifyChanged();
}

void USettingsScreenWidget::HandlePresetMediumClicked()
{
	if (UContrarySurvivorGameUserSettings* Settings = UContrarySurvivorGameUserSettings::Get())
	{
		Settings->SetQualityPreset(EContraryGraphicsPreset::Medium);
	}
	NotifyChanged();
}

void USettingsScreenWidget::HandlePresetHighClicked()
{
	if (UContrarySurvivorGameUserSettings* Settings = UContrarySurvivorGameUserSettings::Get())
	{
		Settings->SetQualityPreset(EContraryGraphicsPreset::High);
	}
	NotifyChanged();
}

void USettingsScreenWidget::HandlePresetAutoClicked()
{
	if (UContrarySurvivorGameUserSettings* Settings = UContrarySurvivorGameUserSettings::Get())
	{
		Settings->SetQualityPreset(EContraryGraphicsPreset::Auto);
	}
	NotifyChanged();
}

void USettingsScreenWidget::HandleResolutionMinusClicked()
{
	UContrarySurvivorGameUserSettings* Settings = UContrarySurvivorGameUserSettings::Get();
	if (!Settings)
	{
		return;
	}
	Settings->SetResolutionScalePercent(Settings->GetResolutionScalePercent()
		- UContrarySurvivorGameUserSettings::ResolutionScaleStepPercent);
	if (ResolutionSlider)
	{
		ResolutionSlider->SetValue(ResolutionPercentToSliderValue(Settings->GetResolutionScalePercent()));
	}
	NotifyChanged();
}

void USettingsScreenWidget::HandleResolutionPlusClicked()
{
	UContrarySurvivorGameUserSettings* Settings = UContrarySurvivorGameUserSettings::Get();
	if (!Settings)
	{
		return;
	}
	Settings->SetResolutionScalePercent(Settings->GetResolutionScalePercent()
		+ UContrarySurvivorGameUserSettings::ResolutionScaleStepPercent);
	if (ResolutionSlider)
	{
		ResolutionSlider->SetValue(ResolutionPercentToSliderValue(Settings->GetResolutionScalePercent()));
	}
	NotifyChanged();
}

void USettingsScreenWidget::HandleResolutionSliderChanged(float NewValue)
{
	UContrarySurvivorGameUserSettings* Settings = UContrarySurvivorGameUserSettings::Get();
	if (!Settings)
	{
		return;
	}
	const int32 Percent = SliderValueToResolutionPercent(NewValue);
	if (Percent == Settings->GetResolutionScalePercent())
	{
		return; // палец ведёт внутри одного шага — лишний раз графику не пересобираем
	}
	Settings->SetResolutionScalePercent(Percent);
	NotifyChanged();
}

void USettingsScreenWidget::HandleFrameLimitClicked()
{
	if (UContrarySurvivorGameUserSettings* Settings = UContrarySurvivorGameUserSettings::Get())
	{
		Settings->CycleFrameRateLimit();
	}
	NotifyChanged();
}

void USettingsScreenWidget::HandleFpsCounterClicked()
{
	if (UContrarySurvivorGameUserSettings* Settings = UContrarySurvivorGameUserSettings::Get())
	{
		Settings->SetFpsCounterShown(!Settings->IsFpsCounterShown());
	}
	NotifyChanged();
}

void USettingsScreenWidget::HandleMusicSliderChanged(float NewValue)
{
	if (UContrarySurvivorGameUserSettings* Settings = UContrarySurvivorGameUserSettings::Get())
	{
		Settings->SetMusicVolume(NewValue);
	}
	NotifyChanged();
}

void USettingsScreenWidget::HandleEffectsSliderChanged(float NewValue)
{
	if (UContrarySurvivorGameUserSettings* Settings = UContrarySurvivorGameUserSettings::Get())
	{
		Settings->SetEffectsVolume(NewValue);
	}
	NotifyChanged();
}

void USettingsScreenWidget::HandleSensitivitySliderChanged(float NewValue)
{
	if (UContrarySurvivorGameUserSettings* Settings = UContrarySurvivorGameUserSettings::Get())
	{
		const float Span = UContrarySurvivorGameUserSettings::MaxControlSensitivity
			- UContrarySurvivorGameUserSettings::MinControlSensitivity;
		Settings->SetControlSensitivity(
			UContrarySurvivorGameUserSettings::MinControlSensitivity + FMath::Clamp(NewValue, 0.0f, 1.0f) * Span);
	}
	NotifyChanged();
}

void USettingsScreenWidget::HandleOpacitySliderChanged(float NewValue)
{
	if (UContrarySurvivorGameUserSettings* Settings = UContrarySurvivorGameUserSettings::Get())
	{
		const float Span = UContrarySurvivorGameUserSettings::MaxTouchButtonsOpacity
			- UContrarySurvivorGameUserSettings::MinTouchButtonsOpacity;
		Settings->SetTouchButtonsOpacity(
			UContrarySurvivorGameUserSettings::MinTouchButtonsOpacity + FMath::Clamp(NewValue, 0.0f, 1.0f) * Span);
	}
	NotifyChanged();
}

void USettingsScreenWidget::HandleVibrationClicked()
{
	if (UContrarySurvivorGameUserSettings* Settings = UContrarySurvivorGameUserSettings::Get())
	{
		Settings->SetVibrationEnabled(!Settings->IsVibrationEnabled());
	}
	NotifyChanged();
}

void USettingsScreenWidget::HandleReportBugClicked()
{
	const FString Url = UMainMenuSettings::GetEffectiveBugReportUrl();
	if (Url.IsEmpty())
	{
		// Пункт при пустом адресе спрятан целиком, штатно сюда не попасть — строка в журнал.
		UE_LOG(LogQA, Display, TEXT("QA: settings REPORT BUG clicked (no url in config)"));
		return;
	}
	FString Error;
	FPlatformProcess::LaunchURL(*Url, nullptr, &Error);
	UE_LOG(LogQA, Display, TEXT("QA: settings REPORT BUG clicked, url '%s'%s%s"),
		*Url, Error.IsEmpty() ? TEXT("") : TEXT(", error: "), *Error);
}

void USettingsScreenWidget::HandleResetProgressClicked()
{
	// Первое нажатие НИЧЕГО не стирает — открывает первый вопрос (спека: двойной переспрос).
	ResetConfirmStage = EResetConfirmStage::First;
	RefreshConfirmPanel();
	UE_LOG(LogQA, Display, TEXT("QA: settings RESET asked (stage 1)"));
}

void USettingsScreenWidget::HandleConfirmYesClicked()
{
	if (ResetConfirmStage == EResetConfirmStage::First)
	{
		// Второй вопрос — и он тоже ничего не стирает.
		ResetConfirmStage = EResetConfirmStage::Second;
		RefreshConfirmPanel();
		UE_LOG(LogQA, Display, TEXT("QA: settings RESET asked (stage 2)"));
		return;
	}
	if (ResetConfirmStage == EResetConfirmStage::Second)
	{
		// Стадия закрывается ДО сигнала владельцу: кешированный виджет при следующем показе
		// обязан открыться обычным экраном (та же ловушка, что у переспроса «Новая игра»).
		ResetConfirmStage = EResetConfirmStage::None;
		RefreshConfirmPanel();
		UE_LOG(LogQA, Display, TEXT("QA: settings RESET confirmed — wiping save"));
		OnResetProgressConfirmed.Broadcast();
	}
}

void USettingsScreenWidget::HandleConfirmNoClicked()
{
	ResetConfirmStage = EResetConfirmStage::None;
	RefreshConfirmPanel();
}

void USettingsScreenWidget::HandleCloseClicked()
{
	// Открытый переспрос закрывается вместе с экраном — «Назад» ничего не стирает.
	ResetConfirmStage = EResetConfirmStage::None;
	RefreshConfirmPanel();
	OnCloseRequested.Broadcast();
}

// ---------------------------------------------------------------------------
// Кодовое дерево-фолбэк
// ---------------------------------------------------------------------------

void USettingsScreenWidget::SetRowVisibility(UWidget* Widget, ESlateVisibility InVisibility)
{
	if (!Widget)
	{
		return;
	}
	UWidget* Row = Widget;
	if (USizeBox* Box = Cast<USizeBox>(Widget->GetParent()))
	{
		Row = Box;
	}
	Row->SetVisibility(InVisibility);
}

UTextBlock* USettingsScreenWidget::MakeSectionHeader(UVerticalBox* Column, const FName& Name, const FText& Caption)
{
	UTextBlock* Header = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), Name);
	Header->SetText(Caption);
	Header->SetFont(FCoreStyle::GetDefaultFontStyle("Bold", FMath::Max(8, Layout.HeaderFontSize)));
	Header->SetColorAndOpacity(FSlateColor(TitleColor));
	if (UVerticalBoxSlot* HeaderSlot = Column->AddChildToVerticalBox(Header))
	{
		HeaderSlot->SetPadding(FMargin(0.0f, Layout.SectionGap, 0.0f, Layout.RowGap * 0.75f));
	}
	return Header;
}

UButton* USettingsScreenWidget::MakeRowButton(UVerticalBox* Column, const FName& BaseName,
	const FText& Caption, TObjectPtr<UTextBlock>& OutCaption)
{
	// SizeBox задаёт габарит под палец (у UButton 5.5 нет SetPadding) — и он же прячется,
	// когда строка не нужна (иначе в колонке осталось бы пустое место).
	USizeBox* Box = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(),
		FName(*(BaseName.ToString() + TEXT("Box"))));
	Box->SetWidthOverride(Layout.RowButtonSize.X);
	Box->SetHeightOverride(Layout.RowButtonSize.Y);
	ButtonBoxes.Add(Box);

	UButton* Button = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), BaseName);
	Box->SetContent(Button);

	OutCaption = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(),
		FName(*(BaseName.ToString() + TEXT("Label"))));
	OutCaption->SetText(Caption);
	OutCaption->SetFont(FCoreStyle::GetDefaultFontStyle("Bold", FMath::Max(8, Layout.ButtonFontSize)));
	OutCaption->SetColorAndOpacity(FSlateColor(ButtonTextColor));
	OutCaption->SetJustification(ETextJustify::Center);
	Button->SetContent(OutCaption);

	if (UVerticalBoxSlot* BoxSlot = Column->AddChildToVerticalBox(Box))
	{
		BoxSlot->SetHorizontalAlignment(HAlign_Center);
		BoxSlot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, Layout.RowGap));
	}
	return Button;
}

USlider* USettingsScreenWidget::MakeRowSlider(UVerticalBox* Column, const FName& BaseName,
	const FText& Label, TObjectPtr<UTextBlock>& OutValueText)
{
	UTextBlock* LabelText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(),
		FName(*(BaseName.ToString() + TEXT("Caption"))));
	LabelText->SetText(Label);
	LabelText->SetFont(FCoreStyle::GetDefaultFontStyle("Regular", FMath::Max(8, Layout.LabelFontSize)));
	LabelText->SetColorAndOpacity(FSlateColor(LabelColor));
	Column->AddChildToVerticalBox(LabelText);

	USlider* Slider = WidgetTree->ConstructWidget<USlider>(USlider::StaticClass(), BaseName);
	Slider->SetStepSize(0.1f);
	if (UVerticalBoxSlot* SliderSlot = Column->AddChildToVerticalBox(Slider))
	{
		SliderSlot->SetPadding(FMargin(0.0f, 4.0f, 0.0f, 2.0f));
	}

	OutValueText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(),
		FName(*(BaseName.ToString() + TEXT("Value"))));
	OutValueText->SetFont(FCoreStyle::GetDefaultFontStyle("Regular", FMath::Max(8, Layout.LabelFontSize)));
	OutValueText->SetColorAndOpacity(FSlateColor(ValueColor));
	if (UVerticalBoxSlot* ValueSlot = Column->AddChildToVerticalBox(OutValueText))
	{
		ValueSlot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 10.0f));
	}
	return Slider;
}

void USettingsScreenWidget::BuildCodeTree()
{
	// Отметка «дерево наше»: только здесь код вправе писать поверх непустых подписей
	// (в окне владельца его текст не трогаем — UI/OwnerTextGuard.h).
	bCodeTreeBuilt = true;

	UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("SettingsRoot"));
	WidgetTree->RootWidget = Root;

	// Затемнение на весь экран. Visible — ловит хит-тест, чтобы клик мимо кнопок не ушёл в мир.
	DimBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("DimBorder"));
	DimBorder->SetBrushColor(DimColor);
	if (UCanvasPanelSlot* DimSlot = Root->AddChildToCanvas(DimBorder))
	{
		DimSlot->SetAnchors(FAnchors(0.0f, 0.0f, 1.0f, 1.0f));
		DimSlot->SetOffsets(FMargin(0.0f));
	}

	FrameBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("SettingsFrame"));
	FrameBorder->SetBrushColor(FrameColor);
	FrameBorder->SetPadding(FMargin(2.0f));

	PanelBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("SettingsPanel"));
	PanelBorder->SetBrushColor(PanelColor);
	PanelBorder->SetPadding(FMargin(24.0f, 18.0f));
	FrameBorder->SetContent(PanelBorder);

	// Настроек много, экран телефона низкий — список прокручивается пальцем.
	UScrollBox* Scroll = WidgetTree->ConstructWidget<UScrollBox>(UScrollBox::StaticClass(), TEXT("SettingsScroll"));
	PanelBorder->SetContent(Scroll);

	UVerticalBox* Column = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("SettingsColumn"));
	Scroll->AddChild(Column);

	TitleText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("TitleText"));
	TitleText->SetText(LOCTEXT("Title", "НАСТРОЙКИ"));
	TitleText->SetFont(FCoreStyle::GetDefaultFontStyle("Bold", FMath::Max(8, Layout.TitleFontSize)));
	TitleText->SetColorAndOpacity(FSlateColor(TitleColor));
	if (UVerticalBoxSlot* TitleSlot = Column->AddChildToVerticalBox(TitleText))
	{
		TitleSlot->SetHorizontalAlignment(HAlign_Center);
		TitleSlot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 10.0f));
	}

	// --- Картинка ---
	GraphicsHeaderText = MakeSectionHeader(Column, TEXT("GraphicsHeaderText"), LOCTEXT("GraphicsHeader", "Картинка"));

	PresetValueText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("PresetValueText"));
	PresetValueText->SetFont(FCoreStyle::GetDefaultFontStyle("Regular", FMath::Max(8, Layout.LabelFontSize)));
	PresetValueText->SetColorAndOpacity(FSlateColor(ValueColor));
	if (UVerticalBoxSlot* PresetSlot = Column->AddChildToVerticalBox(PresetValueText))
	{
		PresetSlot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 6.0f));
	}

	PresetLowButton = MakeRowButton(Column, TEXT("PresetLowButton"),
		UContrarySurvivorGameUserSettings::MakePresetName(EContraryGraphicsPreset::Low), PresetLowText);
	PresetMediumButton = MakeRowButton(Column, TEXT("PresetMediumButton"),
		UContrarySurvivorGameUserSettings::MakePresetName(EContraryGraphicsPreset::Medium), PresetMediumText);
	PresetHighButton = MakeRowButton(Column, TEXT("PresetHighButton"),
		UContrarySurvivorGameUserSettings::MakePresetName(EContraryGraphicsPreset::High), PresetHighText);
	PresetAutoButton = MakeRowButton(Column, TEXT("PresetAutoButton"),
		UContrarySurvivorGameUserSettings::MakePresetName(EContraryGraphicsPreset::Auto), PresetAutoText);

	ResolutionLabelText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("ResolutionLabelText"));
	ResolutionLabelText->SetText(LOCTEXT("ResolutionRow", "Масштаб разрешения"));
	ResolutionLabelText->SetFont(FCoreStyle::GetDefaultFontStyle("Regular", FMath::Max(8, Layout.LabelFontSize)));
	ResolutionLabelText->SetColorAndOpacity(FSlateColor(LabelColor));
	Column->AddChildToVerticalBox(ResolutionLabelText);

	ResolutionSlider = WidgetTree->ConstructWidget<USlider>(USlider::StaticClass(), TEXT("ResolutionSlider"));
	// Шаг ползунка — ровно шаг спеки (10% от 50 до 100 = пять шагов на всю длину).
	ResolutionSlider->SetStepSize(1.0f / 5.0f);
	if (UVerticalBoxSlot* ResSliderSlot = Column->AddChildToVerticalBox(ResolutionSlider))
	{
		ResSliderSlot->SetPadding(FMargin(0.0f, 4.0f, 0.0f, 2.0f));
	}

	ResolutionValueText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("ResolutionValueText"));
	ResolutionValueText->SetFont(FCoreStyle::GetDefaultFontStyle("Regular", FMath::Max(8, Layout.LabelFontSize)));
	ResolutionValueText->SetColorAndOpacity(FSlateColor(ValueColor));
	Column->AddChildToVerticalBox(ResolutionValueText);

	// Кнопки шага рядом с ползунком: на телефоне точное попадание пальцем в шаг ползунка
	// неудобно, а шаг фиксированный — «−» и «+» дают его гарантированно.
	ResolutionMinusButton = MakeRowButton(Column, TEXT("ResolutionMinusButton"), LOCTEXT("Minus", "−"), ResolutionMinusText);
	ResolutionPlusButton = MakeRowButton(Column, TEXT("ResolutionPlusButton"), LOCTEXT("Plus", "+"), ResolutionPlusText);
	// Кнопки шага — квадратные, а не во всю строку (в них один знак).
	auto ShrinkToSmall = [this](UButton* Button)
	{
		if (Button)
		{
			if (USizeBox* Box = Cast<USizeBox>(Button->GetParent()))
			{
				Box->SetWidthOverride(Layout.SmallButtonSize.X);
				Box->SetHeightOverride(Layout.SmallButtonSize.Y);
			}
		}
	};
	ShrinkToSmall(ResolutionMinusButton);
	ShrinkToSmall(ResolutionPlusButton);

	FrameLimitButton = MakeRowButton(Column, TEXT("FrameLimitButton"), FText::GetEmpty(), FrameLimitText);
	FpsCounterButton = MakeRowButton(Column, TEXT("FpsCounterButton"), FText::GetEmpty(), FpsCounterText);

	// --- Звук ---
	SoundHeaderText = MakeSectionHeader(Column, TEXT("SoundHeaderText"), LOCTEXT("SoundHeader", "Звук"));
	MusicSlider = MakeRowSlider(Column, TEXT("MusicSlider"), LOCTEXT("MusicRow", "Громкость музыки"), MusicValueText);
	EffectsSlider = MakeRowSlider(Column, TEXT("EffectsSlider"), LOCTEXT("EffectsRow", "Громкость эффектов"), EffectsValueText);

	// --- Управление ---
	ControlsHeaderText = MakeSectionHeader(Column, TEXT("ControlsHeaderText"), LOCTEXT("ControlsHeader", "Управление"));
	SensitivitySlider = MakeRowSlider(Column, TEXT("SensitivitySlider"),
		LOCTEXT("SensitivityRow", "Чувствительность управления"), SensitivityValueText);
	OpacitySlider = MakeRowSlider(Column, TEXT("OpacitySlider"),
		LOCTEXT("OpacityRow", "Прозрачность экранных кнопок"), OpacityValueText);
	VibrationButton = MakeRowButton(Column, TEXT("VibrationButton"), FText::GetEmpty(), VibrationText);

	// --- Прочее ---
	MiscHeaderText = MakeSectionHeader(Column, TEXT("MiscHeaderText"), LOCTEXT("MiscHeader", "Прочее"));
	ReportBugButton = MakeRowButton(Column, TEXT("ReportBugButton"), LOCTEXT("ReportBug", "Сообщить об ошибке"), ReportBugText);

	ReportBugHintText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("ReportBugHintText"));
	ReportBugHintText->SetAutoWrapText(true);
	ReportBugHintText->SetFont(FCoreStyle::GetDefaultFontStyle("Regular", 12));
	ReportBugHintText->SetColorAndOpacity(FSlateColor(LabelColor));
	if (UVerticalBoxSlot* HintSlot = Column->AddChildToVerticalBox(ReportBugHintText))
	{
		HintSlot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, Layout.RowGap));
	}

	ResetProgressButton = MakeRowButton(Column, TEXT("ResetProgressButton"),
		LOCTEXT("ResetProgress", "Сбросить прогресс"), ResetProgressText);
	CloseButton = MakeRowButton(Column, TEXT("CloseButton"), LOCTEXT("Close", "Назад"), CloseText);

	if (UCanvasPanelSlot* PanelSlot = Root->AddChildToCanvas(FrameBorder))
	{
		PanelSlot->SetAnchors(FAnchors(0.5f, 0.5f));
		PanelSlot->SetAlignment(FVector2D(0.5f, 0.5f));
		PanelSlot->SetPosition(FVector2D::ZeroVector);
		PanelSlot->SetSize(Layout.PanelSize); // прокрутка требует ограниченной высоты
	}

	// --- Панель двойного переспроса поверх экрана (по умолчанию спрятана) ---
	ConfirmPanel = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("ConfirmPanel"));
	ConfirmPanel->SetBrushColor(PanelColor);
	ConfirmPanel->SetPadding(FMargin(24.0f, 20.0f));
	ConfirmPanel->SetVisibility(ESlateVisibility::Collapsed);

	UVerticalBox* ConfirmColumn = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("ConfirmColumn"));
	ConfirmPanel->SetContent(ConfirmColumn);

	ConfirmTitleText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("ConfirmTitleText"));
	ConfirmTitleText->SetAutoWrapText(true);
	ConfirmTitleText->SetJustification(ETextJustify::Center);
	ConfirmTitleText->SetFont(FCoreStyle::GetDefaultFontStyle("Bold", FMath::Max(8, Layout.HeaderFontSize)));
	ConfirmTitleText->SetColorAndOpacity(FSlateColor(TitleColor));
	if (UVerticalBoxSlot* ConfirmTitleSlot = ConfirmColumn->AddChildToVerticalBox(ConfirmTitleText))
	{
		ConfirmTitleSlot->SetHorizontalAlignment(HAlign_Center);
		ConfirmTitleSlot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 16.0f));
	}
	ConfirmYesButton = MakeRowButton(ConfirmColumn, TEXT("ConfirmYesButton"), FText::GetEmpty(), ConfirmYesText);
	ConfirmNoButton = MakeRowButton(ConfirmColumn, TEXT("ConfirmNoButton"), LOCTEXT("ResetNo", "Отмена"), ConfirmNoText);

	if (UCanvasPanelSlot* ConfirmSlot = Root->AddChildToCanvas(ConfirmPanel))
	{
		ConfirmSlot->SetAnchors(FAnchors(0.5f, 0.5f));
		ConfirmSlot->SetAlignment(FVector2D(0.5f, 0.5f));
		ConfirmSlot->SetPosition(FVector2D::ZeroVector);
		ConfirmSlot->SetAutoSize(true);
	}
}

// --- Модальный барьер: события мимо кнопок не идут дальше в мир ---

FReply USettingsScreenWidget::NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	Super::NativeOnMouseButtonDown(InGeometry, InMouseEvent);
	return FReply::Handled();
}

FReply USettingsScreenWidget::NativeOnMouseButtonUp(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	Super::NativeOnMouseButtonUp(InGeometry, InMouseEvent);
	return FReply::Handled();
}

FReply USettingsScreenWidget::NativeOnTouchStarted(const FGeometry& InGeometry, const FPointerEvent& InGestureEvent)
{
	Super::NativeOnTouchStarted(InGeometry, InGestureEvent);
	return FReply::Handled();
}

FReply USettingsScreenWidget::NativeOnTouchEnded(const FGeometry& InGeometry, const FPointerEvent& InGestureEvent)
{
	Super::NativeOnTouchEnded(InGeometry, InGestureEvent);
	return FReply::Handled();
}

#undef LOCTEXT_NAMESPACE

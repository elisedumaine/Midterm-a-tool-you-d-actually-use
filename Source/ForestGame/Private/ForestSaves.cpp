#include "ForestSaves.h"

#include "ForestBlocks.h"
#include "ForestBonds.h"
#include "ForestEndlessWorld.h"
#include "ForestGameInstance.h"
#include "ForestGameManager.h"
#include "ForestGods.h"
#include "ForestHouse.h"
#include "ForestIsland.h"
#include "ForestJournal.h"
#include "ForestLanguage.h"
#include "ForestLife.h"
#include "ForestSeasons.h"
#include "ForestSky.h"
#include "ForestSpirit.h"
#include "ForestStyle.h"

#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Paths.h"
#include "HAL/IConsoleManager.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
	const TCHAR* Section = TEXT("ForestGame");
	int32 PendingSlot = 0;
	bool bCleanupHooked = false;

	FString CardName(int32 Slot)
	{
		return FString::Printf(TEXT("ForestJourney_%d"), Slot);
	}

	FString SaveFolder()
	{
		return FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("SaveGames"));
	}

	/** Does this save file belong to that journey?  (Journey 1 keeps the old names.) */
	bool Belongs(const FString& File, int32 Slot)
	{
		if (File.StartsWith(TEXT("ForestJourney_")))
		{
			return false;
		}
		if (Slot == 1)
		{
			return File.StartsWith(TEXT("Forest"));
		}
		return File.StartsWith(FString::Printf(TEXT("Voyage%d_"), Slot));
	}

	void SetActive(int32 Slot)
	{
		GConfig->SetInt(Section, TEXT("Journey"), FMath::Clamp(Slot, 1, ForestSaves::Count), GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}

	// Tests and the presentation (no clicks needed).
	FAutoConsoleCommandWithWorld GSaveCommand(
		TEXT("Forest.Save"),
		TEXT("Save the journey being played now."),
		FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
		{
			if (UForestSaves* Saves = UForestSaves::Get(World)) Saves->SaveNow(true);
		}));

	FAutoConsoleCommandWithWorld GJourneysCommand(
		TEXT("Forest.Journeys"),
		TEXT("Open the journeys window."),
		FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
		{
			if (UForestSaves* Saves = UForestSaves::Get(World)) Saves->OpenJourneys(!ForestSaves::IsPlaying(World));
		}));

	FAutoConsoleCommandWithWorld GContinueCommand(
		TEXT("Forest.Continue"),
		TEXT("From the title: wake up where the journey stopped (like CONTINUE)."),
		FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
		{
			if (UForestGameInstance* Game = World ? Cast<UForestGameInstance>(World->GetGameInstance()) : nullptr) Game->ResumeHere();
		}));

	FAutoConsoleCommandWithWorldAndArgs GJourneyCommand(
		TEXT("Forest.Journey"),
		TEXT("Forest.Journey <1-3>: leave for that journey and resume it (or begin it if it is new)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			const int32 Slot = Args.Num() > 0 ? FCString::Atoi(*Args[0]) : 1;
			if (UForestSaves* Saves = UForestSaves::Get(World))
			{
				Saves->Travel(Slot, UForestSaves::Card(Slot) ? EForestAfterLoad::Resume : EForestAfterLoad::NewJourney);
			}
		}));
}

int32 ForestSaves::Active()
{
	int32 Slot = 1;
	GConfig->GetInt(Section, TEXT("Journey"), Slot, GGameUserSettingsIni);
	return FMath::Clamp(Slot, 1, Count);
}

FString ForestSaves::Name(const FString& Base)
{
	const int32 Slot = Active();
	return Slot == 1 ? Base : FString::Printf(TEXT("Voyage%d_%s"), Slot, *Base);
}

bool ForestSaves::IsPlaying(const UWorld* World)
{
	const APlayerController* Controller = World ? World->GetFirstPlayerController() : nullptr;
	return Controller && Controller->GetPawn() && !Controller->IsMoveInputIgnored();
}

void FForestSaveFlush::All(UWorld* World)
{
	if (!World)
	{
		return;
	}
	if (UForestBlocks* Blocks = UForestBlocks::Get(World)) Blocks->SaveBlocks();
	if (UForestBonds* Bonds = UForestBonds::Get(World)) Bonds->SaveBonds();
	if (AForestEndlessWorld* Endless = AForestEndlessWorld::Get(World)) Endless->SaveGathered();
	if (AForestGameManager* Manager = AForestGameManager::Get(World)) Manager->SaveCamp();
	if (UForestGods* Gods = UForestGods::Get(World)) { if (Gods->bStarted) Gods->SaveGods(); }
	if (UForestHouse* House = UForestHouse::Get(World)) House->SaveHouses();
	if (UForestIsland* Island = UForestIsland::Get(World)) { if (Island->bStarted) Island->SaveIsland(); }
	if (UForestJournal* Journal = UForestJournal::Get(World)) Journal->SaveJournal();
	if (UForestLife* Life = UForestLife::Get(World)) Life->SaveLife();
	if (UForestSpirit* Spirit = UForestSpirit::Get(World)) { if (Spirit->bStarted) Spirit->SaveSpirit(); }
}

// --- The journeys window ----------------------------------------------------------------

namespace
{
	class SForestJourneys : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SForestJourneys) {}
			SLATE_ARGUMENT(TWeakObjectPtr<UForestSaves>, Saves)
		SLATE_END_ARGS()

		virtual bool SupportsKeyboardFocus() const override { return true; }

		virtual FReply OnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override
		{
			if (Event.GetKey() == EKeys::Escape || Event.GetKey() == EKeys::P)
			{
				if (Saves.IsValid())
				{
					Saves->CloseJourneys();
				}
				return FReply::Handled();
			}
			return FReply::Unhandled();
		}

		TSharedRef<SWidget> Button(TFunction<FString()> Label, TFunction<void()> Click, TFunction<bool()> Shown, bool bMain)
		{
			return SNew(SButton)
				.ButtonStyle(&ForestStyle::Button())
				.Visibility_Lambda([Shown]() { return Shown() ? EVisibility::Visible : EVisibility::Collapsed; })
				.ContentPadding(FMargin(18.0f, 6.0f))
				.ButtonColorAndOpacity(bMain ? FLinearColor(0.95f, 0.78f, 0.45f, 0.34f) : FLinearColor(0.2f, 0.2f, 0.2f, 0.3f))
				.OnClicked_Lambda([Click]() { Click(); return FReply::Handled(); })
				[
					SNew(STextBlock)
					.Font(ForestStyle::BodyFont(13))
					.ColorAndOpacity(ForestStyle::Cream)
					.Text_Lambda([Label]() { return FText::FromString(Label()); })
				];
		}

		TSharedRef<SWidget> Card(int32 Slot)
		{
			TWeakObjectPtr<UForestSaves> Weak = Saves;
			auto Used = [Slot]() { return UForestSaves::Card(Slot) != nullptr; };
			auto Playing = [Slot]() { return ForestSaves::Active() == Slot; };
			auto FromTitle = [Weak]() { return Weak.IsValid() && Weak->IsFromTitle(); };
			return SNew(SBox)
				.WidthOverride(560.0f)
				.Padding(FMargin(0.0f, 6.0f))
				[
					SNew(SBorder)
					.BorderImage(ForestStyle::Card())
					.BorderBackgroundColor_Lambda([Playing]() { return Playing() ? ForestStyle::CardChosen : ForestStyle::CardIdle; })
					.Padding(FMargin(18.0f, 12.0f))
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot()
						.AutoHeight()
						[
							SNew(STextBlock)
							.Font(ForestStyle::TitleFont(16))
							.ColorAndOpacity(ForestStyle::Gold)
							.Text_Lambda([Slot, Playing]()
							{
								return FText::FromString(FOREST_PRINTF(TEXT("Journey %d%s"), TEXT("Voyage %d%s"), Slot,
									Playing() ? *FString(ForestLanguage::Pick(TEXT("  ·  being played"), TEXT("  ·  en cours"))) : TEXT("")));
							})
						]
						+ SVerticalBox::Slot()
						.AutoHeight()
						.Padding(0.0f, 3.0f)
						[
							SNew(STextBlock)
							.Font(ForestStyle::BodyFont(13))
							.ColorAndOpacity(ForestStyle::Cream)
							.Text_Lambda([Slot]() { return FText::FromString(UForestSaves::Describe(Slot)); })
						]
						+ SVerticalBox::Slot()
						.AutoHeight()
						.Padding(0.0f, 0.0f, 0.0f, 8.0f)
						[
							SNew(STextBlock)
							.Font(FCoreStyle::GetDefaultFontStyle("Italic", 12))
							.ColorAndOpacity(ForestStyle::Dim)
							.Text_Lambda([Slot]() { return FText::FromString(UForestSaves::Verse(Slot)); })
						]
						+ SVerticalBox::Slot()
						.AutoHeight()
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().AutoWidth().Padding(0.0f, 0.0f, 10.0f, 0.0f)
							[
								// Resume it (from the title, or another journey from the pause menu).
								Button([]() { return FString(ForestLanguage::Pick(TEXT("Resume"), TEXT("Reprendre"))); },
									[Weak, Slot, Playing, FromTitle]()
									{
										if (!Weak.IsValid()) return;
										UGameInstance* Instance = Weak->GetWorld() ? Weak->GetWorld()->GetGameInstance() : nullptr;
										if (FromTitle() && Playing())
										{
											// This journey is the one loaded behind the title: just wake up in it.
											Weak->CloseJourneys();
											if (UForestGameInstance* Game = Cast<UForestGameInstance>(Instance)) Game->ResumeHere();
										}
										else
										{
											Weak->Travel(Slot, EForestAfterLoad::Resume);
										}
									},
									[Used, Playing, FromTitle]() { return Used() && (FromTitle() || !Playing()); }, true)
							]
							+ SHorizontalBox::Slot().AutoWidth().Padding(0.0f, 0.0f, 10.0f, 0.0f)
							[
								Button([]() { return FString(ForestLanguage::Pick(TEXT("Save now"), TEXT("Sauvegarder"))); },
									[Weak]() { if (Weak.IsValid()) Weak->SaveNow(true); },
									[Playing, FromTitle]() { return Playing() && !FromTitle(); }, true)
							]
							+ SHorizontalBox::Slot().AutoWidth().Padding(0.0f, 0.0f, 10.0f, 0.0f)
							[
								Button([]() { return FString(ForestLanguage::Pick(TEXT("Begin this journey"), TEXT("Commencer ce voyage"))); },
									[Weak, Slot]() { if (Weak.IsValid()) Weak->Travel(Slot, EForestAfterLoad::NewJourney); },
									[Used]() { return !Used(); }, true)
							]
							+ SHorizontalBox::Slot().AutoWidth()
							[
								Button([Weak, Slot]()
									{
										return FString(Weak.IsValid() && Weak->ErasePending == Slot
											? ForestLanguage::Pick(TEXT("Really erase?"), TEXT("Vraiment effacer ?"))
											: ForestLanguage::Pick(TEXT("Erase"), TEXT("Effacer")));
									},
									[Weak, Slot]()
									{
										if (!Weak.IsValid()) return;
										if (Weak->ErasePending == Slot)
										{
											UForestSaves::Erase(Slot);
											Weak->ErasePending = 0;
										}
										else
										{
											Weak->ErasePending = Slot;
										}
									},
									[Used, Playing]() { return Used() && !Playing(); }, false)
							]
						]
					]
				];
		}

		void Construct(const FArguments& Args)
		{
			Saves = Args._Saves;
			TWeakObjectPtr<UForestSaves> Weak = Saves;
			TSharedRef<SVerticalBox> Cards = SNew(SVerticalBox);
			for (int32 Slot = 1; Slot <= ForestSaves::Count; ++Slot)
			{
				Cards->AddSlot().AutoHeight()[Card(Slot)];
			}
			ChildSlot
			[
				SNew(SOverlay)
				+ SOverlay::Slot()
				[
					SNew(SBorder)
					.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
					.BorderBackgroundColor(FLinearColor(0.01f, 0.015f, 0.02f, 0.55f))
				]
				+ SOverlay::Slot()
				.HAlign(HAlign_Center)
				.VAlign(VAlign_Center)
				[
					SNew(SBorder)
					.BorderImage(ForestStyle::Panel())
					.Padding(FMargin(30.0f, 22.0f))
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot()
						.AutoHeight()
						.HAlign(HAlign_Center)
						[
							SNew(STextBlock)
							.Font(ForestStyle::TitleFont(24))
							.ColorAndOpacity(ForestStyle::Gold)
							.Text_Lambda([]() { return FText::FromString(ForestLanguage::Pick(TEXT("Your journeys"), TEXT("Tes voyages"))); })
						]
						+ SVerticalBox::Slot()
						.AutoHeight()
						.HAlign(HAlign_Center)
						.Padding(0.0f, 2.0f, 0.0f, 14.0f)
						[
							SNew(STextBlock)
							.Font(FCoreStyle::GetDefaultFontStyle("Italic", 14))
							.ColorAndOpacity(ForestStyle::Cream)
							.Text_Lambda([]() { return FText::FromString(ForestLanguage::Pick(
								TEXT("Each journey keeps its own forest, and remembers you."),
								TEXT("Chaque voyage garde sa forêt, et se souvient de toi."))); })
						]
						+ SVerticalBox::Slot().AutoHeight()[Cards]
						+ SVerticalBox::Slot()
						.AutoHeight()
						.HAlign(HAlign_Center)
						.Padding(0.0f, 14.0f, 0.0f, 0.0f)
						[
							Button([]() { return FString(ForestLanguage::Pick(TEXT("Close"), TEXT("Fermer"))); },
								[Weak]() { if (Weak.IsValid()) Weak->CloseJourneys(); }, []() { return true; }, false)
						]
					]
				]
			];
		}

		TWeakObjectPtr<UForestSaves> Saves;
	};

	/** "Journey saved": a small word at the bottom of the screen. */
	class SForestSaveToast : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SForestSaveToast) {}
			SLATE_ARGUMENT(TWeakObjectPtr<UForestSaves>, Saves)
		SLATE_END_ARGS()

		void Construct(const FArguments& Args)
		{
			TWeakObjectPtr<UForestSaves> Weak = Args._Saves;
			ChildSlot
			[
				SNew(SOverlay)
				.Visibility(EVisibility::HitTestInvisible)
				+ SOverlay::Slot()
				.HAlign(HAlign_Right)
				.VAlign(VAlign_Bottom)
				.Padding(FMargin(0.0f, 0.0f, 36.0f, 30.0f))
				[
					SNew(STextBlock)
					.Font(FCoreStyle::GetDefaultFontStyle("Italic", 15))
					.ShadowOffset(FVector2D(0.0f, 2.0f))
					.ShadowColorAndOpacity(FLinearColor(0.0f, 0.0f, 0.0f, 0.6f))
					.ColorAndOpacity_Lambda([Weak]()
					{
						const float Alpha = Weak.IsValid() ? FMath::Clamp(Weak->ToastTime / 1.2f, 0.0f, 1.0f) : 0.0f;
						return FSlateColor(FLinearColor(0.98f, 0.92f, 0.75f, Alpha));
					})
					.Text_Lambda([Weak]() { return FText::FromString(Weak.IsValid() ? Weak->Toast : FString()); })
				]
			];
		}
	};
}

// --- The subsystem ------------------------------------------------------------------------

bool UForestSaves::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UForestSaves::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UForestSaves, STATGROUP_Tickables);
}

UForestSaves* UForestSaves::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UForestSaves>() : nullptr;
}

void UForestSaves::Deinitialize()
{
	// Every system writes its own file on the way out; the card goes with them.
	if (bLoadedCard)
	{
		WriteCard();
	}
	for (TSharedPtr<SWidget>* Widget : {&Window, &ToastWidget})
	{
		if (Widget->IsValid() && Viewport.IsValid())
		{
			Viewport->RemoveViewportWidgetContent(Widget->ToSharedRef());
		}
		Widget->Reset();
	}
	Super::Deinitialize();
}

UForestJourneySave* UForestSaves::Card(int32 Slot)
{
	if (!UGameplayStatics::DoesSaveGameExist(CardName(Slot), 0))
	{
		return nullptr;
	}
	return Cast<UForestJourneySave>(UGameplayStatics::LoadGameFromSlot(CardName(Slot), 0));
}

FString UForestSaves::Describe(int32 Slot)
{
	const UForestJourneySave* Saved = Card(Slot);
	if (!Saved)
	{
		return ForestLanguage::Pick(TEXT("An untouched forest."), TEXT("Une forêt encore intacte."));
	}
	const int32 Hours = FMath::FloorToInt(Saved->Hour);
	const int32 Minutes = FMath::FloorToInt((Saved->Hour - Hours) * 60.0f);
	const TCHAR* EnglishSeasons[] = {TEXT("Spring"), TEXT("Summer"), TEXT("Autumn"), TEXT("Winter")};
	const TCHAR* FrenchSeasons[] = {TEXT("Printemps"), TEXT("Été"), TEXT("Automne"), TEXT("Hiver")};
	const int32 Season = FMath::Clamp(Saved->Season, 0, 3);
	const FDateTime When = Saved->When;
	return FOREST_PRINTF(TEXT("Day %d  ·  %02d:%02d  ·  %s  ·  saved %02d/%02d/%d %02d:%02d  ·  %d min played"),
		TEXT("Jour %d  ·  %02d h %02d  ·  %s  ·  sauvé le %02d/%02d/%d à %02d h %02d  ·  %d min de jeu"),
		Saved->Day, Hours, Minutes, ForestLanguage::Pick(EnglishSeasons[Season], FrenchSeasons[Season]),
		When.GetDay(), When.GetMonth(), When.GetYear(), When.GetHour(), When.GetMinute(), FMath::RoundToInt(Saved->PlaySeconds / 60.0f));
}

FString UForestSaves::Verse(int32 Slot)
{
	const UForestJourneySave* Saved = Card(Slot);
	if (!Saved)
	{
		return ForestLanguage::Pick(TEXT("Nobody has walked here yet."), TEXT("Personne n'y a encore marché."));
	}
	const float Hour = Saved->Hour;
	if (Hour < 5.0f || Hour >= 21.0f)
		return ForestLanguage::Pick(TEXT("You fell asleep under the stars."), TEXT("Tu t'es endormi·e sous les étoiles."));
	if (Hour < 8.0f)
		return ForestLanguage::Pick(TEXT("You stopped as the dew was rising."), TEXT("Tu t'es arrêté·e quand montait la rosée."));
	if (Hour < 17.0f)
		return ForestLanguage::Pick(TEXT("The forest kept your footsteps in the moss."), TEXT("La forêt a gardé tes pas dans la mousse."));
	return ForestLanguage::Pick(TEXT("You stopped in the golden light of evening."), TEXT("Tu t'es arrêté·e dans la lumière dorée du soir."));
}

void UForestSaves::WriteCard() const
{
	UWorld* World = GetWorld();
	UForestJourneySave* Saved = Cast<UForestJourneySave>(UGameplayStatics::CreateSaveGameObject(UForestJourneySave::StaticClass()));
	if (!World || !Saved)
	{
		return;
	}
	Saved->When = FDateTime::Now();
	Saved->PlaySeconds = PlaySeconds;
	Saved->Level = UGameplayStatics::GetCurrentLevelName(World, true);
	if (const AForestSky* Sky = AForestSky::Get(World))
	{
		// The days of survival (as in the corner), not the sky's count that restarts each Play.
		const UForestLife* Life = UForestLife::Get(World);
		Saved->Day = Life ? Life->GetSurvivalDay() : Sky->GetDay();
		Saved->Hour = Sky->GetHour();
		Saved->Weather = Sky->GetWeather();
	}
	if (const UForestSeasons* Seasons = UForestSeasons::Get(World))
	{
		Saved->Season = int32(Seasons->GetSeason());
	}
	if (const APawn* Player = UGameplayStatics::GetPlayerPawn(World, 0))
	{
		Saved->Location = Player->GetActorLocation();
		Saved->Yaw = Player->GetActorRotation().Yaw;
	}
	UGameplayStatics::SaveGameToSlot(Saved, CardName(ForestSaves::Active()), 0);
}

void UForestSaves::SaveNow(bool bTell)
{
	if (!bLoadedCard)
	{
		return;   // not played yet in this world: the files on disk are already right
	}
	FForestSaveFlush::All(GetWorld());
	WriteCard();
	AutoTimer = 180.0f;
	if (bTell)
	{
		Toast = ForestLanguage::Pick(TEXT("The forest keeps your journey."), TEXT("La forêt garde ton voyage."));
		ToastTime = 3.5f;
		EnsureToast();
	}
}

void UForestSaves::EnsureToast()
{
	if (ToastWidget.IsValid())
	{
		return;
	}
	UGameViewportClient* Client = GetWorld() ? GetWorld()->GetGameViewport() : nullptr;
	if (Client)
	{
		ToastWidget = SNew(SForestSaveToast).Saves(this);
		Client->AddViewportWidgetContent(ToastWidget.ToSharedRef(), 200);
		Viewport = Client;
	}
}

void UForestSaves::Tick(float DeltaSeconds)
{
	UWorld* World = GetWorld();
	ToastTime = FMath::Max(0.0f, ToastTime - DeltaSeconds);
	if (!ForestSaves::IsPlaying(World))
	{
		return;
	}
	if (!bLoadedCard)
	{
		bLoadedCard = true;
		if (const UForestJourneySave* Saved = Card(ForestSaves::Active()))
		{
			PlaySeconds = Saved->PlaySeconds;
		}
	}
	PlaySeconds += DeltaSeconds;
	// Every few minutes, quietly; at dawn, with a word.
	AutoTimer -= DeltaSeconds;
	const AForestSky* Sky = AForestSky::Get(World);
	const float Hour = Sky ? Sky->GetHour() : 12.0f;
	const bool bDawn = LastHour >= 0.0f && LastHour < 6.0f && Hour >= 6.0f;
	LastHour = Hour;
	if (bDawn)
	{
		SaveNow(true);
	}
	else if (AutoTimer <= 0.0f)
	{
		SaveNow(false);
	}
}

void UForestSaves::Travel(int32 Slot, EForestAfterLoad After)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	SaveNow(false);
	CloseJourneys();
	// The journey changes once the old world has written its files and is gone.
	PendingSlot = FMath::Clamp(Slot, 1, ForestSaves::Count);
	if (!bCleanupHooked)
	{
		bCleanupHooked = true;
		FWorldDelegates::OnPostWorldCleanup.AddLambda([](UWorld* Cleaned, bool, bool)
		{
			if (PendingSlot > 0 && Cleaned && Cleaned->IsGameWorld())
			{
				SetActive(PendingSlot);
				PendingSlot = 0;
			}
		});
	}
	if (UForestGameInstance* Game = Cast<UForestGameInstance>(World->GetGameInstance()))
	{
		Game->PrepareAfterLoad(After);
	}
	UGameplayStatics::SetGamePaused(World, false);
	UGameplayStatics::OpenLevel(World, FName(*UGameplayStatics::GetCurrentLevelName(World, true)));
}

void UForestSaves::Erase(int32 Slot)
{
	if (Slot == ForestSaves::Active())
	{
		return;
	}
	TArray<FString> Files;
	IFileManager::Get().FindFiles(Files, *FPaths::Combine(SaveFolder(), TEXT("*.sav")), true, false);
	for (const FString& File : Files)
	{
		if (Belongs(File, Slot) || File == CardName(Slot) + TEXT(".sav"))
		{
			IFileManager::Get().Delete(*FPaths::Combine(SaveFolder(), File));
		}
	}
}

void UForestSaves::OpenJourneys(bool bTitle)
{
	UWorld* World = GetWorld();
	UGameViewportClient* Client = World ? World->GetGameViewport() : nullptr;
	if (!Client || Window.IsValid())
	{
		return;
	}
	bFromTitle = bTitle;
	ErasePending = 0;
	Window = SNew(SForestJourneys).Saves(this);
	Client->AddViewportWidgetContent(Window.ToSharedRef(), 150);
	Viewport = Client;
	if (APlayerController* Controller = World->GetFirstPlayerController())
	{
		FInputModeUIOnly Mode;
		Mode.SetWidgetToFocus(Window);
		Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		Controller->SetInputMode(Mode);
		Controller->bShowMouseCursor = true;
	}
}

void UForestSaves::CloseJourneys()
{
	if (Window.IsValid() && Viewport.IsValid())
	{
		Viewport->RemoveViewportWidgetContent(Window.ToSharedRef());
	}
	Window.Reset();
	// Back to the menu underneath (the title or the pause menu), which takes its keys again.
	if (UWorld* World = GetWorld())
	{
		if (APlayerController* Controller = World->GetFirstPlayerController())
		{
			FInputModeUIOnly Mode;
			Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
			Controller->SetInputMode(Mode);
		}
	}
}

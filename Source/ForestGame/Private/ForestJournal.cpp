#include "ForestJournal.h"

#include "ForestEndlessWorld.h"

#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "ForestAnimal.h"
#include "ForestBlocks.h"
#include "ForestBonds.h"
#include "ForestCrafting.h"
#include "ForestGameManager.h"
#include "ForestHearth.h"
#include "ForestLanguage.h"
#include "ForestLife.h"
#include "ForestSky.h"
#include "ForestSpirit.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
	constexpr float SeeDistance = 1500.0f;

	FString JournalCapitalized(FString Text)
	{
		if (!Text.IsEmpty())
		{
			Text[0] = FChar::ToUpper(Text[0]);
		}
		return Text;
	}

	/** The open book on the right, and the "new in the journal" line at the top. */
	class SForestJournalBook : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SForestJournalBook) {}
			SLATE_ARGUMENT(TWeakObjectPtr<UForestJournal>, Journal)
		SLATE_END_ARGS()

		void Construct(const FArguments& Args)
		{
			TWeakObjectPtr<UForestJournal> Weak = Args._Journal;
			const FLinearColor Paper(0.95f, 0.88f, 0.72f, 1.0f);
			const FLinearColor Ink(0.93f, 0.78f, 0.5f, 1.0f);
			ChildSlot
			[
				SNew(SOverlay)
				.Visibility(EVisibility::HitTestInvisible)
				+ SOverlay::Slot()
				.HAlign(HAlign_Right)
				.VAlign(VAlign_Center)
				.Padding(FMargin(0.0f, 0.0f, 30.0f, 0.0f))
				[
					SNew(SBox)
					.WidthOverride(600.0f)
					.Visibility_Lambda([Weak]() { return Weak.IsValid() && Weak->IsOpen() && Weak->ShowsHud() ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
					[
						SNew(SBorder)
						.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
						.BorderBackgroundColor(FLinearColor(0.08f, 0.06f, 0.03f, 0.86f))
						.Padding(FMargin(24.0f, 18.0f))
						[
							SNew(SVerticalBox)
							+ SVerticalBox::Slot().AutoHeight()
							[
								SNew(STextBlock)
								.Font(FCoreStyle::GetDefaultFontStyle("Bold", 18))
								.ColorAndOpacity(Ink)
								.Text_Lambda([Weak]() { return FText::FromString(Weak.IsValid() ? Weak->PageTitle() : FString()); })
							]
							+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.0f, 2.0f, 0.0f, 12.0f))
							[
								SNew(STextBlock)
								.Font(FCoreStyle::GetDefaultFontStyle("Regular", 11))
								.ColorAndOpacity(FLinearColor(0.75f, 0.7f, 0.6f, 1.0f))
								.Text_Lambda([]() { return FText::FromString(ForestLanguage::Pick(TEXT("[Left] [Right] Turn the page   [J] Close"), TEXT("[Gauche] [Droite] Tourner la page   [J] Fermer"))); })
							]
							+ SVerticalBox::Slot().AutoHeight()
							[
								SNew(STextBlock)
								.Font(FCoreStyle::GetDefaultFontStyle("Regular", 13))
								.ColorAndOpacity(Paper)
								.AutoWrapText(true)
								.Text_Lambda([Weak]() { return FText::FromString(Weak.IsValid() ? Weak->PageText() : FString()); })
							]
						]
					]
				]
				+ SOverlay::Slot()
				.HAlign(HAlign_Center)
				.VAlign(VAlign_Top)
				.Padding(FMargin(0.0f, 92.0f, 0.0f, 0.0f))
				[
					SNew(STextBlock)
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", 15))
					.ShadowOffset(FVector2D(1.5f, 1.5f))
					.Visibility_Lambda([Weak]() { return Weak.IsValid() && Weak->ShowsHud() && Weak->GetToastAlpha() > 0.0f ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
					.Text_Lambda([Weak]() { return FText::FromString(Weak.IsValid() ? Weak->GetToast() : FString()); })
					.ColorAndOpacity_Lambda([Weak, Ink]()
					{
						FLinearColor Color = Ink;
						Color.A = Weak.IsValid() ? Weak->GetToastAlpha() : 0.0f;
						return FSlateColor(Color);
					})
				]
			];
		}
	};
}

// --- Setup ------------------------------------------------------------------

bool UForestJournal::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UForestJournal::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UForestJournal, STATGROUP_Tickables);
}

UForestJournal* UForestJournal::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UForestJournal>() : nullptr;
}

const TArray<FString>& UForestJournal::Species()
{
	static const TArray<FString> List = {TEXT("the deer"), TEXT("the bunny"), TEXT("the fox"), TEXT("the boar"), TEXT("the beaver")};
	return List;
}

int32 UForestJournal::SpeciesIndex(const AForestAnimal* Animal)
{
	if (!Animal)
	{
		return INDEX_NONE;
	}
	const FString Name = Animal->DisplayName.ToString();
	return Species().IndexOfByPredicate([&Name](const FString& Known) { return Known.Equals(Name, ESearchCase::IgnoreCase); });
}

void UForestJournal::Deinitialize()
{
	if (bStarted)
	{
		SaveJournal();
	}
	if (Overlay.IsValid() && Viewport.IsValid())
	{
		Viewport->RemoveViewportWidgetContent(Overlay.ToSharedRef());
	}
	Overlay.Reset();
	Super::Deinitialize();
}

void UForestJournal::EnsureOverlay()
{
	if (Overlay.IsValid())
	{
		return;
	}
	UGameViewportClient* Client = GetWorld() ? GetWorld()->GetGameViewport() : nullptr;
	if (!Client)
	{
		return;
	}
	Overlay = SNew(SForestJournalBook).Journal(this);
	Client->AddViewportWidgetContent(Overlay.ToSharedRef(), 41);
	Viewport = Client;
}

bool UForestJournal::ShowsHud() const
{
	const UWorld* World = GetWorld();
	const APlayerController* Controller = World ? World->GetFirstPlayerController() : nullptr;
	return bStarted && Controller && !Controller->IsMoveInputIgnored();
}

// --- Save --------------------------------------------------------------------

FString UForestJournal::SaveSlot() const
{
	return FString::Printf(TEXT("ForestJournal_%s"), *UGameplayStatics::GetCurrentLevelName(this, true));
}

void UForestJournal::SaveJournal() const
{
	// Before the saved journal is read back, saving would wipe it.
	if (!bStarted)
	{
		return;
	}
	if (UForestJournalSave* Save = Cast<UForestJournalSave>(UGameplayStatics::CreateSaveGameObject(UForestJournalSave::StaticClass())))
	{
		Save->Seen = Seen;
		Save->Fed = Fed;
		Save->Tamed = Tamed;
		Save->Tracked = Tracked;
		Save->Trailed = Trailed;
		Save->Made = Made;
		Save->Faints = Faints;
		Save->Themes = Themes;
		Save->Places = Places;
		UGameplayStatics::SaveGameToSlot(Save, SaveSlot(), 0);
	}
}

void UForestJournal::Start()
{
	bStarted = true;
	if (UGameplayStatics::DoesSaveGameExist(SaveSlot(), 0))
	{
		if (const UForestJournalSave* Save = Cast<UForestJournalSave>(UGameplayStatics::LoadGameFromSlot(SaveSlot(), 0)))
		{
			Seen = Save->Seen;
			Fed = Save->Fed;
			Tamed = Save->Tamed;
			Tracked = Save->Tracked;
			Trailed = Save->Trailed;
			Made = Save->Made;
			Faints = Save->Faints;
			Themes = Save->Themes;
			Places = Save->Places;
		}
	}
	const AForestSky* Sky = AForestSky::Get(GetWorld());
	bNight = Sky && Sky->IsNight();
}

void UForestJournal::Reset()
{
	Seen.Reset();
	Fed.Reset();
	Tamed.Reset();
	Tracked.Reset();
	Trailed.Reset();
	Made.Reset();
	Faints = 0;
	Themes.Reset();
	Places.Reset();
	UGameplayStatics::DeleteGameInSlot(SaveSlot(), 0);
}

// --- Every frame -------------------------------------------------------------

void UForestJournal::Tick(float DeltaSeconds)
{
	UWorld* World = GetWorld();
	APlayerController* Controller = World ? World->GetFirstPlayerController() : nullptr;
	if (!Controller || !Controller->GetPawn())
	{
		return;
	}
	EnsureOverlay();
	if (!bStarted)
	{
		Start();
	}
	ToastTime -= DeltaSeconds;
	if (Controller->IsMoveInputIgnored())
	{
		return;
	}
	ReadKeys(Controller);
	WatchTimer -= DeltaSeconds;
	if (WatchTimer <= 0.0f)
	{
		WatchTimer = 1.0f;
		Watch();
	}
	SaveTimer += DeltaSeconds;
	if (SaveTimer > 30.0f)
	{
		SaveTimer = 0.0f;
		SaveJournal();
	}
}

void UForestJournal::ReadKeys(APlayerController* Controller)
{
	if (Controller->WasInputKeyJustPressed(EKeys::F9))
	{
		Reset();
		return;
	}
	if (Controller->WasInputKeyJustPressed(EKeys::J))
	{
		bOpen = !bOpen;
	}
	if (!bOpen)
	{
		return;
	}
	if (Controller->WasInputKeyJustPressed(EKeys::Right))
	{
		Page = (Page + 1) % NumPages;
	}
	if (Controller->WasInputKeyJustPressed(EKeys::Left))
	{
		Page = (Page + NumPages - 1) % NumPages;
	}
}

void UForestJournal::OpenPage(int32 NewPage)
{
	bOpen = NewPage >= 0;
	Page = FMath::Clamp(NewPage, 0, NumPages - 1);
}

bool UForestJournal::Note(TArray<FString>& List, const FString& Name)
{
	const FString Key = Name.ToLower();
	if (List.Contains(Key))
	{
		return false;
	}
	List.Add(Key);
	return true;
}

void UForestJournal::Discover(const FString& What)
{
	Toast = FOREST_PRINTF(TEXT("New in your journal [J]: %s"), TEXT("Nouveau dans ton carnet [J] : %s"), *What);
	ToastTime = 4.0f;
}

void UForestJournal::Watch()
{
	UWorld* World = GetWorld();
	const APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
	if (const AForestGameManager* Manager = AForestGameManager::Get(World))
	{
		for (const AForestAnimal* Animal : Manager->GetAnimals())
		{
			if (!IsValid(Animal))
			{
				continue;
			}
			const FString Name = Animal->DisplayName.ToString();
			const FString Shown = JournalCapitalized(ForestLanguage::Animal(Name));
			if (Player && FVector::Dist(Player->GetActorLocation(), Animal->GetActorLocation()) < SeeDistance && Note(Seen, Name))
			{
				Discover(Shown);
			}
			if (Animal->GetTrust() > 0.0f && Note(Fed, Name))
			{
				Discover(FOREST_PRINTF(TEXT("what %s loves"), TEXT("ce qu'aime %s"), *ForestLanguage::Animal(Name)));
			}
			if (Animal->IsTame() && Note(Tamed, Name))
			{
				Discover(FOREST_PRINTF(TEXT("%s, tamed"), TEXT("%s, apprivoisé"), *Shown));
			}
		}
	}
	// The kind of each night, from its first moment.
	if (const AForestSky* Sky = AForestSky::Get(World))
	{
		const bool bNowNight = Sky->IsNight();
		if (bNowNight && !bNight)
		{
			if (const UForestSpirit* Spirit = UForestSpirit::Get(World))
			{
				const uint8 Theme = uint8(Spirit->GetTheme());
				if (!Themes.Contains(Theme))
				{
					Themes.Add(Theme);
					Discover(UForestSpirit::ThemeName(Spirit->GetTheme()));
				}
			}
		}
		bNight = bNowNight;
	}
}

void UForestJournal::NoteMade(FName Key)
{
	int32& Count = Made.FindOrAdd(Key);
	++Count;
	if (Count == 1)
	{
		Discover(ForestLanguage::Pick(TEXT("a new recipe"), TEXT("une nouvelle recette")));
	}
	SaveJournal();
}

void UForestJournal::NoteFaint()
{
	++Faints;
	SaveJournal();
}

void UForestJournal::NoteTracksRead(const AForestAnimal* Animal)
{
	if (Animal && Note(Tracked, Animal->DisplayName.ToString()))
	{
		Discover(FOREST_PRINTF(TEXT("the tracks of %s"), TEXT("les traces de %s"), *ForestLanguage::Animal(Animal->DisplayName.ToString())));
	}
}

bool UForestJournal::NoteTrailFound(const AForestAnimal* Animal)
{
	if (!Animal || !Note(Trailed, Animal->DisplayName.ToString()))
	{
		return false;
	}
	SaveJournal();
	return true;
}

// --- The pages ---------------------------------------------------------------

FString UForestJournal::PageTitle() const
{
	const TCHAR* Titles[NumPages][2] = {
		{TEXT("Diary"), TEXT("Journal de bord")},
		{TEXT("Animals of the forest"), TEXT("Animaux de la forêt")},
		{TEXT("Nights"), TEXT("Les nuits")},
		{TEXT("Recipes"), TEXT("Recettes")},
		{TEXT("Places"), TEXT("Lieux")},
	};
	return FString::Printf(TEXT("%s   %d / %d   —   %s"), ForestLanguage::Pick(TEXT("Forest journal"), TEXT("Carnet de la forêt")),
		Page + 1, NumPages, ForestLanguage::Pick(Titles[Page][0], Titles[Page][1]));
}

FString UForestJournal::PageText() const
{
	switch (Page)
	{
	case 1: return AnimalsPage();
	case 2: return NightsPage();
	case 3: return RecipesPage();
	case 4: return PlacesPage();
	default: return DiaryPage();
	}
}

FString UForestJournal::DiaryPage() const
{
	const UForestLife* Life = UForestLife::Get(GetWorld());
	if (!Life || Life->GetJournal().IsEmpty())
	{
		return ForestLanguage::Pick(TEXT("Nothing written yet."), TEXT("Rien d'écrit pour l'instant."));
	}
	// The newest first.
	const TArray<FString>& Lines = Life->GetJournal();
	TArray<FString> Shown;
	for (int32 Index = Lines.Num() - 1; Index >= 0 && Shown.Num() < 14; --Index)
	{
		Shown.Add(Lines[Index]);
	}
	return FString::Join(Shown, TEXT("\n"));
}

FString UForestJournal::AnimalsPage() const
{
	// What the species table says about each one, once the player knows it.
	const AForestGameManager* Manager = AForestGameManager::Get(GetWorld());
	TArray<FString> Lines;
	for (const FString& Name : Species())
	{
		if (!Seen.Contains(Name))
		{
			Lines.Add(ForestLanguage::Pick(TEXT("???   —   not met yet"), TEXT("???   —   pas encore rencontré")));
			Lines.Add(FString());
			continue;
		}
		TArray<FString> Marks;
		Marks.Add(ForestLanguage::Pick(TEXT("met"), TEXT("rencontré")));
		if (Fed.Contains(Name)) Marks.Add(ForestLanguage::Pick(TEXT("fed"), TEXT("nourri")));
		if (Tamed.Contains(Name)) Marks.Add(ForestLanguage::Pick(TEXT("tamed"), TEXT("apprivoisé")));
		if (Tracked.Contains(Name)) Marks.Add(ForestLanguage::Pick(TEXT("tracks read"), TEXT("traces lues")));
		if (Trailed.Contains(Name)) Marks.Add(ForestLanguage::Pick(TEXT("trail followed"), TEXT("piste suivie")));
		Lines.Add(FString::Printf(TEXT("%s   —   %s"), *JournalCapitalized(ForestLanguage::Animal(Name)), *FString::Join(Marks, TEXT(" · "))));

		// Its tastes and habits, learned by feeding it or reading its tracks.
		const AForestAnimal* Sample = nullptr;
		if (Manager)
		{
			for (const AForestAnimal* Animal : Manager->GetAnimals())
			{
				if (IsValid(Animal) && Animal->DisplayName.ToString().Equals(Name, ESearchCase::IgnoreCase))
				{
					Sample = Animal;
					break;
				}
			}
		}
		if (Sample && (Fed.Contains(Name) || Tracked.Contains(Name)))
		{
			FString Habits = FOREST_PRINTF(TEXT("      Loves %s."), TEXT("      Adore : %s."), *ForestCrafting::ItemName(Sample->FavoriteFood));
			if (Sample->bNocturnal)
			{
				Habits += ForestLanguage::Pick(TEXT(" Awake at night, asleep in the day."), TEXT(" Éveillé la nuit, endormi le jour."));
			}
			if (Sample->bBold)
			{
				Habits += ForestLanguage::Pick(TEXT(" Bold: charges when hungry."), TEXT(" Hardi : charge quand il a faim."));
			}
			Lines.Add(Habits);
		}
		else
		{
			Lines.Add(ForestLanguage::Pick(TEXT("      Feed it or read its tracks (V) to learn its tastes."), TEXT("      Nourris-le ou lis ses traces (V) pour connaître ses goûts.")));
		}
	}
	if (Manager && Manager->AnimalsTotal > 0)
	{
		Lines.Add(FOREST_PRINTF(TEXT("Tame now: %d / %d"), TEXT("Apprivoisés : %d / %d"), Manager->AnimalsTamed, Manager->AnimalsTotal));
	}
	return FString::Join(Lines, TEXT("\n"));
}

FString UForestJournal::NightsPage() const
{
	UWorld* World = GetWorld();
	TArray<FString> Lines;
	const UForestBonds* Bonds = UForestBonds::Get(World);
	Lines.Add(FOREST_PRINTF(TEXT("Nights survived: %d"), TEXT("Nuits survécues : %d"), Bonds ? Bonds->GetNightsSurvived() : 0));
	Lines.Add(FOREST_PRINTF(TEXT("Times you fainted: %d"), TEXT("Évanouissements : %d"), Faints));
	if (const UForestSpirit* Spirit = UForestSpirit::Get(World))
	{
		const AForestSky* Sky = AForestSky::Get(World);
		if (Sky && (Sky->IsNight() || Sky->GetHour() > 19.0f))
		{
			Lines.Add(FOREST_PRINTF(TEXT("Tonight: %s"), TEXT("Cette nuit : %s"), *UForestSpirit::ThemeName(Spirit->GetTheme())));
		}
	}
	Lines.Add(FString());
	Lines.Add(ForestLanguage::Pick(TEXT("Kinds of night lived:"), TEXT("Nuits vécues :")));
	for (uint8 Theme = 0; Theme < uint8(EForestNightTheme::Count); ++Theme)
	{
		Lines.Add(FString::Printf(TEXT("   [%s]  %s"), Themes.Contains(Theme) ? TEXT("x") : TEXT("  "),
			Themes.Contains(Theme) ? *UForestSpirit::ThemeName(EForestNightTheme(Theme)) : TEXT("???")));
	}
	Lines.Add(FString());
	Lines.Add(ForestLanguage::Pick(TEXT("What the nights taught me:"), TEXT("Ce que les nuits m'ont appris :")));
	Lines.Add(ForestLanguage::Pick(TEXT(" · The creatures never step into firelight. A fire eats a log every minute and a half; rain makes it burn faster."),
		TEXT(" · Les créatures n'entrent jamais dans la lumière du feu. Un feu mange une bûche toutes les minutes et demie ; la pluie le fait brûler plus vite.")));
	Lines.Add(ForestLanguage::Pick(TEXT(" · A lantern burns one resin a night. A torch scares the creatures away."),
		TEXT(" · Une lanterne brûle une résine par nuit. Une torche fait fuir les créatures.")));
	Lines.Add(ForestLanguage::Pick(TEXT(" · In the dark, the cold bites. Hot soup keeps it away for a while."),
		TEXT(" · Dans le noir, le froid mord. Une soupe chaude le tient à distance un moment.")));
	Lines.Add(ForestLanguage::Pick(TEXT(" · At home (four walls and a roof) nothing can reach me."),
		TEXT(" · Chez moi (quatre murs et un toit), rien ne peut m'atteindre.")));
	return FString::Join(Lines, TEXT("\n"));
}

bool UForestJournal::NotePlace(const FString& Key, const FString& Shown)
{
	if (!bStarted)
	{
		Start();
	}
	if (!Note(Places, Key))
	{
		return false;
	}
	Discover(Shown);
	SaveJournal();
	return true;
}

FString UForestJournal::PlacesPage() const
{
	const AForestEndlessWorld* Endless = AForestEndlessWorld::Get(GetWorld());
	if (!Endless)
	{
		return ForestLanguage::Pick(TEXT("This forest has no faraway places. The endless world (Lvl_EndlessForest) has."),
			TEXT("Cette forêt n'a pas de lieux lointains. Le monde sans fin (Lvl_EndlessForest), si."));
	}
	if (Places.IsEmpty())
	{
		return ForestLanguage::Pick(TEXT("No special place found yet. Walk far: ruins, stone circles, ancient trees, old camps and cairns hide a chest each."),
			TEXT("Aucun lieu spécial trouvé. Marche loin : ruines, cercles de pierres, arbres anciens, vieux camps et cairns cachent chacun un coffre."));
	}
	const APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
	const FVector From = Player ? Player->GetActorLocation() : FVector::ZeroVector;
	TArray<FString> Lines;
	Lines.Add(FOREST_PRINTF(TEXT("%d places found:"), TEXT("%d lieux trouvés :"), Places.Num()));
	for (const FString& Key : Places)
	{
		FString Name;
		FVector Where;
		if (Endless->ReadPlaceKey(Key, Name, Where))
		{
			Lines.Add(FString::Printf(TEXT(" · %s — %s"), *Name, *AForestEndlessWorld::WayTo(From, Where)));
		}
	}
	return FString::Join(Lines, TEXT("\n"));
}

FString UForestJournal::RecipesPage() const
{
	TArray<FString> Lines;
	auto Add = [this, &Lines](FName Key, const FString& Name, const FString& Cost)
	{
		const int32* Count = Made.Find(Key);
		Lines.Add(Count
			? FOREST_PRINTF(TEXT("   [x]  %s   —   %s   (made %d)"), TEXT("   [x]  %s   —   %s   (fait %d)"), *Name, *Cost, *Count)
			: FString::Printf(TEXT("   [  ]  %s   —   %s"), *Name, *Cost));
	};
	Lines.Add(ForestLanguage::Pick(TEXT("At the fire (K):"), TEXT("Au feu (K) :")));
	for (int32 Index = 0; Index < UForestHearth::NumMeals(); ++Index)
	{
		Add(UForestHearth::MealItem(Index), UForestHearth::MealName(Index), UForestHearth::MealCost(Index));
	}
	if (const UForestBlocks* Blocks = UForestBlocks::Get(GetWorld()))
	{
		Lines.Add(FString());
		Lines.Add(ForestLanguage::Pick(TEXT("Crafting (T):"), TEXT("Fabrication (T) :")));
		for (int32 Index = 0; Index < Blocks->NumRecipes(); ++Index)
		{
			Add(UForestBlocks::RecipeKey(Index), Blocks->RecipeName(Index), Blocks->RecipeCost(Index));
		}
	}
	Lines.Add(FString());
	Lines.Add(ForestLanguage::Pick(TEXT("The camp (B):"), TEXT("Le camp (B) :")));
	for (const ForestCrafting::FRecipe& Recipe : ForestCrafting::Recipes())
	{
		Add(Recipe.Id, ForestLanguage::Pick(Recipe.English, Recipe.French), ForestCrafting::CostText(Recipe));
	}
	return FString::Join(Lines, TEXT("\n"));
}

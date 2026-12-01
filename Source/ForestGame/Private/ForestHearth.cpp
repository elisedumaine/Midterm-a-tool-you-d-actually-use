#include "ForestHearth.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/GameViewportClient.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "ForestBlocks.h"
#include "ForestBuilding.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "ForestCrafting.h"
#include "ForestGameManager.h"
#include "ForestJournal.h"
#include "ForestLanguage.h"
#include "ForestLife.h"
#include "ForestNight.h"
#include "ForestSky.h"
#include "ForestSurvival.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
	struct FMealRecipe
	{
		FName Item;
		const TCHAR* English;
		const TCHAR* French;
		const TCHAR* EnglishGives;
		const TCHAR* FrenchGives;
		TArray<ForestCrafting::FCost> Cost;
		float Seconds;
		FLinearColor Raw;
		FLinearColor Cooked;
	};

	const TArray<FMealRecipe>& MealRecipes()
	{
		static const TArray<FMealRecipe> List = {
			{ForestCrafting::RoastBerries, TEXT("Roast berry skewer"), TEXT("Brochette de baies"), TEXT("+35 food"), TEXT("+35 nourriture"),
				{{ForestCrafting::Berry, 3}}, 8.0f, FLinearColor(0.75f, 0.05f, 0.12f), FLinearColor(0.32f, 0.04f, 0.05f)},
			{ForestCrafting::GrilledMushroom, TEXT("Grilled mushroom"), TEXT("Champignon grillé"), TEXT("+40 food, +½ heart"), TEXT("+40 nourriture, +½ cœur"),
				{{ForestCrafting::Mushroom, 1}}, 10.0f, FLinearColor(0.9f, 0.85f, 0.75f), FLinearColor(0.42f, 0.25f, 0.1f)},
			{ForestCrafting::HerbTea, TEXT("Herb tea"), TEXT("Tisane"), TEXT("+1 heart, night eyes: the dark creeps in slowly"), TEXT("+1 cœur, yeux de nuit : le noir vient lentement"),
				{{ForestCrafting::Herbs, 2}, {ForestCrafting::Berry, 1}}, 10.0f, FLinearColor(0.3f, 0.6f, 0.25f), FLinearColor(0.55f, 0.4f, 0.12f)},
			{ForestCrafting::BerryJam, TEXT("Berry jam"), TEXT("Confiture de baies"), TEXT("+45 food, light feet: you run faster"), TEXT("+45 nourriture, pieds légers : tu cours plus vite"),
				{{ForestCrafting::Berry, 5}}, 20.0f, FLinearColor(0.8f, 0.08f, 0.2f), FLinearColor(0.45f, 0.02f, 0.12f)},
			{ForestCrafting::ForestSoup, TEXT("Forest soup"), TEXT("Soupe des bois"), TEXT("+70 food, +1 heart, keeps you warm"), TEXT("+70 nourriture, +1 cœur, te tient chaud"),
				{{ForestCrafting::Mushroom, 2}, {ForestCrafting::Berry, 2}, {ForestCrafting::Fiber, 2}}, 18.0f, FLinearColor(0.35f, 0.45f, 0.2f), FLinearColor(0.5f, 0.3f, 0.1f)},
			{ForestCrafting::MushroomStew, TEXT("Mushroom stew"), TEXT("Ragoût de champignons"), TEXT("+85 food, +1½ hearts, no hunger for a while"), TEXT("+85 nourriture, +1½ cœur, plus faim pendant un moment"),
				{{ForestCrafting::Mushroom, 3}, {ForestCrafting::Herbs, 2}, {ForestCrafting::Berry, 1}}, 25.0f, FLinearColor(0.75f, 0.65f, 0.45f), FLinearColor(0.38f, 0.2f, 0.08f)},
			{ForestCrafting::AnimalTreat, TEXT("Animal treat"), TEXT("Friandise pour animaux"), TEXT("for the animals: tames 3x faster"), TEXT("pour les animaux : apprivoise 3x plus vite"),
				{{ForestCrafting::Berry, 2}, {ForestCrafting::Mushroom, 1}, {ForestCrafting::Herbs, 1}}, 12.0f, FLinearColor(0.85f, 0.6f, 0.3f), FLinearColor(0.6f, 0.35f, 0.12f)},
			{ForestCrafting::ForestFeast, TEXT("Forest feast"), TEXT("Festin de la forêt"), TEXT("full belly, all hearts, warm + night eyes + no hunger"), TEXT("ventre plein, tous les cœurs, chaud + yeux de nuit + plus faim"),
				{{ForestCrafting::RoastBerries, 1}, {ForestCrafting::GrilledMushroom, 1}, {ForestCrafting::ForestSoup, 1}, {ForestCrafting::Herbs, 2}}, 30.0f,
				FLinearColor(0.7f, 0.45f, 0.2f), FLinearColor(0.85f, 0.5f, 0.12f)},
		};
		return List;
	}

	constexpr int32 MaxCooking = 3;
	constexpr float CookReach = 450.0f;
	constexpr float DarkFillSeconds = 25.0f;	// out of the light, the dark takes hold in this long
	constexpr float DarkBiteSeconds = 8.0f;		// then bites half a heart this often
	constexpr float DyingFuel = 45.0f;
	/** A meal done on the fire waits this long for the player, then burns to charcoal. */
	constexpr float BurnSeconds = 60.0f;
	/** Near enough to take a meal off the fire. */
	constexpr float TakeReach = 700.0f;
	const FLinearColor Burnt(0.03f, 0.03f, 0.03f);

	const TCHAR* TintMaterial = TEXT("/Game/WorldBuilder/Materials/M_IWB_Tint.M_IWB_Tint");

	FString Clock(float Seconds)
	{
		const int32 Whole = FMath::CeilToInt(FMath::Max(0.0f, Seconds));
		return FString::Printf(TEXT("%d:%02d"), Whole / 60, Whole % 60);
	}

	FAutoConsoleCommandWithWorld GCookCommand(
		TEXT("Forest.Cook"),
		TEXT("Opens the cooking panel, as K does by a burning campfire."),
		FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
		{
			if (UForestHearth* Hearth = UForestHearth::Get(World))
			{
				Hearth->OpenCookMenu();
			}
		}));

	FAutoConsoleCommandWithWorld GCampfireCommand(
		TEXT("Forest.Campfire"),
		TEXT("Builds a burning campfire in front of the player, for free (to test the cooking)."),
		FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
		{
			AForestGameManager* Manager = AForestGameManager::Get(World);
			const APawn* Player = UGameplayStatics::GetPlayerPawn(World, 0);
			if (!Manager || !Player)
			{
				return;
			}
			// At the player's feet, a few steps ahead.
			const FVector Spot = Player->GetActorLocation() + Player->GetActorForwardVector().GetSafeNormal2D() * 250.0f - FVector(0.0f, 0.0f, 90.0f);
			if (AForestBuilding* Fire = Manager->BuildFree(TEXT("Campfire"), Spot))
			{
				Fire->SetFuel(600.0f);
			}
		}));

	FAutoConsoleCommandWithWorldAndArgs GFuelCommand(
		TEXT("Forest.Fuel"),
		TEXT("Every campfire and lantern gets this many seconds of fuel: Forest.Fuel 30"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			const float Seconds = Args.IsEmpty() ? 30.0f : FCString::Atof(*Args[0]);
			for (TActorIterator<AForestBuilding> It(World); It; ++It)
			{
				It->SetFuel(Seconds);
			}
		}));

	/** Bottom left above the food: light or dark, the fire nearby, the cooking; the K panel; the dark itself. */
	class SForestHearthOverlay : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SForestHearthOverlay) {}
			SLATE_ARGUMENT(TWeakObjectPtr<UForestHearth>, Hearth)
		SLATE_END_ARGS()

		void Construct(const FArguments& Args)
		{
			TWeakObjectPtr<UForestHearth> Weak = Args._Hearth;
			const FSlateBrush* White = FCoreStyle::Get().GetBrush("WhiteBrush");
			const FLinearColor Shade(0.02f, 0.03f, 0.02f, 0.6f);
			const FLinearColor Cream(0.98f, 0.94f, 0.84f, 1.0f);
			const FLinearColor Dim(0.6f, 0.6f, 0.55f, 1.0f);
			const FLinearColor Flame(1.0f, 0.72f, 0.35f, 1.0f);

			auto Line = [Weak](TFunction<FString(const UForestHearth&)> Text, FLinearColor Color, int32 Size)
			{
				return SNew(STextBlock)
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", Size))
					.ColorAndOpacity(Color)
					.ShadowOffset(FVector2D(1.0f, 1.0f))
					.Visibility_Lambda([Weak, Text]() { return Weak.IsValid() && !Text(*Weak).IsEmpty() ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
					.Text_Lambda([Weak, Text]() { return FText::FromString(Weak.IsValid() ? Text(*Weak) : FString()); });
			};

			TSharedRef<SVerticalBox> Meals = SNew(SVerticalBox);
			Meals->AddSlot().AutoHeight().Padding(FMargin(0.0f, 0.0f, 0.0f, 10.0f))
			[
				SNew(STextBlock)
				.Font(FCoreStyle::GetDefaultFontStyle("Bold", 15))
				.ColorAndOpacity(Flame)
				.Text_Lambda([]() { return FText::FromString(ForestLanguage::Pick(TEXT("COOK on the fire  —  press a number   [K] Close"), TEXT("CUISINER sur le feu  —  appuie sur un chiffre   [K] Fermer"))); })
			];
			for (int32 Index = 0; Index < UForestHearth::NumMeals(); ++Index)
			{
				Meals->AddSlot().AutoHeight().Padding(FMargin(0.0f, 3.0f))
				[
					SNew(STextBlock)
					.Font(FCoreStyle::GetDefaultFontStyle("Regular", 14))
					.Text_Lambda([Weak, Index]() { return FText::FromString(Weak.IsValid() ? Weak->MealLine(Index) : FString()); })
					.ColorAndOpacity_Lambda([Weak, Index, Cream, Dim]() { return FSlateColor(Weak.IsValid() && Weak->CanCook(Index) ? Cream : Dim); })
				];
			}
			Meals->AddSlot().AutoHeight().Padding(FMargin(0.0f, 8.0f, 0.0f, 0.0f))
			[
				Line([](const UForestHearth& Hearth) { return Hearth.CookingLine(); }, Flame, 13)
			];

			ChildSlot
			[
				SNew(SOverlay)
				.Visibility(EVisibility::HitTestInvisible)
				// The dark closing in.
				+ SOverlay::Slot()
				.HAlign(HAlign_Fill)
				.VAlign(VAlign_Fill)
				[
					SNew(SBorder)
					.BorderImage(White)
					.BorderBackgroundColor_Lambda([Weak]()
					{
						const float Dark = Weak.IsValid() && Weak->ShowsHud() ? Weak->GetDarkness() : 0.0f;
						return FSlateColor(FLinearColor(0.0f, 0.01f, 0.03f, Dark * 0.5f));
					})
				]
				// Bottom left, above the food bar.
				+ SOverlay::Slot()
				.HAlign(HAlign_Left)
				.VAlign(VAlign_Bottom)
				.Padding(FMargin(40.0f, 0.0f, 0.0f, 175.0f))
				[
					SNew(SVerticalBox)
					.Visibility_Lambda([Weak]() { return Weak.IsValid() && Weak->ShowsHud() ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(STextBlock)
						.Font(FCoreStyle::GetDefaultFontStyle("Bold", 15))
						.ShadowOffset(FVector2D(1.0f, 1.0f))
						.Visibility_Lambda([Weak]() { return Weak.IsValid() && Weak->IsNightNow() ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
						.Text_Lambda([Weak]()
						{
							if (!Weak.IsValid())
							{
								return FText::GetEmpty();
							}
							if (Weak->IsInLightNow() && Weak->GetDarkness() < 0.05f)
							{
								return FText::FromString(ForestLanguage::Pick(TEXT("In the light: safe from the dark"), TEXT("Dans la lumière : à l'abri du noir")));
							}
							return FText::FromString(FOREST_PRINTF(TEXT("In the dark: %d %%  —  find light!"), TEXT("Dans le noir : %d %%  —  trouve de la lumière !"),
								FMath::RoundToInt(Weak->GetDarkness() * 100.0f)));
						})
						.ColorAndOpacity_Lambda([Weak]()
						{
							const float Dark = Weak.IsValid() ? Weak->GetDarkness() : 0.0f;
							return FSlateColor(Dark < 0.05f ? FLinearColor(1.0f, 0.82f, 0.45f) : FMath::Lerp(FLinearColor(0.55f, 0.65f, 1.0f), FLinearColor(1.0f, 0.25f, 0.2f), Dark));
						})
					]
					+ SVerticalBox::Slot().AutoHeight()
					[
						Line([](const UForestHearth& Hearth)
						{
							return Hearth.BuffLine();
						}, FLinearColor(1.0f, 0.6f, 0.35f), 13)
					]
					+ SVerticalBox::Slot().AutoHeight()
					[
						Line([](const UForestHearth& Hearth) { return Hearth.FireLine(); }, Flame, 14)
					]
					+ SVerticalBox::Slot().AutoHeight()
					[
						Line([](const UForestHearth& Hearth) { return Hearth.IsCookMenuOpen() ? FString() : Hearth.CookingLine(); }, Cream, 13)
					]
				]
				// Left, in the middle: the cooking panel.
				+ SOverlay::Slot()
				.HAlign(HAlign_Left)
				.VAlign(VAlign_Center)
				.Padding(FMargin(30.0f, 0.0f, 0.0f, 0.0f))
				[
					SNew(SBorder)
					.Visibility_Lambda([Weak]() { return Weak.IsValid() && Weak->IsCookMenuOpen() && Weak->ShowsHud() ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
					.BorderImage(White)
					.BorderBackgroundColor(Shade)
					.Padding(FMargin(22.0f, 16.0f))
					[
						Meals
					]
				]
			];
		}
	};
}

// --- Setup ------------------------------------------------------------------

bool UForestHearth::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UForestHearth::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UForestHearth, STATGROUP_Tickables);
}

UForestHearth* UForestHearth::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UForestHearth>() : nullptr;
}

void UForestHearth::Deinitialize()
{
	for (FCooking& Meal : Cooking)
	{
		ClearBits(Meal);
	}
	Cooking.Reset();
	if (Overlay.IsValid() && Viewport.IsValid())
	{
		Viewport->RemoveViewportWidgetContent(Overlay.ToSharedRef());
	}
	Overlay.Reset();
	Super::Deinitialize();
}

void UForestHearth::EnsureOverlay()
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
	Overlay = SNew(SForestHearthOverlay).Hearth(this);
	Client->AddViewportWidgetContent(Overlay.ToSharedRef(), 3);
	Viewport = Client;
}

void UForestHearth::Say(const FString& Text, float Seconds) const
{
	if (AForestGameManager* Manager = AForestGameManager::Get(GetWorld()))
	{
		Manager->ShowMessage(FText::FromString(Text), Seconds);
	}
}

void UForestHearth::MakeWarm(float Seconds)
{
	WarmTime = FMath::Max(WarmTime, Seconds);
	Darkness = 0.0f;
}

void UForestHearth::OnAte(FName Meal)
{
	using namespace ForestCrafting;
	if (Meal == ForestSoup)
	{
		MakeWarm();
		Say(ForestLanguage::Pick(TEXT("Hot forest soup! +1 heart. You feel warm: the dark won't chill you, hunger comes slowly."),
			TEXT("Une soupe des bois bien chaude ! +1 cœur. Tu as chaud : le noir ne te glace plus, la faim vient lentement.")), 4.0f);
	}
	else if (Meal == HerbTea)
	{
		EyesTime = FMath::Max(EyesTime, 300.0f);
		Say(ForestLanguage::Pick(TEXT("A cup of herb tea. +1 heart, and your eyes get used to the night: the dark creeps in slowly."),
			TEXT("Une tasse de tisane. +1 cœur, et tes yeux s'habituent à la nuit : le noir vient lentement.")), 4.0f);
	}
	else if (Meal == BerryJam)
	{
		SwiftTime = FMath::Max(SwiftTime, 180.0f);
		Say(ForestLanguage::Pick(TEXT("Sweet berry jam! Light feet: you run faster for a while."),
			TEXT("De la confiture de baies ! Pieds légers : tu cours plus vite pendant un moment.")), 3.5f);
	}
	else if (Meal == MushroomStew)
	{
		SatedTime = FMath::Max(SatedTime, 360.0f);
		Say(ForestLanguage::Pick(TEXT("A thick mushroom stew. +1½ hearts, and you won't be hungry for a long while."),
			TEXT("Un bon ragoût de champignons. +1½ cœur, et tu n'auras plus faim pendant longtemps.")), 4.0f);
	}
	else if (Meal == ForestFeast)
	{
		MakeWarm(480.0f);
		EyesTime = FMath::Max(EyesTime, 480.0f);
		SatedTime = FMath::Max(SatedTime, 480.0f);
		Say(ForestLanguage::Pick(TEXT("A real forest feast! All your hearts come back; warm, full, and the night holds no fear."),
			TEXT("Un vrai festin de la forêt ! Tous tes cœurs reviennent ; tu as chaud, le ventre plein, et la nuit ne fait plus peur.")), 4.5f);
	}
	else
	{
		Say(FOREST_PRINTF(TEXT("You eat a %s. Delicious!"), TEXT("Tu manges : %s. Délicieux !"), *ItemName(Meal, 1)), 2.5f);
	}
}

void UForestHearth::UpdateBuffs(float DeltaSeconds, APawn* Player)
{
	WarmTime = FMath::Max(0.0f, WarmTime - DeltaSeconds);
	EyesTime = FMath::Max(0.0f, EyesTime - DeltaSeconds);
	SatedTime = FMath::Max(0.0f, SatedTime - DeltaSeconds);
	SwiftTime = FMath::Max(0.0f, SwiftTime - DeltaSeconds);

	// Light feet: the walking speed goes up while the jam lasts, and back down after.
	const ACharacter* Character = Cast<ACharacter>(Player);
	UCharacterMovementComponent* Movement = Character ? Character->GetCharacterMovement() : nullptr;
	if (!Movement)
	{
		return;
	}
	if (SwiftTime > 0.0f && NormalWalkSpeed <= 0.0f)
	{
		NormalWalkSpeed = Movement->MaxWalkSpeed;
		Movement->MaxWalkSpeed = NormalWalkSpeed * 1.35f;
	}
	else if (SwiftTime <= 0.0f && NormalWalkSpeed > 0.0f)
	{
		Movement->MaxWalkSpeed = NormalWalkSpeed;
		NormalWalkSpeed = 0.0f;
	}
}

FString UForestHearth::BuffLine() const
{
	TArray<FString> Parts;
	if (WarmTime > 0.0f)
	{
		Parts.Add(FOREST_PRINTF(TEXT("Warm %s"), TEXT("Au chaud %s"), *Clock(WarmTime)));
	}
	if (EyesTime > 0.0f)
	{
		Parts.Add(FOREST_PRINTF(TEXT("Night eyes %s"), TEXT("Yeux de nuit %s"), *Clock(EyesTime)));
	}
	if (SatedTime > 0.0f)
	{
		Parts.Add(FOREST_PRINTF(TEXT("Full %s"), TEXT("Rassasiée %s"), *Clock(SatedTime)));
	}
	if (SwiftTime > 0.0f)
	{
		Parts.Add(FOREST_PRINTF(TEXT("Light feet %s"), TEXT("Pieds légers %s"), *Clock(SwiftTime)));
	}
	return FString::Join(Parts, TEXT("   ·   "));
}

// --- Every frame -------------------------------------------------------------

void UForestHearth::Tick(float DeltaSeconds)
{
	UWorld* World = GetWorld();
	APlayerController* Controller = World ? World->GetFirstPlayerController() : nullptr;
	APawn* Player = Controller ? Controller->GetPawn() : nullptr;
	if (!Player)
	{
		return;
	}
	EnsureOverlay();
	PlayerSpot = Player->GetActorLocation();

	// The meals go on cooking while the player is away (or in the title screen).
	UpdateCooking(DeltaSeconds);

	const UForestSurvival* Survival = UForestSurvival::Get(World);
	bActive = !Controller->IsMoveInputIgnored() && !(Survival && Survival->IsFainted());
	if (!bActive)
	{
		// Waking up after a faint: the dark starts over.
		Darkness = 0.0f;
		ColdTimer = 0.0f;
		bCookMenu = false;
		bAfterFaint |= Survival && Survival->IsFainted();
		return;
	}
	if (bAfterFaint)
	{
		// Waking by a fire gone cold, the player blows the last embers back to life:
		// a minute of fire to fetch wood, so the dark cannot catch them again at once.
		bAfterFaint = false;
		AForestBuilding* Fire = NearestFire(PlayerSpot, 600.0f, false);
		if (Fire && Fire->GetFuel() < 60.0f)
		{
			Fire->SetFuel(60.0f);
			Say(ForestLanguage::Pick(TEXT("Shivering, you blow the embers back to life. Find wood quickly!"),
				TEXT("En grelottant, tu ranimes les braises. Trouve vite du bois !")), 4.0f);
		}
	}
	UpdateBuffs(DeltaSeconds, Player);
	ReadKeys(Controller);
	UpdateDarkness(DeltaSeconds, Player);
}

void UForestHearth::OpenCookMenu()
{
	if (NearestFire(PlayerSpot, CookReach, true))
	{
		bCookMenu = true;
	}
	else
	{
		Say(ForestLanguage::Pick(TEXT("Cooking needs a campfire: stand by one (build it with B)."), TEXT("Pour cuisiner il faut un feu de camp : mets-toi à côté (construis-le avec B).")), 3.0f);
	}
}

void UForestHearth::ReadKeys(APlayerController* Controller)
{
	const AForestGameManager* Manager = AForestGameManager::Get(GetWorld());
	const UForestBlocks* Blocks = UForestBlocks::Get(GetWorld());
	const bool bOtherMenu = (Manager && (Manager->IsBuildMenuOpen() || Manager->IsPlacing())) || (Blocks && Blocks->WantsInput());
	if (bOtherMenu)
	{
		bCookMenu = false;
		return;
	}
	if (Controller->WasInputKeyJustPressed(EKeys::K))
	{
		if (bCookMenu)
		{
			bCookMenu = false;
		}
		else if (NearestFire(PlayerSpot, CookReach, true))
		{
			bCookMenu = true;
		}
		else if (NearestFire(PlayerSpot, CookReach, false))
		{
			Say(ForestLanguage::Pick(TEXT("The fire is out. Put a log on it first (E)."), TEXT("Le feu est éteint. Mets d'abord une bûche dessus (E).")), 3.0f);
		}
		else
		{
			Say(ForestLanguage::Pick(TEXT("Cooking needs a campfire: stand by one (build it with B)."), TEXT("Pour cuisiner il faut un feu de camp : mets-toi à côté (construis-le avec B).")), 3.0f);
		}
	}
	if (!bCookMenu)
	{
		return;
	}
	// Walking away from the fire, or the fire dying, closes the panel.
	if (!NearestFire(PlayerSpot, CookReach + 150.0f, true))
	{
		bCookMenu = false;
		return;
	}
	static const FKey Numbers[] = {EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four, EKeys::Five, EKeys::Six, EKeys::Seven, EKeys::Eight, EKeys::Nine};
	for (int32 Index = 0; Index < NumMeals() && Index < UE_ARRAY_COUNT(Numbers); ++Index)
	{
		if (Controller->WasInputKeyJustPressed(Numbers[Index]))
		{
			Cook(Index);
		}
	}
}

AForestBuilding* UForestHearth::NearestFire(const FVector& From, float Range, bool bBurningOnly) const
{
	AForestBuilding* Best = nullptr;
	float BestDistance = Range;
	for (TActorIterator<AForestBuilding> It(GetWorld()); It; ++It)
	{
		if (It->GetBuildingType() != TEXT("Campfire") || (bBurningOnly && !It->IsBurning()))
		{
			continue;
		}
		const float Distance = FVector::Dist2D(From, It->GetActorLocation());
		if (Distance < BestDistance)
		{
			BestDistance = Distance;
			Best = *It;
		}
	}
	return Best;
}

// --- Cooking --------------------------------------------------------------

int32 UForestHearth::NumMeals()
{
	return MealRecipes().Num();
}

FName UForestHearth::MealItem(int32 Index)
{
	return MealRecipes().IsValidIndex(Index) ? MealRecipes()[Index].Item : NAME_None;
}

FString UForestHearth::MealName(int32 Index)
{
	return MealRecipes().IsValidIndex(Index) ? FString(ForestLanguage::Pick(MealRecipes()[Index].English, MealRecipes()[Index].French)) : FString();
}

FString UForestHearth::MealCost(int32 Index)
{
	if (!MealRecipes().IsValidIndex(Index))
	{
		return FString();
	}
	TArray<FString> Parts;
	for (const ForestCrafting::FCost& Cost : MealRecipes()[Index].Cost)
	{
		Parts.Add(ForestCrafting::ItemName(Cost.Item, Cost.Amount));
	}
	return FString::Join(Parts, TEXT(" + "));
}

FString UForestHearth::MealLine(int32 Index) const
{
	if (!MealRecipes().IsValidIndex(Index))
	{
		return FString();
	}
	const FMealRecipe& Meal = MealRecipes()[Index];
	return FString::Printf(TEXT("[%d]  %s   —   %s   (%s, %ds)"), Index + 1, *MealName(Index), *MealCost(Index),
		ForestLanguage::Pick(Meal.EnglishGives, Meal.FrenchGives), FMath::RoundToInt(Meal.Seconds));
}

bool UForestHearth::CanCook(int32 Index) const
{
	const AForestGameManager* Manager = AForestGameManager::Get(GetWorld());
	if (!Manager || !MealRecipes().IsValidIndex(Index) || Cooking.Num() >= MaxCooking)
	{
		return false;
	}
	for (const ForestCrafting::FCost& Cost : MealRecipes()[Index].Cost)
	{
		if (Manager->Count(Cost.Item) < Cost.Amount)
		{
			return false;
		}
	}
	return true;
}

bool UForestHearth::Cook(int32 Index)
{
	AForestGameManager* Manager = AForestGameManager::Get(GetWorld());
	AForestBuilding* Fire = NearestFire(PlayerSpot, CookReach + 150.0f, true);
	if (!Manager || !Fire || !MealRecipes().IsValidIndex(Index))
	{
		return false;
	}
	if (Cooking.Num() >= MaxCooking)
	{
		Say(ForestLanguage::Pick(TEXT("The fire is full: wait for a meal to be done."), TEXT("Le feu est plein : attends qu'un plat soit prêt.")), 2.5f);
		return false;
	}
	if (!CanCook(Index))
	{
		Say(FOREST_PRINTF(TEXT("You need %s."), TEXT("Il te faut %s."), *MealCost(Index)), 2.5f);
		return false;
	}
	for (const ForestCrafting::FCost& Cost : MealRecipes()[Index].Cost)
	{
		Manager->AddItem(Cost.Item, -Cost.Amount);
	}
	// The first free spot over the fire (left, middle, right).
	int32 Slot = 1;
	for (const int32 Free : {1, 0, 2})
	{
		if (!Cooking.ContainsByPredicate([Fire, Free](const FCooking& Other) { return Other.Fire == Fire && Other.Slot == Free; }))
		{
			Slot = Free;
			break;
		}
	}
	FCooking& Meal = Cooking.AddDefaulted_GetRef();
	Meal.Meal = Index;
	Meal.Slot = Slot;
	Meal.TimeLeft = MealRecipes()[Index].Seconds;
	Meal.Fire = Fire;
	ShowOnFire(Meal);
	Say(FOREST_PRINTF(TEXT("%s goes on the fire (%ds)."), TEXT("%s sur le feu (%ds)."), *MealName(Index), FMath::RoundToInt(Meal.TimeLeft)), 2.5f);
	return true;
}

void UForestHearth::ShowOnFire(FCooking& Meal)
{
	AForestBuilding* Fire = Meal.Fire.Get();
	UMaterialInterface* Tint = LoadObject<UMaterialInterface>(nullptr, TintMaterial);
	UStaticMesh* Cylinder = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	UStaticMesh* Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	if (!Fire || !Tint || !Cylinder || !Sphere)
	{
		return;
	}
	auto Paint = [Fire, Tint](const FLinearColor& Color)
	{
		UMaterialInstanceDynamic* Look = UMaterialInstanceDynamic::Create(Tint, Fire);
		Look->SetVectorParameterValue(TEXT("Tint"), Color);
		Look->SetScalarParameterValue(TEXT("Sway"), 0.0f);
		return Look;
	};
	auto Add = [&Meal, Fire](UStaticMesh* Mesh, const FVector& Where, const FRotator& Turn, const FVector& Scale, UMaterialInstanceDynamic* Look)
	{
		UStaticMeshComponent* Bit = NewObject<UStaticMeshComponent>(Fire);
		Bit->SetStaticMesh(Mesh);
		Bit->SetupAttachment(Fire->GetRootComponent());
		Bit->SetRelativeLocation(Where);
		Bit->SetRelativeRotation(Turn);
		Bit->SetRelativeScale3D(Scale);
		Bit->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Bit->SetCastShadow(false);
		Bit->SetMaterial(0, Look);
		Bit->RegisterComponent();
		Meal.Bits.Add(Bit);
	};

	const FMealRecipe& Recipe = MealRecipes()[Meal.Meal];
	UMaterialInstanceDynamic* Food = Paint(Recipe.Raw);
	Meal.Look = Food;
	const float X = (Meal.Slot - 1) * 38.0f;
	const FName Item = Recipe.Item;
	if (Item == ForestCrafting::ForestSoup || Item == ForestCrafting::MushroomStew || Item == ForestCrafting::HerbTea
		|| Item == ForestCrafting::BerryJam || Item == ForestCrafting::ForestFeast)
	{
		// A dark pot sitting on the stones, the soup inside it.
		Add(Cylinder, FVector(X, 0.0f, 32.0f), FRotator::ZeroRotator, FVector(0.42f, 0.42f, 0.3f), Paint(FLinearColor(0.08f, 0.08f, 0.09f)));
		Add(Sphere, FVector(X, 0.0f, 46.0f), FRotator::ZeroRotator, FVector(0.38f, 0.38f, 0.04f), Food);
		return;
	}
	// A stick across the fire with the food threaded on it.
	Add(Cylinder, FVector(X, 0.0f, 48.0f), FRotator(0.0f, 0.0f, 90.0f), FVector(0.03f, 0.03f, 1.3f), Paint(FLinearColor(0.3f, 0.18f, 0.08f)));
	const bool bBerries = Recipe.Item == ForestCrafting::RoastBerries;
	for (int32 Index = 0; Index < 3; ++Index)
	{
		Add(Sphere, FVector(X, (Index - 1) * 20.0f, 48.0f), FRotator::ZeroRotator, bBerries ? FVector(0.13f) : FVector(0.2f, 0.2f, 0.14f), Food);
	}
}

void UForestHearth::ClearBits(FCooking& Meal)
{
	for (const TWeakObjectPtr<UStaticMeshComponent>& Bit : Meal.Bits)
	{
		if (Bit.IsValid())
		{
			Bit->DestroyComponent();
		}
	}
	Meal.Bits.Reset();
}

void UForestHearth::UpdateCooking(float DeltaSeconds)
{
	AForestGameManager* Manager = AForestGameManager::Get(GetWorld());
	for (int32 Index = Cooking.Num() - 1; Index >= 0; --Index)
	{
		FCooking& Meal = Cooking[Index];
		AForestBuilding* Fire = Meal.Fire.Get();
		if (!Fire)
		{
			// The fire is gone (a new camp): the food comes back to the basket raw.
			if (Manager)
			{
				for (const ForestCrafting::FCost& Cost : MealRecipes()[Meal.Meal].Cost)
				{
					Manager->AddItem(Cost.Item, Cost.Amount);
				}
			}
			ClearBits(Meal);
			Cooking.RemoveAt(Index);
			continue;
		}
		// A fire that went out stops the cooking until it burns again.
		// A fire that went out stops the cooking (and the burning) until it burns again.
		const bool bBurning = Fire->IsBurning();
		const FMealRecipe& Recipe = MealRecipes()[Meal.Meal];
		if (bBurning)
		{
			Meal.TimeLeft -= DeltaSeconds;
		}
		const float FireDistance = FVector::Dist2D(Fire->GetActorLocation(), PlayerSpot);
		const bool bNear = FireDistance < TakeReach;
		if (Meal.TimeLeft <= 0.0f && !Meal.bBurnt)
		{
			// Done: it waits on the fire for the player, then burns.
			Meal.bReady = true;
			Meal.ReadyFor += bBurning ? DeltaSeconds : 0.0f;
			if (Meal.ReadyFor > BurnSeconds)
			{
				Meal.bBurnt = true;
			}
			else if (!bNear && !Meal.bWarned && FireDistance < 6000.0f)
			{
				Meal.bWarned = true;
				Say(FOREST_PRINTF(TEXT("%s is ready on the fire! Come and take it before it burns."), TEXT("%s : c'est prêt sur le feu ! Viens le prendre avant que ça brûle."),
					*MealName(Meal.Meal)), 4.0f);
			}
		}
		if (Meal.Look.IsValid())
		{
			const FLinearColor Color = Meal.bBurnt ? Burnt
				: Meal.bReady ? FMath::Lerp(Recipe.Cooked, Burnt, FMath::Clamp(Meal.ReadyFor / BurnSeconds, 0.0f, 1.0f) * 0.7f)
				: FMath::Lerp(Recipe.Raw, Recipe.Cooked, 1.0f - FMath::Clamp(Meal.TimeLeft / Recipe.Seconds, 0.0f, 1.0f));
			Meal.Look->SetVectorParameterValue(TEXT("Tint"), Color);
		}
		if (!(Meal.bReady || Meal.bBurnt) || !bNear)
		{
			continue;
		}
		if (Meal.bBurnt)
		{
			if (Manager)
			{
				Manager->AddItem(ForestCrafting::Charcoal, 1);
			}
			Say(FOREST_PRINTF(TEXT("Forgotten on the fire, %s burnt to charcoal... At least charcoal feeds a fire (E)."),
				TEXT("Oublié sur le feu, %s a brûlé et s'est changé en charbon... Au moins, le charbon nourrit le feu (E)."), *MealName(Meal.Meal)), 4.0f);
		}
		else
		{
			if (Manager)
			{
				Manager->AddItem(Recipe.Item, 1);
			}
			if (UForestJournal* Journal = UForestJournal::Get(GetWorld()))
			{
				Journal->NoteMade(Recipe.Item);
			}
			Say(Recipe.Item == ForestCrafting::AnimalTreat
				? FOREST_PRINTF(TEXT("%s is ready! Give it to an animal (E): it will trust you much faster."), TEXT("%s : c'est prêt ! Donne-la à un animal (E) : il te fera confiance bien plus vite."), *MealName(Meal.Meal))
				: FOREST_PRINTF(TEXT("It smells good: %s is ready! (in your basket, C eats)"), TEXT("Ça sent bon : %s, c'est prêt ! (dans ton panier, C pour manger)"), *MealName(Meal.Meal)), 3.0f);
		}
		ClearBits(Meal);
		Cooking.RemoveAt(Index);
	}
}

FString UForestHearth::CookingLine() const
{
	TArray<FString> Parts;
	for (const FCooking& Meal : Cooking)
	{
		const AForestBuilding* Fire = Meal.Fire.Get();
		if (Meal.bBurnt)
		{
			Parts.Add(FOREST_PRINTF(TEXT("%s (burnt!)"), TEXT("%s (brûlé !)"), *MealName(Meal.Meal)));
		}
		else if (Meal.bReady)
		{
			Parts.Add(FOREST_PRINTF(TEXT("%s ready, burns in %s"), TEXT("%s prêt, brûle dans %s"), *MealName(Meal.Meal), *Clock(BurnSeconds - Meal.ReadyFor)));
		}
		else
		{
			Parts.Add(Fire && Fire->IsBurning()
				? FString::Printf(TEXT("%s %s"), *MealName(Meal.Meal), *Clock(Meal.TimeLeft))
				: FOREST_PRINTF(TEXT("%s (the fire is out!)"), TEXT("%s (le feu est éteint !)"), *MealName(Meal.Meal)));
		}
	}
	return Parts.IsEmpty() ? FString() : ForestLanguage::Pick(TEXT("On the fire: "), TEXT("Sur le feu : ")) + FString::Join(Parts, TEXT("   ·   "));
}

FString UForestHearth::FireLine() const
{
	const AForestBuilding* Best = nullptr;
	float BestDistance = 700.0f;
	for (TActorIterator<AForestBuilding> It(GetWorld()); It; ++It)
	{
		const float Distance = FVector::Dist2D(PlayerSpot, It->GetActorLocation());
		if (It->UsesFuel() && Distance < BestDistance)
		{
			BestDistance = Distance;
			Best = *It;
		}
	}
	if (!Best)
	{
		return FString();
	}
	if (Best->GetBuildingType() == TEXT("Lantern"))
	{
		return Best->GetFuel() > 0.0f
			? FOREST_PRINTF(TEXT("Lantern: %s of light (resin feeds it)"), TEXT("Lanterne : %s de lumière (la résine la nourrit)"), *Clock(Best->GetFuel()))
			: FString(ForestLanguage::Pick(TEXT("Lantern empty: [E] with resin"), TEXT("Lanterne vide : [E] avec de la résine")));
	}
	if (Best->GetFuel() <= 0.0f)
	{
		return ForestLanguage::Pick(TEXT("Campfire out: [E] with wood to light it"), TEXT("Feu éteint : [E] avec du bois pour le rallumer"));
	}
	return FOREST_PRINTF(TEXT("Campfire: %s of fire   [K] Cook"), TEXT("Feu de camp : %s de feu   [K] Cuisiner"), *Clock(Best->GetFuel()));
}

// --- The dark ----------------------------------------------------------------

void UForestHearth::UpdateDarkness(float DeltaSeconds, APawn* Player)
{
	UWorld* World = GetWorld();
	FireCheck -= DeltaSeconds;
	if (FireCheck <= 0.0f)
	{
		FireCheck = 0.25f;
		const AForestSky* Sky = AForestSky::Get(World);
		bNight = Sky && Sky->IsNight();
		const UForestNight* Night = UForestNight::Get(World);
		const UForestLife* Life = UForestLife::Get(World);
		const UForestBlocks* Blocks = UForestBlocks::Get(World);
		bInLight = (Night && Night->IsInLight(PlayerSpot)) || (Life && Life->HasTorchLit()) || (Blocks && Blocks->IsHome(PlayerSpot));
		WatchFires(Player);
	}

	if (!bNight || bInLight)
	{
		Darkness = FMath::Max(0.0f, Darkness - DeltaSeconds / 3.0f);
		ColdTimer = 0.0f;
		if (Darkness < 0.2f)
		{
			bWarnedDark = false;
			bWarnedBite = false;
		}
		return;
	}
	Darkness = FMath::Min(1.0f, Darkness + DeltaSeconds / DarkFillSeconds * (IsWarm() ? 0.5f : 1.0f) * (EyesTime > 0.0f ? 0.35f : 1.0f));
	if (Darkness >= 0.5f && !bWarnedDark)
	{
		bWarnedDark = true;
		Say(ForestLanguage::Pick(TEXT("It's too dark... The cold of the night creeps in. Go back to the light, or light a torch."),
			TEXT("Il fait trop noir... Le froid de la nuit te gagne. Retourne à la lumière, ou allume une torche.")), 4.0f);
	}
	if (Darkness < 1.0f || IsWarm())
	{
		return;
	}
	ColdTimer += DeltaSeconds;
	if (ColdTimer < DarkBiteSeconds)
	{
		return;
	}
	ColdTimer = 0.0f;
	if (UForestSurvival* Survival = UForestSurvival::Get(World))
	{
		Survival->Hurt(1, nullptr, false);
	}
	if (!bWarnedBite)
	{
		bWarnedBite = true;
		Say(ForestLanguage::Pick(TEXT("The dark bites! Find a fire, a lantern or a torch!"), TEXT("Le noir te mord ! Trouve un feu, une lanterne ou une torche !")), 3.5f);
	}
}

void UForestHearth::WatchFires(const APawn* Player)
{
	const AForestSky* Sky = AForestSky::Get(GetWorld());
	const bool bEvening = Sky && (Sky->IsNight() || Sky->GetHour() > 19.0f);
	for (TActorIterator<AForestBuilding> It(GetWorld()); It; ++It)
	{
		AForestBuilding* Fire = *It;
		if (Fire->GetBuildingType() != TEXT("Campfire"))
		{
			continue;
		}
		if (Fire->GetFuel() > DyingFuel * 2.0f)
		{
			WarnedFires.Remove(Fire);
			continue;
		}
		if (!bEvening || WarnedFires.Contains(Fire) || FVector::Dist2D(Fire->GetActorLocation(), Player->GetActorLocation()) > 4000.0f)
		{
			continue;
		}
		if (Fire->IsBurning() && Fire->GetFuel() < DyingFuel)
		{
			WarnedFires.Add(Fire);
			Say(ForestLanguage::Pick(TEXT("Your campfire is dying! Put wood on it (E) before the dark comes."),
				TEXT("Ton feu de camp s'éteint ! Remets du bois (E) avant que le noir n'arrive.")), 4.0f);
		}
	}
}

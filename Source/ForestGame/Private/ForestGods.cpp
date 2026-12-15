#include "ForestGods.h"
#include "ForestGestures.h"
#include "ForestSaves.h"

#include "ForestBuilding.h"
#include "ForestCrafting.h"
#include "ForestEndlessWorld.h"
#include "ForestGameManager.h"
#include "ForestIsland.h"
#include "ForestLanguage.h"
#include "ForestPickup.h"
#include "ForestSky.h"
#include "ForestSpirit.h"
#include "ForestStyle.h"
#include "ForestSurvival.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/GameViewportClient.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Styling/SlateTypes.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Notifications/SProgressBar.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/SOverlay.h"
#include "Widgets/SLeafWidget.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/DrawElements.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
	const TCHAR* SpiritMaterialPath = TEXT("/Game/WorldBuilder/Gods/M_IWB_Spirit.M_IWB_Spirit");
	const TCHAR* GlimmerMaterialPath = TEXT("/Game/WorldBuilder/Gods/M_IWB_Glimmer.M_IWB_Glimmer");
	const TCHAR* SphereMesh = TEXT("/Engine/BasicShapes/Sphere.Sphere");
	const TCHAR* ConeMesh = TEXT("/Engine/BasicShapes/Cone.Cone");
	const TCHAR* CylinderMesh = TEXT("/Engine/BasicShapes/Cylinder.Cylinder");
	const TCHAR* SteamMeshPath = TEXT("/Game/WorldBuilder/Wonders/SM_IWB_Steam.SM_IWB_Steam");

	constexpr int32 GodCount = int32(EForestGod::Count);
	constexpr float ShrineReach = 650.0f;     // E at a shrine from this close
	constexpr float FolkReach = 330.0f;       // E with a spirit from this close
	constexpr float FindReach = 2500.0f;      // a shrine counts as found from this close
	constexpr float Forget = 0.022f;          // mood lost per second by a god left alone
	constexpr float RageAt = 10.0f;           // the catastrophe comes at this mood or less
	constexpr float RageSeconds = 100.0f;
	constexpr float GlimmerReach = 2400.0f;

	struct FOffering
	{
		FName Item;
		float Gain;
	};

	TArray<FOffering> OfferingsFor(EForestGod God)
	{
		using namespace ForestCrafting;
		switch (God)
		{
		case EForestGod::Forest: return {{Herbs, 6.0f}, {Berry, 5.0f}, {Fiber, 4.0f}, {Mushroom, 4.0f}};
		case EForestGod::Water:  return {{Stone, 6.0f}, {Mushroom, 4.0f}, {Herbs, 4.0f}};
		case EForestGod::Fire:   return {{Resin, 8.0f}, {Charcoal, 8.0f}, {Plank, 6.0f}, {Wood, 5.0f}};
		case EForestGod::Air:    return {{Plank, 7.0f}, {Fiber, 6.0f}, {Herbs, 4.0f}, {Berry, 3.0f}};
		default:                 return {};
		}
	}

	float Smooth(float From, float To, float X)
	{
		const float T = FMath::Clamp((X - From) / (To - From), 0.0f, 1.0f);
		return T * T * (3.0f - 2.0f * T);
	}

	FAutoConsoleCommandWithWorld GGodsCommand(
		TEXT("Forest.Gods"),
		TEXT("Print the moods of the four gods and where their shrines are."),
		FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
		{
			if (const UForestGods* Gods = UForestGods::Get(World))
			{
				Gods->Describe();
			}
		}));

	FAutoConsoleCommandWithWorldAndArgs GGodCommand(
		TEXT("Forest.God"),
		TEXT("Forest.God Forest|Water|Fire|Air <0-100>: set a god's mood (10 or less brings its catastrophe)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			UForestGods* Gods = UForestGods::Get(World);
			if (!Gods || Args.Num() < 2)
			{
				return;
			}
			for (int32 Index = 0; Index < GodCount; ++Index)
			{
				const EForestGod God = EForestGod(Index);
				const TCHAR* Names[] = {TEXT("Forest"), TEXT("Water"), TEXT("Fire"), TEXT("Air")};
				if (Args[0].Equals(Names[Index], ESearchCase::IgnoreCase))
				{
					Gods->SetMood(God, FCString::Atof(*Args[1]));
				}
			}
		}));

	/** A plain bar: a dark track and a white fill that each god tints with its colour. */
	const FProgressBarStyle& BarStyle()
	{
		static FProgressBarStyle Style = []()
		{
			FProgressBarStyle Made;
			Made.SetBackgroundImage(FSlateRoundedBoxBrush(FLinearColor(0.02f, 0.02f, 0.02f, 0.6f), 4.0f));
			Made.SetFillImage(FSlateRoundedBoxBrush(FLinearColor::White, 4.0f));
			Made.SetMarqueeImage(FSlateRoundedBoxBrush(FLinearColor::White, 4.0f));
			return Made;
		}();
		return Style;
	}

	/** A soft round light: the same white disc, tinted and sized for each layer. */
	/** A white disc of about this radius (a rounded box whose corners make it round). */
	const FSlateBrush* Round(float Radius)
	{
		static TArray<FSlateRoundedBoxBrush> Brushes = []()
		{
			TArray<FSlateRoundedBoxBrush> Made;
			for (int32 Size = 1; Size <= 40; ++Size)
			{
				Made.Emplace(FLinearColor::White, float(Size));
			}
			return Made;
		}();
		return &Brushes[FMath::Clamp(FMath::RoundToInt(Radius), 1, 40) - 1];
	}

	/**
	 * The four gods as four little lights in a row, top right: each breathes,
	 * grows and brightens with its god's mood, fades and flickers when it is
	 * forgotten, throbs red in anger.  Their names, very small, beneath.
	 */
	class SForestGodLights : public SLeafWidget
	{
	public:
		SLATE_BEGIN_ARGS(SForestGodLights) {}
			SLATE_ARGUMENT(TWeakObjectPtr<UForestGods>, Gods)
		SLATE_END_ARGS()

		void Construct(const FArguments& Args) { Gods = Args._Gods; }

		virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(Spacing * GodCount, 96.0f); }

		virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Culling,
			FSlateWindowElementList& Elements, int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const override
		{
			const UForestGods* Owner = Gods.Get();
			if (!Owner)
			{
				return Layer;
			}
			const float Time = float(FPlatformTime::Seconds());
			const FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle("Italic", 11);
			for (int32 Index = 0; Index < GodCount; ++Index)
			{
				const EForestGod God = EForestGod(Index);
				const float Mood = Owner->GetMood(God) / 100.0f;
				const bool bAngry = Owner->GetCatastrophe() == God;
				const float Breath = 0.88f + 0.12f * FMath::Sin(Time * (0.9f + 0.17f * Index) + Index * 1.7f);
				// A forgotten god's light gutters like a candle.
				const float Gutter = Mood < 0.25f ? 0.55f + 0.45f * FMath::Abs(FMath::Sin(Time * 7.0f + Index)) : 1.0f;
				const float Throb = bAngry ? 0.5f + 0.5f * FMath::Sin(Time * 6.0f) : 0.0f;
				const FLinearColor Colour = FMath::Lerp(UForestGods::GodColour(God), FLinearColor(1.0f, 0.2f, 0.12f), Throb);
				const FVector2D Centre(Spacing * (Index + 0.5f), 38.0f);
				auto Disc = [&](float Radius, float Alpha, const FLinearColor& Tint)
				{
					FLinearColor Paint = Tint;
					Paint.A = FMath::Clamp(Alpha, 0.0f, 1.0f);
					FSlateDrawElement::MakeBox(Elements, Layer,
						Geometry.ToPaintGeometry(FVector2D(Radius * 2.0f, Radius * 2.0f), FSlateLayoutTransform(Centre - FVector2D(Radius, Radius))),
						Round(Radius), ESlateDrawEffect::None, Paint);
				};
				const float Size = (0.45f + 0.55f * Mood) * Breath * (1.0f + 0.25f * Throb);
				Disc(36.0f * Size, 0.08f * Gutter * (0.4f + Mood), Colour);
				Disc(23.0f * Size, 0.18f * Gutter * (0.4f + Mood), Colour);
				Disc(13.0f * Size, 0.5f * Gutter * (0.3f + Mood), Colour);
				Disc(6.5f * Size, 0.95f * Gutter, FMath::Lerp(Colour, FLinearColor::White, 0.65f));
				// The name, very small, under its light.
				const FString Name = UForestGods::GodName(God);
				const FVector2D Measure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(Name, Font);
				FSlateDrawElement::MakeText(Elements, Layer + 1,
					Geometry.ToPaintGeometry(Measure, FSlateLayoutTransform(FVector2D(Centre.X - Measure.X * 0.5f, 76.0f))),
					Name, Font, ESlateDrawEffect::None, FLinearColor(0.98f, 0.95f, 0.88f, 0.8f));
			}
			return Layer + 1;
		}

	private:
		static constexpr float Spacing = 70.0f;
		TWeakObjectPtr<UForestGods> Gods;
	};

	/** The gods' lights and their line, top right; the catastrophe, top middle; what E does, low. */
	class SForestGodsPanel : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SForestGodsPanel) {}
			SLATE_ARGUMENT(TWeakObjectPtr<UForestGods>, Gods)
		SLATE_END_ARGS()

		void Construct(const FArguments& Args)
		{
			TWeakObjectPtr<UForestGods> Weak = Args._Gods;
			ChildSlot
			[
				SNew(SOverlay)
				.Visibility(EVisibility::HitTestInvisible)
				// The four lights, and a line beneath: no frame, nothing but light and words.
				+ SOverlay::Slot()
				.HAlign(HAlign_Right)
				.VAlign(VAlign_Top)
				.Padding(FMargin(0.0f, 158.0f, 30.0f, 0.0f))
				[
					SNew(SVerticalBox)
					.Visibility_Lambda([Weak]() { return Weak.IsValid() && Weak->ShowsHud() ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
					+ SVerticalBox::Slot()
					.AutoHeight()
					.HAlign(HAlign_Right)
					[
						SNew(SForestGodLights).Gods(Weak)
					]
					+ SVerticalBox::Slot()
					.AutoHeight()
					.HAlign(HAlign_Right)
					.Padding(0.0f, 2.0f, 0.0f, 0.0f)
					[
						SNew(SBox)
						.MaxDesiredWidth(440.0f)
						[
							SNew(STextBlock)
							.Font(FCoreStyle::GetDefaultFontStyle("Italic", 13))
							.AutoWrapText(true)
							.Justification(ETextJustify::Right)
							.ColorAndOpacity(FLinearColor(0.98f, 0.95f, 0.88f, 0.88f))
							.ShadowOffset(FVector2D(0.0f, 1.5f))
							.ShadowColorAndOpacity(FLinearColor(0.0f, 0.0f, 0.0f, 0.65f))
							.Text_Lambda([Weak]() { return FText::FromString(Weak.IsValid() ? Weak->GetHint() : FString()); })
						]
					]
				]
				// The catastrophe, top middle.
				+ SOverlay::Slot()
				.HAlign(HAlign_Center)
				.VAlign(VAlign_Top)
				.Padding(FMargin(0.0f, 84.0f, 0.0f, 0.0f))
				[
					SNew(SBox)
					.Visibility_Lambda([Weak]() { return Weak.IsValid() && Weak->ShowsHud() && !Weak->GetAlarm().IsEmpty() ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
					.MaxDesiredWidth(720.0f)
					[
						SNew(STextBlock)
						.Font(FCoreStyle::GetDefaultFontStyle("Italic", 19))
						.AutoWrapText(true)
						.ShadowOffset(FVector2D(0.0f, 2.0f))
						.ShadowColorAndOpacity(FLinearColor(0.0f, 0.0f, 0.0f, 0.7f))
						.Justification(ETextJustify::Center)
						.ColorAndOpacity_Lambda([Weak]()
						{
							const EForestGod God = Weak.IsValid() ? Weak->GetCatastrophe() : EForestGod::Count;
							return FSlateColor(God == EForestGod::Count ? ForestStyle::Cream : UForestGods::GodColour(God));
						})
						.Text_Lambda([Weak]() { return FText::FromString(Weak.IsValid() ? Weak->GetAlarm() : FString()); })
					]
				]
				// What E does here, low in the middle.
				+ SOverlay::Slot()
				.HAlign(HAlign_Center)
				.VAlign(VAlign_Bottom)
				.Padding(FMargin(0.0f, 0.0f, 0.0f, 190.0f))
				[
					SNew(SBorder)
					.Visibility_Lambda([Weak]() { return Weak.IsValid() && Weak->ShowsHud() && !Weak->GetPrompt().IsEmpty() ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
					.BorderImage(ForestStyle::Badge())
					.Padding(FMargin(16.0f, 6.0f))
					[
						SNew(STextBlock)
						.Font(ForestStyle::BodyFont(14))
						.ColorAndOpacity(ForestStyle::Cream)
						.Text_Lambda([Weak]() { return FText::FromString(Weak.IsValid() ? Weak->GetPrompt() : FString()); })
					]
				]
			];
		}
	};
}

// --- The subsystem ------------------------------------------------------------------

bool UForestGods::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UForestGods::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UForestGods, STATGROUP_Tickables);
}

UForestGods* UForestGods::Get(const UObject* WorldContext)
{
	const UWorld* InWorld = WorldContext ? WorldContext->GetWorld() : nullptr;
	return InWorld ? InWorld->GetSubsystem<UForestGods>() : nullptr;
}

void UForestGods::Deinitialize()
{
	if (bStarted)
	{
		SaveGods();
	}
	if (Overlay.IsValid() && Viewport.IsValid())
	{
		Viewport->RemoveViewportWidgetContent(Overlay.ToSharedRef());
	}
	Overlay.Reset();
	Super::Deinitialize();
}

bool UForestGods::ShowsHud() const
{
	const UWorld* InWorld = GetWorld();
	const APlayerController* Controller = InWorld ? InWorld->GetFirstPlayerController() : nullptr;
	const UForestIsland* Island = UForestIsland::Get(this);
	return bStarted && Controller && !Controller->IsMoveInputIgnored() && !(Island && Island->IsMapOpen());
}

float UForestGods::GetMood(EForestGod God) const
{
	if (God == EForestGod::Forest)
	{
		const UForestSpirit* Spirit = UForestSpirit::Get(this);
		return Spirit ? Spirit->GetHealth() : 60.0f;
	}
	return God == EForestGod::Count ? 0.0f : Moods[int32(God) - 1];
}

void UForestGods::Change(EForestGod God, float Delta)
{
	if (God == EForestGod::Forest)
	{
		if (UForestSpirit* Spirit = UForestSpirit::Get(this))
		{
			Spirit->ChangeHealth(Delta);
		}
		return;
	}
	if (God != EForestGod::Count)
	{
		float& Mood = Moods[int32(God) - 1];
		Mood = FMath::Clamp(Mood + Delta, 0.0f, 100.0f);
	}
}

FString UForestGods::GodName(EForestGod God)
{
	switch (God)
	{
	case EForestGod::Forest: return ForestLanguage::Pick(TEXT("Forest"), TEXT("Forêt"));
	case EForestGod::Water:  return ForestLanguage::Pick(TEXT("Water"), TEXT("Eau"));
	case EForestGod::Fire:   return ForestLanguage::Pick(TEXT("Fire"), TEXT("Feu"));
	case EForestGod::Air:    return ForestLanguage::Pick(TEXT("Air"), TEXT("Air"));
	default:                 return FString();
	}
}

FLinearColor UForestGods::GodColour(EForestGod God)
{
	switch (God)
	{
	case EForestGod::Forest: return FLinearColor(0.4f, 0.95f, 0.45f);
	case EForestGod::Water:  return FLinearColor(0.35f, 0.75f, 1.0f);
	case EForestGod::Fire:   return FLinearColor(1.0f, 0.5f, 0.18f);
	case EForestGod::Air:    return FLinearColor(0.85f, 0.9f, 1.0f);
	default:                 return FLinearColor::White;
	}
}

FString UForestGods::MoodWord(EForestGod God) const
{
	if (Raging == God)
	{
		return ForestLanguage::Pick(TEXT("furious!"), TEXT("en colère !"));
	}
	const float Mood = GetMood(God);
	if (Mood >= 70.0f) return ForestLanguage::Pick(TEXT("happy (gift)"), TEXT("heureux (cadeau)"));
	if (Mood >= 40.0f) return ForestLanguage::Pick(TEXT("calm"), TEXT("calme"));
	if (Mood >= 20.0f) return ForestLanguage::Pick(TEXT("restless"), TEXT("inquiet"));
	return ForestLanguage::Pick(TEXT("angry"), TEXT("fâché"));
}

const FForestShrine* UForestGods::ShrineOf(EForestGod God) const
{
	for (const FForestShrine& Shrine : Shrines)
	{
		if (Shrine.God == God)
		{
			return &Shrine;
		}
	}
	return nullptr;
}

FString UForestGods::Direction(const FVector& From, const FVector& To) const
{
	// +X is north, +Y is east (the island's map).
	const FVector Way = To - From;
	const float Angle = FMath::RadiansToDegrees(FMath::Atan2(Way.Y, Way.X));
	const int32 Sector = (FMath::RoundToInt(Angle / 45.0f) + 8) % 8;
	const TCHAR* English[] = {TEXT("north"), TEXT("north-east"), TEXT("east"), TEXT("south-east"), TEXT("south"), TEXT("south-west"), TEXT("west"), TEXT("north-west")};
	const TCHAR* French[] = {TEXT("nord"), TEXT("nord-est"), TEXT("est"), TEXT("sud-est"), TEXT("sud"), TEXT("sud-ouest"), TEXT("ouest"), TEXT("nord-ouest")};
	return FOREST_PRINTF(TEXT("%d steps to the %s"), TEXT("à %d pas vers le %s"), FMath::RoundToInt(Way.Size2D() / 100.0f), ForestLanguage::Pick(English[Sector], French[Sector]))
		.Replace(TEXT("vers le est"), TEXT("vers l'est")).Replace(TEXT("vers le ouest"), TEXT("vers l'ouest"));
}

FString UForestGods::GetHint() const
{
	const APawn* Player = GetWorld() ? UGameplayStatics::GetPlayerPawn(GetWorld(), 0) : nullptr;
	if (!Player || Shrines.Num() == 0)
	{
		return FString();
	}
	EForestGod Saddest = EForestGod::Forest;
	float Lowest = 1000.0f;
	for (int32 Index = 0; Index < GodCount; ++Index)
	{
		if (GetMood(EForestGod(Index)) < Lowest)
		{
			Lowest = GetMood(EForestGod(Index));
			Saddest = EForestGod(Index);
		}
	}
	if (Raging != EForestGod::Count)
	{
		Saddest = Raging;
	}
	if (Lowest >= 70.0f)
	{
		return ForestLanguage::Pick(TEXT("The four breaths sing together."), TEXT("Les quatre souffles chantent ensemble."));
	}
	const FForestShrine* Shrine = ShrineOf(Saddest);
	const FString Way = Shrine ? Direction(Player->GetActorLocation(), Shrine->Where) : FString();
	if (Lowest >= 40.0f)
	{
		return FOREST_PRINTF(TEXT("%s whispers your name... %s."), TEXT("%s murmure ton nom... %s."),
			*GodName(Saddest), *Way);
	}
	switch (Saddest)
	{
	case EForestGod::Forest: return FOREST_PRINTF(TEXT("The Forest grows dim; its roots are calling you, %s."), TEXT("La Forêt s'assombrit, ses racines t'appellent, %s."), *Way);
	case EForestGod::Water:  return FOREST_PRINTF(TEXT("The Water thirsts for you; it waits, %s."), TEXT("L'Eau a soif de toi, elle t'attend, %s."), *Way);
	case EForestGod::Fire:   return FOREST_PRINTF(TEXT("The Fire flickers; bring it wood, %s."), TEXT("Le Feu vacille, porte-lui du bois, %s."), *Way);
	case EForestGod::Air:    return FOREST_PRINTF(TEXT("The Air holds its breath; go to it, %s."), TEXT("L'Air retient son souffle, va vers lui, %s."), *Way);
	default:                 return FString();
	}
}

FString UForestGods::GetAlarm() const
{
	switch (Raging)
	{
	case EForestGod::Forest: return ForestLanguage::Pick(
		TEXT("The forest is fading.  Its god weeps: bring berries and herbs to its stones."),
		TEXT("La forêt se fane.  Son dieu pleure : porte-lui des baies et des herbes."));
	case EForestGod::Water: return ForestLanguage::Pick(
		TEXT("The springs have fallen silent.  Stay near the water, and bring stones to its shrine."),
		TEXT("Les sources se sont tues.  Reste près de l'eau, et porte des pierres à son sanctuaire."));
	case EForestGod::Fire: return ForestLanguage::Pick(
		TEXT("The Fire wakes in anger and runs through the grass.  Feed it wood and resin at its shrine."),
		TEXT("Le Feu s'éveille en colère et court dans les herbes.  Nourris-le de bois et de résine."));
	case EForestGod::Air: return ForestLanguage::Pick(
		TEXT("The wind has forgotten its gentleness.  Bring it fibres and planks."),
		TEXT("Le vent a oublié sa douceur.  Porte-lui des fibres et des planches."));
	default: return FString();
	}
}

void UForestGods::Describe() const
{
	for (int32 Index = 0; Index < GodCount; ++Index)
	{
		const FForestShrine* Shrine = ShrineOf(EForestGod(Index));
		UE_LOG(LogTemp, Display, TEXT("God %s: %.0f  shrine (%.0f, %.0f) m%s"), *GodName(EForestGod(Index)), GetMood(EForestGod(Index)),
			Shrine ? Shrine->Where.X / 100.0f : 0.0f, Shrine ? Shrine->Where.Y / 100.0f : 0.0f, Raging == EForestGod(Index) ? TEXT("  RAGING") : TEXT(""));
	}
	UE_LOG(LogTemp, Display, TEXT("Gods: %d spirits, %d fires, %d glimmering"), Folk.Num(), Blazes.Num(), Glimmering.Num());
}

void UForestGods::Say(const FString& Text, float Seconds) const
{
	if (AForestGameManager* Manager = AForestGameManager::Get(GetWorld()))
	{
		Manager->ShowMessage(FText::FromString(Text), Seconds);
	}
}

int32 UForestGods::GameDay() const
{
	const AForestSky* Sky = AForestSky::Get(this);
	return Sky ? Sky->GetDay() : 1;
}

// --- Every frame -------------------------------------------------------------------

void UForestGods::Tick(float DeltaSeconds)
{
	UWorld* InWorld = GetWorld();
	if (!InWorld)
	{
		return;
	}
	APawn* Player = UGameplayStatics::GetPlayerPawn(InWorld, 0);
	if (!bStarted)
	{
		AForestEndlessWorld* Endless = AForestEndlessWorld::Get(InWorld);
		const APlayerController* Controller = InWorld->GetFirstPlayerController();
		if (!Endless || !Player || !Controller || Controller->IsMoveInputIgnored())
		{
			return;
		}
		Start(Endless);
	}
	if (!Player)
	{
		return;
	}
	const float Step = FMath::Min(DeltaSeconds, 0.1f);
	Clock += Step;
	const FVector Spot = Player->GetActorLocation();
	UpdateMoods(Step, Player);
	UpdateFolk(Step, Spot);
	UpdateShrines(Step, Spot);
	UpdateInteraction(Player);
	UpdateGlimmer(Step, Spot);
	UpdateGifts(Step, Player);
	UpdateCatastrophe(Step, Player);
	SaveTimer -= Step;
	if (SaveTimer <= 0.0f)
	{
		SaveTimer = 30.0f;
		SaveGods();
	}
}

void UForestGods::Start(AForestEndlessWorld* Endless)
{
	bStarted = true;
	World = Endless;
	Seed = Endless->Seed;
	SpiritLook = LoadObject<UMaterialInterface>(nullptr, SpiritMaterialPath);
	if (UMaterialInterface* Glimmer = LoadObject<UMaterialInterface>(nullptr, GlimmerMaterialPath))
	{
		FoodGlimmer = UMaterialInstanceDynamic::Create(Glimmer, this);
		FoodGlimmer->SetVectorParameterValue(TEXT("Tint"), FLinearColor(1.0f, 0.72f, 0.25f));
		FoodGlimmer->SetScalarParameterValue(TEXT("Glow"), 0.9f);
		ThingGlimmer = UMaterialInstanceDynamic::Create(Glimmer, this);
		ThingGlimmer->SetVectorParameterValue(TEXT("Tint"), FLinearColor(0.7f, 0.85f, 1.0f));
		ThingGlimmer->SetScalarParameterValue(TEXT("Glow"), 0.35f);
	}

	TArray<bool> Found;
	if (const UForestGodsSave* Save = Cast<UForestGodsSave>(UGameplayStatics::LoadGameFromSlot(SaveSlot(), 0)))
	{
		if (Save->Seed == Seed)
		{
			for (int32 Index = 0; Index < 3 && Index < Save->Moods.Num(); ++Index)
			{
				Moods[Index] = Save->Moods[Index];
			}
			Found = Save->Found;
		}
	}
	PlaceShrines(Endless);
	for (int32 Index = 0; Index < Shrines.Num(); ++Index)
	{
		Shrines[Index].bFound = Found.IsValidIndex(Index) && Found[Index];
		BuildShrine(Shrines[Index], Endless);
	}
	if (const APawn* Player = UGameplayStatics::GetPlayerPawn(GetWorld(), 0))
	{
		LastSpot = Player->GetActorLocation();
	}
	EnsureOverlay();
	UE_LOG(LogTemp, Log, TEXT("Gods: %d shrines, %d spirits."), Shrines.Num(), Folk.Num());
}

void UForestGods::EnsureOverlay()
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
	Overlay = SNew(SForestGodsPanel).Gods(this);
	Client->AddViewportWidgetContent(Overlay.ToSharedRef(), 12);
	Viewport = Client;
}

// --- The shrines and the spirits --------------------------------------------------

void UForestGods::PlaceShrines(AForestEndlessWorld* Endless)
{
	// One shrine in each quarter of the island, each where its god feels at home:
	// the Forest among trees, the Water by a lake or a river, the Fire on dry
	// rocky heights, the Air on the highest ground.
	FRandomStream Random(Seed * 13 + 5);
	const float Reach = Endless->WorldRadius - 12000.0f;
	const FVector Start = Endless->GetStartSpot();
	TArray<FVector> Camps;
	if (const UForestIsland* Island = UForestIsland::Get(this))
	{
		for (const FForestIslandCamp& Camp : Island->GetCamps())
		{
			Camps.Add(Camp.Where);
		}
	}
	auto Score = [Endless, &Start, &Camps](EForestGod God, float X, float Y) -> float
	{
		if (Endless->IsUnderWater(X, Y) || FVector::Dist2D(FVector(X, Y, 0.0f), Start) < 9000.0f)
		{
			return -1.0f;
		}
		for (const FVector& Camp : Camps)
		{
			if (FVector::Dist2D(FVector(X, Y, 0.0f), Camp) < 6000.0f)
			{
				return -1.0f;
			}
		}
		const float Here = Endless->HeightAt(X, Y);
		float Steep = 0.0f;
		int32 Wet = 0;
		for (int32 Side = 0; Side < 8; ++Side)
		{
			const float Angle = Side * PI / 4.0f;
			const float Ax = X + FMath::Cos(Angle) * 800.0f;
			const float Ay = Y + FMath::Sin(Angle) * 800.0f;
			if (Endless->IsUnderWater(Ax, Ay))
			{
				return -1.0f;
			}
			Steep = FMath::Max(Steep, FMath::Abs(Endless->HeightAt(Ax, Ay) - Here));
			Wet += Endless->IsUnderWater(X + FMath::Cos(Angle) * 2600.0f, Y + FMath::Sin(Angle) * 2600.0f) ? 1 : 0;
		}
		float Liking = 1.0f;
		const EForestRegion Region = Endless->RegionAt(X, Y);
		switch (God)
		{
		case EForestGod::Forest: Liking = Region == EForestRegion::Forest || Region == EForestRegion::Autumn ? 2.0f : 0.8f; break;
		case EForestGod::Water:  Liking = 0.6f + 0.5f * Wet; break;
		case EForestGod::Fire:   Liking = Region == EForestRegion::Highlands || Region == EForestRegion::Pines ? 1.8f : 0.9f; break;
		case EForestGod::Air:    Liking = 0.5f + FMath::Max(0.0f, Here) / 3000.0f; break;
		default: break;
		}
		return Liking / (1.0f + Steep / 150.0f);
	};
	const float Turn = Random.FRandRange(0.0f, 2.0f * PI);
	for (int32 Index = 0; Index < GodCount; ++Index)
	{
		const EForestGod God = EForestGod(Index);
		const float Angle = Turn + Index * 0.5f * PI;
		const FVector Wanted = FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0.0f) * Reach * 0.55f;
		FVector Best = Wanted;
		float BestScore = -2.0f;
		for (int32 Try = 0; Try < 90; ++Try)
		{
			const float Around = Try == 0 ? 0.0f : Random.FRandRange(0.0f, 16000.0f);
			const float Way = Random.FRandRange(0.0f, 2.0f * PI);
			const float X = Wanted.X + FMath::Cos(Way) * Around;
			const float Y = Wanted.Y + FMath::Sin(Way) * Around;
			const float Value = Score(God, X, Y);
			if (Value > BestScore)
			{
				BestScore = Value;
				Best = FVector(X, Y, 0.0f);
			}
		}
		FForestShrine& Shrine = Shrines.AddDefaulted_GetRef();
		Shrine.God = God;
		Shrine.Where = FVector(Best.X, Best.Y, Endless->HeightAt(Best.X, Best.Y));
		// The village of its spirits around it.
		const int32 Villagers = Random.RandRange(4, 6);
		for (int32 Each = 0; Each < Villagers; ++Each)
		{
			AddFolk(God, Shrine.Where, 1800.0f, false, Random, Endless);
		}
	}
	// A few spirits live alone, here and there.
	for (int32 Each = 0; Each < 8; ++Each)
	{
		const float Angle = Random.FRandRange(0.0f, 2.0f * PI);
		const float Distance = Random.FRandRange(0.15f, 0.9f) * Reach;
		const FVector Home(FMath::Cos(Angle) * Distance, FMath::Sin(Angle) * Distance, 0.0f);
		if (!Endless->IsUnderWater(Home.X, Home.Y) && FVector::Dist2D(Home, Start) > 4000.0f)
		{
			AddFolk(EForestGod(Random.RandRange(0, GodCount - 1)), Home, 700.0f, true, Random, Endless);
		}
	}
}

void UForestGods::BuildShrine(FForestShrine& Shrine, AForestEndlessWorld* Endless)
{
	UWorld* InWorld = GetWorld();
	if (!InWorld)
	{
		return;
	}
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AActor* Actor = InWorld->SpawnActor<AActor>(AActor::StaticClass(), FTransform(Shrine.Where), Params);
	if (!Actor)
	{
		return;
	}
	USceneComponent* Root = NewObject<USceneComponent>(Actor);
	Actor->SetRootComponent(Root);
	Root->RegisterComponent();
	Actor->SetActorLocation(Shrine.Where);
	Shrine.Actor = Actor;
	const FLinearColor Colour = GodColour(Shrine.God);
	auto Part = [&](const TCHAR* Path, const FVector& Where, const FRotator& Turn, const FVector& Scale, bool bCollide) -> UStaticMeshComponent*
	{
		UStaticMeshComponent* Mesh = NewObject<UStaticMeshComponent>(Actor);
		Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, Path));
		Mesh->SetupAttachment(Root);
		Mesh->SetCollisionEnabled(bCollide ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
		Mesh->SetCanEverAffectNavigation(false);
		Mesh->RegisterComponent();
		// Where.Z is the height above the shrine's ground: each piece sits on the land under it.
		Mesh->SetWorldLocationAndRotation(FVector(Where.X, Where.Y, Endless->HeightAt(Where.X, Where.Y) + Where.Z - Shrine.Where.Z), Turn);
		Mesh->SetWorldScale3D(Scale);
		return Mesh;
	};
	// A ring of standing stones.
	const TCHAR* Stones[] = {TEXT("/Game/WorldBuilder/Imported/Kenney/rock_tallA.rock_tallA"), TEXT("/Game/WorldBuilder/Imported/Kenney/rock_tallB.rock_tallB"),
		TEXT("/Game/WorldBuilder/Imported/Kenney/rock_tallC.rock_tallC"), TEXT("/Game/WorldBuilder/Imported/Kenney/rock_tallE.rock_tallE")};
	for (int32 Index = 0; Index < 7; ++Index)
	{
		const float Angle = Index * 2.0f * PI / 7.0f;
		const FVector At = Shrine.Where + FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0.0f) * 520.0f + FVector(0.0f, 0.0f, -20.0f);
		Part(Stones[Index % 4], At, FRotator(0.0f, FMath::RadiansToDegrees(Angle), 0.0f), FVector(1.6f, 1.6f, 2.4f + 0.4f * (Index % 3)), true);
	}
	// The altar: an old stump in the middle.
	Part(TEXT("/Game/WorldBuilder/Imported/Kenney/stump_roundDetailed.stump_roundDetailed"), Shrine.Where + FVector(0.0f, 0.0f, -10.0f), FRotator::ZeroRotator, FVector(2.2f), true);
	// The orb of the god, floating above the altar.
	if (UStaticMeshComponent* Orb = Part(SphereMesh, Shrine.Where + FVector(0.0f, 0.0f, 260.0f), FRotator::ZeroRotator, FVector(0.9f), false))
	{
		Orb->SetCastShadow(false);
		if (SpiritLook)
		{
			UMaterialInstanceDynamic* Look = UMaterialInstanceDynamic::Create(SpiritLook, Actor);
			Look->SetVectorParameterValue(TEXT("Color"), Colour);
			Look->SetScalarParameterValue(TEXT("Glow"), 2.0f);
			Orb->SetMaterial(0, Look);
			Shrine.OrbLook = Look;
		}
		Shrine.Orb = Orb;
	}
	// A column of light in the god's colour rises from the orb: it shows the way from afar.
	if (UStaticMeshComponent* Beam = Part(CylinderMesh, Shrine.Where + FVector(0.0f, 0.0f, 3200.0f), FRotator::ZeroRotator, FVector(1.1f, 1.1f, 60.0f), false))
	{
		Beam->SetCastShadow(false);
		Beam->SetBoundsScale(4.0f);
		if (UMaterialInterface* Glimmer = LoadObject<UMaterialInterface>(nullptr, GlimmerMaterialPath))
		{
			UMaterialInstanceDynamic* Look = UMaterialInstanceDynamic::Create(Glimmer, Actor);
			Look->SetVectorParameterValue(TEXT("Tint"), Colour);
			Look->SetScalarParameterValue(TEXT("Glow"), 1.5f);
			Beam->SetMaterial(0, Look);
			Shrine.BeamLook = Look;
		}
	}
	UPointLightComponent* Light = NewObject<UPointLightComponent>(Actor);
	Light->SetupAttachment(Root);
	Light->SetMobility(EComponentMobility::Movable);
	Light->SetLightColor(Colour);
	Light->SetAttenuationRadius(2600.0f);
	Light->SetCastShadows(false);
	Light->RegisterComponent();
	Light->SetWorldLocation(Shrine.Where + FVector(0.0f, 0.0f, 300.0f));
	Shrine.Light = Light;
	// The spirits' homes: giant mushrooms and lanterns around the ring.
	FRandomStream Random(Seed + int32(Shrine.God) * 101);
	const TCHAR* Homes[] = {TEXT("/Game/WorldBuilder/Imported/Kenney/mushroom_redTall.mushroom_redTall"), TEXT("/Game/WorldBuilder/Imported/Kenney/mushroom_tanTall.mushroom_tanTall")};
	for (int32 Index = 0; Index < 5; ++Index)
	{
		const float Angle = Random.FRandRange(0.0f, 2.0f * PI);
		const FVector At = Shrine.Where + FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0.0f) * Random.FRandRange(1100.0f, 1800.0f);
		if (!Endless->IsUnderWater(At.X, At.Y))
		{
			Part(Homes[Index % 2], At + FVector(0.0f, 0.0f, -15.0f), FRotator(0.0f, Random.FRandRange(0.0f, 360.0f), 0.0f), FVector(Random.FRandRange(5.0f, 7.5f)), true);
		}
	}
	for (int32 Index = 0; Index < 4; ++Index)
	{
		const float Angle = (Index + 0.5f) * 0.5f * PI;
		Part(TEXT("/Game/WorldBuilder/Imported/FantasyTown/lantern.lantern"), Shrine.Where + FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0.0f) * 800.0f,
			FRotator::ZeroRotator, FVector(2.5f), false);
	}
}

void UForestGods::AddFolk(EForestGod God, const FVector& Home, float Roam, bool bHermit, FRandomStream& Random, AForestEndlessWorld* Endless)
{
	UWorld* InWorld = GetWorld();
	if (!InWorld)
	{
		return;
	}
	FForestFolk& Spirit = Folk.AddDefaulted_GetRef();
	Spirit.God = God;
	Spirit.Home = Home;
	Spirit.Roam = Roam;
	Spirit.bHermit = bHermit;
	Spirit.Phase = Random.FRandRange(0.0f, 6.28f);
	Spirit.Size = Random.FRandRange(0.85f, 1.2f);
	const float Angle = Random.FRandRange(0.0f, 2.0f * PI);
	const FVector Start = Home + FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0.0f) * Random.FRandRange(600.0f, Roam);
	Spirit.Spot = FVector(Start.X, Start.Y, Endless->HeightAt(Start.X, Start.Y));
	Spirit.Goal = Spirit.Spot;
	Spirit.Wait = Random.FRandRange(0.0f, 4.0f);

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AActor* Actor = InWorld->SpawnActor<AActor>(AActor::StaticClass(), FTransform(Spirit.Spot), Params);
	if (!Actor)
	{
		return;
	}
	USceneComponent* Root = NewObject<USceneComponent>(Actor);
	Actor->SetRootComponent(Root);
	Root->RegisterComponent();
	Actor->SetActorLocation(Spirit.Spot);
	Spirit.Actor = Actor;
	const FLinearColor Colour = GodColour(God);
	auto Piece = [&](USceneComponent* Parent, const TCHAR* Path, const FVector& At, const FRotator& Turn, const FVector& Scale, const FLinearColor& Tint, float Glow)
	{
		UStaticMeshComponent* Mesh = NewObject<UStaticMeshComponent>(Actor);
		Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, Path));
		Mesh->SetupAttachment(Parent);
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetCanEverAffectNavigation(false);
		Mesh->SetCastShadow(false);
		Mesh->SetRelativeLocationAndRotation(At, Turn);
		Mesh->SetRelativeScale3D(Scale);
		if (SpiritLook)
		{
			UMaterialInstanceDynamic* Look = UMaterialInstanceDynamic::Create(SpiritLook, Actor);
			Look->SetVectorParameterValue(TEXT("Color"), Tint);
			Look->SetScalarParameterValue(TEXT("Glow"), Glow);
			Mesh->SetMaterial(0, Look);
		}
		Mesh->RegisterComponent();
		return Mesh;
	};
	// A hooded robe that dissolves into light, an ivory mask with closed eyes, and a fine crown of its element.
	USceneComponent* Body = NewObject<USceneComponent>(Actor);
	Body->SetupAttachment(Root);
	Body->RegisterComponent();
	Body->SetRelativeScale3D(FVector(Spirit.Size));
	Spirit.Body = Body;
	auto Dress = [&](USceneComponent* Parent, const TCHAR* MeshPath, const TCHAR* LookPath, const FVector& At, const FRotator& Turn,
		const FVector& Scale, const FLinearColor& Tint, float Glow)
	{
		UStaticMeshComponent* Mesh = Piece(Parent, MeshPath, At, Turn, Scale, Tint, Glow);
		if (UMaterialInterface* Base = LookPath ? LoadObject<UMaterialInterface>(nullptr, LookPath) : nullptr)
		{
			UMaterialInstanceDynamic* Look = UMaterialInstanceDynamic::Create(Base, Actor);
			Look->SetVectorParameterValue(TEXT("Color"), Tint);
			Look->SetScalarParameterValue(TEXT("Glow"), Glow);
			Mesh->SetMaterial(0, Look);
		}
		return Mesh;
	};
	Dress(Body, TEXT("/Game/WorldBuilder/Gods/SM_IWB_SpiritBody.SM_IWB_SpiritBody"), TEXT("/Game/WorldBuilder/Gods/M_IWB_SpiritBody.M_IWB_SpiritBody"),
		FVector::ZeroVector, FRotator::ZeroRotator, FVector(1.0f), Colour, 1.1f);
	Dress(Body, TEXT("/Game/WorldBuilder/Gods/SM_IWB_SpiritMask.SM_IWB_SpiritMask"), TEXT("/Game/WorldBuilder/Gods/M_IWB_SpiritMask.M_IWB_SpiritMask"),
		FVector(0.0f, 0.0f, 86.0f), FRotator::ZeroRotator, FVector(18.4f, 15.0f, 17.0f), Colour, 4.0f);
	USceneComponent* Hat = NewObject<USceneComponent>(Actor);
	Hat->SetupAttachment(Body);
	Hat->RegisterComponent();
	Hat->SetRelativeLocation(FVector(0.0f, 0.0f, 106.0f));
	const TCHAR* Leaf = TEXT("/Game/WorldBuilder/Gods/SM_IWB_SpiritLeaf.SM_IWB_SpiritLeaf");
	switch (God)
	{
	case EForestGod::Forest:
		// A sprig of three leaves.
		Piece(Hat, Leaf, FVector(0.0f, -4.0f, 0.0f), FRotator(0.0f, 0.0f, -38.0f), FVector(1.0f), Colour, 1.4f);
		Piece(Hat, Leaf, FVector(0.0f, 4.0f, 0.0f), FRotator(0.0f, 0.0f, 38.0f), FVector(0.9f), Colour, 1.4f);
		Piece(Hat, Leaf, FVector(-3.0f, 0.0f, 1.0f), FRotator(-15.0f, 90.0f, 0.0f), FVector(1.15f), FMath::Lerp(Colour, FLinearColor(1.0f, 0.95f, 0.6f), 0.3f), 1.8f);
		break;
	case EForestGod::Water:
		// A drop floating above the hood, and three droplets turning around it.
		Piece(Hat, TEXT("/Game/WorldBuilder/Gods/SM_IWB_SpiritDrop.SM_IWB_SpiritDrop"), FVector(0.0f, 0.0f, 14.0f), FRotator(180.0f, 0.0f, 0.0f), FVector(0.9f), Colour, 2.4f);
		for (int32 Index = 0; Index < 3; ++Index)
		{
			const float Around = Index * 2.0f * PI / 3.0f;
			Piece(Hat, SphereMesh, FVector(FMath::Cos(Around) * 13.0f, FMath::Sin(Around) * 13.0f, 6.0f), FRotator::ZeroRotator, FVector(0.035f), Colour, 3.0f);
		}
		break;
	case EForestGod::Fire:
		// A slender flame, and its golden heart.
		Piece(Hat, TEXT("/Game/WorldBuilder/Gods/SM_IWB_SpiritFlame.SM_IWB_SpiritFlame"), FVector(0.0f, 0.0f, -4.0f), FRotator::ZeroRotator, FVector(0.8f), Colour, 4.0f);
		Piece(Hat, TEXT("/Game/WorldBuilder/Gods/SM_IWB_SpiritFlame.SM_IWB_SpiritFlame"), FVector(0.0f, 0.0f, -4.0f), FRotator(0.0f, 60.0f, 0.0f), FVector(0.45f), FLinearColor(1.0f, 0.85f, 0.35f), 6.0f);
		break;
	case EForestGod::Air:
		// Two thin rings, tilted, slowly turning.
		Piece(Hat, TEXT("/Game/WorldBuilder/Gods/SM_IWB_SpiritRing.SM_IWB_SpiritRing"), FVector(0.0f, 0.0f, 8.0f), FRotator(14.0f, 0.0f, 0.0f), FVector(17.0f), Colour, 2.5f);
		Piece(Hat, TEXT("/Game/WorldBuilder/Gods/SM_IWB_SpiritRing.SM_IWB_SpiritRing"), FVector(0.0f, 0.0f, 12.0f), FRotator(-22.0f, 0.0f, 18.0f), FVector(11.0f), Colour, 2.5f);
		break;
	default:
		break;
	}
	Spirit.Hat = Hat;
}

void UForestGods::UpdateFolk(float DeltaSeconds, const FVector& Player)
{
	AForestEndlessWorld* Endless = World.Get();
	if (!Endless)
	{
		return;
	}
	for (FForestFolk& Spirit : Folk)
	{
		AActor* Actor = Spirit.Actor.Get();
		if (!Actor)
		{
			continue;
		}
		const float Near = FVector::Dist2D(Spirit.Spot, Player);
		if (Near > 12000.0f)
		{
			continue;   // far away: they keep still
		}
		// They wander slowly between spots around their home; one who is spoken to looks at you.
		if (Near < 500.0f)
		{
			Spirit.Yaw = FMath::FixedTurn(Spirit.Yaw, (Player - Spirit.Spot).Rotation().Yaw, 180.0f * DeltaSeconds);
		}
		else if (Spirit.Wait > 0.0f)
		{
			Spirit.Wait -= DeltaSeconds;
		}
		else
		{
			const FVector Way = Spirit.Goal - Spirit.Spot;
			if (Way.Size2D() < 40.0f)
			{
				const float Angle = FMath::FRandRange(0.0f, 2.0f * PI);
				const FVector Next = Spirit.Home + FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0.0f) * FMath::FRandRange(300.0f, Spirit.Roam);
				if (!Endless->IsUnderWater(Next.X, Next.Y))
				{
					Spirit.Goal = Next;
				}
				Spirit.Wait = FMath::FRandRange(2.0f, 7.0f);
			}
			else
			{
				const FVector Move = Way.GetSafeNormal2D() * FMath::Min(110.0f * DeltaSeconds, Way.Size2D());
				Spirit.Spot += Move;
				Spirit.Yaw = FMath::FixedTurn(Spirit.Yaw, Move.Rotation().Yaw, 120.0f * DeltaSeconds);
			}
		}
		Spirit.Spot.Z = Endless->HeightAt(Spirit.Spot.X, Spirit.Spot.Y);
		// They float a little above the ground, bobbing.
		const float Bob = 18.0f + 9.0f * FMath::Sin(Clock * 1.4f + Spirit.Phase);
		Actor->SetActorLocationAndRotation(Spirit.Spot + FVector(0.0f, 0.0f, Bob), FRotator(0.0f, Spirit.Yaw, 0.0f));
		if (USceneComponent* Body = Spirit.Body.Get())
		{
			Body->SetRelativeRotation(FRotator(3.0f * FMath::Sin(Clock * 0.9f + Spirit.Phase), 0.0f, 4.0f * FMath::Sin(Clock * 1.3f + Spirit.Phase * 2.0f)));
		}
		if (USceneComponent* Hat = Spirit.Hat.Get())
		{
			const float Spin = Spirit.God == EForestGod::Air ? Clock * 40.0f : Spirit.God == EForestGod::Water ? Clock * 60.0f : 8.0f * FMath::Sin(Clock * 1.5f + Spirit.Phase);
			const float Flicker = Spirit.God == EForestGod::Fire ? 1.0f + 0.15f * FMath::Sin(Clock * 13.0f + Spirit.Phase) : 1.0f;
			Hat->SetRelativeRotation(FRotator(0.0f, Spin, 0.0f));
			Hat->SetRelativeScale3D(FVector(1.0f, 1.0f, Flicker));
		}
	}
}

void UForestGods::UpdateShrines(float DeltaSeconds, const FVector& Player)
{
	const AForestSky* Sky = AForestSky::Get(this);
	const float Exposure = FMath::Pow(2.0f, Sky ? Sky->GetExposure() : 0.0f);
	for (FForestShrine& Shrine : Shrines)
	{
		const float Mood = GetMood(Shrine.God) / 100.0f;
		const bool bAngry = Raging == Shrine.God;
		if (UStaticMeshComponent* Orb = Shrine.Orb.Get())
		{
			// The orb turns and breathes; an angry god's orb throbs.
			const float Beat = bAngry ? 0.5f + 0.5f * FMath::Sin(Clock * 8.0f) : 0.5f + 0.5f * FMath::Sin(Clock * 1.5f);
			Orb->SetWorldLocation(Shrine.Where + FVector(0.0f, 0.0f, 260.0f + 20.0f * FMath::Sin(Clock * 0.9f)));
			Orb->SetWorldScale3D(FVector(1.1f + 0.8f * Mood + 0.15f * Beat));
			if (UMaterialInstanceDynamic* Look = Shrine.OrbLook.Get())
			{
				Look->SetScalarParameterValue(TEXT("Glow"), 0.4f + 3.5f * Mood + (bAngry ? 3.0f * Beat : 0.0f));
				Look->SetVectorParameterValue(TEXT("Color"), bAngry ? FMath::Lerp(GodColour(Shrine.God), FLinearColor(1.0f, 0.1f, 0.05f), Beat) : GodColour(Shrine.God));
			}
		}
		if (UMaterialInstanceDynamic* Look = Shrine.BeamLook.Get())
		{
			// The beam fades as its god loses heart, and throbs red when it is angry.
			Look->SetScalarParameterValue(TEXT("Glow"), 0.3f + 1.6f * Mood + (bAngry ? 1.5f : 0.0f));
		}
		if (UPointLightComponent* Light = Shrine.Light.Get())
		{
			Light->SetIntensity((300.0f + 2500.0f * Mood) * Exposure);
		}
		if (!Shrine.bFound && FVector::Dist2D(Shrine.Where, Player) < FindReach)
		{
			Shrine.bFound = true;
			Say(FOREST_PRINTF(TEXT("You found the shrine of the %s.  Press E at its altar to make an offering."),
				TEXT("Tu as trouvé le sanctuaire : %s.  Appuie sur E près de l'autel pour faire une offrande."), *GodName(Shrine.God)), 7.0f);
			SaveGods();
		}
	}
}

// --- Offerings and talks ---------------------------------------------------------------

void UForestGods::UpdateInteraction(APawn* Player)
{
	Prompt.Reset();
	NearShrine = INDEX_NONE;
	NearFolk = INDEX_NONE;
	if (!ShowsHud())
	{
		return;
	}
	const FVector Spot = Player->GetActorLocation();
	const AForestGameManager* Manager = AForestGameManager::Get(this);
	for (int32 Index = 0; Index < Shrines.Num(); ++Index)
	{
		if (FVector::Dist2D(Shrines[Index].Where, Spot) < ShrineReach)
		{
			NearShrine = Index;
			const EForestGod God = Shrines[Index].God;
			for (const FOffering& Offering : OfferingsFor(God))
			{
				if (Manager && Manager->Count(Offering.Item) > 0)
				{
					Prompt = FOREST_PRINTF(TEXT("[E]  Offer %s to the %s  (+%d)"), TEXT("[E]  Offrir : %s au dieu %s  (+%d)"),
						*ForestCrafting::ItemName(Offering.Item, 1), *GodName(God), FMath::RoundToInt(Offering.Gain));
					break;
				}
			}
			if (Prompt.IsEmpty())
			{
				TArray<FString> Liked;
				for (const FOffering& Offering : OfferingsFor(God))
				{
					Liked.Add(ForestCrafting::ItemName(Offering.Item, 2));
				}
				Prompt = FOREST_PRINTF(TEXT("The %s would like: %s"), TEXT("Le dieu %s aimerait : %s"), *GodName(God), *FString::Join(Liked, TEXT(", ")));
			}
			break;
		}
	}
	if (NearShrine == INDEX_NONE)
	{
		float Best = FolkReach;
		for (int32 Index = 0; Index < Folk.Num(); ++Index)
		{
			const float Distance = FVector::Dist2D(Folk[Index].Spot, Spot);
			if (Distance < Best)
			{
				Best = Distance;
				NearFolk = Index;
			}
		}
		if (NearFolk != INDEX_NONE)
		{
			Prompt = FOREST_PRINTF(TEXT("[E]  Talk to the spirit of the %s"), TEXT("[E]  Parler à l'esprit : %s"), *GodName(Folk[NearFolk].God));
		}
	}
	const APlayerController* Controller = GetWorld()->GetFirstPlayerController();
	if (Controller && Controller->WasInputKeyJustPressed(EKeys::E))
	{
		if (NearShrine != INDEX_NONE)
		{
			Offer(Shrines[NearShrine]);
		}
		else if (NearFolk != INDEX_NONE)
		{
			Talk(Folk[NearFolk], Spot);
		}
	}
}

void UForestGods::Offer(FForestShrine& Shrine)
{
	AForestGameManager* Manager = AForestGameManager::Get(this);
	if (!Manager)
	{
		return;
	}
	for (const FOffering& Offering : OfferingsFor(Shrine.God))
	{
		if (Manager->Count(Offering.Item) <= 0)
		{
			continue;
		}
		Manager->AddItem(Offering.Item, -1);
		Change(Shrine.God, Offering.Gain);
		if (UForestGestures* Gestures = UForestGestures::Get(this))
		{
			Gestures->Play(EForestGesture::Spell);
		}
		// Fire and Water do not get along: feeding one cools the other a little.
		if (Shrine.God == EForestGod::Fire) Change(EForestGod::Water, -1.5f);
		if (Shrine.God == EForestGod::Water) Change(EForestGod::Fire, -1.5f);
		FString Line = FOREST_PRINTF(TEXT("The %s accepts %s."), TEXT("Le dieu %s accepte : %s."), *GodName(Shrine.God), *ForestCrafting::ItemName(Offering.Item, 1));
		// The spirits of the village sometimes give something back to eat.
		if (FMath::FRand() < 0.35f + 0.3f * GetMood(Shrine.God) / 100.0f)
		{
			const bool bBerries = FMath::RandBool();
			const FName Gift = bBerries ? ForestCrafting::Berry : ForestCrafting::Mushroom;
			const int32 Amount = bBerries ? 2 : 1;
			Manager->AddItem(Gift, Amount);
			Line += FOREST_PRINTF(TEXT("  The spirits give you %s."), TEXT("  Les esprits te donnent : %s."), *ForestCrafting::ItemName(Gift, Amount));
		}
		if (Raging == Shrine.God && GetMood(Shrine.God) > 35.0f)
		{
			EndCatastrophe();
			Line += ForestLanguage::Pick(TEXT("  Its anger fades."), TEXT("  Sa colère retombe."));
		}
		Say(Line, 4.0f);
		return;
	}
}

void UForestGods::Talk(FForestFolk& Spirit, const FVector& Player)
{
	AForestGameManager* Manager = AForestGameManager::Get(this);
	const float Mood = GetMood(Spirit.God);
	FString Line;
	// What they say depends on how their god feels.
	if (Mood >= 70.0f)
	{
		const TCHAR* English[] = {TEXT("Our god smiles on you, traveller."), TEXT("Everything sings today. Thank you."), TEXT("Stay a while, the light is soft here.")};
		const TCHAR* French[] = {TEXT("Notre dieu te sourit, voyageur."), TEXT("Tout chante aujourd'hui. Merci."), TEXT("Reste un peu, la lumière est douce ici.")};
		const int32 Pick = FMath::RandRange(0, 2);
		Line = ForestLanguage::Pick(English[Pick], French[Pick]);
	}
	else if (Mood >= 30.0f)
	{
		Line = FOREST_PRINTF(TEXT("Our god (%s) is calm, but do not forget it."), TEXT("Notre dieu (%s) est calme, mais ne l'oublie pas."), *GodName(Spirit.God));
	}
	else
	{
		Line = FOREST_PRINTF(TEXT("Our god (%s) grows angry... bring offerings to its shrine, quickly!"), TEXT("Notre dieu (%s) se fâche... porte des offrandes à son sanctuaire, vite !"), *GodName(Spirit.God));
	}
	// Where to find the shrine, or a little advice.
	if (const FForestShrine* Shrine = ShrineOf(Spirit.God))
	{
		if (FVector::Dist2D(Shrine->Where, Player) > 3000.0f)
		{
			Line += FOREST_PRINTF(TEXT("  Its shrine is %s from here."), TEXT("  Son sanctuaire est à %s d'ici."), *Direction(Player, Shrine->Where));
		}
		else
		{
			Line += ForestLanguage::Pick(TEXT("  What glimmers gold on the ground is good to eat."), TEXT("  Ce qui brille en doré au sol se mange."));
		}
	}
	// Once a day, each spirit gives something to eat (twice as much when the Forest is happy).
	const int32 Today = GameDay();
	if (Manager && Spirit.GiftDay != Today)
	{
		Spirit.GiftDay = Today;
		const int32 Kind = FMath::RandRange(0, 2);
		const FName Gift = Kind == 0 ? ForestCrafting::Berry : Kind == 1 ? ForestCrafting::Mushroom : ForestCrafting::Herbs;
		const int32 Amount = (Kind == 0 ? 3 : 1) * (GetMood(EForestGod::Forest) >= 70.0f ? 2 : 1);
		Manager->AddItem(Gift, Amount);
		Line += FOREST_PRINTF(TEXT("  It gives you %s."), TEXT("  Il te donne : %s."), *ForestCrafting::ItemName(Gift, Amount));
	}
	Say(Line, 6.0f);
}

// --- Moods ---------------------------------------------------------------------------------

void UForestGods::UpdateMoods(float DeltaSeconds, APawn* Player)
{
	const AForestSky* Sky = AForestSky::Get(this);
	const bool bRain = Sky && Sky->IsRaining();
	// Water, Fire and Air slowly forget the player; the Forest too.
	for (int32 Index = 1; Index < GodCount; ++Index)
	{
		if (Raging != EForestGod(Index))
		{
			Change(EForestGod(Index), -Forget * DeltaSeconds);
		}
	}
	ForestDrift -= Forget * 0.7f * DeltaSeconds;
	if (ForestDrift < -1.0f)
	{
		Change(EForestGod::Forest, ForestDrift);
		ForestDrift = 0.0f;
	}
	// Rain pleases the Water and cools the Fire.
	if (bRain)
	{
		Change(EForestGod::Water, 0.06f * DeltaSeconds);
		Change(EForestGod::Fire, -0.02f * DeltaSeconds);
	}
	// Burning campfires please the Fire.
	int32 Fires = 0;
	for (TActorIterator<AForestBuilding> It(GetWorld()); It && Fires < 3; ++It)
	{
		if (It->GetFuel() > 0.0f && It->GetFuelItem() == ForestCrafting::Wood)
		{
			++Fires;
		}
	}
	Change(EForestGod::Fire, 0.012f * Fires * DeltaSeconds);
	// The Air loves travellers: every 40 m walked.
	const FVector Spot = Player->GetActorLocation();
	const float Moved = FVector::Dist2D(Spot, LastSpot);
	LastSpot = Spot;
	if (Moved < 3000.0f)   // not a jump to a campfire
	{
		Walked += Moved;
		if (Walked > 4000.0f)
		{
			Walked -= 4000.0f;
			Change(EForestGod::Air, 1.0f);
		}
	}
	// A warning when a god starts to be angry.
	for (int32 Index = 0; Index < GodCount; ++Index)
	{
		const EForestGod God = EForestGod(Index);
		const float Mood = GetMood(God);
		if (!bWarned[Index] && Mood < 25.0f && Raging == EForestGod::Count)
		{
			bWarned[Index] = true;
			Say(FOREST_PRINTF(TEXT("The god of the %s grows restless...  Visit its shrine before it gets angry."),
				TEXT("Le dieu %s s'impatiente...  Va à son sanctuaire avant qu'il se fâche."), *GodName(God)), 6.0f);
		}
		else if (Mood > 40.0f)
		{
			bWarned[Index] = false;
		}
	}
}

// --- Gifts --------------------------------------------------------------------------------

void UForestGods::UpdateGifts(float DeltaSeconds, APawn* Player)
{
	// Air: a lighter step.
	Boost = FMath::FInterpTo(Boost, GetMood(EForestGod::Air) >= 70.0f ? 1.22f : 1.0f, DeltaSeconds, 1.0f);
	// Water: heals slowly.
	if (GetMood(EForestGod::Water) >= 70.0f)
	{
		HealTimer += DeltaSeconds;
		if (HealTimer > 40.0f)
		{
			HealTimer = 0.0f;
			if (UForestSurvival* Survival = UForestSurvival::Get(this))
			{
				if (Survival->GetHealth() < Survival->GetMaxHealth())
				{
					Survival->Heal(1);
				}
			}
		}
	}
	// At night an ember floats by your shoulder and lights the way (brighter when Fire is happy).
	const AForestSky* Sky = AForestSky::Get(this);
	const bool bEmber = Sky && Sky->IsNight();
	const float EmberPower = GetMood(EForestGod::Fire) >= 70.0f ? 1.0f : 0.5f;
	if (bEmber && !Ember.IsValid())
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		if (AActor* Actor = GetWorld()->SpawnActor<AActor>(AActor::StaticClass(), FTransform(Player->GetActorLocation()), Params))
		{
			USceneComponent* Root = NewObject<USceneComponent>(Actor);
			Actor->SetRootComponent(Root);
			Root->RegisterComponent();
			UStaticMeshComponent* Ball = NewObject<UStaticMeshComponent>(Actor);
			Ball->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, SphereMesh));
			Ball->SetupAttachment(Root);
			Ball->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Ball->SetCastShadow(false);
			Ball->SetRelativeScale3D(FVector(0.12f));
			if (SpiritLook)
			{
				UMaterialInstanceDynamic* Look = UMaterialInstanceDynamic::Create(SpiritLook, Actor);
				Look->SetVectorParameterValue(TEXT("Color"), FLinearColor(1.0f, 0.55f, 0.2f));
				Look->SetScalarParameterValue(TEXT("Glow"), 8.0f);
				Ball->SetMaterial(0, Look);
			}
			Ball->RegisterComponent();
			UPointLightComponent* Light = NewObject<UPointLightComponent>(Actor);
			Light->SetupAttachment(Root);
			Light->SetMobility(EComponentMobility::Movable);
			Light->SetLightColor(FLinearColor(1.0f, 0.6f, 0.3f));
			Light->SetAttenuationRadius(1800.0f);
			Light->SetCastShadows(false);
			Light->RegisterComponent();
			Ember = Actor;
			EmberLight = Light;
		}
	}
	else if (!bEmber && Ember.IsValid())
	{
		Ember->Destroy();
		Ember.Reset();
	}
	if (AActor* Actor = Ember.Get())
	{
		const FVector Shoulder = Player->GetActorLocation() + Player->GetActorRightVector() * 70.0f
			+ FVector(10.0f * FMath::Sin(Clock * 1.3f), 10.0f * FMath::Cos(Clock * 1.1f), 110.0f + 15.0f * FMath::Sin(Clock * 2.0f));
		Actor->SetActorLocation(FMath::VInterpTo(Actor->GetActorLocation(), Shoulder, DeltaSeconds, 4.0f));
		if (UPointLightComponent* Light = EmberLight.Get())
		{
			Light->SetIntensity((700.0f + 120.0f * FMath::Sin(Clock * 11.0f)) * EmberPower * FMath::Pow(2.0f, Sky ? Sky->GetExposure() : 0.0f));
		}
	}
}

// --- What can be picked up glimmers ---------------------------------------------------------

void UForestGods::UpdateGlimmer(float DeltaSeconds, const FVector& Player)
{
	// The motes bob gently above what they show.
	for (const TPair<TWeakObjectPtr<AForestPickup>, TArray<TWeakObjectPtr<UStaticMeshComponent>>>& Pair : Glimmering)
	{
		const AForestPickup* Pickup = Pair.Key.Get();
		UStaticMeshComponent* Mote = Pair.Value.Num() > 0 ? Pair.Value.Last().Get() : nullptr;
		if (Pickup && Mote)
		{
			const float Phase = (Pickup->GetActorLocation().X + Pickup->GetActorLocation().Y) * 0.01f;
			Mote->SetWorldLocation(Pickup->GetActorLocation() + FVector(0.0f, 0.0f, 95.0f + 15.0f * FMath::Sin(Clock * 2.0f + Phase)));
		}
	}
	GlimmerTimer -= DeltaSeconds;
	if (GlimmerTimer > 0.0f || !FoodGlimmer || !ThingGlimmer)
	{
		return;
	}
	GlimmerTimer = 0.4f;
	if (!FoodMote && SpiritLook)
	{
		FoodMote = UMaterialInstanceDynamic::Create(SpiritLook, this);
		FoodMote->SetVectorParameterValue(TEXT("Color"), FLinearColor(1.0f, 0.75f, 0.25f));
		FoodMote->SetScalarParameterValue(TEXT("Glow"), 6.0f);
		ThingMote = UMaterialInstanceDynamic::Create(SpiritLook, this);
		ThingMote->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.75f, 0.88f, 1.0f));
		ThingMote->SetScalarParameterValue(TEXT("Glow"), 3.0f);
	}
	auto Remove = [](TArray<TWeakObjectPtr<UStaticMeshComponent>>& Parts)
	{
		for (const TWeakObjectPtr<UStaticMeshComponent>& Part : Parts)
		{
			if (UStaticMeshComponent* Each = Part.Get())
			{
				Each->DestroyComponent();
			}
		}
		Parts.Reset();
	};
	// Leave what is gathered or too far.
	for (auto It = Glimmering.CreateIterator(); It; ++It)
	{
		const AForestPickup* Pickup = It.Key().Get();
		if (!Pickup || Pickup->IsCollected() || FVector::Dist(Pickup->GetActorLocation(), Player) > GlimmerReach * 1.1f)
		{
			Remove(It.Value());
			It.RemoveCurrent();
		}
	}
	// Light up what came near: a glowing shell around it and a mote above it, gold for food.
	UStaticMesh* Ball = LoadObject<UStaticMesh>(nullptr, SphereMesh);
	for (TActorIterator<AForestPickup> It(GetWorld()); It; ++It)
	{
		AForestPickup* Pickup = *It;
		if (Pickup->IsCollected() || Glimmering.Contains(Pickup) || FVector::Dist(Pickup->GetActorLocation(), Player) > GlimmerReach)
		{
			continue;
		}
		const bool bFood = Pickup->Item == ForestCrafting::Berry || Pickup->Item == ForestCrafting::Mushroom || Pickup->Item == ForestCrafting::Herbs;
		TArray<TWeakObjectPtr<UStaticMeshComponent>>& Parts = Glimmering.Add(Pickup);
		if (UStaticMeshComponent* Body = Pickup->Mesh)
		{
			if (Body->GetStaticMesh())
			{
				UStaticMeshComponent* Shell = NewObject<UStaticMeshComponent>(Pickup);
				Shell->SetStaticMesh(Body->GetStaticMesh());
				Shell->SetupAttachment(Body);
				Shell->SetRelativeScale3D(FVector(1.12f));
				Shell->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				Shell->SetCastShadow(false);
				Shell->SetCanEverAffectNavigation(false);
				for (int32 Slot = 0; Slot < Body->GetNumMaterials(); ++Slot)
				{
					Shell->SetMaterial(Slot, bFood ? FoodGlimmer.Get() : ThingGlimmer.Get());
				}
				Shell->RegisterComponent();
				Parts.Add(Shell);
			}
		}
		if (Ball && FoodMote)
		{
			UStaticMeshComponent* Mote = NewObject<UStaticMeshComponent>(Pickup);
			Mote->SetStaticMesh(Ball);
			Mote->SetupAttachment(Pickup->GetRootComponent());
			Mote->SetAbsolute(false, false, true);
			Mote->SetWorldScale3D(FVector(bFood ? 0.11f : 0.07f));
			Mote->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Mote->SetCastShadow(false);
			Mote->SetCanEverAffectNavigation(false);
			Mote->SetMaterial(0, bFood ? FoodMote.Get() : ThingMote.Get());
			Mote->RegisterComponent();
			Mote->SetWorldLocation(Pickup->GetActorLocation() + FVector(0.0f, 0.0f, 95.0f));
			Parts.Add(Mote);
		}
	}
}

// --- Catastrophes ----------------------------------------------------------------------------

void UForestGods::UpdateCatastrophe(float DeltaSeconds, APawn* Player)
{
	Wither = FMath::FInterpConstantTo(Wither, Raging == EForestGod::Forest ? 1.0f : 0.0f, DeltaSeconds, 0.08f);
	Parch = FMath::FInterpConstantTo(Parch, Raging == EForestGod::Water ? 1.0f : 0.0f, DeltaSeconds, 0.08f);
	Calm -= DeltaSeconds;
	if (Raging == EForestGod::Count)
	{
		if (Calm <= 0.0f)
		{
			for (int32 Index = 0; Index < GodCount; ++Index)
			{
				if (GetMood(EForestGod(Index)) <= RageAt)
				{
					BeginCatastrophe(EForestGod(Index));
					break;
				}
			}
		}
	}
	else
	{
		RageLeft -= DeltaSeconds;
		if (RageLeft <= 0.0f)
		{
			EndCatastrophe();
		}
	}

	const FVector Spot = Player->GetActorLocation();
	ACharacter* Character = Cast<ACharacter>(Player);
	UForestSurvival* Survival = UForestSurvival::Get(this);
	AForestEndlessWorld* Endless = World.Get();
	RageTimer -= DeltaSeconds;
	HurtTimer -= DeltaSeconds;
	switch (Raging)
	{
	case EForestGod::Forest:
		// The fruit dries up around you.
		if (RageTimer <= 0.0f)
		{
			RageTimer = 5.0f;
			for (TActorIterator<AForestPickup> It(GetWorld()); It; ++It)
			{
				if (!It->IsCollected() && (It->Item == ForestCrafting::Berry || It->Item == ForestCrafting::Mushroom)
					&& FVector::Dist(It->GetActorLocation(), Spot) < 4000.0f && FMath::FRand() < 0.3f)
				{
					It->Collect();
				}
			}
		}
		break;
	case EForestGod::Water:
		// Thirst, unless you stay by the water.
		if (RageTimer <= 0.0f)
		{
			RageTimer = 12.0f;
			bool bByWater = false;
			for (int32 Side = 0; Side < 8 && Endless; ++Side)
			{
				const float Angle = Side * PI / 4.0f;
				bByWater |= Endless->IsUnderWater(Spot.X + FMath::Cos(Angle) * 500.0f, Spot.Y + FMath::Sin(Angle) * 500.0f);
			}
			if (!bByWater && Survival)
			{
				Survival->Hurt(1, nullptr, false);
				Say(ForestLanguage::Pick(TEXT("You are so thirsty...  Go to the water."), TEXT("Tu as tellement soif...  Va près de l'eau.")), 3.0f);
			}
		}
		break;
	case EForestGod::Fire:
		if (RageTimer <= 0.0f)
		{
			RageTimer = FMath::FRandRange(3.0f, 6.0f);
			SpawnBlaze(Spot);
		}
		break;
	case EForestGod::Air:
		// Gusts throw you about.
		if (RageTimer <= 0.0f && Character)
		{
			RageTimer = FMath::FRandRange(4.0f, 7.0f);
			const AForestSky* Sky = AForestSky::Get(this);
			const FVector Wind = (Sky ? Sky->WindDirection : FVector(1.0f, 0.0f, 0.0f)).GetSafeNormal2D().RotateAngleAxis(FMath::FRandRange(-40.0f, 40.0f), FVector::UpVector);
			Character->LaunchCharacter(Wind * FMath::FRandRange(700.0f, 1100.0f) + FVector(0.0f, 0.0f, 250.0f), false, false);
		}
		break;
	default:
		break;
	}

	// The fires of the blaze: they flare, burn and die; rain puts them out sooner.
	const AForestSky* Sky = AForestSky::Get(this);
	const float Rain = Sky && Sky->IsRaining() ? 3.0f : 1.0f;
	const float Exposure = FMath::Pow(2.0f, Sky ? Sky->GetExposure() : 0.0f);
	for (int32 Index = Blazes.Num() - 1; Index >= 0; --Index)
	{
		FForestBlaze& Blaze = Blazes[Index];
		Blaze.Age += DeltaSeconds * Rain;
		const float Life = Smooth(0.0f, 3.0f, Blaze.Age) * Smooth(Blaze.Life, Blaze.Life - 6.0f, Blaze.Age);
		if (UPointLightComponent* Light = Blaze.Light.Get())
		{
			Light->SetIntensity(Life * (2600.0f + 900.0f * FMath::Sin(Clock * 17.0f + Index)) * Exposure);
		}
		if (AActor* Actor = Blaze.Actor.Get())
		{
			Actor->SetActorScale3D(FVector(FMath::Max(0.05f, Life)));
		}
		if (Life > 0.4f && HurtTimer <= 0.0f && Survival && FVector::Dist2D(Blaze.Where, Spot) < 420.0f)
		{
			HurtTimer = 1.2f;
			Survival->Hurt(1, Blaze.Actor.Get(), true);
		}
		if (Blaze.Age >= Blaze.Life)
		{
			if (AActor* Actor = Blaze.Actor.Get())
			{
				Actor->Destroy();
			}
			Blazes.RemoveAt(Index);
		}
	}
}

void UForestGods::SpawnBlaze(const FVector& Player)
{
	AForestEndlessWorld* Endless = World.Get();
	UStaticMesh* Steam = LoadObject<UStaticMesh>(nullptr, SteamMeshPath);
	if (!Endless || !Steam || Blazes.Num() >= 12)
	{
		return;
	}
	const float Angle = FMath::FRandRange(0.0f, 2.0f * PI);
	const FVector Where = Player + FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0.0f) * FMath::FRandRange(1200.0f, 4500.0f);
	if (Endless->IsUnderWater(Where.X, Where.Y))
	{
		return;
	}
	const FVector Ground(Where.X, Where.Y, Endless->HeightAt(Where.X, Where.Y));
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AActor* Actor = GetWorld()->SpawnActor<AActor>(AActor::StaticClass(), FTransform(Ground), Params);
	if (!Actor)
	{
		return;
	}
	USceneComponent* Root = NewObject<USceneComponent>(Actor);
	Actor->SetRootComponent(Root);
	Root->RegisterComponent();
	Actor->SetActorLocation(Ground);
	// Flames (the steam columns, glowing orange) and a column of dark smoke above.
	auto Column = [&](const FVector& Offset, float Scale, float Strength, const FLinearColor& Tint)
	{
		UStaticMeshComponent* Mesh = NewObject<UStaticMeshComponent>(Actor);
		Mesh->SetStaticMesh(Steam);
		Mesh->SetupAttachment(Root);
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetCastShadow(false);
		Mesh->SetBoundsScale(8.0f);
		Mesh->SetRelativeLocation(Offset);
		Mesh->SetRelativeScale3D(FVector(Scale));
		Mesh->RegisterComponent();
		if (UMaterialInstanceDynamic* Look = Mesh->CreateDynamicMaterialInstance(0))
		{
			Look->SetScalarParameterValue(TEXT("Strength"), Strength);
			Look->SetScalarParameterValue(TEXT("Phase"), FMath::FRand());
			Look->SetVectorParameterValue(TEXT("Tint"), Tint);
		}
	};
	for (int32 Index = 0; Index < 3; ++Index)
	{
		const FVector Offset(FMath::FRandRange(-180.0f, 180.0f), FMath::FRandRange(-180.0f, 180.0f), 0.0f);
		Column(Offset, FMath::FRandRange(0.35f, 0.55f), 3.0f, FLinearColor(4.0f, 1.2f, 0.2f));
	}
	Column(FVector(0.0f, 0.0f, 300.0f), 1.4f, 1.0f, FLinearColor(0.12f, 0.1f, 0.09f));
	UPointLightComponent* Light = NewObject<UPointLightComponent>(Actor);
	Light->SetupAttachment(Root);
	Light->SetMobility(EComponentMobility::Movable);
	Light->SetLightColor(FLinearColor(1.0f, 0.45f, 0.15f));
	Light->SetAttenuationRadius(2200.0f);
	Light->SetCastShadows(false);
	Light->SetRelativeLocation(FVector(0.0f, 0.0f, 200.0f));
	Light->RegisterComponent();
	FForestBlaze& Blaze = Blazes.AddDefaulted_GetRef();
	Blaze.Where = Ground;
	Blaze.Life = FMath::FRandRange(30.0f, 50.0f);
	Blaze.Actor = Actor;
	Blaze.Light = Light;
}

void UForestGods::BeginCatastrophe(EForestGod God)
{
	Raging = God;
	RageLeft = RageSeconds;
	RageTimer = 2.0f;
	if (AForestSky* Sky = AForestSky::Get(this))
	{
		if (God == EForestGod::Water || God == EForestGod::Air)
		{
			bTookWeather = Sky->bLivingWeather;
			Sky->bLivingWeather = false;
			Sky->SetMoment(Sky->GetHour(), God == EForestGod::Air ? TEXT("Storm") : TEXT("Clear"), false);
		}
	}
	Say(GetAlarm(), 8.0f);
}

void UForestGods::EndCatastrophe()
{
	const EForestGod Was = Raging;
	if (Was == EForestGod::Count)
	{
		return;
	}
	Raging = EForestGod::Count;
	Calm = 240.0f;
	// Its rage spent, the god calms down a little.
	if (GetMood(Was) < 30.0f)
	{
		SetMood(Was, 30.0f);
	}
	if (AForestSky* Sky = AForestSky::Get(this))
	{
		if (Was == EForestGod::Water || Was == EForestGod::Air)
		{
			Sky->bLivingWeather = bTookWeather || Sky->bLivingWeather;
			Sky->SetMoment(Sky->GetHour(), TEXT("Cloudy"), Was == EForestGod::Air);
		}
	}
	Say(FOREST_PRINTF(TEXT("The %s is quiet again."), TEXT("Le dieu %s s'apaise."), *GodName(Was)), 5.0f);
}

// --- Save ---------------------------------------------------------------------------------------

FString UForestGods::SaveSlot() const
{
	return ForestSaves::Name(FString::Printf(TEXT("ForestGods_%s"), *UGameplayStatics::GetCurrentLevelName(this, true)));
}

void UForestGods::SaveGods() const
{
	if (UForestGodsSave* Save = Cast<UForestGodsSave>(UGameplayStatics::CreateSaveGameObject(UForestGodsSave::StaticClass())))
	{
		Save->Seed = Seed;
		Save->Moods = {Moods[0], Moods[1], Moods[2]};
		for (const FForestShrine& Shrine : Shrines)
		{
			Save->Found.Add(Shrine.bFound);
		}
		UGameplayStatics::SaveGameToSlot(Save, SaveSlot(), 0);
	}
}

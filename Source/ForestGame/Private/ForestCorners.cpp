#include "ForestCorners.h"

#include "ForestBonds.h"
#include "ForestCrafting.h"
#include "ForestGods.h"
#include "ForestGameManager.h"
#include "ForestIsland.h"
#include "ForestLife.h"
#include "ForestLanguage.h"
#include "ForestSeasons.h"
#include "ForestShop.h"
#include "ForestSky.h"
#include "ForestStyle.h"

#include "Brushes/SlateRoundedBoxBrush.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/SLeafWidget.h"
#include "Engine/Texture2D.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "Rendering/DrawElements.h"

namespace
{
	const FLinearColor Cream(0.98f, 0.95f, 0.88f, 1.0f);
	const FLinearColor Shadow(0.0f, 0.0f, 0.0f, 0.65f);
	const FVector2D ShadowOffset(0.0f, 1.5f);

	FLinearColor Faded(const FLinearColor& Colour, float Alpha)
	{
		return FLinearColor(Colour.R, Colour.G, Colour.B, Alpha);
	}

	/** Each thing of the basket has its little dot of colour. */
	FLinearColor ItemColour(FName Item)
	{
		using namespace ForestCrafting;
		if (Item == Mushroom) return FLinearColor(0.92f, 0.58f, 0.48f);
		if (Item == Berry) return FLinearColor(0.9f, 0.3f, 0.48f);
		if (Item == Wood) return FLinearColor(0.72f, 0.5f, 0.3f);
		if (Item == Stone) return FLinearColor(0.68f, 0.7f, 0.74f);
		if (Item == Plank) return FLinearColor(0.88f, 0.7f, 0.45f);
		if (Item == Fiber) return FLinearColor(0.68f, 0.86f, 0.5f);
		if (Item == Resin) return FLinearColor(1.0f, 0.76f, 0.3f);
		if (Item == Herbs) return FLinearColor(0.48f, 0.86f, 0.48f);
		if (Item == Charcoal) return FLinearColor(0.35f, 0.33f, 0.34f);
		if (IsMeal(Item)) return FLinearColor(1.0f, 0.82f, 0.52f);
		return FLinearColor(0.9f, 0.88f, 0.8f);
	}

	const FSlateBrush* Dot()
	{
		static FSlateRoundedBoxBrush Brush(FLinearColor::White, 6.0f);
		return &Brush;
	}

	/** A soft dark haze behind the words, so they read on snow as on grass (barely seen). */
	const FSlateBrush* Haze()
	{
		static FSlateRoundedBoxBrush Brush(FLinearColor(0.0f, 0.0f, 0.0f, 0.12f), 14.0f);
		return &Brush;
	}

	TSharedRef<STextBlock> Words(TFunction<FString()> Text, const FSlateFontInfo& Font, const FLinearColor& Colour)
	{
		return SNew(STextBlock)
			.Font(Font)
			.ColorAndOpacity(Colour)
			.ShadowOffset(ShadowOffset)
			.ShadowColorAndOpacity(Shadow)
			.Text_Lambda([Text]() { return FText::FromString(Text()); });
	}

	/**
	 * The mini-map: the island's own map (the one Tab opens, UForestIsland) seen close
	 * around the player, north up, an arrow for where they look, the campfires and the
	 * shrines found.
	 */
	class SForestMinimap : public SLeafWidget
	{
	public:
		SLATE_BEGIN_ARGS(SForestMinimap) {}
			SLATE_ARGUMENT(TWeakObjectPtr<UWorld>, World)
		SLATE_END_ARGS()

		void Construct(const FArguments& Args) { World = Args._World; }

		virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(Size, Size + 16.0f); }

		virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Culling,
			FSlateWindowElementList& Elements, int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const override
		{
			UWorld* InWorld = World.Get();
			const UForestIsland* Island = InWorld ? UForestIsland::Get(InWorld) : nullptr;
			const APawn* Player = InWorld ? UGameplayStatics::GetPlayerPawn(InWorld, 0) : nullptr;
			UTexture2D* Texture = Island ? Island->GetMapTexture() : nullptr;
			if (!Texture || !Player)
			{
				return Layer;
			}
			static const FSlateRoundedBoxBrush Frame(FLinearColor(0.02f, 0.02f, 0.02f, 0.45f), 12.0f, FLinearColor(0.95f, 0.8f, 0.5f, 0.9f), 2.0f);
			// The map close around the player: Span is the share of the whole island shown.
			const FVector2D Centre = Island->ToMap(Player->GetActorLocation());
			MapBrush.SetResourceObject(Texture);
			MapBrush.ImageSize = FVector2f(Size, Size);
			MapBrush.SetUVRegion(FBox2f(FVector2f(Centre.X - Span * 0.5f, Centre.Y - Span * 0.5f), FVector2f(Centre.X + Span * 0.5f, Centre.Y + Span * 0.5f)));
			const FVector2D Box(Size, Size);
			FSlateDrawElement::MakeBox(Elements, Layer, Geometry.ToPaintGeometry(Box + FVector2D(8.0f, 8.0f), FSlateLayoutTransform(FVector2D(-4.0f, -4.0f))), &Frame);
			FSlateDrawElement::MakeBox(Elements, Layer + 1, Geometry.ToPaintGeometry(Box, FSlateLayoutTransform()), &MapBrush, ESlateDrawEffect::None, FLinearColor(1.0f, 1.0f, 1.0f, 0.92f));
			auto ToBox = [&](const FVector& Where, bool& bInside)
			{
				const FVector2D On = Island->ToMap(Where);
				const FVector2D Local = (On - Centre) / Span + FVector2D(0.5f, 0.5f);
				bInside = Local.X > 0.03f && Local.X < 0.97f && Local.Y > 0.03f && Local.Y < 0.97f;
				return Local * Size;
			};
			auto Dot = [&](const FVector2D& At, float Radius, const FLinearColor& Colour)
			{
				static const FSlateRoundedBoxBrush Round(FLinearColor::White, 6.0f);
				FSlateDrawElement::MakeBox(Elements, Layer + 2, Geometry.ToPaintGeometry(FVector2D(Radius * 2.0f, Radius * 2.0f), FSlateLayoutTransform(At - FVector2D(Radius, Radius))),
					&Round, ESlateDrawEffect::None, Colour);
			};
			// The campfires found (glowing) and still cold (grey).
			for (const FForestIslandCamp& Camp : Island->GetCamps())
			{
				bool bInside = false;
				const FVector2D At = ToBox(Camp.Where, bInside);
				if (bInside)
				{
					Dot(At, 4.5f, Camp.bFound ? FLinearColor(1.0f, 0.62f, 0.2f) : FLinearColor(0.6f, 0.6f, 0.6f, 0.8f));
				}
			}
			// The shrines found, in their god's colour.
			if (const UForestGods* Gods = UForestGods::Get(InWorld))
			{
				for (const FForestShrine& Shrine : Gods->GetShrines())
				{
					bool bInside = false;
					const FVector2D At = ToBox(Shrine.Where, bInside);
					if (bInside && Shrine.bFound)
					{
						Dot(At, 5.5f, UForestGods::GodColour(Shrine.God));
					}
				}
			}
			// The player: an arrow pointing where they look.
			bool bInside = false;
			const FVector2D Me = ToBox(Player->GetActorLocation(), bInside);
			const FVector Forward = Player->GetActorForwardVector();
			const FVector2D Ahead = ToBox(Player->GetActorLocation() + Forward * 1000.0f, bInside) - Me;
			const FVector2D D = Ahead.GetSafeNormal();
			const FVector2D Side(-D.Y, D.X);
			TArray<FVector2D> Arrow = {Me + D * 9.0f, Me - D * 6.0f + Side * 6.0f, Me - D * 3.0f, Me - D * 6.0f - Side * 6.0f, Me + D * 9.0f};
			FSlateDrawElement::MakeLines(Elements, Layer + 3, Geometry.ToPaintGeometry(), Arrow, ESlateDrawEffect::None, FLinearColor(1.0f, 0.97f, 0.9f), true, 3.0f);
			// North.
			const FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle("Bold", 11);
			FSlateDrawElement::MakeText(Elements, Layer + 3, Geometry.ToPaintGeometry(FVector2D(14.0f, 16.0f), FSlateLayoutTransform(FVector2D(Size * 0.5f - 5.0f, 2.0f))),
				FString(TEXT("N")), Font, ESlateDrawEffect::None, ForestStyle::Gold);
			return Layer + 3;
		}

	private:
		static constexpr float Size = 190.0f;
		static constexpr float Span = 0.24f;       // about 210 m of the island across
		TWeakObjectPtr<UWorld> World;
		mutable FSlateBrush MapBrush;
	};

	class SForestCorners : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SForestCorners) {}
			SLATE_ARGUMENT(TWeakObjectPtr<UForestCorners>, Corners)
		SLATE_END_ARGS()

		void Construct(const FArguments& Args)
		{
			TWeakObjectPtr<UForestCorners> Weak = Args._Corners;
			UWorld* World = Weak.IsValid() ? Weak->GetWorld() : nullptr;
			TWeakObjectPtr<UWorld> WeakWorld = World;
			auto Manager = [WeakWorld]() { return WeakWorld.IsValid() ? AForestGameManager::Get(WeakWorld.Get()) : nullptr; };
			auto Shown = [Weak]() { return Weak.IsValid() && Weak->ShowsHud() ? EVisibility::HitTestInvisible : EVisibility::Collapsed; };

			// --- Top left: the basket. ------------------------------------------------
			TSharedRef<SVerticalBox> Basket = SNew(SVerticalBox);
			Basket->AddSlot().AutoHeight().Padding(0.0f, 0.0f, 0.0f, 4.0f)
			[
				Words([]() { return FString(ForestLanguage::Pick(TEXT("BASKET"), TEXT("PANIER"))); }, ForestStyle::TitleFont(11), Faded(ForestStyle::Gold, 0.9f))
			];
			for (const FName Item : ForestCrafting::Items())
			{
				const FLinearColor Colour = ItemColour(Item);
				Basket->AddSlot().AutoHeight().Padding(0.0f, 1.0f)
				[
					SNew(SHorizontalBox)
					.Visibility_Lambda([Manager, Item]() { const AForestGameManager* M = Manager(); return M && M->Count(Item) > 0 ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.0f, 0.0f, 8.0f, 0.0f)
					[
						SNew(SBox).WidthOverride(9.0f).HeightOverride(9.0f)
						[
							SNew(SBorder).BorderImage(Dot()).BorderBackgroundColor(Colour)
						]
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[
						Words([Manager, Item]()
						{
							const AForestGameManager* M = Manager();
							return M ? ForestCrafting::ItemName(Item, M->Count(Item)) : FString();
						}, ForestStyle::BodyFont(14), Cream)
					]
				];
			}
			// Empty-handed: a word instead of a list of zeros.
			Basket->AddSlot().AutoHeight()
			[
				SNew(SBox)
				.Visibility_Lambda([Manager]()
				{
					const AForestGameManager* M = Manager();
					if (!M) return EVisibility::Collapsed;
					for (const FName Item : ForestCrafting::Items())
					{
						if (M->Count(Item) > 0) return EVisibility::Collapsed;
					}
					return EVisibility::HitTestInvisible;
				})
				[
					Words([]() { return FString(ForestLanguage::Pick(TEXT("empty... the forest is waiting"), TEXT("vide... la forêt t'attend"))); },
						FCoreStyle::GetDefaultFontStyle("Italic", 13), Faded(Cream, 0.75f))
				]
			];
			Basket->AddSlot().AutoHeight().Padding(0.0f, 6.0f, 0.0f, 0.0f)
			[
				SNew(SBox)
				.Visibility_Lambda([Manager]() { const AForestGameManager* M = Manager(); return M && M->AnimalsTotal > 0 ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
				[
					Words([Manager]()
					{
						const AForestGameManager* M = Manager();
						return M ? FOREST_PRINTF(TEXT("%d / %d animals befriended"), TEXT("%d / %d animaux apprivoisés"), M->AnimalsTamed, M->AnimalsTotal) : FString();
					}, FCoreStyle::GetDefaultFontStyle("Italic", 12), Faded(FLinearColor(0.75f, 0.95f, 0.65f), 0.9f))
				]
			];

			// --- Top right: the almanac. ---------------------------------------------------
			auto Sky = [WeakWorld]() { return WeakWorld.IsValid() ? AForestSky::Get(WeakWorld.Get()) : nullptr; };
			TSharedRef<SVerticalBox> Almanac = SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)
				[
					Words([Sky, WeakWorld]()
					{
						// The days of survival (the same as the date at the top), not the sky's own count.
						const UForestLife* Life = WeakWorld.IsValid() ? UForestLife::Get(WeakWorld.Get()) : nullptr;
						const AForestSky* S = Sky();
						const int32 Day = Life ? Life->GetSurvivalDay() : S ? S->GetDay() : 1;
						return FOREST_PRINTF(TEXT("Day %d"), TEXT("Jour %d"), Day);
					}, ForestStyle::TitleFont(20), ForestStyle::Gold)
				]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)
				[
					Words([Sky]()
					{
						const AForestSky* S = Sky();
						if (!S) return FString();
						const int32 Hours = FMath::FloorToInt(S->GetHour());
						const int32 Minutes = FMath::FloorToInt((S->GetHour() - Hours) * 60.0f);
						return FOREST_PRINTF(TEXT("%02d:%02d  ·  %s"), TEXT("%02d h %02d  ·  %s"), Hours, Minutes, *ForestLanguage::Weather(S->GetWeather()).ToLower());
					}, ForestStyle::BodyFont(15), Cream)
				]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right).Padding(0.0f, 2.0f, 0.0f, 0.0f)
				[
					Words([WeakWorld]()
					{
						UWorld* W = WeakWorld.Get();
						const UForestSeasons* Seasons = W ? UForestSeasons::Get(W) : nullptr;
						const UForestBonds* Bonds = W ? UForestBonds::Get(W) : nullptr;
						FString Line = Seasons ? Seasons->SeasonName() : FString();
						if (Bonds && Bonds->ShowsCounter())
						{
							const int32 Nights = Bonds->GetNightsSurvived();
							Line += FOREST_PRINTF(TEXT("  ·  %d night%s survived"), TEXT("  ·  %d nuit%s traversée%s"), Nights, Nights == 1 ? TEXT("") : TEXT("s"), Nights == 1 ? TEXT("") : TEXT("s"));
						}
						return Line;
					}, FCoreStyle::GetDefaultFontStyle("Italic", 13), Faded(Cream, 0.85f))
				]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)
				[
					Words([]() { return FOREST_PRINTF(TEXT("%d fireflies  ·  U  shop"), TEXT("%d lucioles  ·  U  boutique"), ForestWallet::Fireflies()); },
						FCoreStyle::GetDefaultFontStyle("Italic", 12), Faded(FLinearColor(0.85f, 1.0f, 0.55f), 0.85f))
				];

			// --- Bottom right: the keys. -------------------------------------------------------
			TSharedRef<SVerticalBox> Keys = SNew(SVerticalBox);
			struct FHelp { const TCHAR* Key; const TCHAR* English; const TCHAR* French; };
			static const FHelp Helps[] = {
				{TEXT("Shift"), TEXT("run"), TEXT("courir")},
				{TEXT("Ctrl"), TEXT("walk slowly"), TEXT("marcher doucement")},
				{TEXT("Space"), TEXT("jump"), TEXT("sauter")},
				{TEXT("E"), TEXT("pick up, feed, offer"), TEXT("ramasser, nourrir, offrir")},
				{TEXT("F"), TEXT("tame animal: stay / follow"), TEXT("animal : reste / suis-moi")},
				{TEXT("B"), TEXT("build the camp"), TEXT("construire le camp")},
				{TEXT("M"), TEXT("house"), TEXT("maison")},
				{TEXT("G"), TEXT("blocks"), TEXT("blocs")},
				{TEXT("T"), TEXT("craft"), TEXT("fabriquer")},
				{TEXT("K"), TEXT("cook at the fire"), TEXT("cuisiner au feu")},
				{TEXT("V"), TEXT("read tracks"), TEXT("lire les traces")},
				{TEXT("J"), TEXT("journal"), TEXT("carnet")},
				{TEXT("Tab"), TEXT("map of the island"), TEXT("carte de l'île")},
				{TEXT("Z"), TEXT("sleep at home"), TEXT("dormir chez toi")},
				{TEXT("X"), TEXT("climb out of a hollow"), TEXT("sortir d'un creux")},
				{TEXT("P"), TEXT("pause, journeys"), TEXT("pause, voyages")},
				{TEXT("H"), TEXT("hide these keys"), TEXT("cacher ces touches")},
			};
			for (const FHelp& Help : Helps)
			{
				Keys->AddSlot().AutoHeight().HAlign(HAlign_Right).Padding(0.0f, 1.5f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.0f, 0.0f, 8.0f, 0.0f)
					[
						Words([Help]() { return FString(ForestLanguage::Pick(Help.English, Help.French)); }, ForestStyle::BodyFont(12), Faded(Cream, 0.9f))
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[
						ForestStyle::Key(Help.Key)
					]
				];
			}

			ChildSlot
			[
				SNew(SOverlay)
				.Visibility(EVisibility::HitTestInvisible)
				+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(FMargin(26.0f, 22.0f, 0.0f, 0.0f))
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(SBorder).Visibility_Lambda(Shown).BorderImage(Haze()).Padding(FMargin(14.0f, 10.0f, 18.0f, 10.0f))[Basket]
					]
					// The mini-map, under the basket; it steps aside for the build menu drawn there (AForestHUD).
					+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(6.0f, 16.0f, 0.0f, 0.0f))
					[
						SNew(SBox).Visibility_Lambda([Shown, Manager]()
						{
							const AForestGameManager* M = Manager();
							return M && M->IsBuildMenuOpen() ? EVisibility::Collapsed : Shown();
						})
						[
							SNew(SForestMinimap).World(WeakWorld)
						]
					]
				]
				+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(FMargin(0.0f, 22.0f, 26.0f, 0.0f))
				[
					SNew(SBorder).Visibility_Lambda(Shown).BorderImage(Haze()).Padding(FMargin(18.0f, 8.0f, 14.0f, 10.0f))[Almanac]
				]
				+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Bottom).Padding(FMargin(0.0f, 0.0f, 26.0f, 24.0f))
				[
					SNew(SBorder)
					.Visibility_Lambda([Weak, Manager]()
					{
						const AForestGameManager* M = Manager();
						return Weak.IsValid() && Weak->ShowsHud() && M && M->bShowHelp && !M->IsPlacing() ? EVisibility::HitTestInvisible : EVisibility::Collapsed;
					})
					.BorderImage(Haze())
					.Padding(FMargin(14.0f, 10.0f))
					[Keys]
				]
				+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Bottom).Padding(FMargin(0.0f, 0.0f, 28.0f, 26.0f))
				[
					SNew(SHorizontalBox)
					.Visibility_Lambda([Weak, Manager]()
					{
						const AForestGameManager* M = Manager();
						return Weak.IsValid() && Weak->ShowsHud() && M && !M->bShowHelp ? EVisibility::HitTestInvisible : EVisibility::Collapsed;
					})
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.0f, 0.0f, 8.0f, 0.0f)
					[
						Words([]() { return FString(ForestLanguage::Pick(TEXT("keys"), TEXT("touches"))); }, FCoreStyle::GetDefaultFontStyle("Italic", 12), Faded(Cream, 0.7f))
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[ForestStyle::Key(TEXT("H"))]
				]
				// What E would do here.
				+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Bottom).Padding(FMargin(0.0f, 0.0f, 0.0f, 150.0f))
				[
					SNew(SBorder)
					.Visibility_Lambda([Weak, Manager]()
					{
						const AForestGameManager* M = Manager();
						return Weak.IsValid() && Weak->ShowsHud() && M && !M->Prompt.IsEmpty() ? EVisibility::HitTestInvisible : EVisibility::Collapsed;
					})
					.BorderImage(ForestStyle::Badge())
					.Padding(FMargin(20.0f, 7.0f))
					[
						Words([Manager]() { const AForestGameManager* M = Manager(); return M ? M->Prompt.ToString() : FString(); }, ForestStyle::BodyFont(15), Cream)
					]
				]
				// The game's short messages, upper centre.
				+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Top).Padding(FMargin(0.0f, 150.0f, 0.0f, 0.0f))
				[
					SNew(SBox)
					.MaxDesiredWidth(900.0f)
					.Visibility_Lambda([Weak, Manager]()
					{
						const AForestGameManager* M = Manager();
						return Weak.IsValid() && Weak->ShowsHud() && M && M->MessageTimeLeft > 0.0f && !M->Message.IsEmpty() ? EVisibility::HitTestInvisible : EVisibility::Collapsed;
					})
					[
						SNew(STextBlock)
						.Font(FCoreStyle::GetDefaultFontStyle("Italic", 19))
						.AutoWrapText(true)
						.Justification(ETextJustify::Center)
						.ShadowOffset(FVector2D(0.0f, 2.0f))
						.ShadowColorAndOpacity(FLinearColor(0.0f, 0.0f, 0.0f, 0.75f))
						.ColorAndOpacity_Lambda([Manager]()
						{
							const AForestGameManager* M = Manager();
							const float Alpha = M ? FMath::Clamp(M->MessageTimeLeft / 0.6f, 0.0f, 1.0f) : 0.0f;
							return FSlateColor(FLinearColor(0.98f, 0.95f, 0.85f, Alpha));
						})
						.Text_Lambda([Manager]() { const AForestGameManager* M = Manager(); return M ? M->Message : FText::GetEmpty(); })
					]
				]
			];
		}
	};
}

bool UForestCorners::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UForestCorners::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UForestCorners, STATGROUP_Tickables);
}

UForestCorners* UForestCorners::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UForestCorners>() : nullptr;
}

bool UForestCorners::ShowsHud() const
{
	const UWorld* World = GetWorld();
	const APlayerController* Controller = World ? World->GetFirstPlayerController() : nullptr;
	const UForestIsland* Island = UForestIsland::Get(this);
	return Controller && Controller->GetPawn() && !Controller->IsMoveInputIgnored() && !(Island && Island->IsMapOpen());
}

void UForestCorners::Deinitialize()
{
	if (Overlay.IsValid() && Viewport.IsValid())
	{
		Viewport->RemoveViewportWidgetContent(Overlay.ToSharedRef());
	}
	Overlay.Reset();
	Super::Deinitialize();
}

void UForestCorners::Tick(float DeltaSeconds)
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
	Overlay = SNew(SForestCorners).Corners(this);
	Client->AddViewportWidgetContent(Overlay.ToSharedRef(), 10);
	Viewport = Client;
}

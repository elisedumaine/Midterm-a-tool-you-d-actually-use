#include "ForestIsland.h"
#include "ForestSaves.h"

#include "ForestBuilding.h"
#include "ForestEndlessWorld.h"
#include "ForestGameManager.h"
#include "ForestJournal.h"
#include "ForestLanguage.h"
#include "ForestStyle.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/GameViewportClient.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
	constexpr int32 CampCount = 5;
	constexpr float FindDistance = 1000.0f;   // walk this close to a cold campfire to light it
	constexpr int32 RowsPerFrame = 6;
	const TCHAR* StoneMesh = TEXT("/Game/WorldBuilder/Imported/Kenney/stone_smallA.stone_smallA");
	const TCHAR* LogMesh = TEXT("/Game/WorldBuilder/Imported/Kenney/log.log");

	FAutoConsoleCommandWithWorld GCampfiresCommand(
		TEXT("Forest.Campfires"),
		TEXT("Light every campfire of the island (they show on the map, Tab)."),
		FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
		{
			if (UForestIsland* Island = UForestIsland::Get(World))
			{
				Island->FindAllCamps();
			}
		}));

	FAutoConsoleCommandWithWorld GMapCommand(
		TEXT("Forest.Map"),
		TEXT("Open or close the map of the island (like Tab)."),
		FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
		{
			if (UForestIsland* Island = UForestIsland::Get(World))
			{
				Island->ToggleMap();
			}
		}));

	FLinearColor RegionColour(EForestRegion Region)
	{
		switch (Region)
		{
		case EForestRegion::Forest:    return FLinearColor(0.20f, 0.42f, 0.20f);
		case EForestRegion::Autumn:    return FLinearColor(0.66f, 0.40f, 0.15f);
		case EForestRegion::Meadow:    return FLinearColor(0.50f, 0.66f, 0.30f);
		case EForestRegion::Pines:     return FLinearColor(0.13f, 0.30f, 0.22f);
		case EForestRegion::Highlands: return FLinearColor(0.55f, 0.52f, 0.46f);
		case EForestRegion::Shore:     return FLinearColor(0.86f, 0.77f, 0.54f);
		default:                       return FLinearColor(0.4f, 0.5f, 0.3f);
		}
	}

	/** A campfire's name: what grows around it, and which side of the island it is on. */
	FString CampName(EForestRegion Region, const FVector& Where)
	{
		const TCHAR* English = TEXT("Woods");
		const TCHAR* French = TEXT("des Bois");
		switch (Region)
		{
		case EForestRegion::Forest:    English = TEXT("Tall Trees"); French = TEXT("des Grands Arbres"); break;
		case EForestRegion::Autumn:    English = TEXT("Red Leaves"); French = TEXT("des Feuilles Rousses"); break;
		case EForestRegion::Meadow:    English = TEXT("Meadows"); French = TEXT("des Prés"); break;
		case EForestRegion::Pines:     English = TEXT("Pines"); French = TEXT("des Pins"); break;
		case EForestRegion::Highlands: English = TEXT("Heights"); French = TEXT("des Hauteurs"); break;
		case EForestRegion::Shore:     English = TEXT("Shore"); French = TEXT("de la Grève"); break;
		default: break;
		}
		// X is north, Y is east.
		static const TCHAR* SideEnglish[4] = {TEXT("North"), TEXT("East"), TEXT("South"), TEXT("West")};
		static const TCHAR* SideFrench[4] = {TEXT("du nord"), TEXT("de l'est"), TEXT("du sud"), TEXT("de l'ouest")};
		const float Angle = FMath::RadiansToDegrees(FMath::Atan2(Where.Y, Where.X));
		const int32 Side = ((FMath::RoundToInt(Angle / 90.0f) % 4) + 4) % 4;
		return FOREST_PRINTF(TEXT("%s %s Fire"), TEXT("Feu %s %s"),
			ForestLanguage::Pick(SideEnglish[Side], French), ForestLanguage::Pick(English, SideFrench[Side]));
	}

	/** The map: the island's picture, the campfires, the places found, the player. */
	class SForestIslandCanvas : public SLeafWidget
	{
	public:
		SLATE_BEGIN_ARGS(SForestIslandCanvas) {}
			SLATE_ARGUMENT(TWeakObjectPtr<UForestIsland>, Island)
		SLATE_END_ARGS()

		void Construct(const FArguments& Args)
		{
			Island = Args._Island;
		}

		virtual FVector2D ComputeDesiredSize(float) const override
		{
			return FVector2D(560.0f, 560.0f);
		}

		virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Culling,
			FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const override
		{
			const UForestIsland* Map = Island.Get();
			if (!Map)
			{
				return Layer;
			}
			const FVector2f Size = FVector2f(Geometry.GetLocalSize());
			const FSlateBrush* White = FCoreStyle::Get().GetBrush("WhiteBrush");
			const FSlateBrush* Round = ForestStyle::Card();
			auto Box = [&](const FVector2f& Center, float Half, const FSlateBrush* Brush, const FLinearColor& Colour, int32 At)
			{
				FSlateDrawElement::MakeBox(Out, At, Geometry.ToPaintGeometry(FVector2f(Half * 2.0f), FSlateLayoutTransform(Center - FVector2f(Half))),
					Brush, ESlateDrawEffect::None, Colour);
			};
			auto Text = [&](const FVector2f& Where, const FString& Words, const FSlateFontInfo& Font, const FLinearColor& Colour, int32 At)
			{
				FSlateDrawElement::MakeText(Out, At, Geometry.ToPaintGeometry(FVector2f(400.0f, 24.0f), FSlateLayoutTransform(Where)), Words, Font, ESlateDrawEffect::None, Colour);
			};
			auto Spot = [&](const FVector& World) { return FVector2f(Map->ToMap(World)) * Size; };

			// The island, or the parchment while it is being drawn.
			if (UTexture2D* Texture = Map->GetMapProgress() >= 1.0f ? Map->GetMapTexture() : nullptr)
			{
				Brush.SetResourceObject(Texture);
				Brush.ImageSize = FVector2D(UForestIsland::MapSize);
				FSlateDrawElement::MakeBox(Out, Layer, Geometry.ToPaintGeometry(), &Brush);
			}
			else
			{
				FSlateDrawElement::MakeBox(Out, Layer, Geometry.ToPaintGeometry(), White, ESlateDrawEffect::None, FLinearColor(0.78f, 0.70f, 0.55f));
				Text(Size * 0.5f - FVector2f(90.0f, 10.0f), FOREST_PRINTF(TEXT("Drawing the map... %d%%"), TEXT("La carte se dessine... %d%%"),
					FMath::RoundToInt(Map->GetMapProgress() * 100.0f)), ForestStyle::BodyFont(13), FLinearColor(0.25f, 0.18f, 0.1f), Layer + 1);
			}

			// A compass in the corner.
			const FVector2f Rose(Size.X - 34.0f, 40.0f);
			TArray<FVector2f> Needle = {Rose + FVector2f(0.0f, 16.0f), Rose + FVector2f(0.0f, -18.0f)};
			FSlateDrawElement::MakeLines(Out, Layer + 1, Geometry.ToPaintGeometry(), Needle, ESlateDrawEffect::None, FLinearColor(0.25f, 0.15f, 0.08f), true, 2.0f);
			Text(Rose + FVector2f(-5.0f, -38.0f), ForestLanguage::Pick(TEXT("N"), TEXT("N")), ForestStyle::TitleFont(13), FLinearColor(0.3f, 0.12f, 0.06f), Layer + 1);

			// The special places found (their name small, in ink).
			TArray<TPair<FVector, FString>> Places;
			Map->GetFoundPlaces(Places);
			for (const TPair<FVector, FString>& Place : Places)
			{
				const FVector2f At = Spot(Place.Key);
				Box(At, 4.0f, White, FLinearColor(0.2f, 0.12f, 0.06f), Layer + 2);
				Text(At + FVector2f(7.0f, -8.0f), Place.Value, ForestStyle::SmallFont(9), FLinearColor(0.15f, 0.08f, 0.04f, 0.9f), Layer + 2);
			}

			// The campfires: cold ones grey, lit ones glowing, the chosen one ringed.
			const float Pulse = 0.75f + 0.25f * FMath::Sin(FPlatformTime::Seconds() * 4.0);
			const TArray<FForestIslandCamp>& Camps = Map->GetCamps();
			for (int32 Index = 0; Index < Camps.Num(); ++Index)
			{
				const FForestIslandCamp& Camp = Camps[Index];
				const FVector2f At = Spot(Camp.Where);
				if (Index == Map->GetChosenCamp())
				{
					Box(At, 13.0f, Round, FLinearColor(1.0f, 0.95f, 0.7f, 0.9f), Layer + 3);
				}
				Box(At, 9.0f, Round, FLinearColor(0.1f, 0.06f, 0.03f, 0.85f), Layer + 4);
				Box(At, 6.0f, Round, Camp.bFound ? FLinearColor(1.0f, 0.5f * Pulse + 0.2f, 0.1f) : FLinearColor(0.5f, 0.5f, 0.5f), Layer + 5);
				const FString Label = Camp.bFound ? Camp.Name : ForestLanguage::Pick(TEXT("Cold campfire"), TEXT("Feu éteint"));
				Text(At + FVector2f(12.0f, -9.0f), Label, ForestStyle::BodyFont(Camp.bFound ? 11 : 9),
					Camp.bFound ? FLinearColor(0.35f, 0.1f, 0.02f) : FLinearColor(0.2f, 0.2f, 0.2f, 0.8f), Layer + 5);
			}

			// The player: an arrow pointing where they look.
			const FVector2f Me = Spot(Map->GetPlayerSpot());
			const float Yaw = FMath::DegreesToRadians(Map->GetPlayerYaw());
			// North (+X) is up on the map, east (+Y) to the right.
			const FVector2f Ahead(FMath::Sin(Yaw), -FMath::Cos(Yaw));
			const FVector2f Side(-Ahead.Y, Ahead.X);
			TArray<FVector2f> Arrow = {Me + Ahead * 13.0f, Me - Ahead * 8.0f + Side * 8.0f, Me - Ahead * 4.0f, Me - Ahead * 8.0f - Side * 8.0f, Me + Ahead * 13.0f};
			FSlateDrawElement::MakeLines(Out, Layer + 6, Geometry.ToPaintGeometry(), Arrow, ESlateDrawEffect::None, FLinearColor(0.05f, 0.03f, 0.02f), true, 5.0f);
			FSlateDrawElement::MakeLines(Out, Layer + 7, Geometry.ToPaintGeometry(), Arrow, ESlateDrawEffect::None, FLinearColor(1.0f, 1.0f, 1.0f), true, 2.5f);
			return Layer + 7;
		}

	private:
		TWeakObjectPtr<UForestIsland> Island;
		mutable FSlateBrush Brush;
	};

	/** The map window in the middle of the screen, and the "campfire found" line at the top. */
	class SForestIslandMap : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SForestIslandMap) {}
			SLATE_ARGUMENT(TWeakObjectPtr<UForestIsland>, Island)
		SLATE_END_ARGS()

		void Construct(const FArguments& Args)
		{
			TWeakObjectPtr<UForestIsland> Weak = Args._Island;
			ChildSlot
			[
				SNew(SOverlay)
				.Visibility(EVisibility::HitTestInvisible)
				+ SOverlay::Slot()
				.HAlign(HAlign_Center)
				.VAlign(VAlign_Center)
				[
					SNew(SBorder)
					.BorderImage(ForestStyle::Panel())
					.Padding(FMargin(18.0f, 14.0f))
					.Visibility_Lambda([Weak]() { return Weak.IsValid() && Weak->IsMapOpen() && Weak->ShowsHud() ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.0f, 0.0f, 0.0f, 8.0f))
						[
							ForestStyle::Title([Weak]() { return Weak.IsValid() ? Weak->GetTitle() : FString(); }, 18)
						]
						+ SVerticalBox::Slot().AutoHeight()
						[
							SNew(SBox)
							.WidthOverride(560.0f)
							.HeightOverride(560.0f)
							[
								SNew(SForestIslandCanvas).Island(Weak)
							]
						]
						+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.0f, 10.0f, 0.0f, 0.0f))
						[
							SNew(STextBlock)
							.Font(ForestStyle::SmallFont(11))
							.ColorAndOpacity(ForestStyle::Dim)
							.Text_Lambda([Weak]() { return FText::FromString(Weak.IsValid() ? Weak->GetHint() : FString()); })
						]
					]
				]
				+ SOverlay::Slot()
				.HAlign(HAlign_Center)
				.VAlign(VAlign_Top)
				.Padding(FMargin(0.0f, 120.0f, 0.0f, 0.0f))
				[
					SNew(STextBlock)
					.Font(ForestStyle::TitleFont(16))
					.ShadowOffset(FVector2D(1.5f, 1.5f))
					.Visibility_Lambda([Weak]() { return Weak.IsValid() && Weak->ShowsHud() && Weak->GetToastAlpha() > 0.0f ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
					.Text_Lambda([Weak]() { return FText::FromString(Weak.IsValid() ? Weak->GetToast() : FString()); })
					.ColorAndOpacity_Lambda([Weak]()
					{
						FLinearColor Colour(1.0f, 0.72f, 0.35f);
						Colour.A = Weak.IsValid() ? Weak->GetToastAlpha() : 0.0f;
						return FSlateColor(Colour);
					})
				]
			];
		}
	};
}

// --- Setup ------------------------------------------------------------------

bool UForestIsland::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UForestIsland::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UForestIsland, STATGROUP_Tickables);
}

UForestIsland* UForestIsland::Get(const UObject* WorldContext)
{
	const UWorld* InWorld = WorldContext ? WorldContext->GetWorld() : nullptr;
	return InWorld ? InWorld->GetSubsystem<UForestIsland>() : nullptr;
}

void UForestIsland::Deinitialize()
{
	if (bStarted)
	{
		SaveIsland();
	}
	if (Overlay.IsValid() && Viewport.IsValid())
	{
		Viewport->RemoveViewportWidgetContent(Overlay.ToSharedRef());
	}
	Overlay.Reset();
	Super::Deinitialize();
}

void UForestIsland::EnsureOverlay()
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
	Overlay = SNew(SForestIslandMap).Island(this);
	Client->AddViewportWidgetContent(Overlay.ToSharedRef(), 42);
	Viewport = Client;
}

bool UForestIsland::ShowsHud() const
{
	const UWorld* InWorld = GetWorld();
	const APlayerController* Controller = InWorld ? InWorld->GetFirstPlayerController() : nullptr;
	return bStarted && Controller && !Controller->IsMoveInputIgnored();
}

void UForestIsland::ShowToast(const FString& Text)
{
	Toast = Text;
	ToastTime = 6.0f;
}

// --- Save ----------------------------------------------------------------------

FString UForestIsland::SaveSlot() const
{
	return ForestSaves::Name(FString::Printf(TEXT("ForestIsland_%s"), *UGameplayStatics::GetCurrentLevelName(this, true)));
}

void UForestIsland::SaveIsland() const
{
	if (UForestIslandSave* Save = Cast<UForestIslandSave>(UGameplayStatics::CreateSaveGameObject(UForestIslandSave::StaticClass())))
	{
		Save->Seed = Seed;
		for (int32 Index = 0; Index < Camps.Num(); ++Index)
		{
			if (Camps[Index].bFound)
			{
				Save->Found.Add(Index);
			}
		}
		UGameplayStatics::SaveGameToSlot(Save, SaveSlot(), 0);
	}
}

void UForestIsland::Reset()
{
	// A fresh camp: every campfire of the island goes cold again.
	for (FForestIslandCamp& Camp : Camps)
	{
		for (const TWeakObjectPtr<AActor>& Piece : Camp.Pieces)
		{
			if (Piece.IsValid())
			{
				Piece->Destroy();
			}
		}
		Camp.Pieces.Reset();
		Camp.bFound = false;
		BuildCamp(Camp);
	}
	Chosen = INDEX_NONE;
	UGameplayStatics::DeleteGameInSlot(SaveSlot(), 0);
}

// --- The campfires ---------------------------------------------------------------

void UForestIsland::Start(AForestEndlessWorld* Endless)
{
	bStarted = true;
	World = Endless;
	Seed = Endless->Seed;
	Extent = Endless->WorldRadius + 4000.0f;
	Pixels.SetNumZeroed(MapSize * MapSize);
	Heights.SetNumZeroed(MapSize * MapSize);
	PlaceCamps(Endless);

	TArray<int32> Found;
	if (UGameplayStatics::DoesSaveGameExist(SaveSlot(), 0))
	{
		if (const UForestIslandSave* Save = Cast<UForestIslandSave>(UGameplayStatics::LoadGameFromSlot(SaveSlot(), 0)))
		{
			// Another seed is another island: its campfires are new.
			if (Save->Seed == Seed)
			{
				Found = Save->Found;
			}
		}
	}
	for (int32 Index = 0; Index < Camps.Num(); ++Index)
	{
		Camps[Index].bFound = Found.Contains(Index);
		BuildCamp(Camps[Index]);
	}
}

void UForestIsland::PlaceCamps(AForestEndlessWorld* Endless)
{
	// Around the island, roughly evenly, each on dry and fairly flat ground,
	// away from the start (the player builds their own first fire there).
	FRandomStream Random(Seed * 31 + 7);
	const float Reach = Endless->WorldRadius - 13000.0f;
	const FVector Start = Endless->GetStartSpot();
	auto Score = [Endless, &Start](float X, float Y) -> float
	{
		if (Endless->IsUnderWater(X, Y))
		{
			return -1.0f;
		}
		float Steep = 0.0f;
		const float Here = Endless->HeightAt(X, Y);
		for (int32 Side = 0; Side < 8; ++Side)
		{
			const float Angle = Side * PI / 4.0f;
			const float Ax = X + FMath::Cos(Angle) * 400.0f;
			const float Ay = Y + FMath::Sin(Angle) * 400.0f;
			if (Endless->IsUnderWater(Ax, Ay))
			{
				return -1.0f;
			}
			Steep = FMath::Max(Steep, FMath::Abs(Endless->HeightAt(Ax, Ay) - Here));
		}
		if (FVector::Dist2D(FVector(X, Y, 0.0f), Start) < 9000.0f)
		{
			return -1.0f;
		}
		// Flat, open ground is best.
		const EForestRegion Region = Endless->RegionAt(X, Y);
		const float Open = Region == EForestRegion::Meadow || Region == EForestRegion::Shore ? 1.0f : 0.6f;
		return Open / (1.0f + Steep / 60.0f);
	};
	const float Turn = Random.FRandRange(0.0f, 2.0f * PI);
	for (int32 Index = 0; Index < CampCount; ++Index)
	{
		const float Angle = Turn + Index * 2.0f * PI / CampCount + Random.FRandRange(-0.25f, 0.25f);
		const float Distance = Reach * Random.FRandRange(0.4f, 0.9f);
		const FVector Wanted(FMath::Cos(Angle) * Distance, FMath::Sin(Angle) * Distance, 0.0f);
		FVector Best = Wanted;
		float BestScore = -2.0f;
		for (int32 Try = 0; Try < 40; ++Try)
		{
			const float Around = Try == 0 ? 0.0f : Random.FRandRange(0.0f, 6000.0f);
			const float Way = Random.FRandRange(0.0f, 2.0f * PI);
			const float X = Wanted.X + FMath::Cos(Way) * Around;
			const float Y = Wanted.Y + FMath::Sin(Way) * Around;
			const float Value = Score(X, Y);
			if (Value > BestScore)
			{
				BestScore = Value;
				Best = FVector(X, Y, 0.0f);
			}
		}
		if (BestScore < 0.0f)
		{
			continue;
		}
		FForestIslandCamp& Camp = Camps.AddDefaulted_GetRef();
		Camp.Where = FVector(Best.X, Best.Y, Endless->HeightAt(Best.X, Best.Y));
		Camp.Name = CampName(Endless->RegionAt(Best.X, Best.Y), Best);
		UE_LOG(LogTemp, Log, TEXT("Island: %s at (%.0f, %.0f) m"), *Camp.Name, Camp.Where.X / 100.0f, Camp.Where.Y / 100.0f);
	}
}

void UForestIsland::BuildCamp(FForestIslandCamp& Camp)
{
	UWorld* InWorld = GetWorld();
	AForestEndlessWorld* Endless = World.Get();
	if (!InWorld || !Endless)
	{
		return;
	}
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	// The seats face the fire from the side of the island's middle.
	const float Yaw = FMath::RadiansToDegrees(FMath::Atan2(-Camp.Where.Y, -Camp.Where.X));
	const FVector Back = FRotator(0.0f, Yaw, 0.0f).Vector();
	auto Ground = [Endless](const FVector& Spot) { return FVector(Spot.X, Spot.Y, Endless->HeightAt(Spot.X, Spot.Y)); };

	if (Camp.bFound)
	{
		// A real campfire (it warms, keeps the night beasts away, the player wakes by it),
		// and a lean-to behind it.
		if (AForestBuilding* Fire = InWorld->SpawnActor<AForestBuilding>(AForestBuilding::StaticClass(), FTransform(Camp.Where), Params))
		{
			Fire->Build(TEXT("Campfire"), false);
			Fire->SetFuel(Fire->GetMaxFuel());
			Camp.Fire = Fire;
			Camp.Pieces.Add(Fire);
		}
		const FVector ShelterSpot = Ground(Camp.Where - Back * 380.0f);
		if (AForestBuilding* Shelter = InWorld->SpawnActor<AForestBuilding>(AForestBuilding::StaticClass(), FTransform(FRotator(0.0f, Yaw, 0.0f), ShelterSpot), Params))
		{
			Shelter->Build(TEXT("Shelter"), false);
			Camp.Pieces.Add(Shelter);
		}
		return;
	}

	// Cold: a ring of stones, charred logs and two log seats, waiting.
	AActor* Cold = InWorld->SpawnActor<AActor>(AActor::StaticClass(), FTransform(Camp.Where), Params);
	if (!Cold)
	{
		return;
	}
	USceneComponent* Root = NewObject<USceneComponent>(Cold);
	Cold->SetRootComponent(Root);
	Root->RegisterComponent();
	Cold->SetActorLocation(Camp.Where);
	const AForestGameManager* Manager = AForestGameManager::Get(this);
	auto Part = [&](const TCHAR* Path, const FVector& Offset, const FRotator& Rotation, const FVector& Scale, const FLinearColor* Tint)
	{
		UStaticMeshComponent* Mesh = NewObject<UStaticMeshComponent>(Cold);
		Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, Path));
		Mesh->SetupAttachment(Root);
		Mesh->SetWorldLocation(Ground(Camp.Where + Offset) + FVector(0.0f, 0.0f, Offset.Z));
		Mesh->SetWorldRotation(Rotation);
		Mesh->SetWorldScale3D(Scale);
		Mesh->SetCollisionProfileName(TEXT("NoCollision"));
		Mesh->RegisterComponent();
		if (Manager)
		{
			Manager->DressLikeWorld(Mesh);
		}
		if (Tint)
		{
			Mesh->SetVectorParameterValueOnMaterials(TEXT("Tint"), FVector(*Tint));
		}
	};
	const FLinearColor Charred(0.12f, 0.1f, 0.09f);
	for (int32 Index = 0; Index < 8; ++Index)
	{
		const float Angle = Index * 2.0f * PI / 8.0f;
		Part(StoneMesh, FVector(FMath::Cos(Angle) * 55.0f, FMath::Sin(Angle) * 55.0f, 4.0f), FRotator(0.0f, Index * 47.0f, 0.0f), FVector(0.85f), nullptr);
	}
	Part(LogMesh, FVector(0.0f, 0.0f, 4.0f), FRotator(0.0f, Yaw + 20.0f, 0.0f), FVector(1.0f, 1.1f, 1.0f), &Charred);
	Part(LogMesh, FVector(0.0f, 0.0f, 9.0f), FRotator(0.0f, Yaw + 95.0f, 0.0f), FVector(0.9f, 1.0f, 0.9f), &Charred);
	const FVector Across(-Back.Y, Back.X, 0.0f);
	Part(LogMesh, -Back * 170.0f + FVector(0.0f, 0.0f, 10.0f), FRotator(0.0f, Yaw, 0.0f), FVector(1.6f, 2.2f, 1.6f), nullptr);
	Part(LogMesh, Across * 175.0f + FVector(0.0f, 0.0f, 10.0f), FRotator(0.0f, Yaw + 90.0f, 0.0f), FVector(1.6f, 2.0f, 1.6f), nullptr);
	Camp.Pieces.Add(Cold);
}

void UForestIsland::Light(FForestIslandCamp& Camp)
{
	for (const TWeakObjectPtr<AActor>& Piece : Camp.Pieces)
	{
		if (Piece.IsValid())
		{
			Piece->Destroy();
		}
	}
	Camp.Pieces.Reset();
	Camp.bFound = true;
	BuildCamp(Camp);
	SaveIsland();
}

void UForestIsland::FindAllCamps()
{
	for (FForestIslandCamp& Camp : Camps)
	{
		if (!Camp.bFound)
		{
			Light(Camp);
		}
	}
}

void UForestIsland::Watch(APawn* Player)
{
	const FVector Where = Player->GetActorLocation();
	for (FForestIslandCamp& Camp : Camps)
	{
		if (!Camp.bFound && FVector::Dist2D(Where, Camp.Where) < FindDistance)
		{
			Light(Camp);
			ShowToast(FOREST_PRINTF(TEXT("You lit an old campfire: %s.  It will burn for good (Tab: map)"),
				TEXT("Tu as rallumé un vieux feu de camp : %s.  Il brûlera pour toujours (Tab : carte)"), *Camp.Name));
		}
		// The island's fires never need wood.
		if (AForestBuilding* Fire = Camp.Fire.Get())
		{
			Fire->SetFuel(Fire->GetMaxFuel());
		}
	}
}

void UForestIsland::TravelTo(const FForestIslandCamp& Camp)
{
	AForestEndlessWorld* Endless = World.Get();
	APlayerController* Controller = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	APawn* Player = Controller ? Controller->GetPawn() : nullptr;
	if (!Endless || !Player)
	{
		return;
	}
	// Arrive a few steps from the fire, on the island's side, looking at it.
	const FVector Toward = FVector(-Camp.Where.X, -Camp.Where.Y, 0.0f).GetSafeNormal();
	FVector Spot = Camp.Where + Toward * 260.0f;
	Spot.Z = Endless->HeightAt(Spot.X, Spot.Y) + 120.0f;
	Endless->PrepareAround(Spot);
	const FRotator Look = (Camp.Where - Spot).GetSafeNormal2D().Rotation();
	Player->TeleportTo(Spot, Look);
	Controller->SetControlRotation(Look);
	bOpen = false;
	ShowToast(FOREST_PRINTF(TEXT("You walked to the %s."), TEXT("Tu as marché jusqu'au %s."), *Camp.Name));
}

// --- The map --------------------------------------------------------------------

FVector2D UForestIsland::ToMap(const FVector& Where) const
{
	// North (+X) up, east (+Y) to the right.
	return FVector2D((Where.Y + Extent) / (2.0f * Extent), (Extent - Where.X) / (2.0f * Extent));
}

float UForestIsland::GetMapProgress() const
{
	return MapTexture ? 1.0f : NextRow / float(MapSize + 1);
}

void UForestIsland::DrawMapRows(int32 Rows)
{
	AForestEndlessWorld* Endless = World.Get();
	if (!Endless || MapTexture)
	{
		return;
	}
	const float Step = 2.0f * Extent / MapSize;
	const FLinearColor Parchment(0.93f, 0.85f, 0.66f);
	for (int32 Count = 0; Count < Rows && NextRow < MapSize; ++Count, ++NextRow)
	{
		const int32 V = NextRow;
		const float X = Extent - (V + 0.5f) * Step;
		for (int32 U = 0; U < MapSize; ++U)
		{
			const float Y = -Extent + (U + 0.5f) * Step;
			const float H = Endless->HeightAt(X, Y);
			Heights[V * MapSize + U] = H;
			const float Up = V > 0 ? Heights[(V - 1) * MapSize + U] : H;
			const float Left = U > 0 ? Heights[V * MapSize + U - 1] : H;
			FLinearColor Colour;
			if (Endless->IsUnderWater(X, Y))
			{
				// Shallow water near the shores, deep blue out at sea.
				const float Deep = FMath::Clamp((Endless->WaterLevel - H) / 900.0f, 0.0f, 1.0f);
				Colour = FMath::Lerp(FLinearColor(0.42f, 0.70f, 0.72f), FLinearColor(0.12f, 0.32f, 0.48f), Deep);
			}
			else
			{
				Colour = RegionColour(Endless->RegionAt(X, Y));
				// Snow on the highest tops.
				Colour = FMath::Lerp(Colour, FLinearColor(0.95f, 0.95f, 0.97f), FMath::Clamp((H - 9000.0f) / 3000.0f, 0.0f, 1.0f));
				// Hills lit from the north-west, and thin contour lines every 15 m.
				const float Shade = FMath::Clamp(1.0f + 0.0009f * ((H - Up) + (H - Left)), 0.6f, 1.35f);
				Colour *= Shade;
				const float Band = 1500.0f;
				if (FMath::FloorToInt(H / Band) != FMath::FloorToInt(Up / Band) || FMath::FloorToInt(H / Band) != FMath::FloorToInt(Left / Band))
				{
					Colour *= 0.8f;
				}
			}
			// A storybook look: a little parchment in every colour.
			Colour = FMath::Lerp(Colour, Parchment, 0.18f);
			Pixels[V * MapSize + U] = Colour.ToFColor(true);
		}
	}
	if (NextRow < MapSize)
	{
		return;
	}
	MapTexture = UTexture2D::CreateTransient(MapSize, MapSize, PF_B8G8R8A8);
	if (!MapTexture)
	{
		return;
	}
	MapTexture->SRGB = true;
	MapTexture->Filter = TF_Bilinear;
	void* Data = MapTexture->GetPlatformData()->Mips[0].BulkData.Lock(LOCK_READ_WRITE);
	FMemory::Memcpy(Data, Pixels.GetData(), Pixels.Num() * sizeof(FColor));
	MapTexture->GetPlatformData()->Mips[0].BulkData.Unlock();
	MapTexture->UpdateResource();
	NextRow = MapSize + 1;
}

void UForestIsland::GetFoundPlaces(TArray<TPair<FVector, FString>>& Out) const
{
	// The journal keeps them (it saves every 30 s and on the way out).
	const AForestEndlessWorld* Endless = World.Get();
	const FString Slot = ForestSaves::Name(FString::Printf(TEXT("ForestJournal_%s"), *UGameplayStatics::GetCurrentLevelName(this, true)));
	if (!Endless || !UGameplayStatics::DoesSaveGameExist(Slot, 0))
	{
		return;
	}
	static TWeakObjectPtr<const UForestJournalSave> Cached;
	static double ReadAt = -100.0;
	if (!Cached.IsValid() || FPlatformTime::Seconds() - ReadAt > 10.0)
	{
		Cached = Cast<UForestJournalSave>(UGameplayStatics::LoadGameFromSlot(Slot, 0));
		ReadAt = FPlatformTime::Seconds();
	}
	if (const UForestJournalSave* Save = Cached.Get())
	{
		for (const FString& Key : Save->Places)
		{
			FString Name;
			FVector Where;
			if (Endless->ReadPlaceKey(Key, Name, Where))
			{
				Out.Emplace(Where, Name);
			}
		}
	}
}

FVector UForestIsland::GetPlayerSpot() const
{
	const APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
	return Player ? Player->GetActorLocation() : FVector::ZeroVector;
}

float UForestIsland::GetPlayerYaw() const
{
	const APlayerController* Controller = UGameplayStatics::GetPlayerController(this, 0);
	return Controller ? Controller->GetControlRotation().Yaw : 0.0f;
}

FString UForestIsland::GetTitle() const
{
	int32 Lit = 0;
	for (const FForestIslandCamp& Camp : Camps)
	{
		Lit += Camp.bFound ? 1 : 0;
	}
	return FOREST_PRINTF(TEXT("The island  -  campfires lit: %d / %d"), TEXT("L'île  -  feux de camp allumés : %d / %d"), Lit, Camps.Num());
}

FString UForestIsland::GetHint() const
{
	if (Camps.IsValidIndex(Chosen) && Camps[Chosen].bFound)
	{
		return FOREST_PRINTF(TEXT("[Left] [Right] Choose a lit campfire   [Enter] Go to the %s   [Tab] Close"),
			TEXT("[Gauche] [Droite] Choisir un feu allumé   [Entrée] Aller au %s   [Tab] Fermer"), *Camps[Chosen].Name);
	}
	return ForestLanguage::Pick(TEXT("Walk up to a cold campfire to light it; from the map you can then go back to it.   [Tab] Close"),
		TEXT("Approche-toi d'un feu éteint pour le rallumer ; depuis la carte tu pourras y revenir.   [Tab] Fermer"));
}

// --- Every frame ------------------------------------------------------------------

void UForestIsland::Tick(float DeltaSeconds)
{
	UWorld* InWorld = GetWorld();
	APlayerController* Controller = InWorld ? InWorld->GetFirstPlayerController() : nullptr;
	if (!Controller || !Controller->GetPawn())
	{
		return;
	}
	if (!bStarted)
	{
		// Only the endless world is an island.
		AForestEndlessWorld* Endless = AForestEndlessWorld::Get(InWorld);
		if (!Endless)
		{
			return;
		}
		Start(Endless);
	}
	EnsureOverlay();
	DrawMapRows(RowsPerFrame);
	ToastTime -= DeltaSeconds;
	if (Controller->IsMoveInputIgnored())
	{
		bOpen = false;
		return;
	}
	ReadKeys(Controller);
	WatchTimer -= DeltaSeconds;
	if (WatchTimer <= 0.0f)
	{
		WatchTimer = 0.5f;
		Watch(Controller->GetPawn());
	}
}

void UForestIsland::ReadKeys(APlayerController* Controller)
{
	if (Controller->WasInputKeyJustPressed(EKeys::F9))
	{
		Reset();
		return;
	}
	if (Controller->WasInputKeyJustPressed(EKeys::Tab))
	{
		bOpen = !bOpen;
		if (bOpen)
		{
			// One book open at a time.
			if (UForestJournal* Journal = UForestJournal::Get(this))
			{
				Journal->OpenPage(-1);
			}
			// Start on the lit campfire nearest to the player.
			Chosen = INDEX_NONE;
			float Best = BIG_NUMBER;
			const FVector Here = GetPlayerSpot();
			for (int32 Index = 0; Index < Camps.Num(); ++Index)
			{
				const float Distance = FVector::Dist2D(Here, Camps[Index].Where);
				if (Camps[Index].bFound && Distance < Best)
				{
					Best = Distance;
					Chosen = Index;
				}
			}
		}
	}
	if (!bOpen)
	{
		return;
	}
	const int32 Step = Controller->WasInputKeyJustPressed(EKeys::Right) ? 1 : Controller->WasInputKeyJustPressed(EKeys::Left) ? -1 : 0;
	if (Step != 0 && Camps.Num() > 0)
	{
		// The next lit campfire, round the island.
		int32 Index = Chosen == INDEX_NONE ? 0 : Chosen;
		for (int32 Tries = 0; Tries < Camps.Num(); ++Tries)
		{
			Index = (Index + Step + Camps.Num()) % Camps.Num();
			if (Camps[Index].bFound)
			{
				Chosen = Index;
				break;
			}
		}
	}
	if (Controller->WasInputKeyJustPressed(EKeys::Enter) && Camps.IsValidIndex(Chosen) && Camps[Chosen].bFound)
	{
		TravelTo(Camps[Chosen]);
	}
}

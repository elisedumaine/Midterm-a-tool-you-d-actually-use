#include "ForestHouse.h"
#include "ForestSaves.h"

#include "ForestStyle.h"
#include "ForestEndlessWorld.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/GameViewportClient.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "ForestBlocks.h"
#include "ForestCrafting.h"
#include "ForestGame.h"
#include "ForestGameManager.h"
#include "ForestHearth.h"
#include "ForestLanguage.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Styling/CoreStyle.h"
#include "UObject/ObjectKey.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
	using ForestCrafting::FCost;

	enum EKind : uint8 { Floor, Wall, Door, Window, StoneWall, LowWall, Roof, Upper, Stairs };

	struct FKindInfo
	{
		const TCHAR* English;
		const TCHAR* French;
		TArray<FCost> Cost;
	};

	const FKindInfo& Info(int32 Kind)
	{
		static const FKindInfo Kinds[UForestHouse::NumKinds] = {
			{TEXT("Floor"), TEXT("Sol"), {{ForestCrafting::Wood, 2}, {ForestCrafting::Stone, 2}}},
			{TEXT("Wall"), TEXT("Mur"), {{ForestCrafting::Wood, 3}}},
			{TEXT("Door"), TEXT("Porte"), {{ForestCrafting::Wood, 2}, {ForestCrafting::Plank, 2}}},
			{TEXT("Window"), TEXT("Fenêtre"), {{ForestCrafting::Wood, 2}, {ForestCrafting::Plank, 1}, {ForestCrafting::Resin, 1}}},
			{TEXT("Stone wall"), TEXT("Mur de pierre"), {{ForestCrafting::Stone, 4}}},
			{TEXT("Low wall"), TEXT("Muret"), {{ForestCrafting::Wood, 1}}},
			{TEXT("Roof"), TEXT("Toit"), {{ForestCrafting::Plank, 2}, {ForestCrafting::Fiber, 2}}},
			{TEXT("Upper floor"), TEXT("Étage"), {{ForestCrafting::Plank, 3}}},
			{TEXT("Stairs"), TEXT("Escalier"), {{ForestCrafting::Plank, 3}}},
		};
		return Kinds[FMath::Clamp(Kind, 0, UForestHouse::NumKinds - 1)];
	}

	bool IsWallKind(int32 Kind)
	{
		return Kind == Wall || Kind == Door || Kind == Window || Kind == StoneWall || Kind == LowWall;
	}

	FString CostText(const TArray<FCost>& Cost)
	{
		TArray<FString> Parts;
		for (const FCost& Part : Cost)
		{
			Parts.Add(ForestCrafting::ItemName(Part.Item, Part.Amount));
		}
		return FString::Join(Parts, TEXT(" + "));
	}

	const TCHAR* KitFolder = TEXT("/Game/WorldBuilder/Imported/FantasyTown/House/");

	UStaticMesh* KitMesh(const TCHAR* Name)
	{
		return LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("%s%s.%s"), KitFolder, Name, Name));
	}

	/** The kit's main mesh for a kind of piece. */
	const TCHAR* MeshName(int32 Kind)
	{
		switch (Kind)
		{
		case Floor: case Upper: return TEXT("planks");
		case Wall: return TEXT("wall-wood");
		case Door: return TEXT("wall-wood-doorway-square");
		case Window: return TEXT("wall-wood-window-shutters");
		case StoneWall: return TEXT("wall");
		case LowWall: return TEXT("wall-wood-half");
		case Roof: return TEXT("roof-gable");
		default: return TEXT("stairs-wood");
		}
	}

	/** The kit is 1 m to a cell; the game's cells are 3 m. */
	constexpr float KitScale = 3.0f;
	constexpr float FloorThickness = 18.0f;
	constexpr float Reach = 900.0f;
	constexpr float HouseRange = 1500.0f;
	constexpr float DoorRange = 260.0f;
	/** The stairs start a little before their cell, so the ramp stays walkable (under 44 degrees). */
	constexpr float StairsFoot = 185.0f;

	FTransform MainTransform(int32 Kind)
	{
		const FVector Scale(KitScale);
		if (Kind == Floor || Kind == Upper)
		{
			return FTransform(FRotator::ZeroRotator, FVector(0.0f, 0.0f, -FloorThickness), Scale);
		}
		if (Kind == Roof)
		{
			return FTransform(FRotator::ZeroRotator, FVector(0.0f, 0.0f, UForestHouse::LevelHeight), Scale);
		}
		if (Kind == Stairs)
		{
			return FTransform(FRotator::ZeroRotator, FVector::ZeroVector, FVector(KitScale, 4.0f, KitScale));
		}
		return FTransform(FRotator::ZeroRotator, FVector::ZeroVector, Scale);
	}

	const FLinearColor Cream(0.97f, 0.95f, 0.88f, 1.0f);
	const FLinearColor Dim(0.62f, 0.62f, 0.58f, 1.0f);
	const FLinearColor Gold(0.98f, 0.80f, 0.42f, 1.0f);
	const FLinearColor Warn(1.0f, 0.55f, 0.45f, 1.0f);

	/** The piece bar at the bottom, while the house mode is on. */
	class SForestHouseOverlay : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SForestHouseOverlay) {}
			SLATE_ARGUMENT(TWeakObjectPtr<UForestHouse>, House)
		SLATE_END_ARGS()

		void Construct(const FArguments& Args)
		{
			TWeakObjectPtr<UForestHouse> Weak = Args._House;
			TSharedRef<SHorizontalBox> Bar = SNew(SHorizontalBox);
			for (int32 Kind = 0; Kind < UForestHouse::NumKinds; ++Kind)
			{
				Bar->AddSlot()
					.AutoWidth()
					.Padding(3.0f, 0.0f)
					[
						SNew(SBox)
						.WidthOverride(112.0f)
						[
							SNew(SBorder)
							.BorderImage_Lambda([Weak, Kind]()
							{
								return Weak.IsValid() && Weak->GetSelected() == Kind ? ForestStyle::CardSelected() : ForestStyle::Panel();
							})
							.Padding(FMargin(7.0f, 6.0f))
							[
								SNew(SVerticalBox)
								+ SVerticalBox::Slot().AutoHeight()
								[
									SNew(STextBlock)
									.Font(FCoreStyle::GetDefaultFontStyle("Bold", 11))
									.Text_Lambda([Weak, Kind]() { return FText::FromString(Weak.IsValid() ? FString::Printf(TEXT("%d  %s"), Kind + 1, *Weak->KindName(Kind)) : FString()); })
									.ColorAndOpacity_Lambda([Weak, Kind]() { return FSlateColor(Weak.IsValid() && Weak->CanAfford(Kind) ? Cream : Dim); })
								]
								+ SVerticalBox::Slot().AutoHeight()
								[
									SNew(STextBlock)
									.Font(FCoreStyle::GetDefaultFontStyle("Regular", 9))
									.AutoWrapText(true)
									.Text_Lambda([Weak, Kind]() { return FText::FromString(Weak.IsValid() ? Weak->KindCost(Kind) : FString()); })
									.ColorAndOpacity(Dim)
								]
							]
						]
					];
			}

			ChildSlot
			[
				SNew(SOverlay)
				.Visibility(EVisibility::HitTestInvisible)
				+ SOverlay::Slot()
				.HAlign(HAlign_Center)
				.VAlign(VAlign_Bottom)
				.Padding(FMargin(0.0f, 0.0f, 0.0f, 210.0f))
				[
					SNew(SVerticalBox)
					.Visibility_Lambda([Weak]() { return Weak.IsValid() && Weak->ShowsHud() && Weak->IsHouseMode() ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
					+ SVerticalBox::Slot()
					.AutoHeight()
					.HAlign(HAlign_Center)
					.Padding(0.0f, 0.0f, 0.0f, 4.0f)
					[
						SNew(SBorder)
						.BorderImage(ForestStyle::Badge())
						.Padding(FMargin(16.0f, 6.0f))
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.0f, 0.0f, 16.0f, 0.0f))
							[
								SNew(STextBlock)
								.Font(ForestStyle::TitleFont(13))
								.ColorAndOpacity(Gold)
								.Text_Lambda([]() { return FText::FromString(ForestLanguage::Pick(TEXT("HOUSE"), TEXT("MAISON"))); })
							]
							+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
							[
								ForestStyle::Hints([]()
								{
									return TArray<FString>{
										ForestLanguage::Pick(TEXT("Left click"), TEXT("Clic gauche")), ForestLanguage::Pick(TEXT("Place"), TEXT("Poser")),
										ForestLanguage::Pick(TEXT("Right click"), TEXT("Clic droit")), ForestLanguage::Pick(TEXT("Take back"), TEXT("Reprendre")),
										TEXT("R"), ForestLanguage::Pick(TEXT("Turn"), TEXT("Tourner")),
										ForestLanguage::Pick(TEXT("Wheel|1-9"), TEXT("Molette|1-9")), ForestLanguage::Pick(TEXT("Choose"), TEXT("Choisir")),
										TEXT("M"), ForestLanguage::Pick(TEXT("Done"), TEXT("Fini"))};
								})
							]
						]
					]
					+ SVerticalBox::Slot()
					.AutoHeight()
					.HAlign(HAlign_Center)
					.Padding(0.0f, 0.0f, 0.0f, 6.0f)
					[
						SNew(STextBlock)
						.Font(FCoreStyle::GetDefaultFontStyle("Bold", 12))
						.ColorAndOpacity(Warn)
						.ShadowOffset(FVector2D(0.0f, 1.5f))
						.Text_Lambda([Weak]() { return FText::FromString(Weak.IsValid() ? Weak->HintLine() : FString()); })
					]
					+ SVerticalBox::Slot()
					.AutoHeight()
					.HAlign(HAlign_Center)
					[
						Bar
					]
				]
			];
		}
	};

	FAutoConsoleCommandWithWorld GCabinCommand(
		TEXT("Forest.Cabin"),
		TEXT("Builds a small cabin of house pieces in front of the player (a home)"),
		FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
		{
			if (UForestHouse* House = UForestHouse::Get(World))
			{
				House->BuildDemoCabin();
			}
		}));
}

// --- Life of the subsystem ------------------------------------------------------

bool UForestHouse::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UForestHouse::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UForestHouse, STATGROUP_Tickables);
}

UForestHouse* UForestHouse::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UForestHouse>() : nullptr;
}

void UForestHouse::Deinitialize()
{
	if (bDirty)
	{
		SaveHouses();
	}
	if (Overlay.IsValid() && Viewport.IsValid())
	{
		Viewport->RemoveViewportWidgetContent(Overlay.ToSharedRef());
	}
	Overlay.Reset();
	Super::Deinitialize();
}

bool UForestHouse::ShowsHud() const
{
	const UWorld* World = GetWorld();
	const APlayerController* Controller = World ? World->GetFirstPlayerController() : nullptr;
	return bStarted && Controller && !Controller->IsMoveInputIgnored();
}

void UForestHouse::Say(const FString& Text, float Seconds) const
{
	if (AForestGameManager* Manager = AForestGameManager::Get(GetWorld()))
	{
		Manager->ShowMessage(FText::FromString(Text), Seconds);
	}
}

void UForestHouse::Start()
{
	UWorld* World = GetWorld();
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	Holder = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Params);
	USceneComponent* Root = NewObject<USceneComponent>(Holder, TEXT("Root"));
	Root->SetMobility(EComponentMobility::Movable);
	Holder->SetRootComponent(Root);
	Root->RegisterComponent();

	if (UMaterialInterface* Kit = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/WorldBuilder/Materials/M_IWB_HouseKit.M_IWB_HouseKit")))
	{
		KitMaterial = UMaterialInstanceDynamic::Create(Kit, Holder);
	}

	auto MakeGhost = [this, Root]()
	{
		UStaticMeshComponent* Mesh = NewObject<UStaticMeshComponent>(Holder);
		Mesh->SetMobility(EComponentMobility::Movable);
		Mesh->SetupAttachment(Root);
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetCastShadow(false);
		Mesh->SetVisibility(false);
		Mesh->RegisterComponent();
		return Mesh;
	};
	Ghost = MakeGhost();
	GhostExtra = MakeGhost();
	if (UMaterialInterface* Glow = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/WorldBuilder/Materials/M_IWB_Glow.M_IWB_Glow")))
	{
		GhostMaterial = UMaterialInstanceDynamic::Create(Glow, Holder);
		GhostMaterial->SetScalarParameterValue(TEXT("Glow"), 0.6f);
	}

	LoadHouses();
	bStarted = true;
	UE_LOG(LogForestGame, Log, TEXT("House: %d houses, %d pieces loaded."), Houses.Num(), NumPieces());
}

void UForestHouse::EnsureOverlay()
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
	Overlay = SNew(SForestHouseOverlay).House(this);
	Client->AddViewportWidgetContent(Overlay.ToSharedRef(), 6);
	Viewport = Client;
}

int32 UForestHouse::NumPieces() const
{
	int32 Count = 0;
	for (const FHouse& House : Houses)
	{
		Count += House.Pieces.Num();
	}
	return Count;
}

void UForestHouse::Tick(float DeltaSeconds)
{
	UWorld* World = GetWorld();
	APlayerController* Controller = World ? World->GetFirstPlayerController() : nullptr;
	APawn* Player = Controller ? Controller->GetPawn() : nullptr;
	if (!Player)
	{
		return;
	}
	if (!bStarted)
	{
		Start();
	}
	EnsureOverlay();
	UpdateDoors(DeltaSeconds, Player->GetActorLocation());

	if (bDirty)
	{
		SaveTimer += DeltaSeconds;
		if (SaveTimer > 2.0f)
		{
			SaveHouses();
		}
	}
	CheckTimer -= DeltaSeconds;
	if (CheckTimer <= 0.0f)
	{
		CheckTimer = 0.25f;
		bPlayerHome = IsHome(Player->GetActorLocation());
	}

	if (Controller->IsMoveInputIgnored())
	{
		Ghost->SetVisibility(false);
		GhostExtra->SetVisibility(false);
		return;
	}
	// Another menu took the keys: the house mode steps aside.
	const AForestGameManager* Manager = AForestGameManager::Get(World);
	const UForestBlocks* Blocks = UForestBlocks::Get(World);
	const UForestHearth* Hearth = UForestHearth::Get(World);
	if ((Manager && (Manager->IsBuildMenuOpen() || Manager->IsPlacing())) || (Blocks && (Blocks->IsBlockMode() || Blocks->IsCraftMenuOpen()))
		|| (Hearth && Hearth->IsCookMenuOpen()))
	{
		bHouseMode = false;
	}
	ReadKeys(Controller, Player);
	UpdateAim(Controller, Player);
}

void UForestHouse::SetHouseMode(bool bOn)
{
	bHouseMode = bOn;
	if (bOn)
	{
		if (UForestBlocks* Blocks = UForestBlocks::Get(GetWorld()))
		{
			Blocks->SetBlockMode(false);
		}
		AForestGameManager* Manager = AForestGameManager::Get(GetWorld());
		if (Manager && (Manager->IsBuildMenuOpen() || Manager->IsPlacing()))
		{
			Manager->ToggleBuildMenu();
		}
	}
}

// --- Keys ---------------------------------------------------------------------------

void UForestHouse::ReadKeys(APlayerController* Controller, APawn* Player)
{
	auto Pressed = [Controller](const FKey& Key) { return Controller->WasInputKeyJustPressed(Key); };
	if (Pressed(EKeys::F9))
	{
		ResetHouses();
		return;
	}
	if (Pressed(EKeys::M))
	{
		SetHouseMode(!bHouseMode);
		if (bHouseMode && Houses.IsEmpty())
		{
			Say(ForestLanguage::Pick(TEXT("Build a real house, piece by piece. Start with a floor on the ground, then walls, a door and a roof."),
				TEXT("Construis une vraie maison, pièce par pièce. Commence par un sol, puis des murs, une porte et un toit.")), 6.0f);
		}
		return;
	}
	if (!bHouseMode)
	{
		return;
	}
	static const FKey Numbers[] = {EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four, EKeys::Five, EKeys::Six, EKeys::Seven, EKeys::Eight, EKeys::Nine};
	for (int32 Index = 0; Index < NumKinds; ++Index)
	{
		if (Pressed(Numbers[Index]))
		{
			Selected = Index;
		}
	}
	if (Pressed(EKeys::MouseScrollUp))
	{
		Selected = (Selected + NumKinds - 1) % NumKinds;
	}
	if (Pressed(EKeys::MouseScrollDown))
	{
		Selected = (Selected + 1) % NumKinds;
	}
	if (Pressed(EKeys::R))
	{
		Turn = (Turn + 1) % 4;
	}
	if (Pressed(EKeys::LeftMouseButton))
	{
		Place();
	}
	if (Pressed(EKeys::RightMouseButton))
	{
		TakeBack();
	}
}

// --- The grid -----------------------------------------------------------------------

FVector UForestHouse::CellBase(const FHouse& House, const FIntVector& Cell) const
{
	return House.Origin + FVector(Cell.X * CellSize, Cell.Y * CellSize, Cell.Z * LevelHeight);
}

FIntVector UForestHouse::CellAt(const FHouse& House, const FVector& Where) const
{
	const FVector Local = Where - House.Origin;
	return FIntVector(FMath::RoundToInt(Local.X / CellSize), FMath::RoundToInt(Local.Y / CellSize), FMath::FloorToInt((Local.Z + 40.0f) / LevelHeight));
}

UForestHouse::FPieceKey UForestHouse::EdgeKey(const FIntVector& Cell, int32 Side)
{
	switch (Side & 3)
	{
	case 0: return FPieceKey{Cell, ESlot::EdgeX};
	case 1: return FPieceKey{Cell, ESlot::EdgeY};
	case 2: return FPieceKey{Cell - FIntVector(1, 0, 0), ESlot::EdgeX};
	default: return FPieceKey{Cell - FIntVector(0, 1, 0), ESlot::EdgeY};
	}
}

bool UForestHouse::HasWall(const FHouse& House, const FIntVector& Cell, int32 Side) const
{
	const FPiece* Piece = House.Pieces.Find(EdgeKey(Cell, Side));
	// A low wall is a railing: it does not close a room.
	return Piece && Piece->Kind != LowWall;
}

bool UForestHouse::IsCovered(const FHouse& House, const FIntVector& Cell) const
{
	return Has(House, Cell, ESlot::Roof) || Has(House, Cell + FIntVector(0, 0, 1), ESlot::Floor) || Has(House, Cell, ESlot::Stairs);
}

int32 UForestHouse::NearestHouse(const FVector& Where, float Range) const
{
	int32 Best = INDEX_NONE;
	float BestDistance = Range;
	for (int32 Index = 0; Index < Houses.Num(); ++Index)
	{
		for (const TPair<FPieceKey, FPiece>& Piece : Houses[Index].Pieces)
		{
			const FVector Spot = CellBase(Houses[Index], Piece.Key.Cell);
			const float Distance = FVector::Dist2D(Spot, Where);
			if (Distance < BestDistance && FMath::Abs(Spot.Z - Where.Z) < 900.0f)
			{
				BestDistance = Distance;
				Best = Index;
			}
		}
	}
	return Best;
}

float UForestHouse::GroundZ(const FVector& Where, bool& bFound) const
{
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(ForestHouseGround), false, Holder);
	if (const APawn* Player = UGameplayStatics::GetPlayerPawn(GetWorld(), 0))
	{
		Params.AddIgnoredActor(Player);
	}
	bFound = GetWorld()->LineTraceSingleByObjectType(Hit, Where + FVector(0.0f, 0.0f, 600.0f), Where - FVector(0.0f, 0.0f, 1200.0f),
		FCollisionObjectQueryParams(ECC_WorldStatic), Params);
	return bFound ? Hit.ImpactPoint.Z : Where.Z;
}

// --- Home -------------------------------------------------------------------------

bool UForestHouse::IsHome(const FVector& Where) const
{
	for (const FHouse& House : Houses)
	{
		const FIntVector Start = CellAt(House, Where - FVector(0.0f, 0.0f, 60.0f));
		if (!Has(House, Start, ESlot::Floor) && !Has(House, Start, ESlot::Stairs))
		{
			continue;
		}
		// Walk the room from the player's cell: every way out must be a wall, every cell must have something above it.
		TArray<FIntVector> Open = {Start};
		TSet<FIntVector> Seen = {Start};
		bool bClosed = true;
		while (Open.Num() > 0 && bClosed)
		{
			const FIntVector Cell = Open.Pop();
			if (!IsCovered(House, Cell) || Seen.Num() > 30)
			{
				bClosed = false;
				break;
			}
			static const FIntVector Steps[] = {FIntVector(1, 0, 0), FIntVector(0, 1, 0), FIntVector(-1, 0, 0), FIntVector(0, -1, 0)};
			for (int32 Side = 0; Side < 4; ++Side)
			{
				if (HasWall(House, Cell, Side))
				{
					continue;
				}
				const FIntVector Next = Cell + Steps[Side];
				if (!Has(House, Next, ESlot::Floor) && !Has(House, Next, ESlot::Stairs))
				{
					bClosed = false;
					break;
				}
				if (!Seen.Contains(Next))
				{
					Seen.Add(Next);
					Open.Add(Next);
				}
			}
		}
		if (bClosed)
		{
			return true;
		}
	}
	return false;
}

void UForestHouse::RebuildSpots()
{
	RoofSpots.Reset();
	for (const FHouse& House : Houses)
	{
		for (const TPair<FPieceKey, FPiece>& Piece : House.Pieces)
		{
			if (Piece.Key.Slot == ESlot::Floor && Has(House, Piece.Key.Cell, ESlot::Floor) && IsCovered(House, Piece.Key.Cell) && !Has(House, Piece.Key.Cell, ESlot::Stairs))
			{
				RoofSpots.Add(CellBase(House, Piece.Key.Cell) + FVector(0.0f, 0.0f, 60.0f));
			}
		}
	}
}

// --- Aiming -----------------------------------------------------------------------

bool UForestHouse::FindTarget(APlayerController* Controller, APawn* Player, FTarget& Out, FPieceKey* OutAimedPiece, int32* OutAimedHouse) const
{
	Out = FTarget();
	FVector Eye;
	FRotator View;
	Controller->GetPlayerViewPoint(Eye, View);
	const float CameraToPlayer = FVector::Dist(Eye, Player->GetActorLocation());
	const FVector End = Eye + View.Vector() * (CameraToPlayer + Reach);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(ForestHouse), false, Player);
	FHitResult Hit;
	if (!GetWorld()->LineTraceSingleByChannel(Hit, Eye, End, ECC_Visibility, Params))
	{
		return false;
	}
	if (FVector::Dist(Hit.ImpactPoint, Player->GetActorLocation()) > Reach)
	{
		return false;
	}

	const int32 Kind = Selected;
	const TPair<int32, FPieceKey>* Owner = Hit.GetComponent() ? PartOwners.Find(TObjectKey<UPrimitiveComponent>(Hit.GetComponent())) : nullptr;
	if (Owner && OutAimedPiece && OutAimedHouse)
	{
		*OutAimedHouse = Owner->Key;
		*OutAimedPiece = Owner->Value;
	}

	// Which house, and which cell of it.
	FIntVector Cell;
	if (Owner)
	{
		Out.House = Owner->Key;
		const FHouse& House = Houses[Out.House];
		const FPieceKey& Piece = Owner->Value;
		Cell = Piece.Cell;
		if (Piece.Slot == ESlot::EdgeX || Piece.Slot == ESlot::EdgeY)
		{
			// The side of the wall the player is on.
			Cell = CellAt(House, Hit.ImpactPoint + Hit.ImpactNormal * 40.0f);
			Cell.Z = Piece.Cell.Z;
		}
		else if (Piece.Slot == ESlot::Floor && Kind == Floor && FMath::Abs(Hit.ImpactNormal.Z) < 0.5f)
		{
			// The side of a foundation: the next cell over.
			Cell = CellAt(House, Hit.ImpactPoint + Hit.ImpactNormal * 60.0f);
			Cell.Z = Piece.Cell.Z;
		}
	}
	else
	{
		Out.House = NearestHouse(Hit.ImpactPoint, HouseRange);
		if (Out.House == INDEX_NONE)
		{
			if (Kind != Floor)
			{
				Out.Why = ForestLanguage::Pick(TEXT("Start with a floor (1) on the ground."), TEXT("Commence par un sol (1) sur le terrain."));
				return true;
			}
			// A new house: its grid starts here, a little above the ground.
			Out.NewOrigin = Hit.ImpactPoint + FVector(0.0f, 0.0f, 25.0f);
			Cell = FIntVector::ZeroValue;
		}
		else
		{
			Cell = CellAt(Houses[Out.House], Hit.ImpactPoint);
			Cell.Z = FMath::Max(0, Cell.Z);
		}
	}

	const FHouse* House = Out.House != INDEX_NONE ? &Houses[Out.House] : nullptr;
	auto HasHere = [House](const FIntVector& At, ESlot Slot) { return House && House->Pieces.Contains(FPieceKey{At, Slot}); };
	const FVector Base = House ? CellBase(*House, Cell) : Out.NewOrigin;
	Out.Dir = Turn;

	switch (Kind)
	{
	case Floor:
	{
		if (House)
		{
			Cell.Z = 0;
		}
		Out.Key = FPieceKey{Cell, ESlot::Floor};
		if (HasHere(Cell, ESlot::Floor))
		{
			Out.Why = ForestLanguage::Pick(TEXT("There is a floor here already."), TEXT("Il y a déjà un sol ici."));
			return true;
		}
		bool bGround = false;
		const FVector At = House ? CellBase(*House, Cell) : Out.NewOrigin;
		const float Ground = GroundZ(At, bGround);
		if (!bGround || Ground > At.Z + 60.0f || Ground < At.Z - 550.0f)
		{
			Out.Why = ForestLanguage::Pick(TEXT("The ground is too steep here."), TEXT("Le terrain est trop en pente ici."));
			return true;
		}
		break;
	}
	case Upper:
	{
		Out.Key = FPieceKey{Cell + FIntVector(0, 0, 1), ESlot::Floor};
		if (!House || !HasHere(Cell, ESlot::Floor))
		{
			Out.Why = ForestLanguage::Pick(TEXT("Aim at a floor: the upper floor goes above it."), TEXT("Vise un sol : l'étage se pose au-dessus."));
			return true;
		}
		if (HasHere(Out.Key.Cell, ESlot::Floor) || HasHere(Cell, ESlot::Roof) || HasHere(Cell, ESlot::Stairs))
		{
			Out.Why = ForestLanguage::Pick(TEXT("Something is already above this floor."), TEXT("Il y a déjà quelque chose au-dessus."));
			return true;
		}
		bool bHeld = false;
		for (int32 Side = 0; Side < 4 && !bHeld; ++Side)
		{
			bHeld = HasHere(EdgeKey(Cell, Side).Cell, EdgeKey(Cell, Side).Slot);
		}
		static const FIntVector Steps[] = {FIntVector(1, 0, 0), FIntVector(0, 1, 0), FIntVector(-1, 0, 0), FIntVector(0, -1, 0)};
		for (const FIntVector& Step : Steps)
		{
			bHeld |= HasHere(Out.Key.Cell + Step, ESlot::Floor);
		}
		if (!bHeld)
		{
			Out.Why = ForestLanguage::Pick(TEXT("An upper floor needs a wall under it, or another floor beside it."), TEXT("Un étage a besoin d'un mur dessous, ou d'un autre étage à côté."));
			return true;
		}
		break;
	}
	case Roof:
	case Stairs:
	{
		Out.Key = FPieceKey{Cell, Kind == Roof ? ESlot::Roof : ESlot::Stairs};
		if (!House || !HasHere(Cell, ESlot::Floor))
		{
			Out.Why = ForestLanguage::Pick(TEXT("Aim at a floor."), TEXT("Vise un sol."));
			return true;
		}
		if (HasHere(Cell, ESlot::Roof) || HasHere(Cell, ESlot::Stairs) || HasHere(Cell + FIntVector(0, 0, 1), ESlot::Floor))
		{
			Out.Why = ForestLanguage::Pick(TEXT("Something is already above this floor."), TEXT("Il y a déjà quelque chose au-dessus."));
			return true;
		}
		if (Kind == Roof)
		{
			Out.Dir = Turn & 1;
		}
		break;
	}
	default:
	{
		// A wall: on the edge of the cell nearest to where the player aims.
		if (!House)
		{
			return true;
		}
		const FVector Local = Hit.ImpactPoint - Base;
		const int32 Side = FMath::Abs(Local.X) > FMath::Abs(Local.Y) ? (Local.X > 0.0f ? 0 : 2) : (Local.Y > 0.0f ? 1 : 3);
		Out.Key = EdgeKey(Cell, Side);
		Out.Dir = Side;
		static const FIntVector Steps[] = {FIntVector(1, 0, 0), FIntVector(0, 1, 0), FIntVector(-1, 0, 0), FIntVector(0, -1, 0)};
		if (!HasHere(Cell, ESlot::Floor) && !HasHere(Cell + Steps[Side], ESlot::Floor))
		{
			Out.Why = ForestLanguage::Pick(TEXT("Walls stand on the edge of a floor."), TEXT("Les murs se posent au bord d'un sol."));
			return true;
		}
		if (HasHere(Out.Key.Cell, Out.Key.Slot))
		{
			Out.Why = ForestLanguage::Pick(TEXT("There is a wall here already (right click takes it back)."), TEXT("Il y a déjà un mur ici (clic droit pour le reprendre)."));
			return true;
		}
		break;
	}
	}

	if (!CanAfford(Kind))
	{
		Out.Why = FOREST_PRINTF(TEXT("You need %s."), TEXT("Il te faut %s."), *KindCost(Kind));
		return true;
	}
	// Never build inside the player.
	if (const ACharacter* Character = Cast<ACharacter>(Player))
	{
		const FBox Body = Character->GetCapsuleComponent()->Bounds.GetBox().ExpandBy(-6.0f);
		const FVector PieceBase = House ? CellBase(*House, Out.Key.Cell) : Out.NewOrigin;
		FBox Piece;
		if (IsWallKind(Kind))
		{
			const FVector Edge = PieceBase + (Out.Key.Slot == ESlot::EdgeX ? FVector(CellSize * 0.5f, 0.0f, 0.0f) : FVector(0.0f, CellSize * 0.5f, 0.0f));
			const FVector Extent = Out.Key.Slot == ESlot::EdgeX ? FVector(20.0f, CellSize * 0.5f, 0.0f) : FVector(CellSize * 0.5f, 20.0f, 0.0f);
			Piece = FBox(Edge - Extent, Edge + Extent + FVector(0.0f, 0.0f, LevelHeight));
		}
		else if (Kind == Floor || Kind == Upper)
		{
			Piece = FBox(PieceBase - FVector(CellSize * 0.5f, CellSize * 0.5f, 200.0f), PieceBase + FVector(CellSize * 0.5f, CellSize * 0.5f, 0.0f));
		}
		if (Piece.IsValid && Kind != Door && Body.Intersect(Piece))
		{
			Out.Why = ForestLanguage::Pick(TEXT("Step aside: you are standing in the way."), TEXT("Pousse-toi : tu es dans le passage."));
			return true;
		}
	}
	Out.bValid = true;
	return true;
}

void UForestHouse::UpdateAim(APlayerController* Controller, APawn* Player)
{
	bHasAimedPiece = false;
	if (!bHouseMode)
	{
		Aim = FTarget();
		Ghost->SetVisibility(false);
		GhostExtra->SetVisibility(false);
		return;
	}
	AimedHouse = INDEX_NONE;
	const bool bAny = FindTarget(Controller, Player, Aim, &AimedPiece, &AimedHouse);
	bHasAimedPiece = AimedHouse != INDEX_NONE;
	if (!bAny || (Aim.House == INDEX_NONE && Aim.NewOrigin.IsZero()))
	{
		Ghost->SetVisibility(false);
		GhostExtra->SetVisibility(false);
		return;
	}
	ShowGhost(Aim);
}

void UForestHouse::ShowGhost(const FTarget& Target)
{
	const FVector Base = Target.House != INDEX_NONE ? CellBase(Houses[Target.House], Target.Key.Cell) : Target.NewOrigin;
	const int32 Kind = Selected;
	float Yaw = 0.0f;
	if (IsWallKind(Kind))
	{
		Yaw = Target.Key.Slot == ESlot::EdgeY ? 90.0f : 0.0f;
	}
	else if (Kind == Roof || Kind == Stairs)
	{
		Yaw = Target.Dir * 90.0f;
	}
	const FTransform Turned(FRotator(0.0f, Yaw, 0.0f), Base);
	Ghost->SetStaticMesh(KitMesh(MeshName(Kind)));
	Ghost->SetWorldTransform(MainTransform(Kind) * Turned);
	for (int32 Slot = 0; Slot < Ghost->GetNumMaterials(); ++Slot)
	{
		Ghost->SetMaterial(Slot, GhostMaterial);
	}
	Ghost->SetVisibility(true);
	GhostExtra->SetVisibility(false);
	if (GhostMaterial)
	{
		GhostMaterial->SetVectorParameterValue(TEXT("Tint"), Target.bValid ? FLinearColor(0.25f, 1.0f, 0.45f) : FLinearColor(1.0f, 0.18f, 0.12f));
	}
}

FString UForestHouse::HintLine() const
{
	if (!bHouseMode)
	{
		return FString();
	}
	if (!Aim.Why.IsEmpty())
	{
		return Aim.Why;
	}
	if (bPlayerHome)
	{
		return ForestLanguage::Pick(TEXT("This room is a home: closed and under a roof."), TEXT("Cette pièce est une maison : fermée et sous un toit."));
	}
	return FString();
}

// --- Placing and taking back ---------------------------------------------------------

void UForestHouse::Place()
{
	AForestGameManager* Manager = AForestGameManager::Get(GetWorld());
	if (!Manager)
	{
		return;
	}
	if (!Aim.bValid)
	{
		if (!Aim.Why.IsEmpty())
		{
			const bool bPlanks = Info(Selected).Cost.ContainsByPredicate([](const FCost& Cost) { return Cost.Item == ForestCrafting::Plank; });
			Say(Aim.Why + (bPlanks && !CanAfford(Selected) ? ForestLanguage::Pick(TEXT(" Cut planks at a workbench (T)."), TEXT(" Fais des planches à l'établi (T).")) : TEXT("")), 3.0f);
		}
		return;
	}
	for (const FCost& Part : Info(Selected).Cost)
	{
		Manager->AddItem(Part.Item, -Part.Amount);
	}
	int32 HouseIndex = Aim.House;
	if (HouseIndex == INDEX_NONE)
	{
		FHouse& House = Houses.AddDefaulted_GetRef();
		House.Origin = Aim.NewOrigin;
		HouseIndex = Houses.Num() - 1;
	}
	const bool bWasHome = bPlayerHome;
	AddPiece(HouseIndex, Aim.Key, uint8(Selected), Aim.Dir);
	RebuildSpots();
	bDirty = true;
	SaveTimer = 0.0f;
	CheckTimer = 0.0f;
	if (APawn* Player = UGameplayStatics::GetPlayerPawn(GetWorld(), 0))
	{
		bPlayerHome = IsHome(Player->GetActorLocation());
		if (bPlayerHome && !bWasHome)
		{
			Say(ForestLanguage::Pick(TEXT("Your house is closed and roofed: it is a home now. The night cannot get in."),
				TEXT("Ta maison est fermée et couverte : c'est un vrai chez-toi. La nuit ne peut plus entrer.")), 4.5f);
		}
	}
}

void UForestHouse::TakeBack()
{
	AForestGameManager* Manager = AForestGameManager::Get(GetWorld());
	if (!Manager || !bHasAimedPiece || !Houses.IsValidIndex(AimedHouse))
	{
		return;
	}
	FHouse& House = Houses[AimedHouse];
	FPiece* Piece = House.Pieces.Find(AimedPiece);
	if (!Piece)
	{
		return;
	}
	// A floor holding something up stays.
	if (AimedPiece.Slot == ESlot::Floor)
	{
		const FIntVector Cell = AimedPiece.Cell;
		bool bHolds = Has(House, Cell, ESlot::Roof) || Has(House, Cell, ESlot::Stairs);
		for (int32 Side = 0; Side < 4 && !bHolds; ++Side)
		{
			static const FIntVector Steps[] = {FIntVector(1, 0, 0), FIntVector(0, 1, 0), FIntVector(-1, 0, 0), FIntVector(0, -1, 0)};
			const FPieceKey Edge = EdgeKey(Cell, Side);
			bHolds = Has(House, Edge.Cell, Edge.Slot) && !Has(House, Cell + Steps[Side], ESlot::Floor);
		}
		if (bHolds)
		{
			Say(ForestLanguage::Pick(TEXT("Something stands on this floor: take it away first."), TEXT("Quelque chose tient sur ce sol : enlève-le d'abord.")), 3.0f);
			return;
		}
	}
	for (const FCost& Part : Info(Piece->Kind).Cost)
	{
		Manager->AddItem(Part.Item, Part.Amount);
	}
	ClearParts(*Piece);
	House.Pieces.Remove(AimedPiece);
	if (House.Pieces.IsEmpty())
	{
		Houses.RemoveAt(AimedHouse);
		// The house numbers moved: the collision boxes must learn their new owners.
		PartOwners.Reset();
		for (int32 Index = 0; Index < Houses.Num(); ++Index)
		{
			for (TPair<FPieceKey, FPiece>& Each : Houses[Index].Pieces)
			{
				for (const TWeakObjectPtr<UPrimitiveComponent>& Part : Each.Value.Parts)
				{
					if (Part.IsValid())
					{
						PartOwners.Add(TObjectKey<UPrimitiveComponent>(Part.Get()), TPair<int32, FPieceKey>(Index, Each.Key));
					}
				}
			}
		}
	}
	bHasAimedPiece = false;
	RebuildSpots();
	bDirty = true;
	SaveTimer = 0.0f;
	CheckTimer = 0.0f;
}

void UForestHouse::AddPiece(int32 HouseIndex, const FPieceKey& Key, uint8 Kind, uint8 Dir)
{
	FHouse& House = Houses[HouseIndex];
	FPiece& Piece = House.Pieces.FindOrAdd(Key);
	ClearParts(Piece);
	Piece.Kind = Kind;
	Piece.Dir = Dir;
	BuildParts(HouseIndex, Key, Piece);
}

void UForestHouse::ClearParts(FPiece& Piece)
{
	for (const TWeakObjectPtr<UPrimitiveComponent>& Part : Piece.Parts)
	{
		if (Part.IsValid())
		{
			PartOwners.Remove(TObjectKey<UPrimitiveComponent>(Part.Get()));
			Part->DestroyComponent();
		}
	}
	Piece.Parts.Reset();
	if (Piece.Leaf.IsValid())
	{
		Piece.Leaf->DestroyComponent();
	}
	Piece.Leaf.Reset();
}

void UForestHouse::BuildParts(int32 HouseIndex, const FPieceKey& Key, FPiece& Piece)
{
	const FHouse& House = Houses[HouseIndex];
	const FVector Base = CellBase(House, Key.Cell);
	const int32 Kind = Piece.Kind;
	float Yaw = 0.0f;
	if (IsWallKind(Kind))
	{
		Yaw = Key.Slot == ESlot::EdgeY ? 90.0f : 0.0f;
	}
	else if (Kind == Roof || Kind == Stairs)
	{
		Yaw = Piece.Dir * 90.0f;
	}
	const FTransform Turned(FRotator(0.0f, Yaw, 0.0f), Base);
	USceneComponent* Root = Holder->GetRootComponent();

	auto AddMesh = [this, Root, &Piece](UStaticMesh* Mesh, const FTransform& World, UMaterialInterface* Material)
	{
		UStaticMeshComponent* Part = NewObject<UStaticMeshComponent>(Holder);
		Part->SetStaticMesh(Mesh);
		Part->SetMobility(EComponentMobility::Movable);
		Part->SetupAttachment(Root);
		Part->SetWorldTransform(World);
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->RegisterComponent();
		if (Material)
		{
			for (int32 Slot = 0; Slot < Part->GetNumMaterials(); ++Slot)
			{
				Part->SetMaterial(Slot, Material);
			}
		}
		Piece.Parts.Add(Part);
		return Part;
	};
	// Collision boxes, in the piece's own frame (before its turn).
	auto AddBox = [this, Root, &Piece, &Turned, HouseIndex, Key](const FVector& Center, const FVector& Extent, const FRotator& Tilt = FRotator::ZeroRotator, bool bSolid = true)
	{
		UBoxComponent* Box = NewObject<UBoxComponent>(Holder);
		Box->SetMobility(EComponentMobility::Movable);
		Box->SetupAttachment(Root);
		Box->SetBoxExtent(Extent, false);
		Box->SetWorldTransform(FTransform(Tilt, Center) * Turned);
		if (bSolid)
		{
			Box->SetCollisionProfileName(TEXT("BlockAll"));
		}
		else
		{
			// Only for aiming at it: the player and the camera pass through.
			Box->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
			Box->SetCollisionResponseToAllChannels(ECR_Ignore);
			Box->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
		}
		Box->SetCanEverAffectNavigation(false);
		Box->RegisterComponent();
		Piece.Parts.Add(Box);
		PartOwners.Add(TObjectKey<UPrimitiveComponent>(Box), TPair<int32, FPieceKey>(HouseIndex, Key));
		return Box;
	};

	AddMesh(KitMesh(MeshName(Kind)), MainTransform(Kind) * Turned, KitMaterial);
	const float Half = CellSize * 0.5f;
	const float Inside = Half - 15.0f;

	switch (Kind)
	{
	case Floor:
	case Upper:
		if (Key.Cell.Z == 0)
		{
			// A stone foundation down into the ground, so the floor stays flat on a slope.
			bool bGround = false;
			const float Ground = GroundZ(Base, bGround);
			const float Depth = FMath::Clamp(Base.Z - FloorThickness - Ground + 60.0f, 60.0f, 600.0f);
			AddMesh(KitMesh(TEXT("wall-block")),
				FTransform(FRotator::ZeroRotator, Base - FVector(0.0f, 0.0f, FloorThickness + Depth), FVector(KitScale * 0.98f, KitScale * 0.98f, Depth / 100.0f)), KitMaterial);
			AddBox(FVector(0.0f, 0.0f, -(FloorThickness + Depth) * 0.5f), FVector(Half, Half, (FloorThickness + Depth) * 0.5f));
		}
		else
		{
			AddBox(FVector(0.0f, 0.0f, -FloorThickness * 0.5f), FVector(Half, Half, FloorThickness * 0.5f));
		}
		break;
	case Wall:
	case Window:
	case StoneWall:
		AddBox(FVector(Inside, 0.0f, LevelHeight * 0.5f), FVector(15.0f, Half, LevelHeight * 0.5f));
		break;
	case LowWall:
		AddBox(FVector(Inside, 0.0f, LevelHeight * 0.25f), FVector(15.0f, Half, LevelHeight * 0.25f));
		break;
	case Door:
	{
		const float Gap = 60.0f;
		const float DoorTop = 225.0f;
		AddBox(FVector(Inside, -(Half + Gap) * 0.5f, LevelHeight * 0.5f), FVector(15.0f, (Half - Gap) * 0.5f, LevelHeight * 0.5f));
		AddBox(FVector(Inside, (Half + Gap) * 0.5f, LevelHeight * 0.5f), FVector(15.0f, (Half - Gap) * 0.5f, LevelHeight * 0.5f));
		AddBox(FVector(Inside, 0.0f, (DoorTop + LevelHeight) * 0.5f), FVector(15.0f, Gap, (LevelHeight - DoorTop) * 0.5f));
		// The door leaf, hinged on one side; it swings open as the player comes (no collision).
		USceneComponent* Hinge = NewObject<USceneComponent>(Holder);
		Hinge->SetMobility(EComponentMobility::Movable);
		Hinge->SetupAttachment(Root);
		Hinge->SetWorldTransform(FTransform(FVector(Inside, -Gap, 0.0f)) * Turned);
		Hinge->RegisterComponent();
		UStaticMeshComponent* Leaf = NewObject<UStaticMeshComponent>(Holder);
		Leaf->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
		Leaf->SetMobility(EComponentMobility::Movable);
		Leaf->SetupAttachment(Hinge);
		Leaf->SetRelativeLocation(FVector(0.0f, Gap, DoorTop * 0.5f));
		Leaf->SetRelativeScale3D(FVector(0.08f, Gap * 2.0f / 100.0f - 0.02f, DoorTop / 100.0f - 0.02f));
		Leaf->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Leaf->RegisterComponent();
		if (UMaterialInterface* Tint = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/WorldBuilder/Materials/M_IWB_Tint.M_IWB_Tint")))
		{
			UMaterialInstanceDynamic* Wood = UMaterialInstanceDynamic::Create(Tint, Holder);
			Wood->SetVectorParameterValue(TEXT("Tint"), FLinearColor(0.32f, 0.17f, 0.07f));
			Wood->SetScalarParameterValue(TEXT("Sway"), 0.0f);
			Leaf->SetMaterial(0, Wood);
		}
		Piece.Parts.Add(Leaf);
		Piece.Leaf = Hinge;
		Piece.Open = 0.0f;
		break;
	}
	case Roof:
		AddBox(FVector(0.0f, 0.0f, LevelHeight + 85.0f), FVector(Half + 15.0f, Half + 10.0f, 85.0f), FRotator::ZeroRotator, false);
		break;
	case Stairs:
	{
		// A ramp under the steps, so the player walks up instead of bumping into each step.
		const float Run = Half + StairsFoot;
		const float Length = FMath::Sqrt(Run * Run + LevelHeight * LevelHeight);
		const float Pitch = FMath::RadiansToDegrees(FMath::Atan2(LevelHeight, Run));
		AddBox(FVector((Half - StairsFoot) * 0.5f, 0.0f, LevelHeight * 0.5f), FVector(Length * 0.5f, 100.0f, 5.0f), FRotator(Pitch, 0.0f, 0.0f));
		break;
	}
	default:
		break;
	}
}

void UForestHouse::UpdateDoors(float DeltaSeconds, const FVector& PlayerSpot)
{
	for (FHouse& House : Houses)
	{
		for (TPair<FPieceKey, FPiece>& Each : House.Pieces)
		{
			FPiece& Piece = Each.Value;
			if (Piece.Kind != Door || !Piece.Leaf.IsValid())
			{
				continue;
			}
			const FVector Edge = CellBase(House, Each.Key.Cell) + (Each.Key.Slot == ESlot::EdgeX ? FVector(CellSize * 0.5f, 0.0f, 100.0f) : FVector(0.0f, CellSize * 0.5f, 100.0f));
			const float Target = FVector::Dist(Edge, PlayerSpot) < DoorRange ? 1.0f : 0.0f;
			if (FMath::IsNearlyEqual(Piece.Open, Target))
			{
				continue;
			}
			Piece.Open = FMath::FInterpConstantTo(Piece.Open, Target, DeltaSeconds, 2.5f);
			const float BaseYaw = Each.Key.Slot == ESlot::EdgeY ? 90.0f : 0.0f;
			Piece.Leaf->SetWorldRotation(FRotator(0.0f, BaseYaw - 95.0f * FMath::SmoothStep(0.0f, 1.0f, Piece.Open), 0.0f));
		}
	}
}

// --- What the overlay shows ------------------------------------------------------------

FString UForestHouse::KindName(int32 Kind) const
{
	return ForestLanguage::Pick(Info(Kind).English, Info(Kind).French);
}

FString UForestHouse::KindCost(int32 Kind) const
{
	return CostText(Info(Kind).Cost);
}

bool UForestHouse::CanAfford(int32 Kind) const
{
	const AForestGameManager* Manager = AForestGameManager::Get(GetWorld());
	if (!Manager)
	{
		return false;
	}
	for (const FCost& Part : Info(Kind).Cost)
	{
		if (Manager->Count(Part.Item) < Part.Amount)
		{
			return false;
		}
	}
	return true;
}

// --- Saving -----------------------------------------------------------------------------

namespace
{
	FString HouseSlot(const UObject* WorldContext)
	{
		return ForestSaves::Name(TEXT("ForestHouse_") + UGameplayStatics::GetCurrentLevelName(WorldContext, true));
	}
}

void UForestHouse::SaveHouses()
{
	bDirty = false;
	SaveTimer = 0.0f;
	UForestHouseSave* Save = Cast<UForestHouseSave>(UGameplayStatics::CreateSaveGameObject(UForestHouseSave::StaticClass()));
	for (int32 Index = 0; Index < Houses.Num(); ++Index)
	{
		Save->Origins.Add(Houses[Index].Origin);
		for (const TPair<FPieceKey, FPiece>& Each : Houses[Index].Pieces)
		{
			FForestSavedHousePiece& Saved = Save->Pieces.AddDefaulted_GetRef();
			Saved.House = Index;
			Saved.Cell = Each.Key.Cell;
			Saved.Slot = uint8(Each.Key.Slot);
			Saved.Kind = Each.Value.Kind;
			Saved.Dir = Each.Value.Dir;
		}
	}
	UGameplayStatics::SaveGameToSlot(Save, HouseSlot(GetWorld()), 0);
}

void UForestHouse::LoadHouses()
{
	const FString Slot = HouseSlot(GetWorld());
	if (!UGameplayStatics::DoesSaveGameExist(Slot, 0))
	{
		return;
	}
	const UForestHouseSave* Save = Cast<UForestHouseSave>(UGameplayStatics::LoadGameFromSlot(Slot, 0));
	if (!Save)
	{
		return;
	}
	const AForestEndlessWorld* Endless = AForestEndlessWorld::Get(GetWorld());
	for (FVector Origin : Save->Origins)
	{
		// In the endless world the land may have changed since the save: the house stands on today's ground.
		if (Endless)
		{
			Origin.Z = Endless->HeightAt(Origin.X, Origin.Y) + 25.0f;
		}
		Houses.AddDefaulted_GetRef().Origin = Origin;
	}
	// Floors first: the foundations look for the ground, not for walls.
	for (const bool bFloors : {true, false})
	{
		for (const FForestSavedHousePiece& Saved : Save->Pieces)
		{
			const bool bFloor = Saved.Slot == uint8(ESlot::Floor);
			if (bFloor == bFloors && Houses.IsValidIndex(Saved.House) && Saved.Slot <= uint8(ESlot::EdgeY))
			{
				AddPiece(Saved.House, FPieceKey{Saved.Cell, ESlot(Saved.Slot)}, FMath::Min<uint8>(Saved.Kind, NumKinds - 1), Saved.Dir);
			}
		}
	}
	RebuildSpots();
}

void UForestHouse::ResetHouses()
{
	for (FHouse& House : Houses)
	{
		for (TPair<FPieceKey, FPiece>& Each : House.Pieces)
		{
			ClearParts(Each.Value);
		}
	}
	Houses.Reset();
	PartOwners.Reset();
	RoofSpots.Reset();
	bHouseMode = false;
	UGameplayStatics::DeleteGameInSlot(HouseSlot(GetWorld()), 0);
	bDirty = false;
}

// --- For tests and the presentation ----------------------------------------------------

void UForestHouse::BuildDemoCabin()
{
	UWorld* World = GetWorld();
	const APawn* Player = World ? UGameplayStatics::GetPlayerPawn(World, 0) : nullptr;
	if (!Player || !bStarted)
	{
		return;
	}
	// Two cells long, in front of the player, the door facing them.
	const FVector Forward = Player->GetActorForwardVector().GetSafeNormal2D();
	FVector Spot = Player->GetActorLocation() + Forward * 600.0f;
	bool bGround = false;
	Spot.Z = GroundZ(Spot, bGround) + 25.0f;
	FHouse& House = Houses.AddDefaulted_GetRef();
	House.Origin = Spot;
	const int32 Index = Houses.Num() - 1;
	for (int32 X = 0; X <= 1; ++X)
	{
		AddPiece(Index, FPieceKey{FIntVector(X, 0, 0), ESlot::Floor}, Floor, 0);
		AddPiece(Index, FPieceKey{FIntVector(X, 0, 0), ESlot::Roof}, Roof, 0);
		AddPiece(Index, EdgeKey(FIntVector(X, 0, 0), 1), X == 0 ? Window : Wall, 1);
		AddPiece(Index, EdgeKey(FIntVector(X, 0, 0), 3), X == 1 ? Window : Wall, 3);
	}
	AddPiece(Index, EdgeKey(FIntVector(1, 0, 0), 0), Wall, 0);
	AddPiece(Index, EdgeKey(FIntVector(0, 0, 0), 2), Wall, 2);
	// The door on the side that faces the player.
	const int32 DoorSide = FMath::Abs(Forward.X) > FMath::Abs(Forward.Y) ? (Forward.X > 0.0f ? 2 : 0) : (Forward.Y > 0.0f ? 3 : 1);
	AddPiece(Index, EdgeKey(FIntVector(DoorSide == 0 ? 1 : 0, 0, 0), DoorSide), Door, DoorSide);
	RebuildSpots();
	bDirty = true;
	SaveTimer = 0.0f;
	CheckTimer = 0.0f;
}

void UForestHouse::PlaceAimed()
{
	UWorld* World = GetWorld();
	APlayerController* Controller = World ? World->GetFirstPlayerController() : nullptr;
	if (Controller && Controller->GetPawn())
	{
		const bool bWas = bHouseMode;
		bHouseMode = true;
		UpdateAim(Controller, Controller->GetPawn());
		Place();
		bHouseMode = bWas;
	}
}

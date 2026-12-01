#include "ForestTracks.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/GameViewportClient.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "ForestAnimal.h"
#include "ForestBuilding.h"
#include "ForestCrafting.h"
#include "ForestGameManager.h"
#include "ForestJournal.h"
#include "ForestLanguage.h"
#include "ForestLife.h"
#include "ForestNightBeast.h"
#include "ForestShop.h"
#include "ForestSky.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Styling/CoreStyle.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
	/** The looks of the prints: the five species of the journal, any other animal, the night beasts' claws. */
	constexpr uint8 OtherAnimal = 5;
	constexpr uint8 Claw = 6;
	constexpr int32 NumKinds = 7;

	struct FPrintLook
	{
		FVector Scale;			// of the engine's 1 m cylinder (or cube for the claws)
		FLinearColor Color;
		float Stride;			// cm between two prints
		float Width;			// cm between the left and right feet
	};

	const FPrintLook Looks[NumKinds] = {
		{FVector(0.06f, 0.09f, 0.01f), FLinearColor(0.16f, 0.1f, 0.05f), 75.0f, 9.0f},		// deer: narrow hooves
		{FVector(0.05f, 0.08f, 0.01f), FLinearColor(0.3f, 0.24f, 0.18f), 45.0f, 6.0f},		// bunny: little hops
		{FVector(0.07f, 0.07f, 0.01f), FLinearColor(0.22f, 0.1f, 0.04f), 55.0f, 5.0f},		// fox: round paws in a line
		{FVector(0.09f, 0.09f, 0.01f), FLinearColor(0.1f, 0.07f, 0.05f), 60.0f, 11.0f},	// boar: big trotters
		{FVector(0.09f, 0.12f, 0.01f), FLinearColor(0.2f, 0.14f, 0.09f), 40.0f, 10.0f},	// beaver: wide webbed feet
		{FVector(0.07f, 0.07f, 0.01f), FLinearColor(0.15f, 0.1f, 0.06f), 60.0f, 8.0f},		// any other animal
		{FVector(0.03f, 0.28f, 0.006f), FLinearColor(0.7f, 0.03f, 0.02f), 95.0f, 14.0f},	// claws: three red slashes
	};

	constexpr float AnimalPrintSeconds = 180.0f;
	constexpr float ClawSeconds = 330.0f;	// they last through the night, until the morning
	constexpr int32 MaxPrints = 1600;
	constexpr float ReadReach = 350.0f;
	constexpr float TrailSeconds = 60.0f;
	constexpr float FoundDistance = 450.0f;
	constexpr float StepRange = 6000.0f;

	FString TracksCapitalized(FString Text)
	{
		if (!Text.IsEmpty())
		{
			Text[0] = FChar::ToUpper(Text[0]);
		}
		return Text;
	}

	/** Where something is, seen by the player: ahead, behind, left, right. */
	FString TracksDirection(const APawn* Player, const FVector& Where)
	{
		const APlayerController* Controller = Cast<APlayerController>(Player->GetController());
		const float ViewYaw = Controller ? Controller->GetControlRotation().Yaw : Player->GetActorRotation().Yaw;
		const float Angle = FRotator::NormalizeAxis((Where - Player->GetActorLocation()).Rotation().Yaw - ViewYaw);
		if (FMath::Abs(Angle) < 45.0f)
		{
			return ForestLanguage::Pick(TEXT("ahead of you"), TEXT("devant toi"));
		}
		if (FMath::Abs(Angle) > 135.0f)
		{
			return ForestLanguage::Pick(TEXT("behind you"), TEXT("derrière toi"));
		}
		return Angle > 0.0f ? ForestLanguage::Pick(TEXT("on your right"), TEXT("à ta droite")) : ForestLanguage::Pick(TEXT("on your left"), TEXT("à ta gauche"));
	}

	FString AgeText(float Seconds)
	{
		if (Seconds < 30.0f)
		{
			return ForestLanguage::Pick(TEXT("very fresh"), TEXT("toutes fraîches"));
		}
		if (Seconds < 90.0f)
		{
			return ForestLanguage::Pick(TEXT("fresh"), TEXT("fraîches"));
		}
		return ForestLanguage::Pick(TEXT("old"), TEXT("anciennes"));
	}

	/** The trail being followed, top centre under the date. */
	class SForestTrailLabel : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SForestTrailLabel) {}
			SLATE_ARGUMENT(TWeakObjectPtr<UForestTracks>, Tracks)
		SLATE_END_ARGS()

		void Construct(const FArguments& Args)
		{
			TWeakObjectPtr<UForestTracks> Weak = Args._Tracks;
			ChildSlot
			[
				SNew(SOverlay)
				.Visibility(EVisibility::HitTestInvisible)
				+ SOverlay::Slot()
				.HAlign(HAlign_Center)
				.VAlign(VAlign_Top)
				.Padding(FMargin(0.0f, 120.0f, 0.0f, 0.0f))
				[
					SNew(STextBlock)
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", 16))
					.ColorAndOpacity(FLinearColor(0.85f, 1.0f, 0.6f))
					.ShadowOffset(FVector2D(1.5f, 1.5f))
					.Visibility_Lambda([Weak]() { return Weak.IsValid() && Weak->ShowsHud() && !Weak->TrailLine().IsEmpty() ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
					.Text_Lambda([Weak]() { return FText::FromString(Weak.IsValid() ? Weak->TrailLine() : FString()); })
				]
			];
		}
	};
}

bool UForestTracks::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UForestTracks::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UForestTracks, STATGROUP_Tickables);
}

UForestTracks* UForestTracks::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UForestTracks>() : nullptr;
}

void UForestTracks::Deinitialize()
{
	if (Overlay.IsValid() && Viewport.IsValid())
	{
		Viewport->RemoveViewportWidgetContent(Overlay.ToSharedRef());
	}
	Overlay.Reset();
	Super::Deinitialize();
}

void UForestTracks::Say(const FString& Text, float Seconds) const
{
	if (AForestGameManager* Manager = AForestGameManager::Get(GetWorld()))
	{
		Manager->ShowMessage(FText::FromString(Text), Seconds);
	}
}

void UForestTracks::EnsureOverlay()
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
	Overlay = SNew(SForestTrailLabel).Tracks(this);
	Client->AddViewportWidgetContent(Overlay.ToSharedRef(), 4);
	Viewport = Client;
}

void UForestTracks::EnsureSetup()
{
	if (Holder)
	{
		return;
	}
	UWorld* World = GetWorld();
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	Holder = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Params);
	USceneComponent* Root = NewObject<USceneComponent>(Holder, TEXT("Root"));
	Root->SetMobility(EComponentMobility::Movable);
	Holder->SetRootComponent(Root);
	Root->RegisterComponent();

	UStaticMesh* Cylinder = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	UMaterialInterface* Tint = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/WorldBuilder/Materials/M_IWB_Tint.M_IWB_Tint"));
	UMaterialInterface* Glow = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/WorldBuilder/Materials/M_IWB_Glow.M_IWB_Glow"));
	auto MakeMesh = [this, Root](UStaticMesh* Mesh, UMaterialInterface* Base, const FLinearColor& Color, float GlowAmount)
	{
		UInstancedStaticMeshComponent* Instances = NewObject<UInstancedStaticMeshComponent>(Holder);
		Instances->SetStaticMesh(Mesh);
		Instances->SetMobility(EComponentMobility::Movable);
		Instances->SetupAttachment(Root);
		Instances->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Instances->SetCastShadow(false);
		Instances->RegisterComponent();
		if (Base)
		{
			UMaterialInstanceDynamic* Look = UMaterialInstanceDynamic::Create(Base, Holder);
			Look->SetVectorParameterValue(TEXT("Tint"), Color);
			Look->SetScalarParameterValue(TEXT("Sway"), 0.0f);
			if (GlowAmount >= 0.0f)
			{
				Look->SetScalarParameterValue(TEXT("Glow"), GlowAmount);
			}
			Instances->SetMaterial(0, Look);
		}
		return Instances;
	};
	for (int32 Kind = 0; Kind < NumKinds; ++Kind)
	{
		Meshes.Add(Kind == Claw ? MakeMesh(Cube, Glow, Looks[Kind].Color, 1.2f) : MakeMesh(Cylinder, Tint, Looks[Kind].Color, -1.0f));
	}
	// The trail being followed shines softly over its prints.
	Glowing = MakeMesh(Cylinder, Glow, FLinearColor(0.7f, 1.0f, 0.45f), 2.5f);
}

// --- Every frame -------------------------------------------------------------

void UForestTracks::Tick(float DeltaSeconds)
{
	UWorld* World = GetWorld();
	APlayerController* Controller = World ? World->GetFirstPlayerController() : nullptr;
	APawn* Player = Controller ? Controller->GetPawn() : nullptr;
	if (!Player)
	{
		return;
	}
	EnsureSetup();
	EnsureOverlay();
	bActive = !Controller->IsMoveInputIgnored();
	const FVector PlayerSpot = Player->GetActorLocation();

	// Footsteps, a few times a second.
	StepTimer -= DeltaSeconds;
	if (StepTimer <= 0.0f)
	{
		StepTimer = 0.15f;
		if (const AForestGameManager* Manager = AForestGameManager::Get(World))
		{
			for (AForestAnimal* Animal : Manager->GetAnimals())
			{
				// Only where the player can see them: far-off prints would only crowd out the near ones.
				if (IsValid(Animal) && FVector::Dist2D(Animal->GetActorLocation(), PlayerSpot) < StepRange)
				{
					const int32 Species = UForestJournal::SpeciesIndex(Animal);
					const uint8 Kind = Species == INDEX_NONE ? OtherAnimal : uint8(Species);
					Step(Animal, Kind, Looks[Kind].Stride, Looks[Kind].Width);
				}
			}
		}
		for (TActorIterator<AForestNightBeast> It(World); It; ++It)
		{
			if (!It->IsFleeing())
			{
				Step(*It, Claw, Looks[Claw].Stride, Looks[Claw].Width);
			}
		}
	}

	// Old prints fade away.
	const float Now = World->GetTimeSeconds();
	const int32 Before = Prints.Num();
	Prints.RemoveAll([Now](const FPrint& Print) { return Now - Print.Born > (Print.Kind == Claw ? ClawSeconds : AnimalPrintSeconds); });
	if (Prints.Num() > MaxPrints)
	{
		Prints.RemoveAt(0, Prints.Num() - MaxPrints);
	}
	bDirty |= Prints.Num() != Before;

	RebuildTimer -= DeltaSeconds;
	if (RebuildTimer <= 0.0f && bDirty)
	{
		RebuildTimer = 0.5f;
		Rebuild();
	}

	if (bActive && Controller->WasInputKeyJustPressed(EKeys::V))
	{
		ReadTracks();
	}
	UpdateTrail(PlayerSpot);
	if (DawnIn > 0.0f)
	{
		DawnIn -= DeltaSeconds;
		if (DawnIn <= 0.0f)
		{
			Dawn(PlayerSpot);
		}
	}

	// Dawn: the claw marks tell how close the creatures came.
	if (const AForestSky* Sky = AForestSky::Get(World))
	{
		const bool bNowNight = Sky->IsNight();
		if (bKnowsNight && bNight && !bNowNight)
		{
			// A little after the dawn's own message.
			DawnIn = 8.0f;
		}
		bNight = bNowNight;
		bKnowsNight = true;
	}
}

void UForestTracks::Step(AActor* Walker, uint8 Kind, float Stride, float Width)
{
	const FVector Here = Walker->GetActorLocation();
	FWalker* Known = Walkers.Find(Walker);
	if (!Known)
	{
		Walkers.Add(Walker, FWalker{Here, false});
		return;
	}
	const FVector Move = Here - Known->LastStep;
	if (Move.Size2D() < Stride)
	{
		return;
	}
	if (Move.Size2D() > Stride * 6.0f)
	{
		// It jumped (a teleport, a respawn): no trail across the gap.
		Known->LastStep = Here;
		return;
	}
	Known->LastStep = Here;
	Known->bLeft = !Known->bLeft;

	// The ground under it (not the animal itself, not the player).
	FHitResult Hit;
	FCollisionQueryParams Query(TEXT("ForestTracks"), false, Walker);
	if (const APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0))
	{
		Query.AddIgnoredActor(Player);
	}
	if (!GetWorld()->LineTraceSingleByObjectType(Hit, Here + FVector(0.0f, 0.0f, 60.0f), Here - FVector(0.0f, 0.0f, 400.0f),
		FCollisionObjectQueryParams(ECC_WorldStatic), Query))
	{
		return;
	}
	const FVector Forward = FVector(Move.X, Move.Y, 0.0f).GetSafeNormal();
	const FVector Side = FVector::CrossProduct(FVector::UpVector, Forward) * (Known->bLeft ? -0.5f : 0.5f) * Width;
	const FMatrix Frame = FRotationMatrix::MakeFromZX(Hit.ImpactNormal, Forward);

	FPrint Print;
	Print.Kind = Kind;
	Print.Born = GetWorld()->GetTimeSeconds();
	Print.Owner = Walker;
	Print.Transform = FTransform(Frame.ToQuat(), Hit.ImpactPoint + Side + Hit.ImpactNormal * 0.6f, Looks[Kind].Scale);
	Prints.Add(Print);
	if (Kind == Claw)
	{
		// Three slashes side by side, raked a little sideways.
		for (const float Offset : {-6.0f, 6.0f})
		{
			FPrint Slash = Print;
			const FVector Across = FVector::CrossProduct(Hit.ImpactNormal, Forward).GetSafeNormal();
			Slash.Transform.SetLocation(Print.Transform.GetLocation() + Across * Offset - Forward * FMath::Abs(Offset) * 0.6f);
			Prints.Add(Slash);
		}
	}
	bDirty = true;
}

void UForestTracks::Rebuild()
{
	bDirty = false;
	for (auto It = Walkers.CreateIterator(); It; ++It)
	{
		if (!It.Key().IsValid())
		{
			It.RemoveCurrent();
		}
	}
	const float Now = GetWorld()->GetTimeSeconds();
	TArray<TArray<FTransform>> ByKind;
	ByKind.SetNum(NumKinds);
	TArray<FTransform> Trail;
	for (const FPrint& Print : Prints)
	{
		// The last third of their life, prints shrink away.
		const float Life = Print.Kind == Claw ? ClawSeconds : AnimalPrintSeconds;
		const float Fade = FMath::Clamp((Life - (Now - Print.Born)) / (Life * 0.33f), 0.2f, 1.0f);
		FTransform Transform = Print.Transform;
		Transform.SetScale3D(FVector(Transform.GetScale3D().X * Fade, Transform.GetScale3D().Y * Fade, Transform.GetScale3D().Z));
		ByKind[Print.Kind].Add(Transform);
		if (Followed.IsValid() && Print.Owner == Followed && Print.Kind != Claw)
		{
			Transform.SetScale3D(Transform.GetScale3D() * FVector(1.25f, 1.25f, 1.2f));
			Transform.AddToTranslation(FVector(0.0f, 0.0f, 0.4f));
			Trail.Add(Transform);
		}
	}
	for (int32 Kind = 0; Kind < NumKinds && Kind < Meshes.Num(); ++Kind)
	{
		Meshes[Kind]->ClearInstances();
		if (ByKind[Kind].Num() > 0)
		{
			Meshes[Kind]->AddInstances(ByKind[Kind], false, true);
		}
	}
	if (Glowing)
	{
		Glowing->ClearInstances();
		if (Trail.Num() > 0)
		{
			Glowing->AddInstances(Trail, false, true);
		}
	}
}

// --- Reading the tracks ---------------------------------------------------------

FString UForestTracks::OwnerName(const FPrint& Print) const
{
	if (const AForestAnimal* Animal = Cast<AForestAnimal>(Print.Owner.Get()))
	{
		return ForestLanguage::Animal(Animal->DisplayName.ToString());
	}
	if (const AForestNightBeast* Beast = Cast<AForestNightBeast>(Print.Owner.Get()))
	{
		return Beast->GetBeastName();
	}
	if (Print.Kind < OtherAnimal)
	{
		return ForestLanguage::Animal(UForestJournal::Species()[Print.Kind]);
	}
	return Print.Kind == Claw ? ForestLanguage::Pick(TEXT("a night creature"), TEXT("une créature de la nuit")) : ForestLanguage::Pick(TEXT("an animal"), TEXT("un animal"));
}

void UForestTracks::ReadTracks()
{
	const APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
	if (!Player)
	{
		return;
	}
	// The freshest print near the player's feet.
	const FVector From = Player->GetActorLocation();
	const FPrint* Best = nullptr;
	for (const FPrint& Print : Prints)
	{
		if (FVector::Dist2D(From, Print.Transform.GetLocation()) < ReadReach && (!Best || Print.Born > Best->Born))
		{
			Best = &Print;
		}
	}
	if (!Best)
	{
		Say(ForestLanguage::Pick(TEXT("No tracks here. Look on the ground where the animals walk."), TEXT("Pas de traces ici. Regarde le sol là où passent les animaux.")), 3.0f);
		return;
	}
	const float Age = GetWorld()->GetTimeSeconds() - Best->Born;
	const FString Name = OwnerName(*Best);
	AActor* Owner = Best->Owner.Get();
	if (Best->Kind == Claw)
	{
		const AForestNightBeast* Beast = Cast<AForestNightBeast>(Owner);
		Say(Beast && !Beast->IsFleeing()
			? FOREST_PRINTF(TEXT("Claw marks of %s, %s... It is %s. Stay in the light!"), TEXT("Des griffures de %s, %s... Elle est %s. Reste dans la lumière !"),
				*Name, *AgeText(Age), *TracksDirection(Player, Beast->GetActorLocation()))
			: FOREST_PRINTF(TEXT("Old claw marks of %s. It came this close in the night..."), TEXT("D'anciennes griffures de %s. Elle est venue jusqu'ici dans la nuit..."), *Name), 4.0f);
		return;
	}
	if (const AForestAnimal* Animal = Cast<AForestAnimal>(Owner))
	{
		if (UForestJournal* Journal = UForestJournal::Get(GetWorld()))
		{
			Journal->NoteTracksRead(Animal);
		}
		Followed = Owner;
		TrailTime = TrailSeconds;
		bDirty = true;
		// Tracks teach what a wild animal eats: there are droppings and nibbled food along them.
		const FString Hint = Animal->IsTame() ? FString()
			: FOREST_PRINTF(TEXT("  (It loves %s.)"), TEXT("  (Il adore : %s.)"), *ForestCrafting::ItemName(Animal->FavoriteFood));
		Say(FOREST_PRINTF(TEXT("%s tracks of %s. The trail goes %s: follow the glowing prints!%s"), TEXT("Des traces %s : %s. La piste part %s : suis les empreintes qui brillent !%s"),
			*TracksCapitalized(AgeText(Age)), *Name, *TracksDirection(Player, Animal->GetActorLocation()), *Hint), 4.5f);
		return;
	}
	Say(FOREST_PRINTF(TEXT("Tracks of %s, %s. Whoever made them is gone."), TEXT("Des traces de %s, %s. Celui qui les a faites est parti."), *Name, *AgeText(Age)), 3.0f);
}

void UForestTracks::UpdateTrail(const FVector& PlayerSpot)
{
	if (!Followed.IsValid())
	{
		return;
	}
	TrailTime -= GetWorld()->GetDeltaSeconds();
	const APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
	const FVector Target = Followed->GetActorLocation();
	TrailDistance = FVector::Dist2D(PlayerSpot, Target);
	TrailDirection = Player ? TracksDirection(Player, Target) : FString();
	if (TrailDistance < FoundDistance)
	{
		const AForestAnimal* Animal = Cast<AForestAnimal>(Followed.Get());
		const FString Name = Animal ? TracksCapitalized(ForestLanguage::Animal(Animal->DisplayName.ToString())) : FString();
		UForestJournal* Journal = UForestJournal::Get(GetWorld());
		if (Journal && Journal->NoteTrailFound(Animal))
		{
			ForestWallet::Add(this, 3);
			if (UForestLife* Life = UForestLife::Get(GetWorld()))
			{
				Life->Log(FOREST_PRINTF(TEXT("I followed the tracks of %s all the way to it."), TEXT("J'ai suivi les traces de %s jusqu'au bout."),
					*ForestLanguage::Animal(Animal ? Animal->DisplayName.ToString() : FString())));
			}
		}
		Say(FOREST_PRINTF(TEXT("You found %s at the end of its trail!"), TEXT("Tu as trouvé %s au bout de sa piste !"), *ForestLanguage::Animal(Animal ? Animal->DisplayName.ToString() : FString())), 3.0f);
		Followed.Reset();
		bDirty = true;
		return;
	}
	if (TrailTime <= 0.0f)
	{
		Say(ForestLanguage::Pick(TEXT("You lost the trail. Read the tracks again (V)."), TEXT("Tu as perdu la piste. Relis les traces (V).")), 2.5f);
		Followed.Reset();
		bDirty = true;
	}
}

FString UForestTracks::TrailLine() const
{
	const AForestAnimal* Animal = Cast<AForestAnimal>(Followed.Get());
	if (!Animal)
	{
		return FString();
	}
	return FOREST_PRINTF(TEXT("Following the trail of %s: %d m, %s"), TEXT("Sur la piste de %s : %d m, %s"),
		*ForestLanguage::Animal(Animal->DisplayName.ToString()), FMath::RoundToInt(TrailDistance / 100.0f), *TrailDirection);
}

// --- Dawn ---------------------------------------------------------------------

int32 UForestTracks::CountProwlers(const FVector& Around, float Range) const
{
	TSet<TWeakObjectPtr<AActor>> Owners;
	for (const FPrint& Print : Prints)
	{
		if (Print.Kind == Claw && FVector::Dist2D(Around, Print.Transform.GetLocation()) < Range)
		{
			Owners.Add(Print.Owner);
		}
	}
	return Owners.Num();
}

void UForestTracks::Dawn(const FVector& PlayerSpot)
{
	// Around the camp's fire if there is one, else around the player.
	FVector Camp = PlayerSpot;
	for (TActorIterator<AForestBuilding> It(GetWorld()); It; ++It)
	{
		if (It->GetBuildingType() == TEXT("Campfire"))
		{
			Camp = It->GetActorLocation();
			break;
		}
	}
	const int32 Prowlers = CountProwlers(Camp, 2200.0f);
	if (Prowlers <= 0)
	{
		return;
	}
	const FString Line = Prowlers == 1
		? FString(ForestLanguage::Pick(TEXT("In the morning light, claw marks around the camp: a creature prowled here last night."),
			TEXT("À la lumière du matin, des griffures autour du camp : une créature a rôdé ici cette nuit.")))
		: FOREST_PRINTF(TEXT("In the morning light, claw marks around the camp: %d creatures prowled here last night."),
			TEXT("À la lumière du matin, des griffures autour du camp : %d créatures ont rôdé ici cette nuit."), Prowlers);
	Say(Line, 5.0f);
	if (UForestLife* Life = UForestLife::Get(GetWorld()))
	{
		Life->Log(Line);
	}
}

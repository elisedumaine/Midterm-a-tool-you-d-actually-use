#include "ForestGameInstance.h"
#include "ForestGameManager.h"
#include "ForestEndlessWorld.h"
#include "ForestLanguage.h"
#include "ForestLife.h"
#include "ForestSaves.h"
#include "ForestSeasons.h"
#include "GameFramework/Character.h"

#include "UObject/UObjectGlobals.h"
#include "ForestCreator.h"
#include "ForestIntroDirector.h"
#include "ForestSky.h"
#include "ForestStartMenu.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"

void UForestGameInstance::OnStart()
{
	Super::OnStart();
	UWorld* World = GetWorld();
	if (!World || !World->IsGameWorld())
	{
		return;
	}
	World->GetTimerManager().SetTimer(MenuRetryTimer, this, &UForestGameInstance::TryShowStartMenu, 0.15f, true);
	if (!bMapHooked)
	{
		bMapHooked = true;
		FCoreUObjectDelegates::PostLoadMapWithWorld.AddUObject(this, &UForestGameInstance::HandleMapLoaded);
	}
}

void UForestGameInstance::ReturnToTitle()
{
	bBackToTitle = true;
}

void UForestGameInstance::PrepareAfterLoad(EForestAfterLoad After)
{
	bBackToTitle = true;
	AfterLoad = uint8(After);
}

void UForestGameInstance::ResumeHere()
{
	UWorld* World = GetWorld();
	APlayerController* PlayerController = World ? UGameplayStatics::GetPlayerController(World, 0) : nullptr;
	ACharacter* Player = PlayerController ? Cast<ACharacter>(PlayerController->GetPawn()) : nullptr;
	if (!World || !PlayerController || !Player)
	{
		return;
	}
	bMenuShown = true;
	bIntroStarted = true;
	World->GetTimerManager().ClearTimer(MenuRetryTimer);
	if (StartMenu)
	{
		StartMenu->RemoveFromParent();
		StartMenu = nullptr;
	}
	if (Creator)
	{
		Creator->RemoveFromParent();
		Creator = nullptr;
	}
	if (Director.IsValid())
	{
		Director->Destroy();
		Director = nullptr;
	}
	// The character, the world and the length of the days, as chosen.
	const FForestSetup Setup = FForestSetup::Load();
	Setup.ApplyCharacter(World);
	Setup.ApplyWorld(World, false);
	Setup.ApplyDayLength(World);
	// Back where the journey stopped: the same day, hour, weather, season and place.
	const UForestJourneySave* Saved = UForestSaves::Card(ForestSaves::Active());
	if (Saved)
	{
		if (UForestSeasons* Seasons = UForestSeasons::Get(World))
		{
			Seasons->SetSeason(static_cast<EForestSeason>(Saved->Season), true);
		}
		if (AForestSky* Sky = AForestSky::Get(World))
		{
			// No SetDay: the card keeps the days of survival, which ForestLife already carries over.
			Sky->SetMoment(Saved->Hour, Saved->Weather, false);
		}
		// A place saved on the bigger island of before may now be out in its lake: then the start.
		const AForestEndlessWorld* Endless = AForestEndlessWorld::Get(World);
		const bool bOnIsland = !Endless || Saved->Location.Size2D() < Endless->WorldRadius - 10000.0f;
		if (!Saved->Location.IsNearlyZero() && bOnIsland)
		{
			Player->TeleportTo(Saved->Location + FVector(0.0f, 0.0f, 60.0f), FRotator(0.0f, Saved->Yaw, 0.0f));
			PlayerController->SetControlRotation(FRotator(-10.0f, Saved->Yaw, 0.0f));
		}
	}
	Player->EnableInput(PlayerController);
	PlayerController->SetViewTargetWithBlend(Player, 0.0f);
	PlayerController->ResetIgnoreInputFlags();
	PlayerController->SetInputMode(FInputModeGameOnly());
	PlayerController->bShowMouseCursor = false;
	if (AForestGameManager* Manager = AForestGameManager::Get(World))
	{
		const UForestLife* Life = UForestLife::Get(World);
		const int32 Day = Life ? Life->GetSurvivalDay() : Saved ? Saved->Day : 1;
		Manager->ShowMessage(FText::FromString(Saved
			? FOREST_PRINTF(TEXT("You open your eyes again.  Day %d of your journey."), TEXT("Tu rouvres les yeux.  Jour %d de ton voyage."), Day)
			: FString(ForestLanguage::Pick(TEXT("You open your eyes again."), TEXT("Tu rouvres les yeux.")))), 6.0f);
	}
}

void UForestGameInstance::HandleMapLoaded(UWorld* LoadedWorld)
{
	if (!bBackToTitle || !LoadedWorld || LoadedWorld->GetGameInstance() != this)
	{
		return;
	}
	bBackToTitle = false;
	bMenuShown = false;
	bIntroStarted = false;
	StartMenu = nullptr;
	Creator = nullptr;
	Director = nullptr;
	LoadedWorld->GetTimerManager().SetTimer(MenuRetryTimer, this, &UForestGameInstance::TryShowStartMenu, 0.15f, true);
}

void UForestGameInstance::TryShowStartMenu()
{
	if (bMenuShown || bIntroStarted)
	{
		return;
	}

	UWorld* World = GetWorld();
	APlayerController* PlayerController = World ? UGameplayStatics::GetPlayerController(World, 0) : nullptr;
	if (!PlayerController || !PlayerController->GetPawn())
	{
		return;
	}

	// A journey was just loaded: wake up in it straight away.
	const EForestAfterLoad After = EForestAfterLoad(AfterLoad);
	AfterLoad = uint8(EForestAfterLoad::None);
	if (After == EForestAfterLoad::Resume)
	{
		ResumeHere();
		return;
	}

	bMenuShown = true;
	World->GetTimerManager().ClearTimer(MenuRetryTimer);
	PlayerController->SetIgnoreMoveInput(true);
	PlayerController->SetIgnoreLookInput(true);
	PlayerController->bShowMouseCursor = true;

	// The character and world chosen last time.
	const FForestSetup Setup = FForestSetup::Load();
	Setup.ApplyCharacter(World);
	Setup.ApplyWorld(World, false);
	// The sun stays at golden hour while the player chooses.
	if (AForestSky* Sky = AForestSky::Get(World))
	{
		Sky->DayMinutes = 100000.0f;
	}

	Director = World->SpawnActor<AForestIntroDirector>();
	if (Director.IsValid())
	{
		Director->StartTitle(PlayerController);
	}

	StartMenu = CreateWidget<UForestStartMenu>(PlayerController, UForestStartMenu::StaticClass());
	if (!StartMenu)
	{
		return;
	}
	StartMenu->AddToViewport(100);
	FInputModeUIOnly InputMode;
	InputMode.SetWidgetToFocus(StartMenu->TakeWidget());
	InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	PlayerController->SetInputMode(InputMode);
	// A new journey: straight to the creative pages.
	if (After == EForestAfterLoad::NewJourney)
	{
		OpenCreator();
	}
}

void UForestGameInstance::StartForestIntro()
{
	if (bIntroStarted)
	{
		return;
	}
	bIntroStarted = true;
	if (StartMenu)
	{
		StartMenu->RemoveFromParent();
		StartMenu = nullptr;
	}
	if (Creator)
	{
		Creator->RemoveFromParent();
		Creator = nullptr;
	}

	UWorld* World = GetWorld();
	APlayerController* PlayerController = World ? UGameplayStatics::GetPlayerController(World, 0) : nullptr;
	if (!World || !PlayerController)
	{
		return;
	}

	FForestSetup::Load().ApplyDayLength(World);
	if (!Director.IsValid())
	{
		Director = World->SpawnActor<AForestIntroDirector>();
	}
	if (Director.IsValid())
	{
		Director->StartIntro(PlayerController);
	}
}

void UForestGameInstance::OpenCreator()
{
	UWorld* World = GetWorld();
	APlayerController* PlayerController = World ? UGameplayStatics::GetPlayerController(World, 0) : nullptr;
	if (bIntroStarted || !PlayerController)
	{
		return;
	}
	if (StartMenu)
	{
		StartMenu->RemoveFromParent();
		StartMenu = nullptr;
	}
	if (!Creator)
	{
		Creator = CreateWidget<UForestCreator>(PlayerController, UForestCreator::StaticClass());
	}
	if (!Creator)
	{
		StartForestIntro();
		return;
	}
	Creator->AddToViewport(100);
	FInputModeUIOnly InputMode;
	InputMode.SetWidgetToFocus(Creator->TakeWidget());
	InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	PlayerController->SetInputMode(InputMode);
	PlayerController->bShowMouseCursor = true;
}

void UForestGameInstance::BackToTitle()
{
	UWorld* World = GetWorld();
	APlayerController* PlayerController = World ? UGameplayStatics::GetPlayerController(World, 0) : nullptr;
	if (bIntroStarted || !PlayerController)
	{
		return;
	}
	if (Creator)
	{
		Creator->RemoveFromParent();
		Creator = nullptr;
	}
	ShowCreatorView(1);
	StartMenu = CreateWidget<UForestStartMenu>(PlayerController, UForestStartMenu::StaticClass());
	if (StartMenu)
	{
		StartMenu->AddToViewport(100);
		FInputModeUIOnly InputMode;
		InputMode.SetWidgetToFocus(StartMenu->TakeWidget());
		InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		PlayerController->SetInputMode(InputMode);
	}
}

void UForestGameInstance::ShowCreatorView(int32 Page)
{
	if (Director.IsValid())
	{
		if (Page == 0)
		{
			Director->ShowPortrait();
		}
		else
		{
			Director->ShowForest();
		}
	}
}

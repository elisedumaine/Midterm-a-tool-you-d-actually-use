#include "ForestHUD.h"

#include "Components/CapsuleComponent.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "ForestAnimal.h"
#include "ForestCrafting.h"
#include "ForestGameManager.h"
#include "ForestLanguage.h"
#include "ForestSky.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"

void AForestHUD::DrawPanel(float X, float Y, float Width, float Height, const FLinearColor& Color)
{
	DrawRect(Color, X, Y, Width, Height);
}

void AForestHUD::DrawLine(const FString& Text, float X, float Y, float Scale, const FLinearColor& Color, bool bCentered)
{
	UFont* Font = GEngine ? GEngine->GetLargeFont() : nullptr;
	if (!Font)
	{
		return;
	}
	float Width = 0.0f;
	float Height = 0.0f;
	GetTextSize(Text, Width, Height, Font, Scale);
	DrawText(Text, Color, bCentered ? X - Width * 0.5f : X, Y, Font, Scale);
}

void AForestHUD::DrawHUD()
{
	Super::DrawHUD();
	const AForestGameManager* Manager = AForestGameManager::Get(this);
	if (!Manager || !Canvas)
	{
		return;
	}
	// Nothing over the title screen and the waking: the picture stays clean.
	if (PlayerOwner && PlayerOwner->IsMoveInputIgnored())
	{
		return;
	}

	const float UiScale = FMath::Clamp(Canvas->ClipY / 1080.0f, 0.7f, 2.0f);
	const FLinearColor Cream(0.98f, 0.94f, 0.84f, 1.0f);
	const FLinearColor Leaf(0.62f, 0.90f, 0.56f, 1.0f);
	const FLinearColor Dim(0.65f, 0.65f, 0.6f, 1.0f);
	const FLinearColor Shade(0.02f, 0.03f, 0.02f, 0.55f);
	const float Pad = 24.0f * UiScale;

	// Above the animals near the player: their mood and how much they trust you.
	DrawAnimals(Manager, UiScale);

	// The basket, the clock, the keys, the prompt and the messages: UForestCorners.

	// Left: the build menu.
	if (Manager->IsBuildMenuOpen())
	{
		const TArray<ForestCrafting::FRecipe>& Recipes = ForestCrafting::Recipes();
		const float MenuY = Pad + 260.0f * UiScale;
		const float LineHeight = 58.0f * UiScale;
		DrawPanel(Pad, MenuY, 640.0f * UiScale, (Recipes.Num() + 1) * LineHeight + 20.0f * UiScale, Shade);
		DrawLine(ForestLanguage::Pick(TEXT("BUILD  —  press a number   [B] Close"), TEXT("CONSTRUIRE  —  appuie sur un chiffre   [B] Fermer")),
			Pad * 1.6f, MenuY + 14.0f * UiScale, 1.05f * UiScale, Leaf);
		for (int32 Index = 0; Index < Recipes.Num(); ++Index)
		{
			const ForestCrafting::FRecipe& Recipe = Recipes[Index];
			const bool bAfford = Manager->CanAfford(Recipe.Id);
			const float LineY = MenuY + (Index + 1) * LineHeight + 4.0f * UiScale;
			DrawLine(FString::Printf(TEXT("[%d]  %s   —   %s"), Index + 1, ForestLanguage::Pick(Recipe.English, Recipe.French), *ForestCrafting::CostText(Recipe)),
				Pad * 1.6f, LineY, 1.0f * UiScale, bAfford ? Cream : Dim);
			DrawLine(ForestLanguage::Pick(Recipe.EnglishHint, Recipe.FrenchHint), Pad * 1.6f + 40.0f * UiScale, LineY + 26.0f * UiScale, 0.75f * UiScale, Dim);
		}
	}

}

void AForestHUD::DrawAnimals(const AForestGameManager* Manager, float UiScale)
{
	const APawn* Player = GetOwningPawn();
	if (!Player)
	{
		return;
	}
	const FVector Eye = Player->GetActorLocation();
	for (const AForestAnimal* Animal : Manager->GetAnimals())
	{
		if (!Animal)
		{
			continue;
		}
		const float Distance = FVector::Dist(Eye, Animal->GetActorLocation());
		if (Distance > 2200.0f)
		{
			continue;
		}
		const float Top = Animal->Capsule ? Animal->Capsule->GetScaledCapsuleHalfHeight() + 35.0f : 100.0f;
		const FVector Screen = Project(Animal->GetActorLocation() + FVector(0.0f, 0.0f, Top), true);
		if (Screen.Z <= 0.0f)
		{
			continue;
		}
		// Fade out with distance so the forest is not covered in labels.
		const float Alpha = FMath::Clamp((2200.0f - Distance) / 600.0f, 0.0f, 1.0f);
		const float Scale = 0.8f * UiScale;

		// Trust: a little bar that fills up; green with a heart once tame.
		const float BarWidth = 70.0f * UiScale;
		const float BarHeight = 7.0f * UiScale;
		const float BarX = Screen.X - BarWidth * 0.5f;
		const float BarY = Screen.Y;
		DrawRect(FLinearColor(0.0f, 0.0f, 0.0f, 0.5f * Alpha), BarX - 2.0f, BarY - 2.0f, BarWidth + 4.0f, BarHeight + 4.0f);
		const FLinearColor Fill = Animal->IsTame() ? FLinearColor(0.45f, 0.95f, 0.45f, Alpha) : FLinearColor(1.0f, 0.55f, 0.65f, Alpha);
		DrawRect(Fill, BarX, BarY, BarWidth * Animal->GetTrust(), BarHeight);

		const FString Mood = Animal->DescribeMood();
		if (!Mood.IsEmpty())
		{
			const FLinearColor Color = Animal->GetAnimalState() == EAnimalState::Wary ? FLinearColor(1.0f, 0.6f, 0.4f, Alpha)
				: Animal->IsHungry() && !Animal->IsTame() ? FLinearColor(1.0f, 0.85f, 0.45f, Alpha)
				: FLinearColor(0.95f, 0.95f, 0.9f, Alpha);
			DrawLine(Mood, Screen.X, BarY - 30.0f * UiScale, Scale, Color, true);
		}
	}
}

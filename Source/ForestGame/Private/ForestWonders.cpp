#include "ForestWonders.h"

#include "ForestLanguage.h"

namespace
{
	using ForestWonders::EKind;

	uint32 Hash(int32 A, int32 B, int32 C)
	{
		uint32 H = 2166136261u;
		for (const int32 V : {A, B, C})
		{
			H = (H ^ (uint32)V) * 16777619u;
			H ^= H >> 13;
			H *= 0x5bd1e995u;
		}
		return H ^ (H >> 15);
	}

	/** Two cells in five hold a wonder. */
	constexpr float Chance = 0.4f;
}

bool ForestWonders::InCell(int32 CX, int32 CY, int32 Seed, FWonder& Out)
{
	Out = FWonder();
	Out.Hash = Hash(CX, CY, Seed + 911);
	FRandomStream Random((int32)Out.Hash);
	// The first cell always shows one glowing pool, a short walk from where the journey begins.
	if (CX == 0 && CY == 0)
	{
		Out.Kind = EKind::GlowPool;
		Out.Center = FVector2D(3400.0f, -2800.0f);
		Out.Radius = 650.0f;
		Out.Depth = 160.0f;
		return true;
	}
	if (Random.FRand() > Chance)
	{
		return false;
	}
	const float Roll = Random.FRand();
	Out.Kind = Roll < 0.45f ? EKind::GlowPool : Roll < 0.72f ? EKind::HotSpring : EKind::AcidLake;
	const float Margin = 2000.0f;
	Out.Center = FVector2D(CX * CellSize + Random.FRandRange(Margin, CellSize - Margin),
		CY * CellSize + Random.FRandRange(Margin, CellSize - Margin));
	switch (Out.Kind)
	{
	case EKind::GlowPool:
		Out.Radius = Random.FRandRange(450.0f, 950.0f);
		Out.Depth = Random.FRandRange(120.0f, 220.0f);
		break;
	case EKind::AcidLake:
		Out.Radius = Random.FRandRange(650.0f, 1250.0f);
		Out.Depth = Random.FRandRange(150.0f, 260.0f);
		break;
	default:
		Out.Radius = Random.FRandRange(330.0f, 560.0f);
		Out.Depth = Random.FRandRange(90.0f, 150.0f);
		break;
	}
	return true;
}

float ForestWonders::ShoreScale(const FWonder& Wonder, float X, float Y)
{
	// Lobes and coves around the shore: a few waves around the circle, each lake its own.
	const float Angle = FMath::Atan2(Y - Wonder.Center.Y, X - Wonder.Center.X);
	const float A = (Wonder.Hash & 0xff) / 255.0f * 2.0f * PI;
	const float B = ((Wonder.Hash >> 8) & 0xff) / 255.0f * 2.0f * PI;
	return 1.0f + 0.12f * FMath::Sin(Angle * 2.0f + A) + 0.08f * FMath::Sin(Angle * 3.0f + B);
}

FString ForestWonders::Name(EKind Kind)
{
	switch (Kind)
	{
	case EKind::GlowPool: return ForestLanguage::Pick(TEXT("Glowing pool"), TEXT("Lac lumineux"));
	case EKind::AcidLake: return ForestLanguage::Pick(TEXT("Acid lake"), TEXT("Lac acide"));
	case EKind::HotSpring: return ForestLanguage::Pick(TEXT("Hot spring"), TEXT("Source chaude"));
	default: return FString();
	}
}

FString ForestWonders::FoundText(EKind Kind)
{
	switch (Kind)
	{
	case EKind::GlowPool:
		return ForestLanguage::Pick(TEXT("A little lake... at night its water glows."), TEXT("Un petit lac... la nuit, son eau s'illumine."));
	case EKind::AcidLake:
		return ForestLanguage::Pick(TEXT("An acid lake! Don't step in, it burns."), TEXT("Un lac acide ! N'y mets pas les pieds, ça brûle."));
	case EKind::HotSpring:
		return ForestLanguage::Pick(TEXT("A hot spring: a bath here heals you."), TEXT("Une source chaude : un bain ici te soigne."));
	default:
		return FString();
	}
}

FLinearColor ForestWonders::LightColor(EKind Kind)
{
	switch (Kind)
	{
	case EKind::GlowPool: return FLinearColor(0.15f, 0.85f, 1.0f);
	case EKind::AcidLake: return FLinearColor(0.55f, 1.0f, 0.1f);
	default: return FLinearColor(1.0f, 0.6f, 0.3f);
	}
}

const TCHAR* ForestWonders::WaterMaterialPath(EKind Kind)
{
	switch (Kind)
	{
	case EKind::GlowPool: return TEXT("/Game/WorldBuilder/Wonders/M_IWB_GlowPool.M_IWB_GlowPool");
	case EKind::AcidLake: return TEXT("/Game/WorldBuilder/Wonders/M_IWB_AcidLake.M_IWB_AcidLake");
	default: return TEXT("/Game/WorldBuilder/Wonders/M_IWB_HotSpring.M_IWB_HotSpring");
	}
}

const TCHAR* ForestWonders::SteamMeshPath()
{
	return TEXT("/Game/WorldBuilder/Wonders/SM_IWB_Steam.SM_IWB_Steam");
}

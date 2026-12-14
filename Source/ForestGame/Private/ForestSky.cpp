#include "ForestSky.h"

#include "ForestPauseMenu.h"
#include "ForestLanguage.h"
#include "ForestBlocks.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/AudioComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/VolumetricCloudComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetMaterialLibrary.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialParameterCollection.h"
#include "Sound/SoundBase.h"

namespace
{
	struct FWeatherLook
	{
		const TCHAR* Name;
		float Clouds, Rain, Snow, Mist, Wind, Sunny;
		float MinHours, MaxHours;   // how long it lasts, in game hours
	};

	// Every weather as a mix of a few ingredients; the sky blends between them.
	const FWeatherLook GLooks[] = {
		{TEXT("Clear"),     0.05f, 0.0f, 0.0f, 0.0f, 0.20f, 0.0f, 2.0f, 5.0f},
		{TEXT("Cloudy"),    0.75f, 0.0f, 0.0f, 0.10f, 0.40f, 0.0f, 1.5f, 3.5f},
		{TEXT("Drizzle"),   0.65f, 0.35f, 0.0f, 0.25f, 0.30f, 0.0f, 1.0f, 2.5f},
		{TEXT("Rain"),      0.85f, 0.80f, 0.0f, 0.25f, 0.55f, 0.0f, 1.0f, 3.0f},
		{TEXT("Storm"),     1.00f, 1.00f, 0.0f, 0.30f, 1.00f, 0.0f, 0.7f, 1.5f},
		{TEXT("SunShower"), 0.30f, 0.55f, 0.0f, 0.0f, 0.30f, 1.0f, 0.6f, 1.2f},
		{TEXT("Mist"),      0.25f, 0.0f, 0.0f, 1.00f, 0.05f, 0.0f, 1.0f, 3.0f},
		{TEXT("Snow"),      0.80f, 0.0f, 0.90f, 0.30f, 0.35f, 0.0f, 1.5f, 3.5f},
		{TEXT("LightSnow"), 0.55f, 0.0f, 0.40f, 0.15f, 0.20f, 0.0f, 1.5f, 3.0f},
	};

	const FWeatherLook& LookFor(FName Weather)
	{
		for (const FWeatherLook& Look : GLooks)
		{
			if (Weather == FName(Look.Name))
			{
				return Look;
			}
		}
		return GLooks[0];
	}

	FName Choose(std::initializer_list<TPair<const TCHAR*, float>> Options)
	{
		float Total = 0.0f;
		for (const auto& Option : Options) Total += Option.Value;
		float Roll = FMath::FRand() * Total;
		for (const auto& Option : Options)
		{
			Roll -= Option.Value;
			if (Roll <= 0.0f) return FName(Option.Key);
		}
		return FName(Options.begin()->Key);
	}

	float Approach(float From, float To, float DeltaSeconds, float Speed)
	{
		return FMath::FInterpTo(From, To, DeltaSeconds, Speed);
	}

	/** 0 at From, 1 at To, smooth in between (From may be larger than To). */
	float Smooth(float From, float To, float X)
	{
		const float T = FMath::Clamp((X - From) / (To - From), 0.0f, 1.0f);
		return T * T * (3.0f - 2.0f * T);
	}

	/** A repeatable random number in 0..1 for an event (a day, a night) and a purpose. */
	float Dice(int32 Seed, int32 Event, int32 Salt)
	{
		uint32 Hash = uint32(Event) * 2654435761u ^ uint32(Seed) * 2246822519u ^ uint32(Salt) * 3266489917u;
		Hash ^= Hash >> 15; Hash *= 2246822519u; Hash ^= Hash >> 13; Hash *= 3266489917u; Hash ^= Hash >> 16;
		return (Hash & 0xFFFFFF) / float(0xFFFFFF);
	}

	/** Every sunrise and every sunset gets its own sky: how the air scatters the light, the clouds, the colours. */
	struct FSkyMood
	{
		const TCHAR* Name;
		const TCHAR* French;
		FLinearColor Glow;        // the colour of the low sun, the horizon, the warm haze
		float Mie;                // haze in the air: a big soft halo around the sun, deeper reds
		float Ozone;              // more ozone: purples and deep blues in the twilight
		float Rayleigh;           // the blue of the sky itself
		float Cover;              // more (or fewer) clouds to catch the colours
		float Density;            // thicker or wispier clouds
		float Haze;               // denser ground haze
		FLinearColor CloudTint;   // the clouds' own colour
	};

	const FSkyMood GMoods[] = {
		{TEXT("Embers"),          TEXT("Braises"),        FLinearColor(1.0f, 0.42f, 0.16f), 2.2f, 1.0f, 1.0f,   0.30f, 1.2f, 1.2f, FLinearColor(1.0f, 0.85f, 0.75f)},
		{TEXT("Powder rose"),     TEXT("Rose poudré"),    FLinearColor(1.0f, 0.52f, 0.62f), 1.2f, 2.2f, 1.0f,   0.05f, 0.9f, 0.9f, FLinearColor(1.0f, 0.88f, 0.92f)},
		{TEXT("Clear gold"),      TEXT("Or limpide"),     FLinearColor(1.0f, 0.72f, 0.38f), 0.7f, 1.0f, 0.95f, -0.30f, 1.0f, 0.6f, FLinearColor(1.0f, 0.95f, 0.85f)},
		{TEXT("Deep violet"),     TEXT("Violet profond"), FLinearColor(0.8f, 0.45f, 0.95f), 1.0f, 3.2f, 1.12f, -0.05f, 0.9f, 0.8f, FLinearColor(0.92f, 0.85f, 1.0f)},
		{TEXT("Honey haze"),      TEXT("Brume de miel"),  FLinearColor(1.0f, 0.68f, 0.32f), 2.6f, 1.0f, 1.0f,  -0.05f, 0.8f, 1.4f, FLinearColor(1.0f, 0.92f, 0.8f)},
		{TEXT("Fire and ash"),    TEXT("Feu et cendre"),  FLinearColor(1.0f, 0.32f, 0.12f), 1.6f, 1.3f, 1.0f,   0.45f, 1.6f, 1.1f, FLinearColor(1.0f, 0.8f, 0.7f)},
		{TEXT("Mother of pearl"), TEXT("Nacre"),          FLinearColor(0.95f, 0.75f, 0.85f), 1.4f, 1.8f, 1.05f, 0.15f, 0.6f, 1.0f, FLinearColor(1.0f, 0.95f, 1.0f)},
	};

	struct FKey
	{
		float At;
		FLinearColor Value;
	};

	/** The value at X along keys sorted by At (colours, or numbers in R), eased between keys. */
	FLinearColor Along(std::initializer_list<FKey> Keys, float X)
	{
		const FKey* Previous = Keys.begin();
		if (X <= Previous->At) return Previous->Value;
		for (const FKey& Key : Keys)
		{
			if (X <= Key.At)
			{
				const float T = (X - Previous->At) / FMath::Max(Key.At - Previous->At, 0.001f);
				return FMath::Lerp(Previous->Value, Key.Value, T * T * (3.0f - 2.0f * T));
			}
			Previous = &Key;
		}
		return Previous->Value;
	}

	FLinearColor Grey(float Value) { return FLinearColor(Value, Value, Value); }
}

AForestSky::AForestSky()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));

	MoonLight = CreateDefaultSubobject<UDirectionalLightComponent>(TEXT("MoonLight"));
	MoonLight->SetupAttachment(RootComponent);
	MoonLight->SetIntensity(0.0f);
	MoonLight->SetLightColor(FLinearColor(0.55f, 0.65f, 1.0f));
	MoonLight->SetAtmosphereSunLight(true);
	MoonLight->SetAtmosphereSunLightIndex(1);
	MoonLight->LightSourceAngle = 2.2f;
	MoonLight->SetCastShadows(false);

	Stars = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Stars"));
	Stars->SetupAttachment(RootComponent);
	Stars->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Stars->SetCastShadow(false);
	// The sphere rides on the camera (see UpdateNightSky); its material pushes it out to the sky.
	Stars->SetBoundsScale(1000.0f);

	auto SkyPiece = [this](const TCHAR* Name, USceneComponent* Parent)
	{
		UStaticMeshComponent* Component = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Component->SetupAttachment(Parent);
		Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Component->SetCastShadow(false);
		Component->SetCanEverAffectNavigation(false);
		Component->SetBoundsScale(1000.0f);
		return Component;
	};
	MilkyWay = SkyPiece(TEXT("MilkyWay"), Stars);
	Moon = SkyPiece(TEXT("Moon"), RootComponent);
	Moon->TranslucencySortPriority = 10;
	Aurora = SkyPiece(TEXT("Aurora"), RootComponent);

	Leaves = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Leaves"));
	Leaves->SetupAttachment(RootComponent);
	Leaves->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Leaves->SetCastShadow(false);
	Leaves->SetCanEverAffectNavigation(false);

	auto Decoration = [this](const TCHAR* Name)
	{
		UStaticMeshComponent* Component = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Component->SetupAttachment(RootComponent);
		Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Component->SetCastShadow(false);
		Component->SetCanEverAffectNavigation(false);
		Component->SetHiddenInGame(true);
		return Component;
	};
	Rainbow = Decoration(TEXT("Rainbow"));
	Bolt = Decoration(TEXT("Bolt"));
	Bolt->SetBoundsScale(4.0f);

	Flash = CreateDefaultSubobject<UDirectionalLightComponent>(TEXT("Flash"));
	Flash->SetupAttachment(RootComponent);
	Flash->SetIntensity(0.0f);
	Flash->SetLightColor(FLinearColor(0.75f, 0.82f, 1.0f));
	Flash->SetCastShadows(false);

	RainSound = CreateDefaultSubobject<UAudioComponent>(TEXT("RainSound"));
	RainSound->SetupAttachment(RootComponent);
	RainSound->bAutoActivate = false;
	WindSound = CreateDefaultSubobject<UAudioComponent>(TEXT("WindSound"));
	WindSound->SetupAttachment(RootComponent);
	WindSound->bAutoActivate = false;

	// Trees sway; grass, shrubs and flowers are lighter and sway more.
	SwayingLayers.Add(TEXT("IWB_Trees"), 1.0f);
	SwayingLayers.Add(TEXT("IWB_Grass"), 2.0f);
	SwayingLayers.Add(TEXT("IWB_Flowers"), 1.5f);
}

AForestSky* AForestSky::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	if (!World)
	{
		return nullptr;
	}
	TActorIterator<AForestSky> It(World);
	return It ? *It : nullptr;
}

FForestWeatherMix AForestSky::MixFor(FName Weather)
{
	const FWeatherLook& Look = LookFor(Weather);
	FForestWeatherMix Result;
	Result.Clouds = Look.Clouds;
	Result.Rain = Look.Rain;
	Result.Snow = Look.Snow;
	Result.Mist = Look.Mist;
	Result.Wind = Look.Wind;
	Result.Sunny = Look.Sunny;
	return Result;
}

FName AForestSky::PickNext() const
{
	const bool bMorning = Hour > 4.0f && Hour < 9.5f;
	FName Next = Current;
	if (Current == TEXT("Clear"))
	{
		Next = bMorning ? Choose({{TEXT("Mist"), 3.0f}, {TEXT("Cloudy"), 2.0f}, {TEXT("Clear"), 1.0f}})
		                : Choose({{TEXT("Cloudy"), 4.0f}, {TEXT("SunShower"), 1.5f}, {TEXT("Clear"), 1.0f}});
	}
	else if (Current == TEXT("Cloudy"))
	{
		Next = Choose({{TEXT("Drizzle"), 3.0f}, {TEXT("Rain"), 2.0f}, {TEXT("Clear"), 2.0f}, {TEXT("SunShower"), 1.0f}});
	}
	else if (Current == TEXT("Drizzle"))
	{
		Next = Choose({{TEXT("Rain"), 3.0f}, {TEXT("Cloudy"), 2.0f}, {TEXT("SunShower"), 1.5f}});
	}
	else if (Current == TEXT("Rain"))
	{
		Next = Choose({{TEXT("Storm"), 2.0f}, {TEXT("Drizzle"), 2.0f}, {TEXT("SunShower"), 1.5f}, {TEXT("Cloudy"), 1.0f}});
	}
	else if (Current == TEXT("Storm"))
	{
		Next = Choose({{TEXT("Rain"), 3.0f}, {TEXT("SunShower"), 1.0f}});
	}
	else if (Current == TEXT("SunShower"))
	{
		Next = Choose({{TEXT("Clear"), 3.0f}, {TEXT("Cloudy"), 1.0f}});
	}
	else if (Current == TEXT("Mist"))
	{
		Next = Choose({{TEXT("Clear"), 3.0f}, {TEXT("Cloudy"), 2.0f}});
	}
	else if (Current == TEXT("Snow"))
	{
		Next = Choose({{TEXT("LightSnow"), 3.0f}, {TEXT("Cloudy"), 2.0f}});
	}
	else if (Current == TEXT("LightSnow"))
	{
		Next = Choose({{TEXT("Snow"), 2.0f}, {TEXT("Cloudy"), 2.0f}, {TEXT("Clear"), 2.0f}});
	}
	if (bWinter)
	{
		// In winter the clouds bring snow instead of rain.
		if (Next == TEXT("Drizzle") || Next == TEXT("SunShower")) Next = TEXT("LightSnow");
		if (Next == TEXT("Rain") || Next == TEXT("Storm")) Next = TEXT("Snow");
	}
	return Next;
}

float AForestSky::HoursToSeconds(float Hours) const
{
	// With time stopped, the weather still changes every minute or two.
	return DayMinutes > 0.0f ? Hours / 24.0f * DayMinutes * 60.0f : Hours * 30.0f;
}

void AForestSky::BeginPlay()
{
	Super::BeginPlay();
	Hour = FMath::Fmod(StartHour, 24.0f);
	Current = StartWeather;
	Mix = Target = MixFor(Current);
	const FWeatherLook& Look = LookFor(Current);
	TimeToChange = HoursToSeconds(FMath::FRandRange(Look.MinHours, Look.MaxHours));
	WetSurfaces = Mix.Rain;
	SnowCover = Mix.Snow;

	if (Sun)
	{
		if (UDirectionalLightComponent* Light = Cast<UDirectionalLightComponent>(Sun->GetLightComponent()))
		{
			SunIntensity = Light->Intensity;
			SunColor = Light->GetLightColor();
			Light->SetAtmosphereSunLightIndex(0);
		}
	}
	if (Fog)
	{
		if (UExponentialHeightFogComponent* Component = Fog->GetComponent())
		{
			FogDensity = Component->FogDensity;
			FogColor = Component->FogInscatteringLuminance;
			ValleyFogDensity = Component->SecondFogData.FogDensity;
		}
	}
	auto TakeMaterial = [](AActor* Actor, float& BaseOpacity) -> UMaterialInstanceDynamic*
	{
		UStaticMeshComponent* Component = Actor ? Actor->FindComponentByClass<UStaticMeshComponent>() : nullptr;
		if (!Component)
		{
			return nullptr;
		}
		UMaterialInstanceDynamic* Material = Cast<UMaterialInstanceDynamic>(Component->GetMaterial(0));
		if (!Material)
		{
			Material = Component->CreateAndSetMaterialInstanceDynamic(0);
		}
		if (Material)
		{
			float Opacity = BaseOpacity;
			if (Material->GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("Opacity")), Opacity))
			{
				BaseOpacity = Opacity;
			}
		}
		return Material;
	};
	RainMaterial = TakeMaterial(RainActor, RainOpacity);
	SnowMaterial = TakeMaterial(SnowActor, SnowOpacity);

	FindSkyActors();
	FlashIntensity = FMath::Max(SunIntensity, 3.0f);
	if (Rainbow && Rainbow->GetStaticMesh())
	{
		RainbowMaterial = Rainbow->CreateAndSetMaterialInstanceDynamic(0);
	}
	if (Bolt && Bolt->GetStaticMesh())
	{
		BoltMaterial = Bolt->CreateAndSetMaterialInstanceDynamic(0);
	}
	for (UAudioComponent* Sound : {RainSound.Get(), WindSound.Get()})
	{
		if (Sound && Sound->Sound)
		{
			Sound->SetVolumeMultiplier(0.001f);
			Sound->Play();
		}
	}
	StartSway();

	// Leaves: one instance each, coloured by a random value the material reads.
	const FVector View = Viewpoint();
	LeafState.SetNum(Leaves && Leaves->GetStaticMesh() ? FMath::Max(0, LeafCount) : 0);
	if (Leaves)
	{
		Leaves->ClearInstances();
		Leaves->SetNumCustomDataFloats(1);
	}
	for (int32 Index = 0; Index < LeafState.Num(); ++Index)
	{
		FLeaf& Leaf = LeafState[Index];
		Leaf = LeafSpawn(View, true);
		Leaves->AddInstance(FTransform(FQuat::Identity, Leaf.Position, FVector(0.001f)), true);
		Leaves->SetCustomDataValue(Index, 0, FMath::FRand(), true);
	}
}

void AForestSky::FindSkyActors()
{
	SkySeed = FMath::Rand();
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
	{
		if (!Atmosphere) Atmosphere = It->FindComponentByClass<USkyAtmosphereComponent>();
		if (!CloudLayer) CloudLayer = It->FindComponentByClass<UVolumetricCloudComponent>();
	}
	for (TActorIterator<APostProcessVolume> It(GetWorld()); It; ++It)
	{
		if (It->bUnbound)
		{
			Grading = *It;
			break;
		}
	}
	if (Atmosphere)
	{
		BaseMie = Atmosphere->MieScatteringScale;
		BaseRayleigh = Atmosphere->RayleighScatteringScale;
		BaseOzone = Atmosphere->OtherAbsorptionScale;
	}
	if (CloudLayer && CloudLayer->GetMaterial())
	{
		UMaterialInterface* Material = CloudLayer->GetMaterial();
		Material->GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("Cloud_GlobalCoverage")), BaseCover);
		Material->GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("Cloud_GlobalDensity")), BaseCloudDensity);
		Material->GetVectorParameterValue(FHashedMaterialParameterInfo(TEXT("Cloud_AlbedoColor")), BaseCloudAlbedo);
		CloudMaterial = UMaterialInstanceDynamic::Create(Material, this);
		CloudLayer->SetMaterial(CloudMaterial);
	}
	if (Grading && Grading->Settings.bOverride_AutoExposureMinBrightness)
	{
		DayExposure = Grading->Settings.AutoExposureMinBrightness;
	}
	Exposure = DayExposure;
	if (Fog && Fog->GetComponent())
	{
		BaseSunGlow = Fog->GetComponent()->DirectionalInscatteringLuminance;
	}
	if (Moon && Moon->GetStaticMesh())
	{
		MoonMaterial = Moon->CreateAndSetMaterialInstanceDynamic(0);
	}
	if (MoonLight)
	{
		// The moon is drawn by its own sphere (with its phase), not as a disc by the atmosphere.
		MoonLight->SetAtmosphereSunDiskColorScale(FLinearColor::Black);
	}
}

float AForestSky::GetSunDegrees() const
{
	return FMath::Sin((Hour - 6.0f) / 12.0f * PI) * NoonElevation;
}

float AForestSky::TwilightWeight(float SunDegrees) const
{
	// The magic hours: from the golden hour down through sunset to the end of the blue hour.
	return Smooth(-16.0f, -9.0f, SunDegrees) * Smooth(20.0f, 9.0f, SunDegrees);
}

int32 AForestSky::MoodIndex() const
{
	const int32 Count = UE_ARRAY_COUNT(GMoods);
	const int32 Event = Day * 2 + (Hour >= 12.0f ? 1 : 0);
	return FMath::Min(int32(Dice(SkySeed, Event, 1) * Count), Count - 1);
}

FString AForestSky::GetSkyMood() const
{
	const FSkyMood& Mood = GMoods[MoodIndex()];
	return ForestLanguage::Pick(Mood.Name, Mood.French);
}

void AForestSky::SetMoment(float AtHour, FName Weather, bool bAfterRain)
{
	Hour = FMath::Fmod(AtHour, 24.0f);
	Current = Weather;
	Mix = Target = MixFor(Current);
	const FWeatherLook& Look = LookFor(Current);
	TimeToChange = HoursToSeconds(FMath::FRandRange(Look.MinHours, Look.MaxHours));
	WetSurfaces = bAfterRain ? 1.0f : Mix.Rain;
}

void AForestSky::StartSway()
{
	// Every plant's material reads Wind from the weather parameters; Sway
	// says how far this one may bend (0 = rocks and ground stay still).
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
	{
		float Amount = 0.0f;
		for (const TPair<FName, float>& Layer : SwayingLayers)
		{
			if (It->ActorHasTag(Layer.Key))
			{
				Amount = FMath::Max(Amount, Layer.Value);
			}
		}
		if (Amount <= 0.0f)
		{
			continue;
		}
		TInlineComponentArray<UStaticMeshComponent*> Meshes(*It);
		for (UStaticMeshComponent* Mesh : Meshes)
		{
			for (int32 Slot = 0; Slot < Mesh->GetNumMaterials(); ++Slot)
			{
				UMaterialInstanceDynamic* Material = Cast<UMaterialInstanceDynamic>(Mesh->GetMaterial(Slot));
				if (!Material)
				{
					Material = Mesh->CreateAndSetMaterialInstanceDynamic(Slot);
				}
				if (Material)
				{
					Material->SetScalarParameterValue(TEXT("Sway"), Amount);
				}
			}
		}
	}
}

FVector AForestSky::Viewpoint() const
{
	if (const APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(this, 0))
	{
		return Camera->GetCameraLocation();
	}
	const UWorld* World = GetWorld();
	if (World && World->ViewLocationsRenderedLastFrame.Num() > 0)
	{
		return World->ViewLocationsRenderedLastFrame[0];
	}
	return GetActorLocation();
}

float AForestSky::GroundHeight(float X, float Y) const
{
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(SkyGround), false, this);
	const FVector Start(X, Y, 30000.0f);
	const FVector End(X, Y, -5000.0f);
	if (GetWorld() && GetWorld()->LineTraceSingleByObjectType(Hit, Start, End, FCollisionObjectQueryParams(ECC_WorldStatic), Params))
	{
		return Hit.ImpactPoint.Z;
	}
	return ValleyHeight;
}

AForestSky::FLeaf AForestSky::LeafSpawn(const FVector& Around, bool bAnywhere) const
{
	// New leaves come in from upwind, so they blow towards the player.
	const FVector Along = WindDirection.GetSafeNormal2D();
	const FVector Across(-Along.Y, Along.X, 0.0f);
	FVector Point;
	if (bAnywhere)
	{
		const float Angle = FMath::FRandRange(0.0f, 2.0f * PI);
		const float Distance = LeafRadius * FMath::Sqrt(FMath::FRand());
		Point = Around + FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0.0f) * Distance;
	}
	else
	{
		Point = Around - Along * LeafRadius * FMath::FRandRange(0.6f, 0.95f) + Across * LeafRadius * FMath::FRandRange(-0.7f, 0.7f);
	}
	const float Ground = GroundHeight(Point.X, Point.Y);
	FLeaf Leaf;
	Leaf.Position = FVector(Point.X, Point.Y, Ground + FMath::FRandRange(60.0f, 900.0f));
	Leaf.Spin = FVector(FMath::FRandRange(-300.0f, 300.0f), FMath::FRandRange(-200.0f, 200.0f), FMath::FRandRange(-250.0f, 250.0f));
	Leaf.Phase = FMath::FRandRange(0.0f, 2.0f * PI);
	Leaf.Floor = Ground - 40.0f;
	Leaf.Size = FMath::FRandRange(0.7f, 1.3f);
	return Leaf;
}

void AForestSky::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!GetWorld() || !GetWorld()->IsGameWorld())
	{
		return;
	}

	// Time.
	if (DayMinutes > 0.0f)
	{
		// The magic hours last longer (not while sleeping, when time rushes to dawn).
		const float Pace = DayMinutes >= 2.0f ? FMath::Lerp(1.0f, MagicHourPace, TwilightWeight(GetSunDegrees())) : 1.0f;
		Hour += DeltaSeconds * 24.0f / (DayMinutes * 60.0f) * Pace;
		if (Hour >= 24.0f)
		{
			Hour -= 24.0f;
			++Day;
		}
	}

	// Weather: a new target now and then, reached slowly.
	if (bLivingWeather)
	{
		TimeToChange -= DeltaSeconds;
		if (TimeToChange <= 0.0f)
		{
			Current = PickNext();
			Target = MixFor(Current);
			const FWeatherLook& Look = LookFor(Current);
			TimeToChange = HoursToSeconds(FMath::FRandRange(Look.MinHours, Look.MaxHours));
		}
	}
	const float Blend = 0.12f;   // about 20 seconds to settle
	Mix.Clouds = Approach(Mix.Clouds, Target.Clouds, DeltaSeconds, Blend);
	Mix.Rain = Approach(Mix.Rain, Target.Rain, DeltaSeconds, Blend);
	Mix.Snow = Approach(Mix.Snow, Target.Snow, DeltaSeconds, Blend);
	Mix.Mist = Approach(Mix.Mist, Target.Mist, DeltaSeconds, Blend * 0.6f);
	Mix.Wind = Approach(Mix.Wind, Target.Wind, DeltaSeconds, Blend);
	Mix.Sunny = Approach(Mix.Sunny, Target.Sunny, DeltaSeconds, Blend);

	// Sun height: up from 6:00, highest at noon, down at 18:00, below at night.
	const float Elevation = FMath::Sin((Hour - 6.0f) / 12.0f * PI);
	const float Night = FMath::Clamp(-Elevation * 5.0f + 0.25f, 0.0f, 1.0f);
	const FVector View = Viewpoint();
	const float Step = FMath::Min(DeltaSeconds, 0.1f);
	Time += DeltaSeconds;
	ApplySun(Elevation);
	UpdateStorm(Step, View);
	ApplyWeather(DeltaSeconds, Night);
	UpdateMoods(DeltaSeconds, Elevation * NoonElevation);
	UpdateNightSky(Elevation * NoonElevation, View);
	UpdateLeaves(Step, View);
	UpdateRainbow(View, Elevation);
	UpdateMist();
	UpdateSounds();
}

void AForestSky::UpdateLeaves(float DeltaSeconds, const FVector& View)
{
	if (!Leaves || LeafState.Num() == 0 || Leaves->GetInstanceCount() != LeafState.Num())
	{
		return;
	}
	// A breeze lifts a few leaves; a storm fills the air with them.  Fewer in winter.
	const float Strength = FMath::Clamp((Mix.Wind - 0.12f) / 0.6f, 0.0f, 1.0f) * (bWinter ? 0.3f : 1.0f) * (1.0f - 0.6f * Mix.Snow);
	const int32 Shown = FMath::RoundToInt(Strength * LeafState.Num());
	const FVector Along = WindDirection.GetSafeNormal2D();
	const float Gust = 0.7f + 0.3f * FMath::Sin(Time * 0.6f) + 0.2f * FMath::Sin(Time * 1.7f + 1.0f);
	const float Speed = (120.0f + 850.0f * Mix.Wind) * Gust;
	TArray<FTransform> Transforms;
	Transforms.Reserve(LeafState.Num());
	for (int32 Index = 0; Index < LeafState.Num(); ++Index)
	{
		FLeaf& Leaf = LeafState[Index];
		const FVector Flutter(
			FMath::Sin(Time * 2.1f + Leaf.Phase) * 70.0f,
			FMath::Cos(Time * 1.7f + Leaf.Phase * 1.3f) * 70.0f,
			-80.0f + FMath::Sin(Time * 1.3f + Leaf.Phase) * 110.0f * Mix.Wind);
		Leaf.Position += (Along * Speed + Flutter) * DeltaSeconds;
		if (FVector::Dist2D(Leaf.Position, View) > LeafRadius || Leaf.Position.Z < Leaf.Floor || Leaf.Position.Z > View.Z + 2500.0f)
		{
			Leaf = LeafSpawn(View, false);
		}
		const FRotator Tumble(Time * Leaf.Spin.X + Leaf.Phase * 57.0f, Time * Leaf.Spin.Y, Time * Leaf.Spin.Z);
		const float Scale = Index < Shown ? Leaf.Size : 0.001f;
		Transforms.Add(FTransform(Tumble, Leaf.Position, FVector(Scale)));
	}
	Leaves->BatchUpdateInstancesTransforms(0, Transforms, true, true, true);
}

void AForestSky::UpdateRainbow(const FVector& View, float Elevation)
{
	if (!Rainbow || !RainbowMaterial || !Sun)
	{
		return;
	}
	// Rain and sun together, the sun behind you and not too high: a rainbow
	// circles the point opposite the sun (only its upper part rises above the horizon).
	const float Amount = FMath::Clamp(Mix.Sunny * Mix.Rain * 2.5f, 0.0f, 1.0f)
		* FMath::Clamp(Elevation * 6.0f, 0.0f, 1.0f) * (1.0f - 0.5f * Mix.Clouds);
	const bool bShow = Amount > 0.01f;
	Rainbow->SetHiddenInGame(!bShow);
	if (bShow)
	{
		const FVector AntiSolar = Sun->GetActorForwardVector();
		Rainbow->SetWorldLocationAndRotation(View, AntiSolar.Rotation());
		Rainbow->SetWorldScale3D(FVector(RainbowDistance));
		RainbowMaterial->SetScalarParameterValue(TEXT("Strength"), Amount);
	}
}

void AForestSky::UpdateStorm(float DeltaSeconds, const FVector& View)
{
	// A storm is strong wind and heavy rain together.
	const float Storm = FMath::Clamp((Mix.Wind - 0.7f) / 0.3f, 0.0f, 1.0f) * FMath::Clamp(Mix.Rain * 1.2f, 0.0f, 1.0f);
	NextStrike -= DeltaSeconds * Storm;
	if (NextStrike <= 0.0f)
	{
		NextStrike = FMath::FRandRange(5.0f, 14.0f);
		if (Storm > 0.3f)
		{
			Strike(View);
		}
	}

	// A bright stroke, a short dark gap, a second weaker stroke.
	FlashAge += DeltaSeconds;
	float Glow = FMath::Exp(-FlashAge * 10.0f);
	if (FlashAge > 0.2f)
	{
		Glow += 0.75f * FMath::Exp(-(FlashAge - 0.2f) * 12.0f);
	}
	if (FlashAge > 0.12f && FlashAge < 0.2f)
	{
		Glow *= 0.15f;
	}
	FlashGlow = FlashAge < 2.0f ? Glow : 0.0f;
	if (Flash)
	{
		Flash->SetIntensity(FlashIntensity * FlashGlow);
	}
	if (Bolt)
	{
		Bolt->SetHiddenInGame(FlashGlow < 0.05f);
		if (BoltMaterial)
		{
			BoltMaterial->SetScalarParameterValue(TEXT("Glow"), FlashGlow);
		}
	}

	// Thunder arrives later the farther the strike: sound covers about 343 m a second.
	if (ThunderDelay >= 0.0f)
	{
		ThunderDelay -= DeltaSeconds;
		if (ThunderDelay < 0.0f && ThunderSound)
		{
			UGameplayStatics::PlaySound2D(this, ThunderSound, ThunderVolume, FMath::FRandRange(0.85f, 1.1f));
		}
	}
}

void AForestSky::Strike(const FVector& View)
{
	const float Angle = FMath::FRandRange(0.0f, 2.0f * PI);
	const float Distance = FMath::FRandRange(2500.0f, 9000.0f);
	const FVector Ground2D = View + FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0.0f) * Distance;
	const FVector Base(Ground2D.X, Ground2D.Y, GroundHeight(Ground2D.X, Ground2D.Y));
	const float Height = FMath::Max(View.Z, Base.Z) + FMath::FRandRange(5000.0f, 8000.0f) - Base.Z;
	if (Bolt)
	{
		// The bolt is a flat jagged ribbon in its XZ plane: turn it to face the player.
		const float Yaw = (View - Base).Rotation().Yaw - 90.0f;
		const float Mirror = FMath::RandBool() ? 1.0f : -1.0f;
		Bolt->SetWorldLocationAndRotation(Base, FRotator(0.0f, Yaw, 0.0f));
		Bolt->SetWorldScale3D(FVector(Height * Mirror, Height, Height));
	}
	if (Flash)
	{
		Flash->SetWorldRotation(FRotator(-45.0f, (View - Base).Rotation().Yaw, 0.0f));
	}
	FlashAge = 0.0f;
	ThunderDelay = Distance / 34300.0f + 0.15f;
	ThunderVolume = FMath::GetMappedRangeValueClamped(FVector2D(2500.0f, 9000.0f), FVector2D(1.0f, 0.45f), Distance);
}

void AForestSky::UpdateMist()
{
	UExponentialHeightFogComponent* Component = Fog ? Fog->GetComponent() : nullptr;
	if (!Component)
	{
		return;
	}
	// Mist pools in the low ground at dawn (and a little in the evening), more
	// after rain, and the wind blows it away.  It is a second, low fog layer.
	const float Dawn = FMath::Clamp(1.0f - FMath::Abs(Hour - 6.5f) / 2.5f, 0.0f, 1.0f);
	const float Evening = 0.4f * FMath::Clamp(1.0f - FMath::Abs(Hour - 21.0f) / 3.0f, 0.0f, 1.0f);
	const float Calm = 1.0f - 0.8f * FMath::Clamp(Mix.Wind * 1.5f, 0.0f, 1.0f);
	const float Valley = FMath::Clamp(Mix.Mist + (Dawn + Evening) * (0.55f + 0.45f * WetSurfaces) * Calm, 0.0f, 1.2f);
	Component->SetSecondFogDensity(ValleyFogDensity + FogDensity * 6.0f * Valley);
	Component->SetSecondFogHeightFalloff(1.2f);
	Component->SetSecondFogHeightOffset(ValleyHeight + 150.0f - Fog->GetActorLocation().Z);
}

void AForestSky::UpdateSounds()
{
	if (RainSound && RainSound->IsPlaying())
	{
		RainSound->SetVolumeMultiplier(FMath::Max(0.001f, FMath::Pow(Mix.Rain, 0.8f) * 0.9f * (1.0f - 0.55f * Indoors) * ForestSettings::NatureMultiplier()));
	}
	if (WindSound && WindSound->IsPlaying())
	{
		const float Blow = FMath::Clamp((Mix.Wind - 0.1f) / 0.9f, 0.0f, 1.0f);
		WindSound->SetVolumeMultiplier(FMath::Max(0.001f, Blow * 0.8f * ForestSettings::NatureMultiplier()));
		WindSound->SetPitchMultiplier(0.85f + 0.3f * Blow);
	}
}

void AForestSky::ApplySun(float Elevation)
{
	const float Angle = (Hour - 6.0f) / 12.0f;                 // 0 at sunrise, 1 at sunset
	const float Yaw = SunriseYaw + Angle * 180.0f;
	const float Pitch = -Elevation * NoonElevation;              // negative pitch points down: sun above
	// Below the horizon the sun still lights the sky (twilight) but no longer the
	// ground; it fades out once the blue hour is over.
	const float Day01 = Smooth(-17.0f, -10.0f, Elevation * NoonElevation);
	// Clouds dim the sun, except in a sun shower.
	const float Shade = 1.0f - (0.8f * Mix.Clouds + 0.15f * Mix.Rain) * (1.0f - Mix.Sunny);
	if (Sun)
	{
		Sun->SetActorRotation(FRotator(Pitch, Yaw, 0.0f));
		if (UDirectionalLightComponent* Light = Cast<UDirectionalLightComponent>(Sun->GetLightComponent()))
		{
			// Its colour is set by UpdateMoods.
			Light->SetIntensity(SunIntensity * Day01 * Shade);
		}
	}
}

void AForestSky::ApplyWeather(float DeltaSeconds, float Night)
{
	// Surfaces get wet fast in the rain and dry slowly; snow settles and melts slowly.
	WetSurfaces = Approach(WetSurfaces, Mix.Rain > 0.05f ? 1.0f : 0.0f, DeltaSeconds, Mix.Rain > 0.05f ? 0.25f : 0.03f);
	SnowCover = Approach(SnowCover, Mix.Snow > 0.05f ? 1.0f : 0.0f, DeltaSeconds, Mix.Snow > 0.05f ? 0.05f : 0.02f);
	SetParameter(TEXT("Wet"), WetSurfaces);
	SetParameter(TEXT("Snow"), SnowCover);
	SetParameter(TEXT("Night"), Night);
	SetParameter(TEXT("Clouds"), Mix.Clouds);
	SetParameter(TEXT("Wind"), Mix.Wind);

	auto Fall = [](AActor* Actor, UMaterialInstanceDynamic* Material, float BaseOpacity, float Amount)
	{
		if (!Actor)
		{
			return;
		}
		Actor->SetActorHiddenInGame(Amount < 0.02f);
		if (Material)
		{
			Material->SetScalarParameterValue(TEXT("Opacity"), BaseOpacity * FMath::Clamp(Amount * 1.3f, 0.0f, 1.3f));
		}
	};
	// The rain falls in a box around the camera, roofs or not: under the player's
	// roof it fades away (and the drumming on the roof gets softer, see UpdateSounds).
	bool bUnderRoof = false;
	const UForestBlocks* Blocks = UForestBlocks::Get(this);
	const APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
	if (Blocks && Player)
	{
		FVector Spot;
		const FVector Where = Player->GetActorLocation();
		bUnderRoof = Blocks->IsHome(Where) || Blocks->FindRoofSpot(Where, 110.0f, Spot);
	}
	Indoors = FMath::FInterpConstantTo(Indoors, bUnderRoof ? 1.0f : 0.0f, DeltaSeconds, 2.5f);
	Fall(RainActor, RainMaterial, RainOpacity, Mix.Rain * (1.0f - Indoors));
	Fall(SnowActor, SnowMaterial, SnowOpacity, Mix.Snow * (1.0f - Indoors));

	// The fog's colour and density follow the hour: see UpdateMoods.
}

void AForestSky::UpdateMoods(float DeltaSeconds, float SunDegrees)
{
	const FSkyMood& Mood = GMoods[MoodIndex()];
	const float Twilight = TwilightWeight(SunDegrees);
	const float Overcast = Mix.Clouds * (1.0f - Mix.Sunny);
	// The mood shows fully on a clear or broken sky; a grey lid of clouds hides most of it.
	const float Strength = Twilight * (1.0f - 0.7f * Overcast);
	// Each day also has its own air: crisp and deep blue, or milky and soft, more or fewer clouds.
	const int32 DayEvent = Day * 2 + 7;
	const float DayHaze = FMath::Lerp(0.7f, 1.5f, Dice(SkySeed, DayEvent, 2));
	const float DayCover = FMath::Lerp(-0.25f, 0.2f, Dice(SkySeed, DayEvent, 3));
	const FLinearColor Glow = FMath::Lerp(FLinearColor(1.0f, 0.6f, 0.4f), Mood.Glow, Strength);
	// How warm the light is: strongest with the sun just above the horizon.
	const float Golden = Smooth(20.0f, 3.0f, SunDegrees) * Smooth(-5.0f, 0.0f, SunDegrees);

	// The air.  The atmosphere is rebuilt when it changes, so only when it really does.
	auto Changed = [this](FName Key, float Value)
	{
		float& Last = LastSet.FindOrAdd(Key, -1.0e9f);
		if (FMath::Abs(Last - Value) < FMath::Abs(Value) * 0.002f) return false;
		Last = Value;
		return true;
	};
	if (Atmosphere)
	{
		const float Mie = BaseMie * FMath::Lerp(DayHaze, Mood.Mie, Twilight) * (1.0f + 1.5f * Mix.Mist + 0.8f * Mix.Rain);
		const float Ozone = BaseOzone * FMath::Lerp(1.0f, Mood.Ozone, Twilight);
		const float Rayleigh = BaseRayleigh * FMath::Lerp(1.0f, Mood.Rayleigh, Twilight);
		if (Changed(TEXT("Mie"), Mie)) Atmosphere->SetMieScatteringScale(Mie);
		if (Changed(TEXT("Ozone"), Ozone)) Atmosphere->SetOtherAbsorptionScale(Ozone);
		if (Changed(TEXT("Rayleigh"), Rayleigh)) Atmosphere->SetRayleighScatteringScale(Rayleigh);
	}

	// The eye gets used to the dark: the twilight glows instead of going black.
	float Wanted = DayExposure + Along({
		{-90.0f, Grey(NightExposure)}, {-16.0f, Grey(NightExposure)}, {-10.0f, Grey(BlueHourExposure)},
		{-5.0f, Grey(BlueHourExposure + 0.3f)}, {-2.0f, Grey(-2.4f)}, {0.0f, Grey(-1.4f)}, {4.0f, Grey(-0.5f)},
		{12.0f, Grey(0.0f)}}, SunDegrees).R;
	Wanted -= 0.6f * Overcast * Smooth(-4.0f, 6.0f, SunDegrees);
	Exposure = FMath::Abs(Exposure - Wanted) > 3.0f ? Wanted : Approach(Exposure, Wanted, DeltaSeconds, 2.0f);
	if (Grading)
	{
		Grading->Settings.bOverride_AutoExposureMinBrightness = true;
		Grading->Settings.bOverride_AutoExposureMaxBrightness = true;
		Grading->Settings.AutoExposureMinBrightness = Exposure;
		Grading->Settings.AutoExposureMaxBrightness = Exposure;
	}
	// A colour meant for the screen becomes a light value for this exposure.
	const float ToLight = FMath::Pow(2.0f, Exposure - DayExposure);

	// The haze takes the colours of the hour.
	if (UExponentialHeightFogComponent* Component = Fog ? Fog->GetComponent() : nullptr)
	{
		const FLinearColor Lavender(0.15f, 0.11f, 0.21f);
		const FLinearColor Dark(0.010f, 0.014f, 0.03f);
		FLinearColor Colour = Along({
			{-90.0f, Dark}, {-15.0f, Dark}, {-8.0f, FLinearColor(0.02f, 0.025f, 0.055f)},
			{-4.0f, FMath::Lerp(Lavender, Glow * 0.18f, 0.3f)}, {0.0f, FMath::Lerp(Lavender, Glow * 0.3f, 0.6f)},
			{6.0f, FMath::Lerp(FogColor * 0.6f, Glow * 0.45f, 0.6f)}, {20.0f, FogColor}}, SunDegrees);
		// Under clouds the haze turns grey; lightning lights it up for a blink.
		const float Light = Colour.GetLuminance();
		Colour = FMath::Lerp(Colour, FLinearColor(Light, Light * 1.03f, Light * 1.12f), Overcast * 0.75f);
		Colour = FMath::Lerp(Colour, FLinearColor(0.55f, 0.6f, 0.8f), FMath::Clamp(FlashGlow * 0.6f, 0.0f, 1.0f));
		Component->SetFogInscatteringColor(Colour * ToLight);
		// The glow around the low sun.
		const FLinearColor SunGlow = FMath::Lerp(BaseSunGlow, Glow * 1.3f, Golden) * Smooth(-6.0f, -1.0f, SunDegrees) * (1.0f - 0.8f * Overcast);
		Component->SetDirectionalInscatteringColor(SunGlow * ToLight);
		Component->SetDirectionalInscatteringExponent(FMath::Lerp(4.0f, 9.0f, Golden));
		Component->SetFogDensity(FogDensity * (1.0f + 3.0f * Mix.Mist + 1.0f * Mix.Rain + 0.5f * Mix.Clouds) * FMath::Lerp(1.0f, Mood.Haze, Twilight));
	}

	// The clouds follow the weather, and catch the colours at dusk and dawn.
	if (CloudMaterial)
	{
		const float Storm = FMath::Clamp((Mix.Wind - 0.6f) / 0.4f, 0.0f, 1.0f) * FMath::Clamp(Mix.Rain * 1.2f, 0.0f, 1.0f);
		const float Cover = BaseCover + FMath::Lerp(-0.05f, 0.6f, Mix.Clouds) + DayCover * (1.0f - Twilight) + Mood.Cover * Twilight * (1.0f - Overcast);
		CloudMaterial->SetScalarParameterValue(TEXT("Cloud_GlobalCoverage"), Cover);
		CloudMaterial->SetScalarParameterValue(TEXT("Cloud_GlobalDensity"), BaseCloudDensity * (1.0f + 1.2f * Mix.Rain) * FMath::Lerp(1.0f, Mood.Density, Twilight));
		CloudMaterial->SetScalarParameterValue(TEXT("StormClouds"), Storm);
		FLinearColor Albedo = FMath::Lerp(BaseCloudAlbedo, Mood.CloudTint, Twilight * 0.6f) * (1.0f - 0.35f * Mix.Rain);
		Albedo.A = BaseCloudAlbedo.A;
		CloudMaterial->SetVectorParameterValue(TEXT("Cloud_AlbedoColor"), Albedo);
	}

	// The low sun takes the mood's colour (the air already reddens it a little).
	if (Sun)
	{
		if (UDirectionalLightComponent* Light = Cast<UDirectionalLightComponent>(Sun->GetLightComponent()))
		{
			Light->SetLightColor(FMath::Lerp(SunColor, FMath::Lerp(SunColor, Glow, 0.55f), Golden));
		}
	}
}

void AForestSky::UpdateNightSky(float SunDegrees, const FVector& View)
{
	// The first stars come out in the blue hour; clouds passing in front hide them by themselves.
	const float Starlight = Smooth(-2.5f, -12.0f, SunDegrees) * (1.0f - 0.35f * Mix.Clouds);

	// The sky turns around the celestial pole, 50 degrees up in the north (+X).
	const FVector Pole = FRotator(50.0f, 0.0f, 0.0f).Vector();
	const float Turn = (Hour / 24.0f + Day * 0.003f) * 2.0f * PI;
	const FQuat Turning = FQuat(Pole, -Turn) * FQuat(FRotator(20.0f, 35.0f, 0.0f));
	if (Stars)
	{
		Stars->SetWorldLocationAndRotation(View, Turning);
		Stars->SetVisibility(Starlight > 0.001f);
	}

	// The moon: its phases in LunarDays, full on the first night.  It rises later
	// every day; lit by the sun, its sphere shows the phase by itself.
	const float Phase = FMath::Frac(((Day - 1) + Hour / 24.0f) / LunarDays + 0.5f);
	const float MoonHour = Hour - Phase * 24.0f;
	const float MoonDegrees = FMath::Sin((MoonHour - 6.0f) / 12.0f * PI) * NoonElevation * 0.9f;
	const FRotator MoonPath(-MoonDegrees, SunriseYaw + (MoonHour - 6.0f) / 12.0f * 180.0f, 0.0f);
	const float Lit = 0.5f * (1.0f - FMath::Cos(2.0f * PI * Phase));
	MoonGlow = Lit * Smooth(-2.0f, 4.0f, MoonDegrees);
	if (MoonLight)
	{
		MoonLight->SetWorldRotation(MoonPath);
		MoonLight->SetIntensity((0.06f + 0.24f * MoonGlow) * (1.0f - 0.7f * Mix.Clouds) * Smooth(0.0f, -8.0f, SunDegrees));
	}
	if (Moon)
	{
		const float Distance = SkyDistance * 0.9f;
		Moon->SetWorldLocation(View - MoonPath.Vector() * Distance);
		Moon->SetWorldScale3D(FVector(Distance * FMath::Tan(FMath::DegreesToRadians(MoonSize * 0.5f))));
		Moon->SetVisibility(MoonDegrees > -4.0f && Lit > 0.02f);
		if (MoonMaterial && Sun)
		{
			const FVector ToSun = -Sun->GetActorForwardVector();
			MoonMaterial->SetVectorParameterValue(TEXT("SunDirection"), FLinearColor(ToSun.X, ToSun.Y, ToSun.Z, 0.0f));
			MoonMaterial->SetScalarParameterValue(TEXT("Brightness"), FMath::Lerp(0.9f, 3.5f, Starlight));
		}
	}

	// The Milky Way needs a dark, clear, moonless sky, once the blue hour is over.
	const float Deep = Smooth(-8.0f, -16.0f, SunDegrees);
	const float Galaxy = Starlight * Deep * (1.0f - 0.8f * MoonGlow) * (1.0f - 0.8f * Mix.Clouds);
	if (MilkyWay)
	{
		MilkyWay->SetVisibility(Galaxy > 0.001f);
	}

	// Northern lights on some nights only (more often in winter), breathing slowly.
	const int32 NightEvent = Day + (Hour < 12.0f ? -1 : 0);
	const float Chance = bWinter ? 0.55f : 0.22f;
	const float Tonight = Dice(SkySeed, NightEvent, 4) < Chance ? FMath::Lerp(0.5f, 1.2f, Dice(SkySeed, NightEvent, 5)) : 0.0f;
	const float Lights = Starlight * Deep * Tonight * (1.0f - Mix.Clouds) * (0.65f + 0.35f * FMath::Sin(Time * 0.07f));
	if (Aurora)
	{
		Aurora->SetWorldLocationAndRotation(View, FRotator::ZeroRotator);
		Aurora->SetVisibility(Lights > 0.001f);
	}

	SetParameter(TEXT("Starlight"), Starlight);
	SetParameter(TEXT("MilkyWay"), Galaxy);
	SetParameter(TEXT("Aurora"), Lights);
}

void AForestSky::SetParameter(FName Name, float Value)
{
	if (WeatherParameters)
	{
		UKismetMaterialLibrary::SetScalarParameterValue(this, WeatherParameters, Name, Value);
	}
}

FString AForestSky::Describe() const
{
	const int32 Hours = FMath::FloorToInt(Hour);
	const int32 Minutes = FMath::FloorToInt((Hour - Hours) * 60.0f);
	return FOREST_PRINTF(TEXT("Day %d  -  %02d:%02d  -  %s"), TEXT("Jour %d  -  %02d:%02d  -  %s"),
		Day, Hours, Minutes, *ForestLanguage::Weather(Current));
}

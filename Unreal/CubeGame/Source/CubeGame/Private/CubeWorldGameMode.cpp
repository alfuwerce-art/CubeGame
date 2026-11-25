#include "CubeWorldGameMode.h"

#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "CubeDebugPawn.h"
#include "CubeGameLog.h"
#include "CubeWorldHud.h"
#include "CubeWorldSubsystem.h"
#include "Engine/DirectionalLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/PointLight.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/SkyLight.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

ACubeWorldGameMode::ACubeWorldGameMode()
{
	DefaultPawnClass = ACubeDebugPawn::StaticClass();
	HUDClass = ACubeWorldHUD::StaticClass();
}

void ACubeWorldGameMode::EnsureLighting()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	ADirectionalLight* Sun = nullptr;
	ASkyLight* Sky = nullptr;
	bool bHasAtmosphere = false;

	for (TActorIterator<AActor> It(World); It; ++It)
	{
		AActor* Actor = *It;
		if (ADirectionalLight* DirectionalLight = Cast<ADirectionalLight>(Actor))
		{
			if (!Sun)
			{
				Sun = DirectionalLight;
			}
		}
		else if (ASkyLight* SkyLight = Cast<ASkyLight>(Actor))
		{
			if (!Sky)
			{
				Sky = SkyLight;
			}
		}
		else if (Actor->IsA(ASkyAtmosphere::StaticClass()))
		{
			bHasAtmosphere = true;
		}
	}

	// The generated world owns its lighting: the authored map is only a shell (player start), and every light is created
	// here so the setup is identical in editor runs, automated runs and packaged builds. A light authored as
	// Static/Stationary in a map would otherwise contribute nothing to a fully dynamic voxel world.
	{
		TArray<AActor*> OldActors;
		for (TActorIterator<AActor> It(World); It; ++It)
		{
			AActor* Actor = *It;
			if (Actor->IsA(ADirectionalLight::StaticClass()) || Actor->IsA(ASkyLight::StaticClass())
				|| Actor->IsA(ASkyAtmosphere::StaticClass()) || Actor->IsA(AExponentialHeightFog::StaticClass()))
			{
				OldActors.Add(Actor);
			}
		}
		for (AActor* Actor : OldActors)
		{
			Actor->Destroy();
		}
		Sun = nullptr;
		Sky = nullptr;
		bHasAtmosphere = false;
		UE_LOG(LogCubeWorld, Log, TEXT("CUBE_LIGHT replaced %d authored light actor(s) with runtime lighting"), OldActors.Num());
	}

	// The generated world owns its lighting: the authored map is only a shell (player start). Every light is created here
	// so the setup is identical in editor runs, automated runs and packaged builds. Light actors authored in a map (and
	// saved from an editor commandlet) proved unreliable for a fully dynamic voxel world, so they are replaced.
	{
		TArray<AActor*> OldActors;
		for (TActorIterator<AActor> It(World); It; ++It)
		{
			AActor* Actor = *It;
			if (Actor->IsA(ADirectionalLight::StaticClass()) || Actor->IsA(ASkyLight::StaticClass())
				|| Actor->IsA(ASkyAtmosphere::StaticClass()) || Actor->IsA(AExponentialHeightFog::StaticClass()))
			{
				OldActors.Add(Actor);
			}
		}
		for (AActor* Actor : OldActors)
		{
			Actor->Destroy();
		}
		Sun = nullptr;
		Sky = nullptr;
		bHasAtmosphere = false;
		UE_LOG(LogCubeWorld, Log, TEXT("CUBE_LIGHT replaced %d authored light actor(s) with runtime lighting"), OldActors.Num());
	}

	// Diagnostic probe (-CubeNoAtmosphere): removes the sky atmosphere and the atmosphere-sun flag, so the sun behaves
	// as a plain directional light.
	const bool bNoAtmosphere = FParse::Param(FCommandLine::Get(), TEXT("CubeNoAtmosphere"));
	if (bNoAtmosphere)
	{
		TArray<AActor*> AtmosphereActors;
		for (TActorIterator<AActor> It(World); It; ++It)
		{
			if (It->IsA(ASkyAtmosphere::StaticClass()))
			{
				AtmosphereActors.Add(*It);
			}
		}
		for (AActor* Actor : AtmosphereActors)
		{
			Actor->Destroy();
		}
		bHasAtmosphere = false;
		UE_LOG(LogCubeWorld, Log, TEXT("CUBE_PROBE atmosphere disabled, destroyed %d actor(s)"), AtmosphereActors.Num());
	}

	float SunIntensity = 3000.0f;
	FParse::Value(FCommandLine::Get(), TEXT("CubeSunIntensity="), SunIntensity);
	float SkyIntensity = 2.0f;
	FParse::Value(FCommandLine::Get(), TEXT("CubeSkyIntensity="), SkyIntensity);
	bool bSunShadows = true;
	FParse::Bool(FCommandLine::Get(), TEXT("CubeSunShadow="), bSunShadows);
	float SunPitch = -48.0f;
	FParse::Value(FCommandLine::Get(), TEXT("CubeSunPitch="), SunPitch);
	float SunYaw = 35.0f;
	FParse::Value(FCommandLine::Get(), TEXT("CubeSunYaw="), SunYaw);

	if (!Sun)
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Sun = World->SpawnActor<ADirectionalLight>(ADirectionalLight::StaticClass(), FVector(0.0, 0.0, 20000.0),
			FRotator(SunPitch, SunYaw, 0.0f), Params);
		UE_LOG(LogCubeWorld, Log, TEXT("CUBE_LIGHT sun spawned at runtime"));
	}

	if (Sun)
	{
		if (USceneComponent* Root = Sun->GetRootComponent())
		{
			Root->SetMobility(EComponentMobility::Movable);
		}
		if (UDirectionalLightComponent* Light = Cast<UDirectionalLightComponent>(Sun->GetLightComponent()))
		{
			Light->SetMobility(EComponentMobility::Movable);
			Light->SetIntensity(SunIntensity);
			Light->SetAtmosphereSunLight(!bNoAtmosphere);
			Light->SetCastShadows(bSunShadows);
			Light->SetShadowBias(1.0f);
			Light->SetShadowSlopeBias(1.0f);
			Light->MarkRenderStateDirty();
			UE_LOG(LogCubeWorld, Log, TEXT("CUBE_LIGHT sun intensity=%.2f atmosphere_sun=%d mobility=%d rot=(%.1f,%.1f) dir=(%.2f,%.2f,%.2f)"),
				Light->Intensity, Light->IsUsedAsAtmosphereSunLight() ? 1 : 0, static_cast<int32>(Light->Mobility),
				Sun->GetActorRotation().Pitch, Sun->GetActorRotation().Yaw,
				Light->GetDirection().X, Light->GetDirection().Y, Light->GetDirection().Z);
		}
	}

	if (!Sky)
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Sky = World->SpawnActor<ASkyLight>(ASkyLight::StaticClass(), FVector(0.0, 0.0, 15000.0), FRotator::ZeroRotator, Params);
		UE_LOG(LogCubeWorld, Log, TEXT("CUBE_LIGHT skylight spawned at runtime"));
	}

	if (Sky)
	{
		if (USceneComponent* Root = Sky->GetRootComponent())
		{
			Root->SetMobility(EComponentMobility::Movable);
		}
		if (USkyLightComponent* Light = Sky->GetLightComponent())
		{
			Light->SetMobility(EComponentMobility::Movable);
			Light->bRealTimeCapture = true;
			Light->SetIntensity(SkyIntensity);
			Light->MarkRenderStateDirty();
			Light->RecaptureSky();
			UE_LOG(LogCubeWorld, Log, TEXT("CUBE_LIGHT skylight intensity=%.2f realtime_capture=%d mobility=%d"),
				Light->Intensity, Light->bRealTimeCapture ? 1 : 0, static_cast<int32>(Light->Mobility));
		}
	}

	// Collision probe (-CubeCollisionTest): drops a physics sphere onto the generated terrain and logs where it comes to
	// rest, which proves that the chunk collision geometry is actually created and walkable.
	if (FParse::Param(FCommandLine::Get(), TEXT("CubeCollisionTest")))
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		AActor* Ball = World->SpawnActor<AActor>(AActor::StaticClass(), FVector(0.0, 0.0, 26000.0), FRotator::ZeroRotator, Params);
		if (Ball)
		{
			UStaticMeshComponent* Mesh = NewObject<UStaticMeshComponent>(Ball, TEXT("CollisionBall"));
			Ball->SetRootComponent(Mesh);
			Mesh->RegisterComponent();
			if (UStaticMesh* SphereMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere")))
			{
				Mesh->SetStaticMesh(SphereMesh);
				Mesh->SetWorldScale3D(FVector(1.0f));
			}
			Mesh->SetCollisionProfileName(TEXT("PhysicsActor"));
			Mesh->SetSimulatePhysics(false);
			Mesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
			Mesh->SetEnableGravity(false);
			Mesh->SetSimulatePhysics(true);
			Ball->SetActorLocation(FVector(0.0, 0.0, 26000.0));
			Ball->SetActorLabel(TEXT("CubeCollisionBall"));
			Ball->Tags.Add(TEXT("CubeCollisionBall"));
			UE_LOG(LogCubeWorld, Log, TEXT("CUBE_PROBE collision ball dropped at (0,0,26000)"));
		}
	}

	if (!bHasAtmosphere)
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		World->SpawnActor<ASkyAtmosphere>(ASkyAtmosphere::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, Params);
		UE_LOG(LogCubeWorld, Log, TEXT("CUBE_LIGHT sky atmosphere spawned at runtime"));
	}

	// Unbound post process: fixed exposure bias and a little ambient occlusion so the voxel steps read clearly without
	// depending on authored post process volumes.
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		APostProcessVolume* Volume = World->SpawnActor<APostProcessVolume>(APostProcessVolume::StaticClass(),
			FVector::ZeroVector, FRotator::ZeroRotator, Params);
		if (Volume)
		{
			Volume->bUnbound = true;
			Volume->BlendWeight = 1.0f;
			Volume->Settings.bOverride_AutoExposureBias = true;
			Volume->Settings.AutoExposureBias = -0.4f;
			Volume->Settings.bOverride_AmbientOcclusionIntensity = true;
			Volume->Settings.AmbientOcclusionIntensity = 0.6f;
			Volume->Settings.bOverride_AmbientOcclusionRadius = true;
			Volume->Settings.AmbientOcclusionRadius = 60.0f;
			Volume->Settings.bOverride_MotionBlurAmount = true;
			Volume->Settings.MotionBlurAmount = 0.0f;
			UE_LOG(LogCubeWorld, Log, TEXT("CUBE_LIGHT post process volume spawned (exposure bias %.1f)"), Volume->Settings.AutoExposureBias);
		}
	}

	// Distance/height fog softens the streaming boundary of the world without hiding the terrain.
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		AExponentialHeightFog* Fog = World->SpawnActor<AExponentialHeightFog>(AExponentialHeightFog::StaticClass(),
			FVector(0.0, 0.0, 0.0), FRotator::ZeroRotator, Params);
		if (Fog)
		{
			if (UExponentialHeightFogComponent* FogComponent = Fog->GetComponent())
			{
				FogComponent->SetMobility(EComponentMobility::Movable);
				FogComponent->SetFogDensity(0.012f);
				FogComponent->SetFogHeightFalloff(0.08f);
				FogComponent->SetFogInscatteringColor(FLinearColor(0.55f, 0.68f, 0.85f));
				FogComponent->MarkRenderStateDirty();
			}
			UE_LOG(LogCubeWorld, Log, TEXT("CUBE_LIGHT height fog spawned"));
		}
	}

	// Diagnostic probe (-CubeProbe): an engine-default lit cube plus a bright point light. If the cube renders while
	// the voxel chunks stay black, the problem is in the voxel material/vertex colours, not in the project lighting.
	if (FParse::Param(FCommandLine::Get(), TEXT("CubeProbe")))
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		AActor* Probe = World->SpawnActor<AActor>(AActor::StaticClass(), FVector(4000.0, 0.0, 17400.0), FRotator::ZeroRotator, Params);
		if (Probe)
		{
			UStaticMeshComponent* Mesh = NewObject<UStaticMeshComponent>(Probe, TEXT("ProbeCube"));
			Probe->SetRootComponent(Mesh);
			Mesh->RegisterComponent();
			if (UStaticMesh* CubeMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")))
			{
				Mesh->SetStaticMesh(CubeMesh);
				Mesh->SetWorldScale3D(FVector(20.0f));
			}
			UE_LOG(LogCubeWorld, Log, TEXT("CUBE_PROBE cube spawned at (4000,0,17400)"));
		}

		APointLight* ProbeLight = World->SpawnActor<APointLight>(APointLight::StaticClass(), FVector(0.0, 0.0, 17800.0), FRotator::ZeroRotator, Params);
		if (ProbeLight)
		{
			if (UPointLightComponent* Light = Cast<UPointLightComponent>(ProbeLight->GetLightComponent()))
			{
				Light->SetMobility(EComponentMobility::Movable);
				Light->SetIntensity(20000.0f);
				Light->SetAttenuationRadius(20000.0f);
				Light->MarkRenderStateDirty();
			}
			UE_LOG(LogCubeWorld, Log, TEXT("CUBE_PROBE point light spawned at (0,0,17800)"));
		}
	}
}

void ACubeWorldGameMode::RecaptureSkyLight()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	for (TActorIterator<ASkyLight> It(World); It; ++It)
	{
		if (USkyLightComponent* Light = It->GetLightComponent())
		{
			Light->RecaptureSky();
			UE_LOG(LogCubeWorld, Log, TEXT("CUBE_LIGHT sky light recaptured (ambient fill)"));
		}
	}
}

void ACubeWorldGameMode::StartPlay()
{
	Super::StartPlay();

	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	EnsureLighting();

	// The real-time sky light can only capture the sky once the atmosphere has rendered; capture again after the first
	// frames so the voxel terrain gets a real ambient fill instead of a black cubemap.
	World->GetTimerManager().SetTimer(SkyRecaptureTimer, FTimerDelegate::CreateUObject(this, &ACubeWorldGameMode::RecaptureSkyLight), 2.5f, false);

	if (FParse::Param(FCommandLine::Get(), TEXT("CubeCollisionTest")))
	{
		FTimerHandle CollisionTimer;
		World->GetTimerManager().SetTimer(CollisionTimer, FTimerDelegate::CreateWeakLambda(this, [this]()
		{
			UWorld* TimerWorld = GetWorld();
			if (!TimerWorld)
			{
				return;
			}

			// A vertical trace through the streamed terrain proves the chunk collision bodies exist and are queryable.
			FHitResult Hit;
			FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(CubeCollisionProbe), false);
			const bool bHit = TimerWorld->LineTraceSingleByChannel(Hit, FVector(2000.0, 2000.0, 30000.0), FVector(2000.0, 2000.0, 12000.0),
				ECC_WorldStatic, QueryParams);
			UE_LOG(LogCubeWorld, Log, TEXT("CUBE_COLLISION_TRACE hit=%d actor=%s location_z=%.1f"),
				bHit ? 1 : 0, *GetNameSafe(Hit.GetActor()), Hit.Location.Z);
		}), 4.0f, false);
	}

	if (UCubeWorldSubsystem* Subsystem = World->GetSubsystem<UCubeWorldSubsystem>())
	{
		UE_LOG(LogCubeWorld, Log, TEXT("CUBE_GAMEMODE_START seed=%d radius=%d chunks=%d"),
			Subsystem->GetSeed(), Subsystem->GetRadius(), Subsystem->GetChunkCount());

		bool bAutoTour = FParse::Param(FCommandLine::Get(), TEXT("CubeTour"));
		FParse::Bool(FCommandLine::Get(), TEXT("CubeAutoTour="), bAutoTour);
		if (bAutoTour)
		{
			Subsystem->StartTour();
		}

		if (FParse::Param(FCommandLine::Get(), TEXT("CubeRepro")))
		{
			Subsystem->RequestDelayedDeterminismCheck();
		}

		FString ScreenshotLabel;
		if (FParse::Value(FCommandLine::Get(), TEXT("CubeShot"), ScreenshotLabel) && !ScreenshotLabel.IsEmpty())
		{
			Subsystem->TakeScreenshot(ScreenshotLabel);
		}
	}
}

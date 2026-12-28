#include "CubeWorldGameMode.h"
#include "CubeScaleReview.h"

#include "Animation/AnimSequence.h"
#include "Animation/SkeletalMeshActor.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "CubeHorizon.h"
#include "Components/PointLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "CubeDebugPawn.h"
#include "CubeWalkProbe.h"
#include "CubeChunkActor.h"
#include "CubeGameLog.h"
#include "CubeWorldHud.h"
#include "CubeWorldLayout.h"
#include "CubeWorldSubsystem.h"
#include "Engine/DirectionalLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/PointLight.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/SkyLight.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

ACubeWorldGameMode::ACubeWorldGameMode()
{
	const bool bWalking = ACubeWalkProbe::Requested();
	DefaultPawnClass = bWalking ? ACubeWalkProbe::StaticClass() : ACubeDebugPawn::StaticClass();
	// Flight controls and scale-review shortcuts do not apply on foot.
	HUDClass = bWalking ? nullptr : ACubeWorldHUD::StaticClass();
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;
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
	// Fill the unlit vertical faces of centimetre-scale steps with sky light.
	float SkyIntensity = 16.0f;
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
			// DirectionalLight's default component rotation can be composed
			// with the spawn rotation. Apply the requested world angle once.
			Sun->SetActorRotation(FRotator(SunPitch, SunYaw, 0.0f));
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
				const bool bMeadow = FParse::Param(FCommandLine::Get(), TEXT("CubeMeadow"));
				const auto* MeadowWorld = World->GetSubsystem<UCubeWorldSubsystem>();
				const bool bHorizon = MeadowWorld && MeadowWorld->GetRadius() == 3 && FCubeHorizon::Enabled();
				if (bMeadow)
				{
					FogComponent->SetWorldLocation(FVector(0, 0, 15000));
					FogComponent->SetStartDistance(bHorizon ? 2800.f : 1600.f);
				}
				FogComponent->SetFogDensity(bHorizon ? .32f : (bMeadow ? .85f : .012f));
				FogComponent->SetFogHeightFalloff(bMeadow ? .004f : .08f);
				// The outdoor exposure uses a 3000 lux sun. Match the meadow haze to
				// that exposure so distant hills fade toward daylight at the horizon.
				FogComponent->SetFogInscatteringColor(bHorizon ? FLinearColor(300.f, 530.f, 750.f) :
					(bMeadow ? FLinearColor(85.f, 142.f, 188.f) : FLinearColor(.55f, .68f, .85f)));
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

void ACubeWorldGameMode::RunCollisionProbe()
{
	UWorld* World = GetWorld();
	UCubeWorldSubsystem* Subsystem = World ? World->GetSubsystem<UCubeWorldSubsystem>() : nullptr;
	const bool bStreamReady = Subsystem && Subsystem->GetChunkCount() > 0 && Subsystem->GetPendingBuildCount() == 0;
	if (World)
	{
		++CollisionProbeAttempts;
		if (!bStreamReady && CollisionProbeAttempts < 60)
		{
			return;
		}
	}

	// A vertical trace through the streamed terrain under the player proves the chunk collision bodies exist and are
	// queryable where the world is actually streamed (fixed world coordinates can be unloaded by a fast tour).
	FVector TraceLoc = FVector(2000.0, 2000.0, 0.0);
	APawn* Pawn = World ? UGameplayStatics::GetPlayerPawn(World, 0) : nullptr;
	if (Pawn)
	{
		TraceLoc = Pawn->GetActorLocation();
	}
	FHitResult Hit;
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(CubeCollisionProbe), false);
	if (Pawn)
	{
		QueryParams.AddIgnoredActor(Pawn);
	}
	// A map prop below the terrain can answer before async collision cooking
	// finishes. Only an actual chunk is evidence of a successful probe.
	const bool bHit = World && World->LineTraceSingleByChannel(Hit, TraceLoc + FVector(0.0, 0.0, 8000.0), TraceLoc - FVector(0.0, 0.0, 8000.0),
		ECC_WorldStatic, QueryParams) && Cast<ACubeChunkActor>(Hit.GetActor()) != nullptr;
	if (World)
	{
		if (!bHit && CollisionProbeAttempts < 60) return;
		World->GetTimerManager().ClearTimer(CollisionProbeTimer);
	}
	UE_LOG(LogCubeWorld, Log, TEXT("CUBE_COLLISION_TRACE at=(%.0f,%.0f) hit=%d actor=%s location_z=%.1f pawn_z=%.0f settled=%d attempts=%d"),
		TraceLoc.X, TraceLoc.Y, bHit ? 1 : 0, *GetNameSafe(Hit.GetActor()), Hit.Location.Z, TraceLoc.Z, bStreamReady ? 1 : 0, CollisionProbeAttempts);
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
		CollisionProbeAttempts = 0;
		World->GetTimerManager().SetTimer(CollisionProbeTimer, FTimerDelegate::CreateUObject(this, &ACubeWorldGameMode::RunCollisionProbe), 0.5f, true, 0.5f);
	}

	if (UCubeWorldSubsystem* Subsystem = World->GetSubsystem<UCubeWorldSubsystem>())
	{
		UE_LOG(LogCubeWorld, Log, TEXT("CUBE_GAMEMODE_START seed=%d radius=%d chunks=%d"),
			Subsystem->GetSeed(), Subsystem->GetRadius(), Subsystem->GetChunkCount());

		bool bAutoTour = FParse::Param(FCommandLine::Get(), TEXT("CubeTour"));
		FParse::Bool(FCommandLine::Get(), TEXT("CubeAutoTour="), bAutoTour);
		if (CubeScaleReview::Enabled() && Subsystem->GetGenerator())
		{
			CubeScaleReview::Place(*World, *Subsystem->GetGenerator());
			bAutoTour = true;
		}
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

	// Visual review presentation: unmodified voxel male/female mannequins as scale references; optional frame-time flight.
	bReviewMode = !ACubeWalkProbe::Requested() && (CubeScaleReview::Enabled() || FParse::Param(FCommandLine::Get(), TEXT("CubeReview")));
	if (bReviewMode)
	{
		SetupReviewMannequin();
		bReviewFlight = FParse::Param(FCommandLine::Get(), TEXT("CubeReviewFlight"));
		FParse::Value(FCommandLine::Get(), TEXT("CubeReviewFlightSeconds="), ReviewFlightSeconds);
		FParse::Value(FCommandLine::Get(), TEXT("CubeReviewFlightWarmup="), ReviewFlightWarmupSeconds);
		const UCubeWorldSubsystem* ReviewSubsystem = World->GetSubsystem<UCubeWorldSubsystem>();
		UE_LOG(LogCubeWorld, Log, TEXT("CUBE_REVIEW enabled seed=%d voxel_uu=%.2f radius=%d flight=%d"),
			ReviewSubsystem ? ReviewSubsystem->GetSeed() : 0, ReviewSubsystem ? ReviewSubsystem->GetVoxelSizeUU() : 0.0f,
			ReviewSubsystem ? ReviewSubsystem->GetRadius() : 0, bReviewFlight ? 1 : 0);
	}
}

void ACubeWorldGameMode::SetupReviewMannequin()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	// Existing voxel mannequins from the project content: package names are Cyrillic, kept as-is.
	const FString MaleName = TEXT("\u043c\u0443\u0436\u0441\u043a\u043e\u0439_\u043c\u0430\u043d\u0435\u043a\u0435\u043d");
	const FString FemaleName = TEXT("\u0436\u0435\u043d\u0441\u043a\u0438\u0439_\u043c\u0430\u043d\u0435\u043a\u0435\u043d");
	const FString Folder = TEXT("/Game/ElfRangerMannequin/");
	USkeletalMesh* MaleMesh = LoadObject<USkeletalMesh>(nullptr, *(Folder + MaleName + TEXT(".") + MaleName));
	USkeletalMesh* FemaleMesh = LoadObject<USkeletalMesh>(nullptr, *(Folder + FemaleName + TEXT(".") + FemaleName));
	UAnimSequence* IdleAnim = LoadObject<UAnimSequence>(nullptr, TEXT("/Game/ElfRangerMannequin/Locomotion/Mannequin_Idle.Mannequin_Idle"));
	if (!MaleMesh || !FemaleMesh)
	{
		UE_LOG(LogCubeWorld, Error, TEXT("CUBE_REVIEW mannequin mesh missing male=%d female=%d"), MaleMesh ? 1 : 0, FemaleMesh ? 1 : 0);
	}

	auto SpawnMannequin = [World, IdleAnim](USkeletalMesh* Mesh, const TCHAR* TagName, float& OutFootZ) -> ASkeletalMeshActor*
	{
		if (!Mesh)
		{
			return nullptr;
		}
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		ASkeletalMeshActor* Actor = World->SpawnActor<ASkeletalMeshActor>(ASkeletalMeshActor::StaticClass(), FVector(0.0, 0.0, -100000.0),
			FRotator::ZeroRotator, Params);
		if (!Actor)
		{
			return nullptr;
		}
		Actor->SetActorLabel(TagName);
		Actor->Tags.Add(TagName);

		if (USkeletalMeshComponent* MeshComp = Actor->GetSkeletalMeshComponent())
		{
			MeshComp->SetSkeletalMeshAsset(Mesh);
			MeshComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			MeshComp->SetGenerateOverlapEvents(false);
			MeshComp->SetCanEverAffectNavigation(false);
			MeshComp->SetAnimationMode(EAnimationMode::AnimationSingleNode);
			if (IdleAnim)
			{
				MeshComp->SetAnimation(IdleAnim);
				MeshComp->Play(true);
			}
			// The mannequin materials are Substrate glTF instances, which render black while r.Substrate is off in this project.
			// Override only the component's display materials with a plain lit grey review material (flagged for skeletal
			// meshes); the source mesh and material assets stay untouched.
			UMaterialInterface* DisplayMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/CubeGame/Materials/M_CubeReviewDisplay.M_CubeReviewDisplay"));
			if (!DisplayMat)
			{
				DisplayMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
			}
			if (DisplayMat)
			{
				for (int32 Slot = 0; Slot < MeshComp->GetNumMaterials(); ++Slot)
				{
					MeshComp->SetMaterial(Slot, DisplayMat);
				}
				UE_LOG(LogCubeWorld, Log, TEXT("CUBE_REVIEW display_material=%s slots=%d"), *DisplayMat->GetPathName(), MeshComp->GetNumMaterials());
			}
			const FBoxSphereBounds Bounds = Mesh->GetImportedBounds();
			OutFootZ = Bounds.Origin.Z - Bounds.BoxExtent.Z;
			UE_LOG(LogCubeWorld, Log, TEXT("CUBE_REVIEW mannequin tag=%s mesh=%s idle=%d height_cm=%.1f foot_z=%.1f origin_z=%.1f"),
				TagName, *Mesh->GetName(), IdleAnim ? 1 : 0, Bounds.BoxExtent.Z * 2.0f, OutFootZ, Bounds.Origin.Z);
		}
		return Actor;
	};

	ReviewMannequinMale = SpawnMannequin(MaleMesh, TEXT("CubeReviewMannequinMale"), ReviewMaleFootZ);
	ReviewMannequinFemale = SpawnMannequin(FemaleMesh, TEXT("CubeReviewMannequinFemale"), ReviewFemaleFootZ);
	bReviewMannequinPlaced = false;
}

FVector ACubeWorldGameMode::TerrainTopWorld(const FVector2D& XY)
{
	UWorld* World = GetWorld();
	UCubeWorldSubsystem* Subsystem = World ? World->GetSubsystem<UCubeWorldSubsystem>() : nullptr;
	if (!Subsystem || !Subsystem->GetGenerator())
	{
		return FVector(XY.X, XY.Y, 0.0);
	}

	const double VoxelUU = static_cast<double>(Subsystem->GetVoxelSizeUU());
	const int32 Sub = Subsystem->GetVoxelSubdiv();
	const double StartFine = static_cast<double>(CubeWorldLayout::StartVoxel) * static_cast<double>(Sub);
	const int32 FineX = FMath::RoundToInt(XY.X / VoxelUU + StartFine);
	const int32 FineZ = FMath::RoundToInt(XY.Y / VoxelUU + StartFine);
	const int32 Top = Subsystem->GetGenerator()->FineSurfaceTop(FineX, FineZ);
	return FVector(XY.X, XY.Y, static_cast<double>(Top + 1) * VoxelUU);
}

void ACubeWorldGameMode::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (!bReviewMode)
	{
		return;
	}

	UpdateReview(DeltaSeconds);
	if (bReviewFlight)
	{
		UpdateReviewFlight(DeltaSeconds);
	}
}

void ACubeWorldGameMode::UpdateReview(float DeltaSeconds)
{
	UWorld* World = GetWorld();
	UCubeWorldSubsystem* Subsystem = World ? World->GetSubsystem<UCubeWorldSubsystem>() : nullptr;
	APawn* Pawn = World ? UGameplayStatics::GetPlayerPawn(World, 0) : nullptr;
	if (!Subsystem || !Pawn)
	{
		return;
	}

	const double Now = FPlatformTime::Seconds();
	const int32 CurrentSubdiv = Subsystem->GetVoxelSubdiv();
	const float CurrentVoxelSize = Subsystem->GetVoxelSizeUU();
	if (LastReviewSubdiv == 0)
	{
		LastReviewSubdiv = CurrentSubdiv;
		LastReviewVoxelSize = CurrentVoxelSize;
	}

	AController* Controller = Pawn->GetController();
	FRotator CamRot = Controller ? Controller->GetControlRotation() : Pawn->GetActorRotation();

	// Live voxel-size switch (keys 1..7): keep the camera at exactly the same world position and rotation while the
	// world restreams, otherwise the spawn logic would move the player back to the spawn point.
	if (CurrentSubdiv != LastReviewSubdiv)
	{
		UE_LOG(LogCubeWorld, Log, TEXT("CUBE_REVIEW_SWITCH from_uu=%.2f to_uu=%.2f seed=%d camera_loc=(%.1f,%.1f,%.1f) camera_rot=(%.1f,%.1f) chunk=(%d,%d)"),
			LastReviewVoxelSize, CurrentVoxelSize, Subsystem->GetSeed(), Pawn->GetActorLocation().X, Pawn->GetActorLocation().Y,
			Pawn->GetActorLocation().Z, CamRot.Pitch, CamRot.Yaw, Subsystem->GetPlayerChunk().X, Subsystem->GetPlayerChunk().Y);
		ReviewSavedCamLoc = Pawn->GetActorLocation();
		ReviewSavedCamRot = CamRot;
		bReviewRestoreCamera = true;
		ReviewRestoreUntil = Now + 12.0;
		ReviewRestoreSettledTime = -1.0;
		LastReviewSubdiv = CurrentSubdiv;
		LastReviewVoxelSize = CurrentVoxelSize;
	}

	if (bReviewRestoreCamera)
	{
		if (Now < ReviewRestoreUntil)
		{
			Pawn->SetActorLocation(ReviewSavedCamLoc, false, nullptr, ETeleportType::TeleportPhysics);
			if (Controller)
			{
				Controller->SetControlRotation(ReviewSavedCamRot);
			}
		}
		if (Subsystem->GetChunkCount() > 0 && Subsystem->GetPendingBuildCount() == 0)
		{
			if (ReviewRestoreSettledTime < 0.0)
			{
				ReviewRestoreSettledTime = Now + 0.5;
			}
			else if (Now >= ReviewRestoreSettledTime)
			{
				bReviewRestoreCamera = false;
				UE_LOG(LogCubeWorld, Log, TEXT("CUBE_REVIEW_RESTORED voxel_uu=%.2f camera_loc=(%.1f,%.1f,%.1f) camera_rot=(%.1f,%.1f) chunks=%d"),
					CurrentVoxelSize, Pawn->GetActorLocation().X, Pawn->GetActorLocation().Y, Pawn->GetActorLocation().Z,
					ReviewSavedCamRot.Pitch, ReviewSavedCamRot.Yaw, Subsystem->GetChunkCount());
			}
		}
		else
		{
			ReviewRestoreSettledTime = -1.0;
		}
	}

	if ((!ReviewMannequinMale && !ReviewMannequinFemale) || !Subsystem->GetGenerator())
	{
		return;
	}

	const float Distance = 360.0f;
	const float Spacing = 55.0f;
	FVector2D TargetXY;
	float DesiredFaceYaw = 0.0f;
	const bool bTourActive = Subsystem->IsTourActive();
	if (bTourActive && CubeScaleReview::Enabled() && Subsystem->ShouldShowTourMannequins())
	{
		const FIntPoint Plot = CubeScaleReview::Origin();
		TargetXY = FVector2D(Plot.X * 100.0 + 625.0, Plot.Y * 100.0 + 800.0);
		DesiredFaceYaw = 180.0f;
	}
	else if (bTourActive)
	{
		if (!Subsystem->ShouldShowTourMannequins())
		{
			if (ReviewMannequinMale)
			{
				ReviewMannequinMale->SetActorHiddenInGame(true);
			}
			if (ReviewMannequinFemale)
			{
				ReviewMannequinFemale->SetActorHiddenInGame(true);
			}
			return;
		}
		const FVector Dir = FRotator(0.0f, CamRot.Yaw, 0.0f).Vector();
		const FVector CamLoc = Pawn->GetActorLocation();
		TargetXY = FVector2D(CamLoc.X + Dir.X * Distance, CamLoc.Y + Dir.Y * Distance);
		DesiredFaceYaw = CamRot.Yaw + 180.0f;
	}
	else
	{
		if (!bReviewMannequinPlaced)
		{
			if (Subsystem->GetChunkCount() == 0 || Subsystem->GetPendingBuildCount() > 0)
			{
				return;
			}
			const FVector Dir = FRotator(0.0f, CamRot.Yaw, 0.0f).Vector();
			const FVector Loc = Pawn->GetActorLocation();
			ReviewMannequinXY = FVector2D(Loc.X + Dir.X * Distance, Loc.Y + Dir.Y * Distance);
			bReviewMannequinPlaced = true;
			const FVector Snap = TerrainTopWorld(ReviewMannequinXY);
			UE_LOG(LogCubeWorld, Log, TEXT("CUBE_REVIEW_MANNEQUINS placed_voxel_uu=%.2f center_xy=(%.1f,%.1f) surface_z=%.1f camera=(%.1f,%.1f,%.1f) yaw=%.1f"),
				Subsystem->GetVoxelSizeUU(), ReviewMannequinXY.X, ReviewMannequinXY.Y, Snap.Z, Loc.X, Loc.Y, Loc.Z, CamRot.Yaw);
		}
		TargetXY = ReviewMannequinXY;
	}

	const FVector Right = bTourActive && CubeScaleReview::Enabled()
		? FVector::RightVector : FRotator(0.0f, CamRot.Yaw + 90.0f, 0.0f).Vector();
	const FVector CamLoc = Pawn->GetActorLocation();
	// Voxel mannequin meshes are authored facing +Y in engine space, so -90 deg aligns them with the desired world yaw.
	auto PlaceMannequin = [&](ASkeletalMeshActor* Actor, float SideOffset, float FootZ)
	{
		if (!Actor)
		{
			return;
		}
		Actor->SetActorHiddenInGame(false);
		const FVector2D Pos(TargetXY.X + Right.X * SideOffset, TargetXY.Y + Right.Y * SideOffset);
		const FVector Ground = TerrainTopWorld(Pos);
		const float FaceYaw = bTourActive
			? DesiredFaceYaw
			: FMath::RadiansToDegrees(FMath::Atan2(CamLoc.Y - Pos.Y, CamLoc.X - Pos.X));
		const float ActorYaw = FaceYaw - 90.0f;
		Actor->SetActorLocationAndRotation(FVector(Pos.X, Pos.Y, Ground.Z - FootZ), FRotator(0.0f, ActorYaw, 0.0f), false, nullptr, ETeleportType::TeleportPhysics);
	};
	PlaceMannequin(ReviewMannequinMale, -Spacing, ReviewMaleFootZ);
	PlaceMannequin(ReviewMannequinFemale, Spacing, ReviewFemaleFootZ);
}

void ACubeWorldGameMode::UpdateReviewFlight(float DeltaSeconds)
{
	UWorld* World = GetWorld();
	UCubeWorldSubsystem* Subsystem = World ? World->GetSubsystem<UCubeWorldSubsystem>() : nullptr;
	APawn* Pawn = World ? UGameplayStatics::GetPlayerPawn(World, 0) : nullptr;
	if (!Subsystem || !Subsystem->GetGenerator() || !Pawn)
	{
		return;
	}

	const double Now = FPlatformTime::Seconds();
	if (!bReviewFlightStarted)
	{
		if (Subsystem->GetChunkCount() == 0 || Subsystem->GetPendingBuildCount() > 0)
		{
			return;
		}
		const FRotator CamRot = Pawn->GetController() ? Pawn->GetController()->GetControlRotation() : Pawn->GetActorRotation();
		ReviewFlightOrigin = Pawn->GetActorLocation();
		ReviewFlightDir = FRotator(0.0f, CamRot.Yaw, 0.0f).Vector();
		ReviewFlightStartTime = Now;
		ReviewFlightWarmupUntil = Now + ReviewFlightWarmupSeconds;
		ReviewFlightLastTickTime = Now;
		ReviewFlightFrameMs.Reset();
		bReviewFlightStarted = true;
		UE_LOG(LogCubeWorld, Log, TEXT("CUBE_REVIEW_FLIGHT_START seed=%d voxel_uu=%.2f origin=(%.1f,%.1f) dir=(%.2f,%.2f) warmup=%.1f duration=%.1f"),
			Subsystem->GetSeed(), Subsystem->GetVoxelSizeUU(), ReviewFlightOrigin.X, ReviewFlightOrigin.Y,
			ReviewFlightDir.X, ReviewFlightDir.Y, ReviewFlightWarmupSeconds, ReviewFlightSeconds);
		return;
	}

	const double Elapsed = Now - ReviewFlightStartTime;
	double Speed = 600.0;
	FParse::Value(FCommandLine::Get(), TEXT("CubeReviewFlightSpeed="), Speed);
	const FVector2D XY(
		ReviewFlightOrigin.X + ReviewFlightDir.X * Speed * Elapsed,
		ReviewFlightOrigin.Y + ReviewFlightDir.Y * Speed * Elapsed);
	const FVector Ground = TerrainTopWorld(XY);
	Pawn->SetActorLocation(FVector(XY.X, XY.Y, Ground.Z + 150.0), false, nullptr, ETeleportType::TeleportPhysics);

	if (Now >= ReviewFlightWarmupUntil)
	{
		const float FrameMs = static_cast<float>((Now - ReviewFlightLastTickTime) * 1000.0);
		if (ReviewFlightLastTickTime >= ReviewFlightWarmupUntil - 0.001)
		{
			ReviewFlightFrameMs.Add(FrameMs);
			if (FrameMs > 33.f && FParse::Param(FCommandLine::Get(), TEXT("CubeStreamProfile")))
				UE_LOG(LogCubeWorld, Log, TEXT("CUBE_SLOW frame=%llu ms=%.2f"), uint64(GFrameCounter), FrameMs);
		}
	}
	ReviewFlightLastTickTime = Now;

	if (Elapsed >= ReviewFlightWarmupSeconds + ReviewFlightSeconds)
	{
		if (ReviewFlightFrameMs.Num() > 0)
		{
			TArray<float> Sorted = ReviewFlightFrameMs;
			Sorted.Sort();
			double Sum = 0.0;
			int32 Over20 = 0;
			int32 Over33 = 0;
			int32 Over50 = 0;
			for (float Ms : Sorted)
			{
				Sum += Ms;
				if (Ms > 20.0f) { ++Over20; }
				if (Ms > 33.3f) { ++Over33; }
				if (Ms > 50.0f) { ++Over50; }
			}
			const int32 Count = Sorted.Num();
			const float P95 = Sorted[FMath::Clamp(FMath::CeilToInt(0.95f * Count) - 1, 0, Count - 1)];
			const float P99 = Sorted[FMath::Clamp(FMath::CeilToInt(0.99f * Count) - 1, 0, Count - 1)];
			UE_LOG(LogCubeWorld, Log, TEXT("CUBE_REVIEW_FLIGHT_RESULT seed=%d voxel_uu=%.2f frames=%d avg_ms=%.2f p95_ms=%.2f p99_ms=%.2f max_ms=%.2f over_20ms=%d over_33ms=%d over_50ms=%d built=%d chunks=%d pending=%d"),
				Subsystem->GetSeed(), Subsystem->GetVoxelSizeUU(), Count, Sum / Count, P95, P99, Sorted.Last(),
				Over20, Over33, Over50, Subsystem->GetBuiltThisSession(), Subsystem->GetChunkCount(), Subsystem->GetPendingBuildCount());
		}
		bReviewFlight = false;
		Subsystem->LogStats(TEXT("review_flight_end"));
		if (GEngine)
		{
			GEngine->Exec(World, TEXT("Quit"));
		}
	}
}

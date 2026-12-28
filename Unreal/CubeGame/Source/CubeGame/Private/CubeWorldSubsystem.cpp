#include "CubeWorldSubsystem.h"
#include "CanopyBirch.h"
#include "ProceduralMeshComponent.h"
#include "CubeScaleReview.h"
#include "CubeMeadow.h"
#include "CubeHorizon.h"
#include "Camera/CameraComponent.h"

#include "Async/Async.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/SkyAtmosphereComponent.h"
#include "CubeChunkActor.h"
#include "CubeGameLog.h"
#include "CubeTerrainGenerator.h"
#include "CubeWorldLayout.h"
#include "Engine/DirectionalLight.h"
#include "Engine/Engine.h"
#include "Engine/SkyLight.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformMemory.h"
#include "HAL/PlatformTime.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "UnrealClient.h"
#include "UObject/UObjectGlobals.h"

namespace
{

	/** Automated screenshot tour: voxel offsets from the spawn point, camera height, and view angles. */
	struct FTourStop
	{
		float OffsetX;
		float OffsetZ;
		float HeightVoxels;
		float Pitch;
		float Yaw;
		const TCHAR* Label;
		bool bShowMannequins;
		float FieldOfView = 68.f;
	};

	const FTourStop TourStops[] =
	{
		{ 0.0f, 0.0f, 26.0f, -14.0f, 15.0f, TEXT("01_spawn_ridge"), true },
		{ 0.0f, 0.0f, 9.0f, -6.0f, 35.0f, TEXT("02_ground_level"), true },
		{ 180.0f, 120.0f, 22.0f, -10.0f, 200.0f, TEXT("03_ridges"), true },
		{ -260.0f, 300.0f, 18.0f, -8.0f, 120.0f, TEXT("04_second_region"), true },
		{ 420.0f, -380.0f, 30.0f, -12.0f, 300.0f, TEXT("05_far_region"), true },
		{ 0.0f, 0.0f, 62.0f, -22.0f, 0.0f, TEXT("06_high_vista"), true },
	};


	// Review tour (-CubeReview): same stops for every voxel size, mostly at character eye level so the mannequin
	// placed in front of the camera by the game mode is visible; two elevated stops show terrain shape without it.
	const FTourStop ReviewTourStops[] =
	{
		{ 0.0f, 0.0f, 1.7f, -12.0f, 20.0f, TEXT("01_scale_spawn"), true },
		{ 0.0f, 0.0f, 1.7f, -6.0f, 120.0f, TEXT("02_scale_spawn_side"), true },
		{ 180.0f, 120.0f, 2.0f, -16.0f, 20.0f, TEXT("03_scale_ridges"), true },
		{ -260.0f, 300.0f, 1.7f, -18.0f, 120.0f, TEXT("04_scale_lowland"), true },
		{ 420.0f, -380.0f, 4.0f, -12.0f, 300.0f, TEXT("05_hills_slopes"), false },
		{ 180.0f, 120.0f, 5.0f, -18.0f, 15.0f, TEXT("06_ravines_hills"), false },
		{ 0.0f, 0.0f, 11.0f, -18.0f, 20.0f, TEXT("07_high_overview"), false },
	};
	// All cameras stay in the spawn chunk. The last three also work with
	// radius zero, for comparing small voxels without loading nine chunks.
	const FTourStop SurfaceStops[] =
	{
		ReviewTourStops[0], ReviewTourStops[1], ReviewTourStops[6],
		// The debug camera sits 60 cm above the pawn. Eye and close shots
		// therefore view the ground from 1.65 m and 0.72 m respectively.
		{ 6.f, 6.f, 1.05f, -24.f, 42.f, TEXT("surface_eye"), false },
		{ 6.f, 6.f, 0.12f, -31.f, 42.f, TEXT("surface_detail"), false },
		{ 8.f, 8.f, 3.8f, -59.f, 138.f, TEXT("surface_patch"), false },
	};

	TConstArrayView<FTourStop> ActiveStops()
	{
		if (CubeScaleReview::Enabled())
		{
			static const FIntPoint Plot = CubeScaleReview::Origin();
			static const float Pitch = CubeScaleReview::Uphill() ? 14.f : 0.f;
			static const FTourStop Plants[] =
			{
				{ Plot.X + 2.f, Plot.Y + 8.f, 0.88f, Pitch - 8.f, 0.f, TEXT("plants_eye"), true },
				{ Plot.X + 1.f, Plot.Y + 8.f, 2.3f, Pitch - 17.f, 0.f, TEXT("plants_wide"), true },
				{ Plot.X + 4.f, Plot.Y + 8.f, 0.18f, Pitch - 10.f, 0.f, TEXT("plants_close"), true },
				{ Plot.X + 2.f, Plot.Y + 13.f, 1.12f, -6.f, -46.f, TEXT("plants_cross"), true, 80.f },
			};
			if (FParse::Param(FCommandLine::Get(), TEXT("CubeMeadow")))
			{
				static const FTourStop Meadow[] =
				{
					Plants[1], Plants[3],
					{ Plot.X + 1.f, Plot.Y + 14.f, 27.f, -57.f, -18.f, TEXT("meadow_overlook"), true, 80.f },
					{ Plot.X + 15.9f, Plot.Y + 9.f, 1.2f, Pitch - 13.f, -5.f, TEXT("meadow_before"), false, 78.f },
					{ Plot.X + 16.1f, Plot.Y + 9.f, 1.2f, Pitch - 13.f, -5.f, TEXT("meadow_after"), false, 78.f },
					{ Plot.X + 18.f, Plot.Y + 9.f, 1.2f, Pitch - 13.f, -5.f, TEXT("meadow_edge"), false, 78.f },
					{ Plot.X + 43.f, Plot.Y + 8.f, 2.4f, -9.f, 175.f, TEXT("meadow_return"), false, 82.f },
					{ Plot.X + 43.f, Plot.Y + 8.f, 18.f, -12.f, 178.f, TEXT("meadow_vista"), false, 84.f },
					{ Plot.X + 7.f, Plot.Y - 19.f, 9.f, -10.f, 144.f, TEXT("stone_ledge"), false, 78.f },
					{ Plot.X - 9.f, Plot.Y + 13.f, 2.6f, 4.f, -155.f, TEXT("rock_close"), false, 84.f },
					{ Plot.X - 14.f, Plot.Y + 24.f, 5.f, -9.f, 16.f, TEXT("grove_edge"), false, 80.f },
					{ Plot.X + 26.f, Plot.Y + 57.f, 26.f, -27.f, -110.f, TEXT("valley"), false, 84.f },
					{ Plot.X + (CubeScaleReview::Uphill() ? 8.f : 49.f), Plot.Y + (CubeScaleReview::Uphill() ? 48.f : 8.f),
						1.45f, -11.f, CubeScaleReview::Uphill() ? 90.f : 0.f, TEXT("wheat"), false, 74.f },
					{ Plot.X + (CubeScaleReview::Uphill() ? 14.f : 60.f), Plot.Y + (CubeScaleReview::Uphill() ? 58.f : 14.f),
						2.3f, -13.f, CubeScaleReview::Uphill() ? -118.f : -155.f, TEXT("wheat_wide"), false, 78.f },
					Plants[0]
				};
				return Meadow;
			}
			return Plants;
		}
		if (FParse::Param(FCommandLine::Get(), TEXT("CubeSurfaceTour")))
		{
			const TConstArrayView<FTourStop> Stops(SurfaceStops);
			return FParse::Param(FCommandLine::Get(), TEXT("CubeDetailOnly")) ? Stops.Right(3) : Stops;
		}
		if (FParse::Param(FCommandLine::Get(), TEXT("CubeReview"))) return ReviewTourStops;
		return TourStops;
	}
	constexpr double TourMinSettleSeconds = 1.5;
	constexpr double TourMaxWaitSeconds = 45.0;
	constexpr double TourShotDelay = 0.8;
}

int32 UCubeWorldSubsystem::DefaultRadiusForSubdiv(int32 Subdiv)
{
	const double FineChunks = static_cast<double>(CubeWorldLayout::ChunkFineSize(Subdiv));
	const double ChunkColumns = FineChunks * FineChunks;
	// Ultra-fine voxels (> 20 subdiv, < 5 uu) get one ring of chunks when that ring stays within the fine-voxel cap:
	// less than one ring leaves the player on a chunk corner with three quarters of the view empty.
	if (Subdiv > 20)
	{
		return 9.0 * ChunkColumns <= 1600000.0 ? 1 : 0;
	}

	int32 Radius = 0;
	while (Radius < DefaultStreamRadius)
	{
		const int32 Next = Radius + 1;
		const double Side = static_cast<double>(2 * Next + 1);
		if (Side * Side * ChunkColumns > MaxAutoStreamColumns)
		{
			break;
		}
		Radius = Next;
	}
	return Radius;
}

void UCubeWorldSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	FParse::Value(FCommandLine::Get(), TEXT("CubeSeed="), Seed);
	bMeadow = FParse::Param(FCommandLine::Get(), TEXT("CubeMeadow"));
	if (bMeadow) VoxelSubdiv = 50;
	if (FParse::Value(FCommandLine::Get(), TEXT("CubeRadius="), StreamRadius))
	{
		bRadiusExplicit = true;
	}
	else if (bMeadow || CubeScaleReview::Enabled())
	{
		StreamRadius = bMeadow ? 3 : 0;
		bRadiusExplicit = true;
	}
	StreamRadius = FMath::Clamp(StreamRadius, 0, 24);

	int32 RequestedSubdiv = VoxelSubdiv;
	FParse::Value(FCommandLine::Get(), TEXT("CubeSubdiv="), RequestedSubdiv);
	float RequestedVoxelUU = 0.0f;
	if (FParse::Value(FCommandLine::Get(), TEXT("CubeVoxelSize="), RequestedVoxelUU) && RequestedVoxelUU > 0.0f)
	{
		RequestedSubdiv = CubeWorldLayout::SubdivForPixelSize(RequestedVoxelUU);
	}
	VoxelSubdiv = CubeWorldLayout::NormalizeVoxelSubdiv(RequestedSubdiv);
	if (!bRadiusExplicit)
	{
		StreamRadius = DefaultRadiusForSubdiv(VoxelSubdiv);
	}
	float BudgetMs = static_cast<float>(UploadBudgetMs);
	FParse::Value(FCommandLine::Get(), TEXT("CubeUploadBudgetMs="), BudgetMs);
	UploadBudgetMs = FMath::Clamp(static_cast<double>(BudgetMs), 0.25, 50.0);

	SessionStartTime = FPlatformTime::Seconds();
	CreateGenerator();
	EnsureMaterials();

	UE_LOG(LogCubeWorld, Log, TEXT("CUBE_INIT seed=%d radius=%d radius_explicit=%d chunk=%d native_voxel=%d subdiv=%d voxel_uu=%.2f fine_chunk=%d origin_chunk=(%d,%d) upload_budget_ms=%.2f"),
		Seed, StreamRadius, bRadiusExplicit ? 1 : 0, CubeWorldLayout::ChunkSize, static_cast<int32>(CubeWorldLayout::VoxelSizeUU),
		VoxelSubdiv, GetVoxelSizeUU(), CubeWorldLayout::ChunkFineSize(VoxelSubdiv), OriginChunk.X, OriginChunk.Y,
		UploadBudgetMs);
}

void UCubeWorldSubsystem::Deinitialize()
{
	DestroyAllChunks();
	WaitForPendingBuilds();
	Generator.Reset();

	Super::Deinitialize();
}

bool UCubeWorldSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UCubeWorldSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UCubeWorldSubsystem, STATGROUP_Tickables);
}

void UCubeWorldSubsystem::CreateGenerator()
{
	const bool bLandscape = bMeadow && !FParse::Param(FCommandLine::Get(), TEXT("CubeClassicMeadow"));
	Generator = MakeUnique<FCubeTerrainGenerator>(Seed, VoxelSubdiv, false, bLandscape);
	if (bMeadow)
	{
		FarTerrain = MakeUnique<FCubeTerrainGenerator>(Seed, CubeMeadow::BaseSubdiv, false, bLandscape);
		MidTerrain = MakeUnique<FCubeTerrainGenerator>(Seed, FMath::Min(VoxelSubdiv, 20), false, bLandscape);
		NextBaseUpload = 0;
	}
	OriginChunk = FIntPoint(
		CubeWorldLayout::FloorDiv(CubeWorldLayout::StartVoxel, CubeWorldLayout::ChunkSize),
		CubeWorldLayout::FloorDiv(CubeWorldLayout::StartVoxel, CubeWorldLayout::ChunkSize));
	bGeneratorReady = true;
	bSpawnApplied = false;
	LastPlayerChunk = FIntPoint(TNumericLimits<int32>::Max(), TNumericLimits<int32>::Max());
}

void UCubeWorldSubsystem::EnsureMaterials()
{
	if (OpaqueMaterial && WaterMaterial)
	{
		return;
	}

	OpaqueMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/CubeGame/Materials/M_CubeVertexColor.M_CubeVertexColor"));
	if (!OpaqueMaterial)
	{
		UE_LOG(LogCubeWorld, Error, TEXT("CUBE_MATERIAL_MISSING M_CubeVertexColor"));
	}

	WaterMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/CubeGame/Materials/M_CubeWater.M_CubeWater"));
	if (!WaterMaterial)
	{
		UE_LOG(LogCubeWorld, Warning, TEXT("CUBE_MATERIAL_MISSING M_CubeWater"));
		WaterMaterial = OpaqueMaterial;
	}
}

void UCubeWorldSubsystem::WaitForPendingBuilds()
{
	for (FPendingPatch& D : PendingDetail) if (D.Future.IsValid()) D.Future.Wait();
	PendingDetail.Reset();
	for (FPendingBuild& Build : PendingBuilds)
	{
		if (Build.Future.IsValid())
		{
			Build.Future.Wait();
		}
	}
	PendingBuilds.Reset();

	for (TFuture<FCubeChunkMeshData>& Future : OrphanedBuilds)
	{
		if (Future.IsValid())
		{
			Future.Wait();
		}
	}
	OrphanedBuilds.Reset();
}

void UCubeWorldSubsystem::CleanupOrphanedBuilds()
{
	for (int32 Index = OrphanedBuilds.Num() - 1; Index >= 0; --Index)
	{
		if (!OrphanedBuilds[Index].IsValid() || OrphanedBuilds[Index].IsReady())
		{
			OrphanedBuilds.RemoveAtSwap(Index);
		}
	}
}

void UCubeWorldSubsystem::DestroyAllChunks()
{
	Horizon.Reset();
	HorizonPending = 0;
	DistantBirch.Reset();
	BirchGeometry.Reset();
	BirchMaterial = nullptr;
	VisibleDetail.Reset();
	bDetailReady = false;
	MaxDetailUploadMs = 0;
	DetailUploads = 0;
	for (TPair<FIntPoint, TObjectPtr<ACubeChunkActor>>& Pair : ChunkActors)
	{
		if (IsValid(Pair.Value))
		{
			Pair.Value->Destroy();
		}
	}
	ChunkActors.Reset();
	RequestedCoords.Reset();
}

void UCubeWorldSubsystem::SetSeed(int32 NewSeed)
{
	if (NewSeed == Seed && bGeneratorReady)
	{
		LastPlayerChunk = FIntPoint(TNumericLimits<int32>::Max(), TNumericLimits<int32>::Max());
		return;
	}

	WaitForPendingBuilds();
	DestroyAllChunks();
	Seed = NewSeed;
	BuiltChunks = 0;
	BuildMillisecondsTotal = 0.0;
	UploadedChunksTotal = 0;
	PeakChunkCount = 0;
	PeakVertices = 0;
	DiscardedBuilds = 0;
	MaxBuildMs = 0.0;
	MaxUploadMs = 0.0;
	MaxFrameMs = 0.0;
	WindowMaxFrameMs = 0.0;
	CreateGenerator();
	UE_LOG(LogCubeWorld, Log, TEXT("CUBE_SEED_CHANGED seed=%d subdiv=%d"), Seed, VoxelSubdiv);
}

void UCubeWorldSubsystem::SetVoxelSubdiv(int32 NewSubdiv)
{
	const int32 Normalized = CubeWorldLayout::NormalizeVoxelSubdiv(NewSubdiv);
	if (Normalized == VoxelSubdiv && bGeneratorReady)
	{
		return;
	}

	WaitForPendingBuilds();
	DestroyAllChunks();
	VoxelSubdiv = Normalized;
	if (!bRadiusExplicit)
	{
		StreamRadius = DefaultRadiusForSubdiv(VoxelSubdiv);
	}
	BuiltChunks = 0;
	BuildMillisecondsTotal = 0.0;
	UploadedChunksTotal = 0;
	PeakChunkCount = 0;
	PeakVertices = 0;
	DiscardedBuilds = 0;
	MaxBuildMs = 0.0;
	MaxUploadMs = 0.0;
	MaxFrameMs = 0.0;
	WindowMaxFrameMs = 0.0;
	CreateGenerator();
	UE_LOG(LogCubeWorld, Log, TEXT("CUBE_VOXEL_SIZE seed=%d radius=%d subdiv=%d voxel_uu=%.2f fine_chunk=%d"),
		Seed, StreamRadius, VoxelSubdiv, GetVoxelSizeUU(), CubeWorldLayout::ChunkFineSize(VoxelSubdiv));
}

bool UCubeWorldSubsystem::SetVoxelSizeUU(float SizeUU)
{
	if (SizeUU < CubeWorldLayout::PixelSizeUU(CubeWorldLayout::MaxVoxelSubdiv) || SizeUU > 105.0f)
	{
		UE_LOG(LogCubeWorld, Warning, TEXT("CUBE_VOXEL_SIZE_REJECTED size_uu=%.2f supported=100,50,25,12.5,10,8.33,5,4,3.33,2.5,2,1.5625"), SizeUU);
		return false;
	}
	SetVoxelSubdiv(CubeWorldLayout::SubdivForPixelSize(SizeUU));
	return true;
}

void UCubeWorldSubsystem::SetRadius(int32 NewRadius)
{
	const int32 OldRadius = StreamRadius;
	StreamRadius = FMath::Clamp(NewRadius, 0, 24);
	if (bMeadow && FCubeHorizon::Enabled() && (OldRadius == 3) != (StreamRadius == 3))
	{
		for (auto& Pair : ChunkActors)
			if (IsValid(Pair.Value)) Pair.Value->MeadowLayers.SetHorizon(StreamRadius == 3);
	}
	bRadiusExplicit = true;
	LastPlayerChunk = FIntPoint(TNumericLimits<int32>::Max(), TNumericLimits<int32>::Max());
	UE_LOG(LogCubeWorld, Log, TEXT("CUBE_RADIUS radius=%d"), StreamRadius);
}

APawn* UCubeWorldSubsystem::GetPlayerPawn() const
{
	if (const UWorld* World = GetWorld())
	{
		if (APlayerController* Controller = World->GetFirstPlayerController())
		{
			return Controller->GetPawn();
		}
	}
	return nullptr;
}

FVector UCubeWorldSubsystem::VoxelToWorld(float VoxelX, float VoxelZ, float VoxelY) const
{
	const double Offset = static_cast<double>(CubeWorldLayout::StartVoxel);
	return FVector(
		(static_cast<double>(VoxelX) - Offset) * CubeWorldLayout::VoxelSizeUU,
		(static_cast<double>(VoxelZ) - Offset) * CubeWorldLayout::VoxelSizeUU,
		static_cast<double>(VoxelY) * CubeWorldLayout::VoxelSizeUU);
}

FVector UCubeWorldSubsystem::ChunkWorldLocation(const FIntPoint& Coord) const
{
	const double Offset = static_cast<double>(CubeWorldLayout::StartVoxel);
	return FVector(
		(static_cast<double>(Coord.X) * CubeWorldLayout::ChunkSize - Offset) * CubeWorldLayout::VoxelSizeUU,
		(static_cast<double>(Coord.Y) * CubeWorldLayout::ChunkSize - Offset) * CubeWorldLayout::VoxelSizeUU,
		0.0);
}

FVector UCubeWorldSubsystem::GetSpawnWorldLocation() const
{
	if (!Generator)
	{
		return FVector::ZeroVector;
	}

	const int32 FineStart = CubeWorldLayout::StartVoxel * VoxelSubdiv;
	const int32 Top = Generator->FineSurfaceTop(FineStart, FineStart);
	const double TopFaceWorldZ = static_cast<double>(Top + 1) * static_cast<double>(GetVoxelSizeUU());
	return FVector(0.0, 0.0, TopFaceWorldZ + static_cast<double>(CubeWorldLayout::VoxelSizeUU));
}

void UCubeWorldSubsystem::TeleportToVoxel(float VoxelX, float VoxelZ, float HeightOffsetVoxels)
{
	if (APawn* Pawn = GetPlayerPawn())
	{
		const int32 FineX = FMath::RoundToInt(VoxelX * static_cast<float>(VoxelSubdiv));
		const int32 FineZ = FMath::RoundToInt(VoxelZ * static_cast<float>(VoxelSubdiv));
		const float Top = Generator ? static_cast<float>(Generator->FineSurfaceTop(FineX, FineZ)) : 40.0f * VoxelSubdiv;
		const double TopFaceWorldZ = (static_cast<double>(Top) + 1.0) * static_cast<double>(GetVoxelSizeUU());
		const FVector Base = VoxelToWorld(VoxelX, VoxelZ, 0.0f);
		Pawn->SetActorLocation(FVector(Base.X, Base.Y, TopFaceWorldZ + static_cast<double>(HeightOffsetVoxels) * CubeWorldLayout::VoxelSizeUU),
			false, nullptr, ETeleportType::TeleportPhysics);
	}
}

void UCubeWorldSubsystem::ApplySpawnIfNeeded(APawn* Pawn)
{
	if (bSpawnApplied || !Pawn || ChunkActors.Num() == 0)
	{
		return;
	}

	Pawn->SetActorLocation(GetSpawnWorldLocation(), false, nullptr, ETeleportType::TeleportPhysics);
	if (AController* Controller = Pawn->GetController())
	{
		Controller->SetControlRotation(FRotator(-8.0f, 20.0f, 0.0f));
	}
	bSpawnApplied = true;
	UE_LOG(LogCubeWorld, Log, TEXT("CUBE_SPAWN location=(%.1f, %.1f, %.1f)"), GetSpawnWorldLocation().X,
		GetSpawnWorldLocation().Y, GetSpawnWorldLocation().Z);
}

void UCubeWorldSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	if (!bGeneratorReady || !Generator)
	{
		return;
	}

	APawn* Pawn = GetPlayerPawn();
	if (!Pawn)
	{
		return;
	}

	if (bTourActive && CubeScaleReview::Enabled() && !bTourStopCameraValid)
	{
		// Prime the requested plot before streaming, avoiding an extra high-density spawn chunk.
		UpdateTour(0.f);
	}
	const FVector Location = Pawn->GetActorLocation();
	const int32 PlayerVoxelX = FMath::FloorToInt(Location.X / CubeWorldLayout::VoxelSizeUU) + CubeWorldLayout::StartVoxel;
	const int32 PlayerVoxelZ = FMath::FloorToInt(Location.Y / CubeWorldLayout::VoxelSizeUU) + CubeWorldLayout::StartVoxel;
	const FIntPoint PlayerChunk(
		CubeWorldLayout::FloorDiv(PlayerVoxelX, CubeWorldLayout::ChunkSize),
		CubeWorldLayout::FloorDiv(PlayerVoxelZ, CubeWorldLayout::ChunkSize));

	if (PlayerChunk != LastPlayerChunk)
	{
		const double RetireStart = FPlatformTime::Seconds();
		DestroyFarChunks(PlayerChunk);
		if (bMeadow && FParse::Param(FCommandLine::Get(), TEXT("CubeStreamProfile")))
			UE_LOG(LogCubeWorld, Log, TEXT("CUBE_RETIRE frame=%llu ms=%.2f"), uint64(GFrameCounter),
				(FPlatformTime::Seconds() - RetireStart) * 1000.);
		// Chunks uploaded while far away have no collision; when they enter the collision radius they are rebuilt so
		// walking/landing near the player always hits real terrain.
		TArray<FIntPoint> Rebuild;
		for (const TPair<FIntPoint, TObjectPtr<ACubeChunkActor>>& Pair : ChunkActors)
		{
			if (!bMeadow && IsValid(Pair.Value) && !Pair.Value->HasCollision())
			{
				const int32 Distance = FMath::Max(FMath::Abs(Pair.Key.X - PlayerChunk.X), FMath::Abs(Pair.Key.Y - PlayerChunk.Y));
				if (Distance <= CollisionRadiusChunks)
				{
					Rebuild.Add(Pair.Key);
				}
			}
		}
		for (const FIntPoint& Coord : Rebuild)
		{
			if (TObjectPtr<ACubeChunkActor>* Found = ChunkActors.Find(Coord))
			{
				if (IsValid(*Found))
				{
					(*Found)->Destroy();
				}
				ChunkActors.Remove(Coord);
				RequestedCoords.Remove(Coord);
			}
		}
		LastPlayerChunk = PlayerChunk;
	}

	UpdateStreaming(PlayerChunk);
	bUploadedPerimeter = false;
	if (!bMeadow || GFrameCounter >= NextBaseUpload) UploadFinishedBuilds();
	if (bMeadow) UpdateDetail(Location);
	if (bMeadow && StreamRadius == 3 && FCubeHorizon::Enabled())
	{
		if (!Horizon)
		{
			EnsureBirch();
			Horizon = MakeShared<FCubeHorizon>(Seed, Generator->HasLandscape());
		}
		Horizon->Update(GetWorld(), PlayerChunk, ChunkActors, OpaqueMaterial, WaterMaterial, BirchMaterial, DistantBirch);
		HorizonPending = Horizon->Pending();
	}
	else if (Horizon)
	{
		Horizon.Reset();
		HorizonPending = 0;
	}
	CleanupOrphanedBuilds();
	UpdateStatistics(DeltaTime);
	UpdateTour(DeltaTime);

	if (bDelayedReproPending)
	{
		const FIntPoint ReproChunk = ComputeReproChunk();
		if (ChunkActors.Contains(ReproChunk))
		{
			bDelayedReproPending = false;
			RunDeterminismCheck();
		}
	}

	if (!bSpawnApplied && !bTourActive && ChunkActors.Num() > 0)
	{
		ApplySpawnIfNeeded(Pawn);
	}
}

void UCubeWorldSubsystem::UpdateStreaming(const FIntPoint& PlayerChunk)
{
	struct FRequest
	{
		FIntPoint Coord;
		int32 Distance;
	};

	TArray<FRequest> Missing;
	Missing.Reserve((StreamRadius * 2 + 1) * (StreamRadius * 2 + 1));
	for (int32 Dx = -StreamRadius; Dx <= StreamRadius; ++Dx)
	{
		for (int32 Dz = -StreamRadius; Dz <= StreamRadius; ++Dz)
		{
			const FIntPoint Coord(PlayerChunk.X + Dx, PlayerChunk.Y + Dz);
			if (!CubeWorldLayout::IsInsideWorld(Coord.X * CubeWorldLayout::ChunkSize, Coord.Y * CubeWorldLayout::ChunkSize))
			{
				continue;
			}
			if (RequestedCoords.Contains(Coord))
			{
				continue;
			}
			const int32 Distance = FMath::Max(FMath::Abs(Dx), FMath::Abs(Dz));
			if (const auto* Existing = ChunkActors.Find(Coord))
			{
				if (IsValid(*Existing)) continue;
			}
			Missing.Add({ Coord, Distance });
		}
	}

	if (Missing.Num() == 0)
	{
		return;
	}

	// Nearest chunks first; ties are broken deterministically (ring order / coordinates) so the build order is stable.
	Missing.Sort([](const FRequest& A, const FRequest& B)
	{
		if (A.Distance != B.Distance)
		{
			return A.Distance < B.Distance;
		}
		if (A.Coord.X != B.Coord.X)
		{
			return A.Coord.X < B.Coord.X;
		}
		return A.Coord.Y < B.Coord.Y;
	});

	if (!bStreamInitialized)
	{
		StreamStartTime = FPlatformTime::Seconds();
		bStreamInitialized = true;
		UE_LOG(LogCubeWorld, Log, TEXT("CUBE_STREAM_START radius=%d requested=%d"), StreamRadius, Missing.Num());
	}

	for (const FRequest& Request : Missing)
	{
		if (PendingBuilds.Num() >= MaxConcurrentBuilds)
		{
			break;
		}
		StartBuild(Request.Coord);
	}
}

void UCubeWorldSubsystem::EnsureBirch()
{
	// Meadow birches use the same generator defaults. Keep the original bark,
	// crown and colours, and vary only the per-chunk transform.
	if (!BirchGeometry)
	{
		FActorSpawnParameters Params;
		Params.ObjectFlags |= RF_Transient;
		Params.bDeferConstruction = true;
		auto* Source = GetWorld()->SpawnActor<ACanopyBirch>(ACanopyBirch::StaticClass(), FTransform::Identity, Params);
		if (!Source) return;
		Source->SetActorHiddenInGame(true);
		Source->FinishSpawning(FTransform::Identity);
		BirchMaterial = Source->Surface;
		FCubeMeshSectionData Combined;
		if (Source->Mesh && BirchMaterial)
		{
			for (int32 I = 0; I < Source->Mesh->GetNumSections(); ++I)
			{
				const FProcMeshSection* Section = Source->Mesh->GetProcMeshSection(I);
				if (!Section || !Section->bSectionVisible) continue;
				if (Source->Mesh->GetMaterial(I) != BirchMaterial)
				{
					UE_LOG(LogCubeWorld, Error, TEXT("CUBE_BIRCH expected one shared material"));
					Source->Destroy();
					return;
				}
				const int32 Base = Combined.Positions.Num();
				const int32 Count = Base + Section->ProcVertexBuffer.Num();
				Combined.Positions.Reserve(Count);
				Combined.Normals.Reserve(Count);
				Combined.Colors.Reserve(Count);
				for (const FProcMeshVertex& V : Section->ProcVertexBuffer)
				{
					Combined.Positions.Add(V.Position);
					Combined.Normals.Add(V.Normal);
					Combined.Colors.Add(V.Color);
				}
				Combined.Triangles.Reserve(Combined.Triangles.Num() + Section->ProcIndexBuffer.Num());
				for (uint32 Index : Section->ProcIndexBuffer) Combined.Triangles.Add(Base + int32(Index));
			}
			// Only the combined geometry survives the transient source actor.
			Source->Mesh->ClearAllMeshSections();
		}
		Source->Destroy();
		BirchGeometry = UCubeDetailComponent::Pack(Combined);
		if (FCubeHorizon::Enabled())
		{
			const auto Mesh = FCubeHorizon::SimplifyTree(Combined);
			DistantBirch = UCubeDetailComponent::Pack(Mesh);
			UE_LOG(LogCubeWorld, Log, TEXT("CUBE_BIRCH_LOD source=%d far=%d"), Combined.Positions.Num(), Mesh.Positions.Num());
		}
		if (!BirchGeometry)
		{
			UE_LOG(LogCubeWorld, Error, TEXT("CUBE_BIRCH invalid source geometry"));
			return;
		}
	}

}

void UCubeWorldSubsystem::PlaceBirch(ACubeChunkActor& Chunk, const FTransform& Pose)
{
	const double Start = FPlatformTime::Seconds();
	const bool bReused = BirchGeometry.IsValid();
	EnsureBirch();
	if (!BirchGeometry) return;
	auto* Instance = NewObject<UCubeDetailComponent>(&Chunk);
	Instance->Buffers = BirchGeometry;
	if (DistantBirch) Chunk.MeadowLayers.AddTree(Instance);
	Instance->SetupAttachment(Chunk.GetRootComponent());
	Instance->SetRelativeTransform(Pose);
	Instance->SetMaterial(0, BirchMaterial);
	Instance->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Instance->SetCanEverAffectNavigation(false);
	Instance->SetGenerateOverlapEvents(false);
	Instance->RegisterComponent();
	UE_LOG(LogCubeWorld, Log, TEXT("CUBE_BIRCH reused=%d ms=%.2f vertices=%d"), bReused,
		(FPlatformTime::Seconds() - Start) * 1000., Instance->VertexCount());
}

const FCubeTerrainGenerator& UCubeWorldSubsystem::BaseTerrain() const
{
	return bMeadow ? *FarTerrain : *Generator;
}

void UCubeWorldSubsystem::UpdateDetail(const FVector& Location)
{
	constexpr int32 M = FCubeChunkMeshData::TileMeters;
	constexpr int32 Side = FCubeChunkMeshData::TilesPerEdge;
	constexpr int32 Start = CubeWorldLayout::StartVoxel / M;
	const FIntPoint Center(Start + FMath::FloorToInt(Location.X / (100. * M)),
		Start + FMath::FloorToInt(Location.Y / (100. * M)));
	auto Parent = [](FIntPoint P) { return FIntPoint(P.X / Side, P.Y / Side); };
	auto Index = [](FIntPoint P) { return (P.X % Side) * Side + P.Y % Side; };
	auto DesiredSubdiv = [&](FIntPoint P)
	{
		const int32 D = FMath::Max(FMath::Abs(P.X - Center.X), FMath::Abs(P.Y - Center.Y));
		if (D > 2 || !ChunkActors.Contains(Parent(P))) return 0;
		return D <= 1 ? VoxelSubdiv : MidTerrain->GetSubdiv();
	};
	// Keep the coarse section available even when a queued detail job
	// becomes obsolete. No upload or wait is needed to show it again.
	for (auto It = VisibleDetail.CreateIterator(); It; ++It)
	{
		if (DesiredSubdiv(It.Key())) continue;
		if (auto* A = ChunkActors.Find(Parent(It.Key()))) (*A)->HideDetail(Index(It.Key()));
		It.RemoveCurrent();
	}
	bool bUploaded = false;
	for (int32 I = PendingDetail.Num() - 1; I >= 0; --I)
	{
		FPendingPatch& D = PendingDetail[I];
		// Retain running jobs in the two worker slots, even on a teleport.
		// Drop obsolete results only once complete, without waiting on the game thread.
		if (!D.Future.IsReady()) continue;
		if (DesiredSubdiv(D.Coord) != D.DetailSubdiv)
		{
			PendingDetail.RemoveAtSwap(I);
			continue;
		}
		if (bUploaded || bUploadedPerimeter) continue;
		const double Begin = FPlatformTime::Seconds();
		auto Result = D.Future.Get();
		if (!Result)
		{
			PendingDetail.RemoveAtSwap(I);
			continue;
		}
		ACubeChunkActor* Chunk = ChunkActors.FindChecked(Parent(D.Coord));
		// Only switch levels after the replacement is ready.
		if (VisibleDetail.Remove(D.Coord)) Chunk->HideDetail(Index(D.Coord));
		Chunk->ShowDetail(Index(D.Coord), MoveTemp(Result), OpaqueMaterial);
		if (Chunk->HasDetail(Index(D.Coord))) VisibleDetail.Add(D.Coord, D.DetailSubdiv);
		PendingDetail.RemoveAtSwap(I);
		bUploaded = true;
		++DetailUploads;
		MaxDetailUploadMs = FMath::Max(MaxDetailUploadMs, (FPlatformTime::Seconds() - Begin) * 1000.);
	}
	bDetailReady = true;
	for (int32 Radius = 0; Radius <= 2; ++Radius)
	for (int32 X = -Radius; X <= Radius; ++X)
	for (int32 Y = -Radius; Y <= Radius; ++Y)
	{
		if (FMath::Max(FMath::Abs(X), FMath::Abs(Y)) != Radius) continue;
		const FIntPoint P = Center + FIntPoint(X, Y);
		const int32 Sub = DesiredSubdiv(P);
		if (!Sub || VisibleDetail.FindRef(P) == Sub) continue;
		bDetailReady = false;
		if (PendingDetail.Num() >= 2 || PendingDetail.ContainsByPredicate([P](const FPendingPatch& D){ return D.Coord == P; })) continue;
		FPendingPatch& D = PendingDetail.AddDefaulted_GetRef();
		D.Coord = P;
		D.DetailSubdiv = Sub;
		const FCubeTerrainGenerator* Terrain = Sub == VoxelSubdiv ? Generator.Get() : MidTerrain.Get();
		D.Future = Async(EAsyncExecution::ThreadPool, [P, Terrain]()
		{
			FCubeChunkMeshData Result;
			FCubeChunkMesher::Build(*Terrain, P.X, P.Y, Result, nullptr, true, FCubeChunkMesher::EGrid::DetailTile);
			return UCubeDetailComponent::Pack(Result.Opaque);
		});
	}
}

void UCubeWorldSubsystem::StartBuild(const FIntPoint& Coord)
{
	if (!Generator)
	{
		return;
	}

	const FCubeTerrainGenerator* GeneratorPtr = &BaseTerrain();
	FPendingBuild Build;
	Build.Coord = Coord;
	Build.Future = Async(EAsyncExecution::ThreadPool, [GeneratorPtr, Coord, Meadow = bMeadow]()
	{
		FCubeChunkMeshData Data;
		if (FCubeChunkMesher::Build(*GeneratorPtr, Coord.X, Coord.Y, Data, nullptr, Meadow,
			Meadow ? FCubeChunkMesher::EGrid::MeadowBase : FCubeChunkMesher::EGrid::Full) && Meadow)
		{
			// Large rock patches would otherwise rebuild an additional procedural
			// vertex stream on the game thread. Keep collision on the regular grid.
			const int32 N = Data.VoxelSubdiv * FCubeChunkMeshData::TileMeters;
			for (int32 I = 0; I < Data.GroundTiles.Num(); ++I)
			{
				const auto& Tile = Data.GroundTiles[I];
				if (Tile.Positions.Num() <= (N+1)*(N+1) + N*16) continue;
				if (auto Packed = UCubeDetailComponent::Pack(Tile)) Data.RockBuffers.Add(I, MoveTemp(Packed));
			}
			CubeMeadow::Prepare(Data, GeneratorPtr->GetSeed());
		}
		return Data;
	});

	RequestedCoords.Add(Coord);
	PendingBuilds.Add(MoveTemp(Build));
}

void UCubeWorldSubsystem::UploadFinishedBuilds()
{
	int32 Uploaded = 0;
	double UploadSpentMs = 0.0;
	while (Uploaded < MaxUploadsPerFrame)
	{
		if (Uploaded > 0 && UploadSpentMs >= UploadBudgetMs)
		{
			break;
		}

		// Always upload the ready build nearest to the player first, so the closest chunks appear as early as possible.
		int32 BestIndex = INDEX_NONE;
		int32 BestDistance = MAX_int32;
		for (int32 Index = 0; Index < PendingBuilds.Num(); ++Index)
		{
			if (!PendingBuilds[Index].Future.IsReady())
			{
				continue;
			}
			const FIntPoint PendingCoord = PendingBuilds[Index].Coord;
			const int32 Distance = FMath::Max(FMath::Abs(PendingCoord.X - LastPlayerChunk.X), FMath::Abs(PendingCoord.Y - LastPlayerChunk.Y));
			if (Distance < BestDistance)
			{
				BestDistance = Distance;
				BestIndex = Index;
			}
		}
		if (BestIndex == INDEX_NONE)
		{
			break;
		}

		const double UploadStart = FPlatformTime::Seconds();
		FCubeChunkMeshData Data = PendingBuilds[BestIndex].Future.Get();
		const FIntPoint Coord = PendingBuilds[BestIndex].Coord;
		PendingBuilds.RemoveAtSwap(BestIndex);
		RequestedCoords.Remove(Coord);
		const int32 PlayerDistance = FMath::Max(FMath::Abs(Coord.X - LastPlayerChunk.X), FMath::Abs(Coord.Y - LastPlayerChunk.Y));
		if (bMeadow && (PlayerDistance > StreamRadius || Data.VoxelSubdiv != BaseTerrain().GetSubdiv()))
		{
			++DiscardedBuilds;
			continue;
		}

		ACubeChunkActor* Chunk = FindOrCreateChunkActor(Coord);
		if (!Chunk)
		{
			continue;
		}

		const bool bCreateCollision = bMeadow || PlayerDistance <= CollisionRadiusChunks;
		Chunk->ApplyMesh(Data, OpaqueMaterial, WaterMaterial, bCreateCollision);
		const double GroundReady = FPlatformTime::Seconds();
		if (bMeadow)
		{
			const FIntPoint Offset = (Coord - OriginChunk) * CubeWorldLayout::ChunkSize;
			if (Data.Plants && (!CubeScaleReview::Enabled() || Offset != CubeScaleReview::Origin()))
			{
				Chunk->MeadowLayers.SetHorizon(StreamRadius == 3 && FCubeHorizon::Enabled());
				CubeMeadow::Populate(*Chunk, Data, PlayerDistance);
				for (const FTransform& Tree : Data.Plants->Trees) PlaceBirch(*Chunk, Tree);
			}
		}
		const double UploadMs = (FPlatformTime::Seconds() - UploadStart) * 1000.0;
		if (bMeadow && FParse::Param(FCommandLine::Get(), TEXT("CubeStreamProfile")))
			UE_LOG(LogCubeWorld, Log, TEXT("CUBE_BASE frame=%llu ground=%.2f plants=%.2f"), uint64(GFrameCounter),
				(GroundReady - UploadStart)*1000., UploadMs - (GroundReady - UploadStart)*1000.);
		UploadSpentMs += UploadMs;
		MaxUploadMs = FMath::Max(MaxUploadMs, UploadMs);
		MaxBuildMs = FMath::Max(MaxBuildMs, Data.BuildMilliseconds);
		BuildMillisecondsTotal += Data.BuildMilliseconds;
		++BuiltChunks;
		++UploadedChunksTotal;
		++Uploaded;
		// Spread new perimeter chunks over time. Do not stack their vegetation
		// registrations and the replacement of a large detail mesh on one frame.
		if (bMeadow && PlayerDistance >= 3)
		{
			bUploadedPerimeter = true;
			NextBaseUpload = GFrameCounter + 3;
			break;
		}

		if (!bStreamInitialized)
		{
			StreamStartTime = FPlatformTime::Seconds();
			bStreamInitialized = true;
		}
	}
}

ACubeChunkActor* UCubeWorldSubsystem::FindOrCreateChunkActor(const FIntPoint& Coord)
{
	if (TObjectPtr<ACubeChunkActor>* Existing = ChunkActors.Find(Coord))
	{
		if (IsValid(*Existing))
		{
			return *Existing;
		}
		ChunkActors.Remove(Coord);
	}

	UWorld* World = GetWorld();
	if (!World)
	{
		return nullptr;
	}

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Params.NameMode = FActorSpawnParameters::ESpawnActorNameMode::Requested;
	ACubeChunkActor* Chunk = World->SpawnActor<ACubeChunkActor>(ACubeChunkActor::StaticClass(), FTransform::Identity, Params);
	if (!Chunk)
	{
		UE_LOG(LogCubeWorld, Error, TEXT("CUBE_CHUNK_SPAWN_FAILED (%d, %d)"), Coord.X, Coord.Y);
		return nullptr;
	}

	Chunk->SetActorLabel(FString::Printf(TEXT("CubeChunk_%d_%d"), Coord.X, Coord.Y));

	Chunk->SetActorLocation(ChunkWorldLocation(Coord));
	ChunkActors.Add(Coord, Chunk);
	return Chunk;
}

void UCubeWorldSubsystem::DestroyFarChunks(const FIntPoint& PlayerChunk)
{
	const int32 KeepRadius = StreamRadius + (bMeadow ? 0 : 2);
	TArray<FIntPoint> ToRemove;
	for (const TPair<FIntPoint, TObjectPtr<ACubeChunkActor>>& Pair : ChunkActors)
	{
		const int32 Distance = FMath::Max(FMath::Abs(Pair.Key.X - PlayerChunk.X), FMath::Abs(Pair.Key.Y - PlayerChunk.Y));
		if (Distance > KeepRadius || !IsValid(Pair.Value))
		{
			ToRemove.Add(Pair.Key);
		}
	}

	for (const FIntPoint& Coord : ToRemove)
	{
		if (TObjectPtr<ACubeChunkActor>* Found = ChunkActors.Find(Coord))
		{
			if (IsValid(*Found))
			{
				// Destroy defers UObject memory reclamation until GC. Release the
				// large resident vertex/index arrays as the chunk leaves the window.
				if (bMeadow) (*Found)->ReleaseMesh();
				(*Found)->Destroy();
			}
			ChunkActors.Remove(Coord);
			RequestedCoords.Remove(Coord);
		}
	}

	// Drop requests that are no longer needed. Far builds are never waited on (a blocking wait here was the hitch
	// source while flying): a running future is moved to OrphanedBuilds, its result is discarded when it finishes.
	for (int32 Index = PendingBuilds.Num() - 1; Index >= 0; --Index)
	{
		const FIntPoint Coord = PendingBuilds[Index].Coord;
		if (FMath::Max(FMath::Abs(Coord.X - PlayerChunk.X), FMath::Abs(Coord.Y - PlayerChunk.Y)) > KeepRadius + (bMeadow ? 0 : 2))
		{
			if (PendingBuilds[Index].Future.IsValid())
			{
				OrphanedBuilds.Add(MoveTemp(PendingBuilds[Index].Future));
			}
			PendingBuilds.RemoveAtSwap(Index);
			RequestedCoords.Remove(Coord);
			++DiscardedBuilds;
		}
	}
}

int64 UCubeWorldSubsystem::GetTotalVertices() const
{
	int64 Total = 0;
	for (const TPair<FIntPoint, TObjectPtr<ACubeChunkActor>>& Pair : ChunkActors)
	{
		if (IsValid(Pair.Value))
		{
			Total += Pair.Value->GetVertexCount();
		}
	}
	return Total;
}

int64 UCubeWorldSubsystem::GetTotalQuads() const
{
	int64 Total = 0;
	for (const TPair<FIntPoint, TObjectPtr<ACubeChunkActor>>& Pair : ChunkActors)
	{
		if (IsValid(Pair.Value))
		{
			Total += Pair.Value->GetQuadCount();
		}
	}
	return Total;
}

double UCubeWorldSubsystem::GetAverageBuildMilliseconds() const
{
	return BuiltChunks > 0 ? BuildMillisecondsTotal / static_cast<double>(BuiltChunks) : 0.0;
}

void UCubeWorldSubsystem::UpdateStatistics(float DeltaTime)
{
	if (DeltaTime > 0.0f)
	{
		SmoothedFrameSeconds = FMath::Lerp(SmoothedFrameSeconds, static_cast<double>(DeltaTime), 0.05);
		const double FrameMs = static_cast<double>(DeltaTime) * 1000.0;
		WindowMaxFrameMs = FMath::Max(WindowMaxFrameMs, FrameMs);
		MaxFrameMs = FMath::Max(MaxFrameMs, FrameMs);
	}

	StatsAccumulator += DeltaTime;
	PeakChunkCount = FMath::Max(PeakChunkCount, ChunkActors.Num());

	if (StatsAccumulator < 2.0)
	{
		return;
	}

	StatsAccumulator = 0.0;
	LastLoggedChunkCount = ChunkActors.Num();
	const int64 Vertices = GetTotalVertices();
	PeakVertices = FMath::Max<int64>(PeakVertices, Vertices);

	const FPlatformMemoryStats Memory = FPlatformMemory::GetStats();
	UE_LOG(LogCubePerf, Log,
		TEXT("CUBE_STAT elapsed=%.1f fps=%.1f frame_ms=%.2f window_max_frame_ms=%.2f chunks=%d pending=%d orphaned=%d discarded=%d verts=%lld quads=%lld built=%d avg_build_ms=%.2f max_build_ms=%.2f max_upload_ms=%.2f voxel_uu=%.2f subdiv=%d ram_used_mb=%.0f"),
		FPlatformTime::Seconds() - SessionStartTime,
		1.0 / FMath::Max(SmoothedFrameSeconds, 1.0e-4),
		SmoothedFrameSeconds * 1000.0,
		WindowMaxFrameMs,
		ChunkActors.Num(), PendingBuilds.Num(), OrphanedBuilds.Num(), DiscardedBuilds, Vertices, GetTotalQuads(), BuiltChunks,
		GetAverageBuildMilliseconds(), MaxBuildMs, MaxUploadMs, GetVoxelSizeUU(), VoxelSubdiv,
		static_cast<double>(Memory.UsedPhysical) / (1024.0 * 1024.0));
	WindowMaxFrameMs = 0.0;
}

void UCubeWorldSubsystem::LogStats(const FString& Reason)
{
	if (Horizon) Horizon->Log(*Reason);
	if (bMeadow) UE_LOG(LogCubeWorld, Log, TEXT("CUBE_DETAIL reason=%s visible=%d uploads=%d max_ms=%.2f"),
		*Reason, VisibleDetail.Num(), DetailUploads, MaxDetailUploadMs);
	const FPlatformMemoryStats Memory = FPlatformMemory::GetStats();
	UE_LOG(LogCubePerf, Log,
		TEXT("CUBE_STATS reason=%s seed=%d radius=%d subdiv=%d voxel_uu=%.2f fps=%.1f frame_ms=%.2f max_frame_ms=%.2f chunks=%d pending=%d orphaned=%d discarded=%d verts=%lld quads=%lld built=%d avg_build_ms=%.2f max_build_ms=%.2f max_upload_ms=%.2f peak_chunks=%d peak_verts=%lld ram_used_mb=%.0f upload_budget_ms=%.2f"),
		*Reason, Seed, StreamRadius, VoxelSubdiv, GetVoxelSizeUU(), 1.0 / FMath::Max(SmoothedFrameSeconds, 1.0e-4), SmoothedFrameSeconds * 1000.0,
		MaxFrameMs, ChunkActors.Num(), PendingBuilds.Num(), OrphanedBuilds.Num(), DiscardedBuilds, GetTotalVertices(), GetTotalQuads(), BuiltChunks,
		GetAverageBuildMilliseconds(), MaxBuildMs, MaxUploadMs, PeakChunkCount, PeakVertices,
		static_cast<double>(Memory.UsedPhysical) / (1024.0 * 1024.0), UploadBudgetMs);
}

FString UCubeWorldSubsystem::GetStatusText() const
{
	const FPlatformMemoryStats Memory = FPlatformMemory::GetStats();
	FString Text = FString::Printf(TEXT("CubeGame :: seed %d :: voxel %.2f uu (sub %d) :: %.0f FPS (%.1f ms) :: chunks %d (+%d pending) :: verts %lld :: avg build %.1f ms"),
		Seed, GetVoxelSizeUU(), VoxelSubdiv, 1.0 / FMath::Max(SmoothedFrameSeconds, 1.0e-4), SmoothedFrameSeconds * 1000.0,
		ChunkActors.Num(), PendingBuilds.Num(), GetTotalVertices(), GetAverageBuildMilliseconds());
	Text += FString::Printf(TEXT("\nRAM %.0f MB :: player chunk (%d, %d)"), static_cast<double>(Memory.UsedPhysical) / (1024.0 * 1024.0),
		LastPlayerChunk.X, LastPlayerChunk.Y);
	return Text;
}

uint64 UCubeWorldSubsystem::ComputeChunkHash(int32 ChunkX, int32 ChunkZ, int32& OutQuads, int32& OutVertices) const
{
	if (!Generator)
	{
		OutQuads = 0;
		OutVertices = 0;
		return 0;
	}

	FCubeChunkMeshData Data;
	if (!FCubeChunkMesher::Build(*Generator, ChunkX, ChunkZ, Data))
	{
		OutQuads = 0;
		OutVertices = 0;
		return 0;
	}

	OutQuads = Data.NumQuads();
	OutVertices = Data.NumVertices();
	return Data.VoxelHash;
}

FIntPoint UCubeWorldSubsystem::ComputeReproChunk() const
{
	// The check waits until this chunk is uploaded, so it must stay inside the streamed radius.
	if (StreamRadius >= 4)
	{
		return FIntPoint(OriginChunk.X - 3, OriginChunk.Y + 5);
	}
	const int32 Offset = StreamRadius;
	return FIntPoint(OriginChunk.X - Offset, OriginChunk.Y + Offset);
}

void UCubeWorldSubsystem::RunDeterminismCheck()
{
	if (!Generator)
	{
		return;
	}

	const FIntPoint ReproChunk = ComputeReproChunk();
	const int32 ChunkX = ReproChunk.X;
	const int32 ChunkZ = ReproChunk.Y;

	FCubeChunkMeshData First;
	FCubeChunkMeshData Second;
	FCubeChunkMeshData Other;

	const int32 Sub = BaseTerrain().GetSubdiv();
	const FCubeTerrainGenerator GeneratorA(Seed, Sub, false, Generator->HasLandscape());
	const FCubeTerrainGenerator GeneratorB(Seed, Sub, false, Generator->HasLandscape());
	const FCubeTerrainGenerator GeneratorC(Seed + 1, Sub, false, Generator->HasLandscape());
	const auto Grid = bMeadow ? FCubeChunkMesher::EGrid::MeadowBase : FCubeChunkMesher::EGrid::Full;
	const bool bBuiltA = FCubeChunkMesher::Build(GeneratorA, ChunkX, ChunkZ, First, nullptr, bMeadow, Grid);
	const bool bBuiltB = FCubeChunkMesher::Build(GeneratorB, ChunkX, ChunkZ, Second, nullptr, bMeadow, Grid);
	const bool bBuiltC = FCubeChunkMesher::Build(GeneratorC, ChunkX, ChunkZ, Other, nullptr, bMeadow, Grid);

	bool bSameChunkInsideRuntime = false;
	uint64 RuntimeHash = 0;
	if (const TObjectPtr<ACubeChunkActor>* Chunk = ChunkActors.Find(FIntPoint(ChunkX, ChunkZ)))
	{
		if (IsValid(*Chunk))
		{
			RuntimeHash = (*Chunk)->GetVoxelHash();
			bSameChunkInsideRuntime = (RuntimeHash == First.VoxelHash);
		}
	}

	const bool bDeterministic = bBuiltA && bBuiltB && First.VoxelHash == Second.VoxelHash
		&& First.NumQuads() == Second.NumQuads() && First.NumVertices() == Second.NumVertices();
	const bool bSeedSensitive = bBuiltA && bBuiltC && First.VoxelHash != Other.VoxelHash;

	UE_LOG(LogCubeWorld, Log,
		TEXT("CUBE_REPRO chunk=(%d,%d) seed=%d subdiv=%d voxel_uu=%.2f hash_a=%016llX hash_b=%016llX quads=%d verts=%d caves=%d floating=%d hash_other_seed=%016llX other_quads=%d runtime_hash=%016llX runtime_matches=%d"),
		ChunkX, ChunkZ, Seed, VoxelSubdiv, GetVoxelSizeUU(), static_cast<uint64>(First.VoxelHash), static_cast<uint64>(Second.VoxelHash),
		First.NumQuads(), First.NumVertices(), First.OpenCaves, First.FloatingVoxels, static_cast<uint64>(Other.VoxelHash),
		Other.NumQuads(), static_cast<uint64>(RuntimeHash), bSameChunkInsideRuntime ? 1 : 0);

	const bool bNoFloating = First.FloatingVoxels == 0 && First.OpenCaves == 0;
	UE_LOG(LogCubeWorld, Log, TEXT("CUBE_REPRO_RESULT %s (deterministic=%d seed_sensitive=%d no_floating=%d subdiv=%d terrain_hash=%016llX)"),
		(bDeterministic && bSeedSensitive && bNoFloating) ? TEXT("PASS") : TEXT("FAIL"),
		bDeterministic ? 1 : 0, bSeedSensitive ? 1 : 0, bNoFloating ? 1 : 0, VoxelSubdiv,
		static_cast<uint64>(GeneratorA.ComputeTerrainHash(CubeWorldLayout::StartVoxel, CubeWorldLayout::StartVoxel, 16)));
}

void UCubeWorldSubsystem::RequestDelayedDeterminismCheck()
{
	bDelayedReproPending = true;
}

void UCubeWorldSubsystem::LogViewDiagnostics(const TCHAR* Reason)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	APawn* Pawn = GetPlayerPawn();
	APlayerController* Controller = World->GetFirstPlayerController();
	const FVector PawnLocation = Pawn ? Pawn->GetActorLocation() : FVector::ZeroVector;
	const FRotator ControlRotation = Controller ? Controller->GetControlRotation() : FRotator::ZeroRotator;
	FVector CameraLocation = FVector::ZeroVector;
	FRotator CameraRotation = FRotator::ZeroRotator;
	AActor* ViewTarget = Controller ? Controller->GetViewTarget() : nullptr;
	if (Controller && Controller->PlayerCameraManager)
	{
		CameraLocation = Controller->PlayerCameraManager->GetCameraLocation();
		CameraRotation = Controller->PlayerCameraManager->GetCameraRotation();
	}

	int32 LightCount = 0;
	for (TActorIterator<AActor> It(World); It; ++It)
	{
		if (It->IsA(ADirectionalLight::StaticClass()) || It->IsA(ASkyLight::StaticClass()) || It->IsA(ASkyAtmosphere::StaticClass()))
		{
			++LightCount;
		}
	}

	FString ChunkInfo;
	if (const TObjectPtr<ACubeChunkActor>* Chunk = ChunkActors.Find(LastPlayerChunk))
	{
		if (IsValid(*Chunk))
		{
			const FBox Bounds = (*Chunk)->GetComponentsBoundingBox();
			ChunkInfo = FString::Printf(TEXT("chunk_loc=(%.0f,%.0f,%.0f) bounds_min_z=%.0f bounds_max_z=%.0f verts=%d"),
				(*Chunk)->GetActorLocation().X, (*Chunk)->GetActorLocation().Y, (*Chunk)->GetActorLocation().Z,
				Bounds.Min.Z, Bounds.Max.Z, (*Chunk)->GetVertexCount());
		}
	}

	UE_LOG(LogCubeWorld, Log,
		TEXT("CUBE_VIEW reason=%s pawn=%s view_target=%s pawn_loc=(%.0f,%.0f,%.0f) control_rot=(%.1f,%.1f) camera_loc=(%.0f,%.0f,%.0f) camera_rot=(%.1f,%.1f) lights=%d %s"),
		Reason,
		Pawn ? *Pawn->GetClass()->GetName() : TEXT("none"),
		ViewTarget ? *ViewTarget->GetClass()->GetName() : TEXT("none"),
		PawnLocation.X, PawnLocation.Y, PawnLocation.Z,
		ControlRotation.Pitch, ControlRotation.Yaw,
		CameraLocation.X, CameraLocation.Y, CameraLocation.Z,
		CameraRotation.Pitch, CameraRotation.Yaw,
		LightCount, *ChunkInfo);
}

void UCubeWorldSubsystem::TakeScreenshot(const FString& Label)
{
	if (!GetWorld())
	{
		return;
	}

	LogViewDiagnostics(*FString::Printf(TEXT("before_shot_%s"), *Label));

	const FString SafeLabel = Label.IsEmpty() ? FString(TEXT("shot")) : Label;
	const FString FileName = FString::Printf(TEXT("CubeWorld_%s_seed%d_%s"), *SafeLabel, Seed,
		*FDateTime::Now().ToString(TEXT("%Y%m%d_%H%M%S")));
	UE_LOG(LogCubeWorld, Log, TEXT("CUBE_SHOT label=%s file=%s frame=%llu"), *SafeLabel, *FileName,
		static_cast<uint64>(GFrameCounter));
	FScreenshotRequest::RequestScreenshot(FileName, false, false);
}

void UCubeWorldSubsystem::StartTour()
{
	bTourActive = true;
	bSuppressShots = FParse::Param(FCommandLine::Get(), TEXT("CubeNoShots"));
	bSpawnApplied = true; // the tour positions the inspection camera itself
	TourStopIndex = 0;
	TourStopTime = 0.0;
	TourShotsTaken = 0;
	bTourStopCameraValid = false;
	const bool bReviewTour = FParse::Param(FCommandLine::Get(), TEXT("CubeReview"));
	UE_LOG(LogCubeWorld, Log, TEXT("CUBE_TOUR_START stops=%d review=%d"), ActiveStops().Num(), bReviewTour ? 1 : 0);
}

bool UCubeWorldSubsystem::ShouldShowTourMannequins() const
{
	if (!bTourActive)
	{
		return true;
	}
	const auto Stops = ActiveStops();
	return Stops.IsValidIndex(TourStopIndex) && Stops[TourStopIndex].bShowMannequins;
}

void UCubeWorldSubsystem::UpdateTour(float DeltaTime)
{
	if (!bTourActive)
	{
		return;
	}

	APawn* Pawn = GetPlayerPawn();
	if (!Pawn)
	{
		return;
	}

	const auto Stops = ActiveStops();

	TourStopTime += DeltaTime;
	if (TourStopIndex >= Stops.Num())
	{
		if (TourStopTime > TourShotDelay)
		{
			bTourActive = false;
			UE_LOG(LogCubeWorld, Log, TEXT("CUBE_TOUR_DONE shots=%d elapsed=%.1f"),
				TourShotsTaken, FPlatformTime::Seconds() - SessionStartTime);
			LogStats(TEXT("tour_end"));
			if (FParse::Param(FCommandLine::Get(), TEXT("CubeQuitAfterTour")))
			{
				if (GEngine && GetWorld())
				{
					GEngine->Exec(GetWorld(), TEXT("Quit"));
				}
			}
		}
		return;
	}

	const double Start = static_cast<double>(CubeWorldLayout::StartVoxel);

	// The stop is captured once the view has settled and the streaming around the waiting camera has no pending builds
	// (or the generous timeout expires), so screenshots never catch a half-streamed region at fine voxel sizes.
	bool bStreamSettled = PendingBuilds.Num() == 0 && OrphanedBuilds.Num() == 0 && HorizonPending == 0;
	if (bMeadow && (LastPlayerChunk.X == MAX_int32 || !bDetailReady || !PendingDetail.IsEmpty())) bStreamSettled = false;
	if (bStreamSettled && bMeadow)
	{
		// Workers can finish a whole batch in one tick before the next batch
		// has been requested. Verify residents too, especially after teleports.
		for (int32 X = -StreamRadius; X <= StreamRadius && bStreamSettled; ++X)
		for (int32 Y = -StreamRadius; Y <= StreamRadius; ++Y)
		{
			const FIntPoint Coord = LastPlayerChunk + FIntPoint(X, Y);
			if (!CubeWorldLayout::IsInsideWorld(Coord.X * CubeWorldLayout::ChunkSize, Coord.Y * CubeWorldLayout::ChunkSize)) continue;
			const auto* Chunk = ChunkActors.Find(Coord);
			if (!Chunk || !IsValid(*Chunk) || (*Chunk)->GetSubdiv() != BaseTerrain().GetSubdiv())
			{
				bStreamSettled = false;
				break;
			}
		}
	}
	const double MinSettle = CubeScaleReview::Enabled() && TourStopIndex == 0 ? 5.0 : TourMinSettleSeconds;
	if (TourStopTime >= MinSettle && (bStreamSettled || TourStopTime >= TourMaxWaitSeconds))
	{
		if (Horizon) Horizon->Log(Stops[TourStopIndex].Label);
		if (bMeadow) UE_LOG(LogCubeWorld, Log, TEXT("CUBE_DETAIL stop=%d visible=%d uploads=%d max_ms=%.2f"),
			TourStopIndex, VisibleDetail.Num(), DetailUploads, MaxDetailUploadMs);
		UE_LOG(LogCubeWorld, Log, TEXT("CUBE_TOUR_SETTLE index=%d label=%s waited=%.1f settled=%d pending=%d chunks=%d"),
			TourStopIndex, Stops[TourStopIndex].Label, TourStopTime, bStreamSettled ? 1 : 0, PendingBuilds.Num(), ChunkActors.Num());
		if (!bSuppressShots)
		{
			TakeScreenshot(Stops[TourStopIndex].Label);
			++TourShotsTaken;
		}
		++TourStopIndex;
		TourStopTime = 0.0;
		bTourStopCameraValid = false;
		return;
	}

	const FTourStop& Stop = Stops[TourStopIndex];
	const int32 WorldVoxelX = FMath::RoundToInt(Start + Stop.OffsetX);
	const int32 WorldVoxelZ = FMath::RoundToInt(Start + Stop.OffsetZ);
	if (!bTourStopCameraValid)
	{
		if (CubeScaleReview::Enabled())
		{
			if (auto* Camera = Pawn->FindComponentByClass<UCameraComponent>()) Camera->SetFieldOfView(Stop.FieldOfView);
		}
		float TopFaceWorldZ = 0.0f;
		if (Generator)
		{
			const int32 FineX = FMath::RoundToInt((Start + Stop.OffsetX) * VoxelSubdiv);
			const int32 FineZ = FMath::RoundToInt((Start + Stop.OffsetZ) * VoxelSubdiv);
			TopFaceWorldZ = static_cast<float>(Generator->FineSurfaceTop(FineX, FineZ) + 1) * GetVoxelSizeUU();
		}
		const FVector Base = FVector(Stop.OffsetX, Stop.OffsetZ, 0) * CubeWorldLayout::VoxelSizeUU;
		// Stop heights are native voxels (metres): the review camera keeps the same physical height at every render-voxel
		// size (2 m eye level, 11 m overview) instead of sinking to ankle height at fine subdivisions.
		TourStopCameraLocation = FVector(Base.X, Base.Y, TopFaceWorldZ + Stop.HeightVoxels * CubeWorldLayout::VoxelSizeUU);
		bTourStopCameraValid = true;
		static const TCHAR* const LandformNames[] = { TEXT("Water"), TEXT("Shore"), TEXT("Plain"), TEXT("Lowland"), TEXT("Hill"), TEXT("Upland"), TEXT("Valley"), TEXT("Ravine"), TEXT("Mountain") };
		FCubeTerrainSample StopSample;
		if (Generator)
		{
			StopSample = Generator->SampleTerrain(static_cast<double>(WorldVoxelX), static_cast<double>(WorldVoxelZ));
		}
		UE_LOG(LogCubeWorld, Log, TEXT("CUBE_TOUR_STOP index=%d label=%s voxel=(%d,%d) top_face_z=%.0f height=%.0f landform=%s height_m=%.1f slope=%.2f"),
			TourStopIndex, Stop.Label, WorldVoxelX, WorldVoxelZ, TopFaceWorldZ, Stop.HeightVoxels,
			LandformNames[static_cast<int32>(StopSample.Landform)], StopSample.Height, StopSample.Slope);
	}

	// Pin the stop camera every frame: stray mouse/keyboard input must not rotate or move the automated review camera
	// between the settle and the screenshot (a single mouse event used to turn the view to the sky at one stop).
	Pawn->SetActorLocation(TourStopCameraLocation, false, nullptr, ETeleportType::TeleportPhysics);
	if (AController* Controller = Pawn->GetController())
	{
		Controller->SetControlRotation(FRotator(Stop.Pitch, Stop.Yaw, 0.0f));
	}
}

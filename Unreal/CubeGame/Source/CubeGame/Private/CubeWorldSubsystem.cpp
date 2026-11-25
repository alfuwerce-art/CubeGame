#include "CubeWorldSubsystem.h"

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
	};

	const FTourStop TourStops[] =
	{
		{ 0.0f, 0.0f, 26.0f, -14.0f, 15.0f, TEXT("01_spawn_ridge") },
		{ 0.0f, 0.0f, 9.0f, -6.0f, 35.0f, TEXT("02_ground_level") },
		{ 180.0f, 120.0f, 22.0f, -10.0f, 200.0f, TEXT("03_ridges") },
		{ -260.0f, 300.0f, 18.0f, -8.0f, 120.0f, TEXT("04_second_region") },
		{ 420.0f, -380.0f, 30.0f, -12.0f, 300.0f, TEXT("05_far_region") },
		{ 0.0f, 0.0f, 62.0f, -22.0f, 0.0f, TEXT("06_high_vista") },
	};

	constexpr int32 TourStopCount = UE_ARRAY_COUNT(TourStops);
	constexpr double TourSettleSeconds = 4.0;
	constexpr double TourShotDelay = 1.5;
}

void UCubeWorldSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	FParse::Value(FCommandLine::Get(), TEXT("CubeSeed="), Seed);
	FParse::Value(FCommandLine::Get(), TEXT("CubeRadius="), StreamRadius);
	StreamRadius = FMath::Clamp(StreamRadius, 1, 24);

	SessionStartTime = FPlatformTime::Seconds();
	CreateGenerator();
	EnsureMaterials();

	UE_LOG(LogCubeWorld, Log, TEXT("CUBE_INIT seed=%d radius=%d chunk=%d voxel=%d origin_chunk=(%d,%d)"),
		Seed, StreamRadius, CubeWorldLayout::ChunkSize, static_cast<int32>(CubeWorldLayout::VoxelSizeUU),
		OriginChunk.X, OriginChunk.Y);
}

void UCubeWorldSubsystem::Deinitialize()
{
	WaitForPendingBuilds();

	for (TPair<FIntPoint, TObjectPtr<ACubeChunkActor>>& Pair : ChunkActors)
	{
		if (IsValid(Pair.Value))
		{
			Pair.Value->Destroy();
		}
	}
	ChunkActors.Reset();
	RequestedCoords.Reset();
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
	Generator = MakeUnique<FCubeTerrainGenerator>(Seed);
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
	for (FPendingBuild& Build : PendingBuilds)
	{
		if (Build.Future.IsValid())
		{
			Build.Future.Wait();
		}
	}
	PendingBuilds.Reset();
}

void UCubeWorldSubsystem::SetSeed(int32 NewSeed)
{
	if (NewSeed == Seed && bGeneratorReady)
	{
		LastPlayerChunk = FIntPoint(TNumericLimits<int32>::Max(), TNumericLimits<int32>::Max());
		return;
	}

	WaitForPendingBuilds();
	for (TPair<FIntPoint, TObjectPtr<ACubeChunkActor>>& Pair : ChunkActors)
	{
		if (IsValid(Pair.Value))
		{
			Pair.Value->Destroy();
		}
	}

	ChunkActors.Reset();
	RequestedCoords.Reset();
	Seed = NewSeed;
	BuiltChunks = 0;
	BuildMillisecondsTotal = 0.0;
	UploadedChunksTotal = 0;
	PeakChunkCount = 0;
	PeakVertices = 0;
	CreateGenerator();
	UE_LOG(LogCubeWorld, Log, TEXT("CUBE_SEED_CHANGED seed=%d"), Seed);
}

void UCubeWorldSubsystem::SetRadius(int32 NewRadius)
{
	StreamRadius = FMath::Clamp(NewRadius, 1, 24);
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

	const int32 Surface = Generator->SurfaceHeight(CubeWorldLayout::StartVoxel, CubeWorldLayout::StartVoxel);
	return FVector(0.0, 0.0, (Surface + 3.0) * CubeWorldLayout::VoxelSizeUU);
}

void UCubeWorldSubsystem::TeleportToVoxel(float VoxelX, float VoxelZ, float HeightOffsetVoxels)
{
	if (APawn* Pawn = GetPlayerPawn())
	{
		const int32 X = FMath::RoundToInt(VoxelX);
		const int32 Z = FMath::RoundToInt(VoxelZ);
		const float Surface = Generator ? static_cast<float>(Generator->SurfaceHeight(X, Z)) : 40.0f;
		Pawn->SetActorLocation(VoxelToWorld(VoxelX, VoxelZ, Surface + HeightOffsetVoxels), false, nullptr, ETeleportType::TeleportPhysics);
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

	const FVector Location = Pawn->GetActorLocation();
	const int32 PlayerVoxelX = FMath::FloorToInt(Location.X / CubeWorldLayout::VoxelSizeUU) + CubeWorldLayout::StartVoxel;
	const int32 PlayerVoxelZ = FMath::FloorToInt(Location.Y / CubeWorldLayout::VoxelSizeUU) + CubeWorldLayout::StartVoxel;
	const FIntPoint PlayerChunk(
		CubeWorldLayout::FloorDiv(PlayerVoxelX, CubeWorldLayout::ChunkSize),
		CubeWorldLayout::FloorDiv(PlayerVoxelZ, CubeWorldLayout::ChunkSize));

	if (PlayerChunk != LastPlayerChunk)
	{
		DestroyFarChunks(PlayerChunk);
		LastPlayerChunk = PlayerChunk;
	}

	UpdateStreaming(PlayerChunk);
	UploadFinishedBuilds();
	UpdateStatistics(DeltaTime);
	UpdateTour(DeltaTime);

	if (bDelayedReproPending)
	{
		const FIntPoint ReproChunk(OriginChunk.X - 3, OriginChunk.Y + 5);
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
			if (ChunkActors.Contains(Coord) || RequestedCoords.Contains(Coord))
			{
				continue;
			}
			Missing.Add({ Coord, FMath::Max(FMath::Abs(Dx), FMath::Abs(Dz)) });
		}
	}

	if (Missing.Num() == 0)
	{
		return;
	}

	Missing.Sort([](const FRequest& A, const FRequest& B) { return A.Distance < B.Distance; });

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

void UCubeWorldSubsystem::StartBuild(const FIntPoint& Coord)
{
	if (!Generator)
	{
		return;
	}

	const FCubeTerrainGenerator* GeneratorPtr = Generator.Get();
	FPendingBuild Build;
	Build.Coord = Coord;
	Build.Future = Async(EAsyncExecution::ThreadPool, [GeneratorPtr, Coord]()
	{
		FCubeChunkMeshData Data;
		FCubeChunkMesher::Build(*GeneratorPtr, Coord.X, Coord.Y, Data);
		return Data;
	});

	RequestedCoords.Add(Coord);
	PendingBuilds.Add(MoveTemp(Build));
}

void UCubeWorldSubsystem::UploadFinishedBuilds()
{
	int32 Uploaded = 0;
	for (int32 Index = PendingBuilds.Num() - 1; Index >= 0 && Uploaded < MaxUploadsPerFrame; --Index)
	{
		FPendingBuild& Build = PendingBuilds[Index];
		if (!Build.Future.IsReady())
		{
			continue;
		}

		FCubeChunkMeshData Data = Build.Future.Get();
		const FIntPoint Coord = Build.Coord;
		PendingBuilds.RemoveAtSwap(Index);

		ACubeChunkActor* Chunk = FindOrCreateChunkActor(Coord);
		if (!Chunk)
		{
			continue;
		}

		Chunk->ApplyMesh(Data, OpaqueMaterial, WaterMaterial);
		BuildMillisecondsTotal += Data.BuildMilliseconds;
		++BuiltChunks;
		++UploadedChunksTotal;
		++Uploaded;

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
	const int32 KeepRadius = StreamRadius + 2;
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
				(*Found)->Destroy();
			}
			ChunkActors.Remove(Coord);
			RequestedCoords.Remove(Coord);
		}
	}

	// Drop pending requests that are no longer needed.
	for (int32 Index = PendingBuilds.Num() - 1; Index >= 0; --Index)
	{
		const FIntPoint Coord = PendingBuilds[Index].Coord;
		if (FMath::Max(FMath::Abs(Coord.X - PlayerChunk.X), FMath::Abs(Coord.Y - PlayerChunk.Y)) > KeepRadius + 2)
		{
			PendingBuilds[Index].Future.Wait();
			PendingBuilds.RemoveAtSwap(Index);
			RequestedCoords.Remove(Coord);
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
		TEXT("CUBE_STAT elapsed=%.1f fps=%.1f frame_ms=%.2f chunks=%d pending=%d verts=%lld quads=%lld built=%d avg_build_ms=%.2f ram_used_mb=%.0f"),
		FPlatformTime::Seconds() - SessionStartTime,
		1.0 / FMath::Max(SmoothedFrameSeconds, 1.0e-4),
		SmoothedFrameSeconds * 1000.0,
		ChunkActors.Num(), PendingBuilds.Num(), Vertices, GetTotalQuads(), BuiltChunks,
		GetAverageBuildMilliseconds(),
		static_cast<double>(Memory.UsedPhysical) / (1024.0 * 1024.0));
}

void UCubeWorldSubsystem::LogStats(const FString& Reason)
{
	const FPlatformMemoryStats Memory = FPlatformMemory::GetStats();
	UE_LOG(LogCubePerf, Log,
		TEXT("CUBE_STATS reason=%s seed=%d radius=%d fps=%.1f frame_ms=%.2f chunks=%d pending=%d verts=%lld quads=%lld built=%d avg_build_ms=%.2f peak_chunks=%d peak_verts=%lld ram_used_mb=%.0f"),
		*Reason, Seed, StreamRadius, 1.0 / FMath::Max(SmoothedFrameSeconds, 1.0e-4), SmoothedFrameSeconds * 1000.0,
		ChunkActors.Num(), PendingBuilds.Num(), GetTotalVertices(), GetTotalQuads(), BuiltChunks,
		GetAverageBuildMilliseconds(), PeakChunkCount, PeakVertices,
		static_cast<double>(Memory.UsedPhysical) / (1024.0 * 1024.0));
}

FString UCubeWorldSubsystem::GetStatusText() const
{
	const FPlatformMemoryStats Memory = FPlatformMemory::GetStats();
	FString Text = FString::Printf(TEXT("CubeGame :: seed %d :: %.0f FPS (%.1f ms) :: chunks %d (+%d pending) :: verts %lld :: avg build %.1f ms"),
		Seed, 1.0 / FMath::Max(SmoothedFrameSeconds, 1.0e-4), SmoothedFrameSeconds * 1000.0,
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

void UCubeWorldSubsystem::RunDeterminismCheck()
{
	if (!Generator)
	{
		return;
	}

	const int32 ChunkX = OriginChunk.X - 3;
	const int32 ChunkZ = OriginChunk.Y + 5;

	FCubeChunkMeshData First;
	FCubeChunkMeshData Second;
	FCubeChunkMeshData Other;

	const FCubeTerrainGenerator GeneratorA(Seed);
	const FCubeTerrainGenerator GeneratorB(Seed);
	const FCubeTerrainGenerator GeneratorC(Seed + 1);

	const bool bBuiltA = FCubeChunkMesher::Build(GeneratorA, ChunkX, ChunkZ, First);
	const bool bBuiltB = FCubeChunkMesher::Build(GeneratorB, ChunkX, ChunkZ, Second);
	const bool bBuiltC = FCubeChunkMesher::Build(GeneratorC, ChunkX, ChunkZ, Other);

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
		TEXT("CUBE_REPRO chunk=(%d,%d) seed=%d hash_a=%016llX hash_b=%016llX quads=%d verts=%d caves=%d hash_other_seed=%016llX other_quads=%d runtime_hash=%016llX runtime_matches=%d"),
		ChunkX, ChunkZ, Seed, static_cast<uint64>(First.VoxelHash), static_cast<uint64>(Second.VoxelHash),
		First.NumQuads(), First.NumVertices(), First.OpenCaves, static_cast<uint64>(Other.VoxelHash),
		Other.NumQuads(), static_cast<uint64>(RuntimeHash), bSameChunkInsideRuntime ? 1 : 0);

	UE_LOG(LogCubeWorld, Log, TEXT("CUBE_REPRO_RESULT %s (deterministic=%d seed_sensitive=%d terrain_hash=%016llX)"),
		(bDeterministic && bSeedSensitive) ? TEXT("PASS") : TEXT("FAIL"),
		bDeterministic ? 1 : 0, bSeedSensitive ? 1 : 0,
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
	bSpawnApplied = true; // the tour positions the inspection camera itself
	TourStopIndex = 0;
	TourStopTime = 0.0;
	TourShotsTaken = 0;
	UE_LOG(LogCubeWorld, Log, TEXT("CUBE_TOUR_START stops=%d"), TourStopCount);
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

	TourStopTime += DeltaTime;
	if (TourStopIndex >= TourStopCount)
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

	const FTourStop& Stop = TourStops[TourStopIndex];
	const double SpawnOffsetX = static_cast<double>(CubeWorldLayout::StartVoxel);
	const double SpawnOffsetZ = static_cast<double>(CubeWorldLayout::StartVoxel);

	if (TourStopTime >= TourSettleSeconds)
	{
		TakeScreenshot(Stop.Label);
		++TourShotsTaken;
		++TourStopIndex;
		TourStopTime = 0.0;
		return;
	}

	// First frames of a stop: place the camera at the stop view point.
	if (TourStopTime < DeltaTime * 1.5f)
	{
		const int32 VoxelX = FMath::RoundToInt(SpawnOffsetX + Stop.OffsetX);
		const int32 VoxelZ = FMath::RoundToInt(SpawnOffsetZ + Stop.OffsetZ);
		const float Surface = Generator ? static_cast<float>(Generator->SurfaceHeight(VoxelX, VoxelZ)) : 40.0f;
		Pawn->SetActorLocation(VoxelToWorld(static_cast<float>(VoxelX), static_cast<float>(VoxelZ), Surface + Stop.HeightVoxels),
			false, nullptr, ETeleportType::TeleportPhysics);
		if (AController* Controller = Pawn->GetController())
		{
			Controller->SetControlRotation(FRotator(Stop.Pitch, Stop.Yaw, 0.0f));
		}
		UE_LOG(LogCubeWorld, Log, TEXT("CUBE_TOUR_STOP index=%d label=%s voxel=(%d,%d) surface=%d height=%.0f"),
			TourStopIndex, Stop.Label, VoxelX, VoxelZ, FMath::RoundToInt(Surface), Stop.HeightVoxels);
	}
}

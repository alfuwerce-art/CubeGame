#include "CubeMeadow.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "CubeChunkActor.h"
#include "CubeGameLog.h"
#include "CubeWorldLayout.h"
#include "CubeTerrainGenerator.h"
#include "Engine/StaticMesh.h"

namespace CubeMeadow
{
	static const FName PlantTag(TEXT("CubeMeadowPlant"));
	static const TCHAR* const Names[] = {
		TEXT("SM_ForestBush"), TEXT("SM_SparseBush"), TEXT("SM_BerryBush"),
		TEXT("Ferns/SM_Fern_Carpet"), TEXT("Ferns/SM_Fern_Shield"),
		TEXT("Flowers/SM_Daisy_Dawn"), TEXT("Flowers/SM_Poppy_Scarlet"), TEXT("Flowers/SM_Bell_Bluebird"),
		TEXT("Flowers/SM_Dandelion_Gold"), TEXT("Flowers/SM_Lupine_Amethyst"),
		TEXT("Grass/Blades/SM_Blade_Trail_01"), TEXT("Grass/Blades/SM_Blade_Trail_02"),
		TEXT("Grass/Blades/SM_Blade_Trail_04"), TEXT("Grass/Blades/SM_Blade_Meadow_01"),
		TEXT("Grass/Blades/SM_Blade_Meadow_04"), TEXT("Grass/Blades/SM_Blade_Forest_02"),
		TEXT("Grass/Blades/SM_Blade_Forest_05"), TEXT("Grass/Blades/SM_Blade_Wild_03")
	};
	static_assert(UE_ARRAY_COUNT(Names) == FBatch::Count);
	static const TCHAR* const Ears[] = { TEXT("Dawn"), TEXT("Honey"), TEXT("Pale"), TEXT("Hook"),
		TEXT("Gold"), TEXT("Breeze"), TEXT("Bronze"), TEXT("Crown") };
	static_assert(UE_ARRAY_COUNT(Ears) == FBatch::WheatCount);

	bool FBatch::Load()
	{
		for (int32 I = 0; I < Count; ++I)
		{
			const FString Path = FString(TEXT("/Game/CubeGame/Vegetation/Forest/")) + Names[I];
			Meshes[I] = LoadObject<UStaticMesh>(nullptr, *Path);
			if (!Meshes[I])
			{
				UE_LOG(LogCubeWorld, Error, TEXT("CUBE_SCALE missing %s"), *Path);
				return false;
			}
		}
		return true;
	}

	int32 FBatch::Attach(AActor* Bed, bool bLog) const
	{
		auto* Chunk = Cast<ACubeChunkActor>(Bed);
		USceneComponent* Root = Bed->GetRootComponent();
		auto Configure = [&](UStaticMeshComponent* Layer, UStaticMesh* Mesh)
		{
			Bed->AddInstanceComponent(Layer);
			Layer->ComponentTags.Add(PlantTag);
			Layer->SetupAttachment(Root);
			Layer->SetStaticMesh(Mesh);
			Layer->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Layer->SetGenerateOverlapEvents(false);
			Layer->SetCanEverAffectNavigation(false);
		};
		int32 Total = 0;
		for (int32 I = 0; I < Count; ++I)
		{
			// The three bushes use M_CubeVertexColor, which has no ISM permutation.
			if (Instances[I].IsEmpty()) continue;
			if (I < 3)
			{
				for (const FTransform& Pose : Instances[I])
				{
					auto* Bush = NewObject<UStaticMeshComponent>(Bed);
					Configure(Bush, Meshes[I]);
					Bush->SetRelativeTransform(Pose);
					Bush->RegisterComponent();
				}
			}
			else
			{
				auto* Layer = NewObject<UInstancedStaticMeshComponent>(Bed);
				Configure(Layer, Meshes[I]);
				// All five species are interspersed. Their individual instances
				// retire in stages as the persistent tuft layer takes over.
				if (Chunk && I >= 13) Chunk->MeadowLayers.AddGrass(Layer, 3200 + (I-13)*350);
				Layer->AddInstances(Instances[I], false, false, false);
				Layer->RegisterComponent();
			}
			Total += Instances[I].Num();
			if (bLog)
			{
				UE_LOG(LogCubeWorld, Log, TEXT("CUBE_SCALE mesh=%s count=%d source_cm=%.1f"),
					Names[I], Instances[I].Num(), Meshes[I]->GetBoundingBox().GetSize().Z);
			}
		}
		for (int32 I = 0; I < WheatCount; ++I)
		{
			if (Wheat[I].IsEmpty()) continue;
			const FString Path = FString(TEXT("/Game/CubeGame/Vegetation/Forest/Wheat/SM_Wheat_")) + Ears[I];
			auto* Mesh = LoadObject<UStaticMesh>(nullptr, *Path);
			if (!Mesh)
			{
				UE_LOG(LogCubeWorld, Error, TEXT("CUBE_WHEAT missing %s"), *Path);
				continue;
			}
			auto* Layer = NewObject<UInstancedStaticMeshComponent>(Bed);
			Configure(Layer, Mesh);
			Layer->AddInstances(Wheat[I], false, false, false);
			Layer->RegisterComponent();
			Total += Wheat[I].Num();
		}
		return Total;
	}

	void Scatter(FBatch& Batch, const FCubeChunkMeshData& Data, int32 Seed, int32 Ring, TArray<FTransform>& Trees,
		const FCubeTerrainGenerator* Horizon)
	{
		const int32 N = CubeWorldLayout::ChunkFineSize(Data.VoxelSubdiv);
		if (Data.SurfaceTops.Num() != N * N) return;
		const double Pixel = Data.PixelSizeUU;
		auto Height = [&](double X, double Y)
		{
			const int32 I = FMath::Clamp(FMath::FloorToInt(X / Pixel), 0, N - 1);
			const int32 J = FMath::Clamp(FMath::FloorToInt(Y / Pixel), 0, N - 1);
			return (Data.GroundTiles.IsEmpty() ? Pixel : 1.) * Data.SurfaceTops[I * N + J];
		};
		// Root coordinates and density are independent of camera distance.
		// All plants stay attached to the resident base when detail tiles change.
		auto Stream = [&](uint32 Salt)
		{
			return FRandomStream(int32(MakePlacementRandom(Data.ChunkX, Data.ChunkZ, uint32(Seed) ^ Salt).State));
		};
		// Isolate density decisions from the species streams. Skipping a plant
		// must never change the pose of any later candidate in either grid.
		FRandomStream Density = Stream(641);
		auto Plant = [&](int32 Id, double X, double Y, double Yaw, double Scale, double Depth)
		{
			if (X < 0 || X >= 1600 || Y < 0 || Y >= 1600) return;
			if (Data.HabitatStride)
			{
				const FVector3f Site = Data.Site(X*.01, Y*.01);
				if (Site.X >= FCubeTerrainGenerator::StoneExposure) return;
				if (Id < 10)
				{
					const float Chance = Id < 5 ? .32f + .66f*Site.Y + .25f*Site.Z : 1.f - .65f*Site.Y;
					if (Density.FRand() > Chance * (1.f-Site.X)) return;
				}
				Scale *= (1. - .68*Site.X) * (1. + .18*Site.Z);
			}
			const double Z = Height(X, Y);
			if (Z <= 100 || FMath::Abs(Height(X - 24, Y) - Height(X + 24, Y)) > 43 ||
				FMath::Abs(Height(X, Y - 24) - Height(X, Y + 24)) > 43) return;
			Batch.Instances[Id].Emplace(FRotator(0, Yaw, 0), FVector(X, Y, Z - Depth), FVector(Scale));
		};

		FRandomStream Wood = Stream(131);
		// Match the centre of the same 10 cm footing used by the resident mesh.
		// A coarser slope test could otherwise add or remove a whole birch.
		auto Root = [&](double X, double Y)
		{
			if (!Horizon) return Height(X,Y);
			const int32 I = Data.ChunkX * 16 * BaseSubdiv + FMath::FloorToInt(X / 10.);
			const int32 J = Data.ChunkZ * 16 * BaseSubdiv + FMath::FloorToInt(Y / 10.);
			auto Top = [&](int32 K)
			{
				const float H = Horizon->TotalHeight((I+K)/10., (J+K)/10.);
				return 200 + 2 * FMath::FloorToInt((H * BaseSubdiv) * (50.f / BaseSubdiv));
			};
			return double((Top(0) + Top(1)) / 2);
		};
		auto TryTree = [&](double X, double Y, bool bCompanion)
		{
			const FVector3f Site = Data.Site(X*.01, Y*.01);
			if (Site.X > .24f || (bCompanion && Site.Y < .55f)) return;
			const double Z = Root(X, Y);
			const double Low = FMath::Min(FMath::Min(Root(X - 70,Y), Root(X + 70,Y)),
				FMath::Min(Root(X,Y - 70), Root(X,Y + 70)));
			if (Low > 160 && FMath::Abs(Z - Low) < 55)
			{
				const double Scale = Wood.FRandRange(.65f, 1.f) * (bCompanion ? .78 : 1.);
				Trees.Emplace(FRotator(0, Wood.FRandRange(0,360), 0), FVector(X, Y, FMath::Min(Z - 10, Low - 5)), FVector(Scale));
			}
		};
		const float Roll = Wood.FRand();
		const double TreeX = Wood.FRandRange(260, 1340);
		const double TreeY = Wood.FRandRange(260, 1340);
		const float Grove = Data.Site(TreeX*.01, TreeY*.01).Y;
		if (Roll < (Data.HabitatStride ? .025f + .55f*Grove*Grove : .24f))
		{
			TryTree(TreeX, TreeY, false);
			if (!Trees.IsEmpty() && Grove > .72f && Wood.FRand() < .48f)
			{
				const double Dx = (TreeX < 800 ? 1 : -1) * Wood.FRandRange(420, 590);
				const double Dy = (TreeY < 800 ? 1 : -1) * Wood.FRandRange(160, 370);
				TryTree(TreeX + Dx, TreeY + Dy, true);
			}
		}
		FRandomStream Shrubs = Stream(241);
		const int32 Bushes = Shrubs.RandRange(2, 7);
		for (int32 I = 0; I < Bushes; ++I)
		{
			const float X = Shrubs.FRandRange(85, 1515);
			const float Y = Shrubs.FRandRange(85, 1515);
			const float Size = Shrubs.FRandRange(.6f, 1.06f);
			const int32 Id = Shrubs.RandRange(0, 2);
			Plant(Id, X, Y, Shrubs.FRand() * 360, Size, 9);
		}
		FRandomStream Bloom = Stream(379);
		constexpr int32 Groups = 42;
		for (int32 I = 0; I < Groups; ++I)
		{
			const float X = Bloom.FRandRange(0, 1600);
			const float Y = Bloom.FRandRange(0, 1600);
			const int32 Id = Bloom.RandRange(3, 9);
			const int32 Count = Bloom.RandRange(2, 6);
			for (int32 J = 0; J < Count; ++J)
			{
				const float Dx = Bloom.FRandRange(-49, 49);
				const float Dy = Bloom.FRandRange(-49, 49);
				const float Size = Bloom.FRandRange(.56f, .95f);
				Plant(Id, X + Dx, Y + Dy, Bloom.FRand() * 360, Size, Id < 5 ? 3 : 1.5);
			}
		}
		// Irregular stands on dry clearings. Test sites in world space so
		// the boundary of a patch never follows the 16 m chunk grid.
		const FVector2D Offset((Data.ChunkX * 16 - CubeWorldLayout::StartVoxel) * 100.,
			(Data.ChunkZ * 16 - CubeWorldLayout::StartVoxel) * 100.);
		if (Data.HabitatStride)
		{
			FRandomStream Grain = Stream(829);
			const FVector2D Shift(Seed % 997, Seed % 541);
			for (int32 I = 0; I < 620; ++I)
			{
				const double X = Grain.FRand()*1600., Y = Grain.FRand()*1600.;
				const FVector3f Site = Data.Site(X*.01,Y*.01);
				if (Site.X > .02f || Site.Y > .26f || Site.Z > .4f) continue;
				const FVector2D World = Offset + FVector2D(X,Y);
				const float Field = FMath::PerlinNoise2D(World*.00085 + Shift)
					+ .22f*FMath::PerlinNoise2D(World*.004 + Shift);
				if (Field < .31f) continue;
				const int32 Kind = Grain.RandRange(0, FBatch::WheatCount-1);
				const float Yaw = Grain.FRandRange(-35,35), Size = Grain.FRandRange(.76f,1.08f);
				const double Z = Height(X,Y);
				if (Z <= 165 || FMath::Abs(Height(X-35,Y)-Height(X+35,Y)) > 22 ||
					FMath::Abs(Height(X,Y-35)-Height(X,Y+35)) > 22) continue;
				Batch.Wheat[Kind].Emplace(FRotator(0,Yaw,0), FVector(X,Y,Z-4), FVector(Size));
			}
		}
		FRandomStream Grass = Stream(509);
		constexpr int32 Fans = 2900;
		for (int32 I = 0; I < Fans; ++I)
		{
			const float X = Grass.FRandRange(0, 1600);
			const float Y = Grass.FRandRange(0, 1600);
			const FVector3f Site = Data.Site(X*.01, Y*.01);
			const float Cover = FMath::PerlinNoise2D((Offset + FVector2D(X, Y)) * .004) + .43f
				- Site.X - .20f*Site.Y + .09f*Site.Z;
			if (Cover < .1f) continue;
			for (int32 J = 0; J < 2; ++J)
			{
				const int32 Id = Grass.RandRange(13, 17);
				const float Dx = Grass.FRandRange(-6, 6);
				const float Dy = Grass.FRandRange(-6, 6);
				const float Size = Grass.FRandRange(.52f, 1.f) * FMath::Clamp(Cover + .45f, .5f, 1.3f);
				const float Yaw = Grass.FRand() * 360;
				// Consume exactly the same random sequence. Distant tufts use the
				// first blade of alternate fans as their position and orientation.
				if (!Horizon || (I % 2 == 0 && J == 0))
					Plant(Id, X + Dx, Y + Dy, Yaw, Size, 2.2);
			}
		}
	}

	void Prepare(FCubeChunkMeshData& Data, int32 Seed)
	{
		const double Start = FPlatformTime::Seconds();
		Data.Plants = MakeShared<FBatch>();
		Scatter(*Data.Plants, Data, Seed, 0, Data.Plants->Trees);
		Data.Plants->ScatterMs = (FPlatformTime::Seconds()-Start)*1000.;
	}

	void Populate(ACubeChunkActor& Chunk, const FCubeChunkMeshData& Data, int32 Ring)
	{
		// Only the game thread resolves assets and registers components.
		FBatch& Batch = *Data.Plants;
		const double Start = FPlatformTime::Seconds();
		if (!Batch.Load()) return;
		const double Loaded = FPlatformTime::Seconds();
		const int32 Count = Batch.Attach(&Chunk, false);
		int32 Stalks = 0;
		for (const auto& Group : Batch.Wheat) Stalks += Group.Num();
		if (Stalks > 0) UE_LOG(LogCubeWorld, Verbose, TEXT("CUBE_WHEAT chunk=%d,%d stems=%d"), Data.ChunkX, Data.ChunkZ, Stalks);
		if (FParse::Param(FCommandLine::Get(), TEXT("CubeStreamProfile")))
			UE_LOG(LogCubeWorld, Log, TEXT("CUBE_PLANTS frame=%llu load=%.2f worker_scatter=%.2f attach=%.2f tree=%d"),
				uint64(GFrameCounter), (Loaded-Start)*1000., Batch.ScatterMs, (FPlatformTime::Seconds()-Loaded)*1000., Batch.Trees.Num());
		UE_LOG(LogCubeWorld, Log, TEXT("CUBE_MEADOW chunk=%d,%d ring=%d sub=%d plants=%d tree=%d"),
			Data.ChunkX, Data.ChunkZ, Ring, Data.VoxelSubdiv, Count, Batch.Trees.Num());
	}
}

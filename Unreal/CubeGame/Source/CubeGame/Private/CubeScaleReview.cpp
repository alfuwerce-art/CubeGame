#include "CubeScaleReview.h"
#include "CubeMeadow.h"

#include "CanopyBirch.h"
#include "CanopyOak.h"
#include "Components/SceneComponent.h"
#include "CubeGameLog.h"
#include "CubeTerrainGenerator.h"
#include "CubeWorldLayout.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"

namespace CubeScaleReview
{
	// A temporary study in a single generated 16 m chunk. Positions are in
	// centimetres from its SW corner. The same layout is used at every resolution.
	void Place(UWorld& World, const FCubeTerrainGenerator& Terrain)
	{
		const FIntPoint Offset = Origin();
		const double Pixel = Terrain.GetPixelSizeUU();
		const int32 Sub = Terrain.GetSubdiv();
		auto Ground = [&](double X, double Y, double Burial)
		{
			const int32 Fx = (CubeWorldLayout::StartVoxel + Offset.X) * Sub + FMath::FloorToInt(X / Pixel);
			const int32 Fz = (CubeWorldLayout::StartVoxel + Offset.Y) * Sub + FMath::FloorToInt(Y / Pixel);
			const double Height = (Terrain.FineSurfaceTop(Fx, Fz) + 1) * Pixel;
			return FVector(100.0 * Offset.X + X, 100.0 * Offset.Y + Y, Height - Burial);
		};

		FActorSpawnParameters Params;
		Params.ObjectFlags |= RF_Transient;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		auto TreeBase = [&](double X, double Y, double Radius, double Burial)
		{
			FVector Base = Ground(X, Y, Burial);
			// A centre sample alone exposes the underside of a broad root collar downhill.
			for (int32 I = 0; I < 12; ++I)
			{
				const double Angle = I * UE_DOUBLE_PI / 6;
				const FVector Edge = Ground(X + Radius * FMath::Cos(Angle), Y + Radius * FMath::Sin(Angle), 0);
				Base.Z = FMath::Min(Base.Z, Edge.Z - 2.0);
			}
			return Base;
		};
		World.SpawnActor<ACanopyOak>(TreeBase(1080, 369, 194, 12), FRotator(0, 55, 0), Params);
		World.SpawnActor<ACanopyBirch>(TreeBase(937, 1175, 69, 9), FRotator(0, -30, 0), Params);
		World.SpawnActor<ACanopyBirch>(TreeBase(1460, 961, 69, 9), FRotator(0, 112, 0), Params);
		AActor* Bed = World.SpawnActor<AActor>(FVector::ZeroVector, FRotator::ZeroRotator, Params);
		if (!Bed) return;
		USceneComponent* Root = NewObject<USceneComponent>(Bed);
		Bed->SetRootComponent(Root);
		Root->RegisterComponent();

		CubeMeadow::FBatch Batch;
		if (!Batch.Load()) return;
		auto& Meshes = Batch.Meshes;
		auto& Instances = Batch.Instances;
		constexpr int32 Count = CubeMeadow::FBatch::Count;

		FRandomStream Random(165633);
		auto R = [&](float A, float B) { return Random.FRandRange(A, B); };
		auto Add = [&](int32 Id, double X, double Y, float Scale, double Burial)
		{
			const double Angle = R(0, 360);
			Instances[Id].Emplace(FRotator(0, Angle, 0), Ground(X, Y, Burial), FVector(Scale));
		};
		// Near and far scale references. Leave the centre strip clear for both feet.
		Add(1, 494, 592, 1, 5);
		Add(2, 720, 1045, 1, 6);
		Add(0, 793, 456, 1, 6);
		Add(1, 1220, 938, 1, 5);
		Add(0, 1360, 678, 1, 6);
		for (int32 I = 0; I < 10; ++I)
			Add(I % 3, R(1390, 1530), 116 + 146 * I, R(.9f, 1.15f), 7);
		for (int32 I = 0; I < 26; ++I)
		{
			const float X = R(345, 1300);
			const float Y = 800 + (I % 2 ? -1 : 1) * R(167, 432);
			Add(3 + I % 2, X, Y, R(.73f, 1.f), 3);
		}
		for (int32 I = 0; I < 48; ++I)
		{
			const float X = R(305, 1250);
			const float Y = 800 + (I % 2 ? -1 : 1) * R(102, 353);
			const int32 GroupSize = Random.RandRange(2, 5);
			const float MaxScale = (I % 5 == 4 || I % 5 == 1) ? .78f : 1.f;
			for (int32 J = 0; J < GroupSize; ++J)
			{
				const float Dx = R(-28, 28);
				const float Dy = R(-25, 25);
				Add(5 + I % 5, X + Dx, Y + Dy, R(.7f, 1.f) * MaxScale, 1.5);
			}
		}
		// Individual blades share an instance buffer per source mesh. All roots
		// sample their own voxel, including the blades on the uphill side of a fan.
		for (int32 I = 0; I < 6900; ++I)
		{
			const float X = R(223, 1520);
			const float Y = R(70, 1530);
			if (FMath::Abs(X - 625) < 28 && FMath::Abs(Y - 800) < 82) continue;
			const float Verge = FMath::Abs(Y - 800 - 22 * FMath::Sin((X-575) * .009f));
			const float Cover = FMath::PerlinNoise2D(FVector2D(X, Y) * .006) * .5f + .5f;
			if (Verge < 54 || (Verge < 90 && R(0, 1) < .75f) || R(0, 1) > .43f + Cover) continue;
			const float Height = FMath::Clamp((Verge - 55) / 140, 0.f, 1.f) * (9 + Cover * 26) + 7;
			const int32 Blades = Random.RandRange(4, 8);
			for (int32 J = 0; J < Blades; ++J)
			{
				const int32 Id = Height < 16 ? Random.RandRange(10, 12) : Random.RandRange(13, Count - 1);
				const float H = Meshes[Id]->GetBoundingBox().GetSize().Z;
				const float Dx = R(-5, 5);
				const float Dy = R(-5, 5);
				Add(Id, X + Dx, Y + Dy, Height * R(.65f, 1.14f) / FMath::Max(H, 1.f), 1.0);
			}
		}

		const int32 Total = Batch.Attach(Bed, true);
		UE_LOG(LogCubeWorld, Log, TEXT("CUBE_SCALE offset=%d,%d instances=%d sub=%d"), Offset.X, Offset.Y, Total, Sub);
	}
}

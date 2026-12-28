#include "CubeHorizon.h"

#include "CubeChunkActor.h"
#include "CubeGameLog.h"
#include "CubeMeadow.h"
#include "CubeWorldLayout.h"
#include "Async/Async.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"

namespace
{
	int32 Ring(FIntPoint P, FIntPoint Center)
	{
		return FMath::Max(FMath::Abs(P.X - Center.X), FMath::Abs(P.Y - Center.Y));
	}

	FVector Origin(FIntPoint P)
	{
		return FVector((P.X * 16 - CubeWorldLayout::StartVoxel) * 100.,
			(P.Y * 16 - CubeWorldLayout::StartVoxel) * 100., 0);
	}

	const FIntVector Directions[] = {{1,0,0},{-1,0,0},{0,1,0},{0,-1,0},{0,0,1},{0,0,-1}};

	void Face(FCubeMeshSectionData& Mesh, FVector Center, FVector N, double Size, FColor Color)
	{
		const FVector A = (N.Z == 0 ? FVector::UpVector : FVector::ForwardVector) * Size;
		const FVector B = N ^ A;
		const int32 V = Mesh.Positions.Num();
		Mesh.Positions.Append({Center-A-B, Center+A-B, Center+A+B, Center-A+B});
		Mesh.Triangles.Append({V,V+2,V+1,V,V+3,V+2});
		for (int32 I = 0; I < 4; ++I)
		{
			Mesh.Normals.Add(N);
			Mesh.Colors.Add(Color);
		}
	}
}

bool FCubeHorizon::Enabled()
{
	return FParse::Param(FCommandLine::Get(), TEXT("CubeMeadow")) &&
		!FParse::Param(FCommandLine::Get(), TEXT("CubeNoHorizon"));
}

FCubeMeshSectionData FCubeHorizon::SimplifyTree(const FCubeMeshSectionData& Source)
{
	// Bin the original bark and leaf faces once. Keep gaps in the canopy and
	// discard faces between occupied bins. Every distant tree shares the result.
	struct FBin { int32 R = 0, G = 0, B = 0, Count = 0; };
	constexpr double Step = 20.;
	TMap<FIntVector, FBin> Bins;
	for (int32 I = 0; I + 3 < Source.Positions.Num(); I += 4)
	{
		FVector P = FVector::ZeroVector;
		for (int32 J = 0; J < 4; ++J) P += Source.Positions[I+J];
		P /= 4 * Step;
		const FIntVector Key(FMath::RoundToInt(P.X), FMath::RoundToInt(P.Y), FMath::RoundToInt(P.Z));
		FBin& Bin = Bins.FindOrAdd(Key);
		const FColor C = Source.Colors[I];
		Bin.R += C.R;
		Bin.G += C.G;
		Bin.B += C.B;
		++Bin.Count;
	}
	FCubeMeshSectionData Mesh;
	for (const auto& Pair : Bins)
	{
		const FBin& Bin = Pair.Value;
		const FColor Color(Bin.R / Bin.Count, Bin.G / Bin.Count, Bin.B / Bin.Count);
		for (FIntVector D : Directions)
		{
			if (Bins.Contains(Pair.Key + D)) continue;
			const FVector N(D);
			Face(Mesh, FVector(Pair.Key) * Step + N * (Step / 2), N, Step / 2, Color);
		}
	}
	// Stable random order spreads the transition over the whole crown. Keep
	// each pair of triangles together, including during partial draws.
	FRandomStream Shuffle(2039);
	for (int32 I = Mesh.NumQuads()-1; I > 0; --I)
	{
		const int32 J = Shuffle.RandRange(0,I);
		for (int32 K = 0; K < 6; ++K) Mesh.Triangles.Swap(6*I+K,6*J+K);
	}
	return Mesh;
}

FCubeHorizon::FCubeHorizon(int32 InSeed, bool bLandscape) : Seed(InSeed), Terrain(InSeed, Subdiv, false, bLandscape) {}

FCubeHorizon::~FCubeHorizon()
{
	// The generator belongs to this layer. Nothing waits on workers during travel.
	for (auto& Pair : Jobs) Pair.Value.Wait();
	if (Owner.IsValid()) Owner->Destroy();
}

FCubeHorizon::FReady FCubeHorizon::Build(FIntPoint Coord) const
{
	FReady Ready;
	FCubeChunkMeshData Data;
	if (!FCubeChunkMesher::Build(Terrain, Coord.X, Coord.Y, Data, nullptr, true,
		FCubeChunkMesher::EGrid::Horizon)) return Ready;
	FCubeMeshSectionData& Mesh = Data.GroundTiles[0];
	CubeMeadow::FBatch Plants;
	CubeMeadow::Scatter(Plants, Data, Seed, 4, Ready.Trees, &Terrain);
	const FVector Offset = Origin(Coord);
	for (int32 I = 0; I < Mesh.Positions.Num(); ++I)
	{
		const FVector P = Mesh.Positions[I] + Offset;
		if (P.Z <= 100) continue;
		const FVector3f Site = Data.Site(Mesh.Positions[I].X*.01, Mesh.Positions[I].Y*.01);
		if (Site.X >= FCubeTerrainGenerator::StoneExposure || P.Z < 155) continue;
		const float Cover = FMath::Clamp(FMath::PerlinNoise2D(FVector2D(P.X,P.Y)*.004) + .43f
			- Site.X - .20f*Site.Y + .09f*Site.Z, 0.f, 1.f);
		FColor& C = Mesh.Colors[I];
		C.R = uint8(C.R * (1.f - Cover * .45f));
		C.G = uint8(C.G * (1.f - Cover * .23f));
		C.B = uint8(C.B * (1.f - Cover * .28f));
	}
	// Fold shrub volumes and small patches of blossom into the ground draw.
	const FColor Tint[] = {{28,68,9},{44,83,12},{31,60,8},{35,72,8},{30,62,7},
		{212,203,159},{174,21,10},{38,55,156},{202,142,8},{94,36,134}};
	for (int32 Id = 0; Id < 10; ++Id)
	for (const FTransform& Pose : Plants.Instances[Id])
	{
		const double S = Pose.GetScale3D().X;
		const FVector Root = Pose.GetTranslation();
		if (Id < 3)
		{
			for (int32 K = -1; K <= 1; ++K)
			{
				const double R = (K == 0 ? 29. : 19.) * S;
				const FVector P = Root + Pose.TransformVector(FVector(K*30., K*9., K == 0 ? 31. : 21.));
				for (FIntVector D : Directions)
				{
					if (D.Z >= 0) Face(Mesh, P + FVector(D)*R, FVector(D), R, Tint[Id]);
				}
			}
		}
		else
		{
			Face(Mesh, Root + FVector(0,0,22*S), FVector::UpVector, (Id < 5 ? 13 : 5)*S, Tint[Id]);
		}
	}
	// Four outward faces avoid the back-lit black silhouettes of crossed cards.
	// Keep the local shade within the dry gold palette even in a distant field.
	constexpr double Heights[] = {54,61,70,80,85,93,101,111};
	static_assert(UE_ARRAY_COUNT(Heights) == CubeMeadow::FBatch::WheatCount);
	for (int32 Id = 0; Id < CubeMeadow::FBatch::WheatCount; ++Id)
	for (const FTransform& Pose : Plants.Wheat[Id])
	{
		const FVector Root = Pose.GetTranslation();
		const FVector Tip = Root + Pose.TransformVector(FVector(0,0,Heights[Id]));
		const FVector X = Pose.TransformVector(FVector(3.2,0,0)), Y = Pose.TransformVector(FVector(0,3.2,0));
		const FVector Rim[] = {X,Y,-X,-Y};
		for (int32 K = 0; K < 4; ++K)
		{
			const FVector A = Rim[K], B = Rim[(K+1)%4];
			const FVector Normal = ((A+B).GetSafeNormal() + FVector::UpVector*.75).GetSafeNormal();
			const int32 V = Mesh.Positions.Num();
			Mesh.Positions.Append({Root+A*.32, Root+B*.32, Tip+B, Tip+A});
			Mesh.Triangles.Append({V,V+2,V+1,V,V+3,V+2});
			for (int32 J = 0; J < 4; ++J) Mesh.Normals.Add(Normal);
			Mesh.Colors.Append({FColor(47,25,4),FColor(47,25,4),FColor(108,57,9),FColor(108,57,9)});
		}
	}
	// Tufts stay resident under the near layer. Grow the drawn subset with
	// distance instead of replacing all grass at the edge of a 16 m cell.
	FCubeMeshSectionData Tufts;
	const int32 N = Terrain.GetChunkFineSize();
	for (int32 Id = 13; Id < CubeMeadow::FBatch::Count; ++Id)
	for (const FTransform& Pose : Plants.Instances[Id])
	{
		FVector P = Pose.GetTranslation();
		const double X = P.X / Data.PixelSizeUU, Y = P.Y / Data.PixelSizeUU;
		const int32 I = FMath::FloorToInt(X), J = FMath::FloorToInt(Y);
		const int32 A = I*(N+1) + J;
		const double U = X-I, V = Y-J;
		P.Z = (1-FMath::Max(U,V))*Mesh.Positions[A].Z + FMath::Min(U,V)*Mesh.Positions[A+N+2].Z
			+ FMath::Abs(U-V)*Mesh.Positions[A+(U>V ? N+1 : 1)].Z - 3;
		const FVector Side = Pose.TransformVector(FVector(6.5,0,0));
		const FVector Tip = Pose.TransformVector(FVector(0,13,0));
		const FVector Up = Pose.TransformVector(FVector(0,0,30));
		const int32 B = Tufts.Positions.Num();
		Tufts.Positions.Append({P-Side, P+Side, P+Tip+Up, P-Tip+Up*.87});
		Tufts.Triangles.Append({B,B+2,B+1,B,B+1,B+3});
		for (int32 K = 0; K < 4; ++K) Tufts.Normals.Add(FVector::UpVector);
		Tufts.Colors.Append({FColor(25,75,18), FColor(31,83,20), FColor(66,165,44), FColor(46,145,36)});
	}
	Ready.Tufts = UCubeDetailComponent::Pack(Tufts);
	Ready.Ground = UCubeDetailComponent::Pack(Mesh);
	for (FColor& C : Data.Water.Colors) C = FLinearColor::FromSRGBColor(C).ToFColor(false);
	Ready.Water = UCubeDetailComponent::Pack(Data.Water);
	return Ready;
}

void FCubeHorizon::Recenter(FIntPoint Center)
{
	LastCenter = Center;
	for (auto It = Cells.CreateIterator(); It; ++It)
	{
		if (Ring(It.Key(), Center) <= Radius) continue;
		for (auto& Part : It.Value().Parts)
		{
			if (auto* C = Part.Get())
			{
				C->UnregisterComponent();
				C->Buffers.Reset();
				C->DestroyComponent();
			}
		}
		It.RemoveCurrent();
	}
	Queue.Reset();
	for (int32 X = -Radius; X <= Radius; ++X)
	for (int32 Y = -Radius; Y <= Radius; ++Y)
	{
		const FIntPoint P = Center + FIntPoint(X,Y);
		if (!Cells.Contains(P) && !Jobs.Contains(P) && CubeWorldLayout::IsInsideWorld(P.X*16, P.Y*16))
			Queue.Add(P);
	}
	Queue.Sort([Center](FIntPoint A, FIntPoint B) { return Ring(A, Center) > Ring(B, Center); });
}

void FCubeHorizon::Update(UWorld* World, FIntPoint Center,
	const TMap<FIntPoint, TObjectPtr<ACubeChunkActor>>& Resident,
	UMaterialInterface* Ground, UMaterialInterface* Water, UMaterialInterface* Bark,
	const TSharedPtr<FCubeTileBuffers>& Birch)
{
	const double Start = FPlatformTime::Seconds();
	if (!Owner.IsValid())
	{
		FActorSpawnParameters Params;
		Params.ObjectFlags |= RF_Transient;
		Owner = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Params);
		if (!Owner.IsValid()) return;
		auto* Root = NewObject<USceneComponent>(Owner.Get());
		Owner->SetRootComponent(Root);
		Root->RegisterComponent();
	}
	if (Center != LastCenter) Recenter(Center);
	// A resident mesh takes over only after upload. Keep the hidden copy so a
	// departing chunk can reveal its distant replacement in the same frame.
	for (auto& Pair : Cells)
	{
		FCell& Cell = Pair.Value;
		const bool bShow = !Resident.Contains(Pair.Key);
		if (Cell.bShown == bShow) continue;
		for (auto& Part : Cell.Parts)
			if (auto* C = Part.Get(); C && C->DistanceLayer == ECubeDistanceLayer::Surface) C->SetVisibility(bShow);
		Cell.bShown = bShow;
	}
	for (auto It = Jobs.CreateIterator(); It; ++It)
	{
		if (!It.Value().IsReady()) continue;
		const FIntPoint P = It.Key();
		FReady Ready = It.Value().Get();
		It.RemoveCurrent();
		if (Ring(P, Center) > Radius) continue;
		if (!Ready.Ground)
		{
			UE_LOG(LogCubeWorld, Error, TEXT("CUBE_HORIZON missing ground %d %d"), P.X, P.Y);
			continue;
		}
		FCell& Cell = Cells.Add(P);
		Cell.bShown = !Resident.Contains(P);
		const FTransform Base(Origin(P));
		auto Add = [&](const TSharedPtr<FCubeTileBuffers>& Geometry, UMaterialInterface* Material, const FTransform& Pose,
			ECubeDistanceLayer Layer = ECubeDistanceLayer::Surface)
		{
			if (!Geometry || !Material) return;
			auto* Part = NewObject<UCubeDetailComponent>(Owner.Get());
			Part->Buffers = Geometry;
			Part->SetupAttachment(Owner->GetRootComponent());
			Part->SetRelativeTransform(Pose);
			Part->SetMaterial(0, Material);
			Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Part->SetGenerateOverlapEvents(false);
			Part->SetCanEverAffectNavigation(false);
			Part->SetCastShadow(false);
			Part->DistanceLayer = Layer;
			Part->SetVisibility(Cell.bShown || Layer != ECubeDistanceLayer::Surface);
			Part->RegisterComponent();
			Cell.Parts.Add(Part);
		};
		Add(Ready.Ground, Ground, Base);
		Add(Ready.Water, Water, Base);
		Add(Ready.Tufts, Ground, Base, ECubeDistanceLayer::Tufts);
		Cell.TreeCount = Birch && Bark ? Ready.Trees.Num() : 0;
		for (const FTransform& Tree : Ready.Trees) Add(Birch, Bark, Tree * Base, ECubeDistanceLayer::Crown);
		++Built;
		if (FPlatformTime::Seconds() - Start >= .0015) break;
	}
	while (!Queue.IsEmpty() && Jobs.Num() < 4)
	{
		const FIntPoint P = Queue.Pop(EAllowShrinking::No);
		Jobs.Add(P, Async(EAsyncExecution::ThreadPool, [this, P]() { return Build(P); }));
	}
	MaxMs = FMath::Max(MaxMs, (FPlatformTime::Seconds()-Start)*1000.);
}

void FCubeHorizon::Log(const TCHAR* Reason) const
{
	int32 Visible = 0, Trees = 0;
	for (const auto& Pair : Cells)
	{
		if (!Pair.Value.bShown) continue;
		++Visible;
		Trees += Pair.Value.TreeCount;
	}
	UE_LOG(LogCubeWorld, Log, TEXT("CUBE_HORIZON reason=%s cached=%d visible=%d trees=%d pending=%d built=%d max_ms=%.2f"),
		Reason, Cells.Num(), Visible, Trees, Pending(), Built, MaxMs);
}

#include "CubeChunkMesher.h"

#include "CubeColumn.h"
#include "CubeTerrainGenerator.h"
#include "CubeVoxel.h"
#include "CubeWorldLayout.h"

namespace
{
	constexpr int32 FaceCount = 6;

	/** Face order: +X, -X, +Z, -Z, +Y(up), -Y(down) in voxel space (UE axes: X = voxel X, Y = voxel Z, Z = voxel Y). */
	struct FFaceDef
	{
		int32 Dx;
		int32 Dy;
		int32 Dz;
	};

	const FFaceDef FaceDirs[FaceCount] =
	{
		{ 1, 0, 0 },
		{ -1, 0, 0 },
		{ 0, 0, 1 },
		{ 0, 0, -1 },
		{ 0, 1, 0 },
		{ 0, -1, 0 },
	};

	/** Corner offsets (render-voxel space x, y, z), counter-clockwise when seen from outside. */
	const int32 FaceCorners[FaceCount][4][3] =
	{
		// +X
		{ { 1, 0, 0 }, { 1, 0, 1 }, { 1, 1, 1 }, { 1, 1, 0 } },
		// -X
		{ { 0, 0, 1 }, { 0, 0, 0 }, { 0, 1, 0 }, { 0, 1, 1 } },
		// +Z (voxel z = UE Y)
		{ { 1, 0, 1 }, { 0, 0, 1 }, { 0, 1, 1 }, { 1, 1, 1 } },
		// -Z
		{ { 0, 0, 0 }, { 1, 0, 0 }, { 1, 1, 0 }, { 0, 1, 0 } },
		// +Y (up)
		{ { 0, 1, 0 }, { 1, 1, 0 }, { 1, 1, 1 }, { 0, 1, 1 } },
		// -Y (down)
		{ { 0, 0, 1 }, { 1, 0, 1 }, { 1, 0, 0 }, { 0, 0, 0 } },
	};

	const FColor WaterColor(62, 116, 180, 255);

	void AppendQuad(FCubeMeshSectionData& Section, const FVector (&Corners)[4], const FVector& Normal, const FColor& Color)
	{
		const int32 Base = Section.Positions.Num();
		for (int32 Index = 0; Index < 4; ++Index)
		{
			Section.Positions.Add(Corners[Index]);
			Section.Normals.Add(Normal);
			Section.Colors.Add(Color);
		}

		// Winding: Unreal treats clockwise triangles (seen from the front) as front faces; the corner order above is
		// counter-clockwise when seen from outside, so the indices are emitted in reverse order.
		Section.Triangles.Add(Base + 0);
		Section.Triangles.Add(Base + 2);
		Section.Triangles.Add(Base + 1);
		Section.Triangles.Add(Base + 0);
		Section.Triangles.Add(Base + 3);
		Section.Triangles.Add(Base + 2);
	}

	// Shared terrain vertices are safe inside a material. At its edge, give
	// the cell its own four corners so the GPU cannot interpolate into a
	// different palette. The original grid stays intact for collision.
	void SplitMaterials(FCubeMeshSectionData& Tile, const TArray<uint8>& Materials, int32 Row)
	{
		for (int32 K = 0; K < Tile.Triangles.Num(); K += 6)
		{
			const int32 A = Tile.Triangles[K];
			if (A >= Materials.Num()) continue; // already a separate rock face
			const int32 B = A+Row, C = B+1, D = A+1;
			if (Materials[A] == Materials[B] && Materials[A] == Materials[C] && Materials[A] == Materials[D]) continue;
			const FColor Color = Tile.Colors[A];
			const int32 Base = Tile.Positions.Num();
			for (int32 Id : {A,D,C,B})
			{
				const FVector P = Tile.Positions[Id], N = Tile.Normals[Id];
				Tile.Positions.Add(P);
				Tile.Normals.Add(N);
				Tile.Colors.Add(Color);
			}
			constexpr int32 Corners[] = {0,1,2,0,2,3};
			for (int32 J = 0; J < 6; ++J) Tile.Triangles[K+J] = Base + Corners[J];
		}
	}

	// Keep the first Row*Row samples intact for collision. Inside exposed rock,
	// flatten each tread and close the gap to the next tread with a riser.
	// A shared weight at each corner guarantees both sides agree at the rim.
	void StepRock(FCubeMeshSectionData& Tile, const FCubeChunkMeshData& Data, int32 Width, TArray<float>& Weight)
	{
		const int32 Row = Width+1;
		Weight.Init(0.f, Row*Row);
		bool bAny = false;
		for (int32 I = 0; I <= Width; ++I)
		for (int32 J = 0; J <= Width; ++J)
		{
			const int32 A = I*Row+J;
			const FVector& P = Tile.Positions[A];
			const float Rock = Data.Site(P.X*.01, P.Y*.01).X;
			Weight[A] = FMath::SmoothStep(.32f, .66f, Rock);
			bAny |= Weight[A] > 0;
		}
		if (!bAny) { Weight.Reset(); return; }
		auto Level = [&](int32 A)
		{
			return 2.*FMath::RoundToDouble((Tile.Positions[A].Z + Tile.Positions[A+Row+1].Z)*.25);
		};
		auto Point = [&](int32 A, double Z)
		{
			FVector P = Tile.Positions[A];
			P.Z = FMath::Lerp(P.Z, Z, double(Weight[A]));
			return P;
		};
		Tile.Triangles.Reset();
		for (int32 I = 0; I < Width; ++I)
		for (int32 J = 0; J < Width; ++J)
		{
			const int32 A = I*Row+J, B = A+Row, C = B+1, D = A+1;
			if (Weight[A]+Weight[B]+Weight[C]+Weight[D] == 0.f)
			{
				Tile.Triangles.Append({A,D,C, A,C,B});
				continue;
			}
			const double H = Level(A);
			const FVector Cap[] = {Point(A,H),Point(B,H),Point(C,H),Point(D,H)};
			const FColor Color = Tile.Colors[A];
			AppendQuad(Tile, Cap, FVector::UpVector, Color);
			auto Wall = [&](int32 From, int32 To, int32 Neighbour, FVector Normal)
			{
				if (Weight[From]+Weight[To] == 0.f) return;
				const double Next = Level(Neighbour);
				if (Next == H) return;
				const FVector P[] = {Point(From,Next),Point(To,Next),Point(To,H),Point(From,H)};
				const FColor Side = H > Next ? Color : Tile.Colors[Neighbour];
				const FVector Lit = ((H > Next ? Normal : -Normal) + FVector::UpVector*.45).GetSafeNormal();
				AppendQuad(Tile, P, Lit, Side);
			};
			if (I+1 < Width) Wall(B,C,B,FVector::ForwardVector);
			if (J+1 < Width) Wall(C,D,D,FVector::RightVector);
		}
	}

	/** Words of one fine render column (top band + cave mapping of the containing native column). */
	struct FFineColumnCells
	{
		int32 Surf = 0;
		int32 TopSolid = 0;
		uint32 TopWord = 0;
		uint32 BandWord = 0;
		uint32 FloorWord = 0;
		int32 CarveBot = 0;
		int32 CarveTop = 0;
		uint32 CoverFlags = 0;
		bool bCarve = false;
	};
}

FIntPoint FCubeChunkMesher::ChunkOrigin(int32 ChunkX, int32 ChunkZ)
{
	return FIntPoint(ChunkX * CubeWorldLayout::ChunkSize, ChunkZ * CubeWorldLayout::ChunkSize);
}

bool FCubeChunkMesher::Build(const FCubeTerrainGenerator& Terrain, int32 ChunkX, int32 ChunkZ, FCubeChunkMeshData& Out,
	const ICubeVoxelEditSource* EditSource, bool bMeadow, EGrid Grid)
{
	const int32 N = Grid == EGrid::DetailTile ? FCubeChunkMeshData::TileMeters : CubeWorldLayout::ChunkSize;
	const int32 Sub = Terrain.GetSubdiv();
	const int32 FineN = N * Sub;
	const float Pixel = Terrain.GetPixelSizeUU();
	const float InvSub = 1.0f / static_cast<float>(Sub);

	const int32 X0n = ChunkX * N;
	const int32 Z0n = ChunkZ * N;
	if (!CubeWorldLayout::IsInsideWorld(X0n, Z0n) || !CubeWorldLayout::IsInsideWorld(X0n + N - 1, Z0n + N - 1))
	{
		return false;
	}

	const double StartTime = FPlatformTime::Seconds();
	Out.ChunkX = ChunkX;
	Out.ChunkZ = ChunkZ;
	Out.VoxelSubdiv = Sub;
	Out.PixelSizeUU = Pixel;
	Out.Opaque.Reset();
	Out.Water.Reset();
	Out.SurfaceTops.Reset();
	Out.GroundTiles.Reset();
	Out.RockBuffers.Reset();
	Out.Plants.Reset();
	Out.bPackedLinearColors = false;

	const int32 X0f = X0n * Sub;
	const int32 Z0f = Z0n * Sub;
	const int32 FineDim = FineN + 2;   // render columns incl. one-column border
	const int32 NativeDim = N + 3;     // native columns incl. border and the +1 ring for bilinear / steep tests

	// --- native macro data: Base (for the steep test), continuous macro height, cave columns and the low-frequency
	// native column height (macro + relief without micro detail, coast fade included). Relief varies at metre scale and
	// above, so it is evaluated once per native column and bilinearly interpolated across the render columns: this
	// removes ~Sub² relief evaluations per chunk (the dominant cost at 4/3.33/2.5 uu voxels) and keeps chunk borders
	// bit-identical. The per-column micro detail is still evaluated exactly on the render grid to keep the surface
	// roughness irregular (no regular contour-step pattern).
	TArray<float> BaseGrid;
	BaseGrid.SetNumUninitialized(NativeDim * NativeDim);
	TArray<float> ContHeight;
	ContHeight.SetNumUninitialized(NativeDim * NativeDim);
	TArray<float> NativeLowHeight;
	NativeLowHeight.SetNumUninitialized(NativeDim * NativeDim);
	TArray<FCubeColumn> NativeCols;
	NativeCols.SetNum(NativeDim * NativeDim);
	Out.HabitatStride = Terrain.HasLandscape() ? NativeDim : 0;
	Out.Habitat.SetNumUninitialized(Out.HabitatStride * Out.HabitatStride);

	for (int32 A = 0; A < NativeDim; ++A)
	{
		const int32 X = X0n + A - 1;
		for (int32 B = 0; B < NativeDim; ++B)
		{
			const int32 Z = Z0n + B - 1;
			BaseGrid[A * NativeDim + B] = Terrain.Base(X, Z);
		}
	}

	auto BaseAt = [&BaseGrid, NativeDim](int32 A, int32 B) -> float
	{
		const int32 ClampedA = FMath::Clamp(A, 0, NativeDim - 1);
		const int32 ClampedB = FMath::Clamp(B, 0, NativeDim - 1);
		return BaseGrid[ClampedA * NativeDim + ClampedB];
	};

	Out.NativeColumns = N * N;
	Out.OpenCaves = 0;
	for (int32 A = 0; A < NativeDim; ++A)
	{
		const int32 X = X0n + A - 1;
		for (int32 B = 0; B < NativeDim; ++B)
		{
			const int32 Z = Z0n + B - 1;
			const float BaseValue = BaseAt(A, B);
			const bool bSteep = FMath::Abs(BaseValue - BaseAt(A + 1, B)) > 0.3f
				|| FMath::Abs(BaseValue - BaseAt(A, B + 1)) > 0.3f;

			const float MountainValue = Terrain.Mountain(X, Z);
			const float Macro = Terrain.MacroHeightAt(X, Z, BaseValue, MountainValue);
			ContHeight[A * NativeDim + B] = Macro;
			NativeLowHeight[A * NativeDim + B] = Macro
				+ Terrain.ReliefBase(static_cast<double>(X), static_cast<double>(Z), Macro, MountainValue,
					Out.HabitatStride ? &Out.Habitat[A * NativeDim + B] : nullptr)
					* FCubeTerrainGenerator::CoastFade(Macro);

			FCubeColumn& Column = NativeCols[A * NativeDim + B];
			bool bCaveOpen = false;
			float CaveTop = 0.0f;
			float CaveBottom = 0.0f;
			Terrain.GenerateColumnVoxels(X, Z, BaseValue, bSteep, Column, bCaveOpen, CaveTop, CaveBottom);
			if (bCaveOpen && A >= 1 && A <= N && B >= 1 && B <= N)
			{
				++Out.OpenCaves;
			}
		}
	}

	// --- fine surface heights: bilinear native low-frequency height plus exact per-column micro detail (the same
	// formula as FCubeTerrainGenerator::TotalHeight). Keep fractional heights until
	// the material gradient has been sampled, so steps do not create stripes of rock.
	TArray<float> Heights;
	Heights.SetNumUninitialized(FineDim * FineDim);
	for (int32 Hx = 0; Hx < FineDim; ++Hx)
	{
		const int32 Fx = X0f - 1 + Hx;
		const int32 Nx = CubeWorldLayout::FloorDiv(Fx, Sub);
		const int32 A = Nx - (X0n - 1);
		const float Tx = static_cast<float>(Fx - Nx * Sub) * InvSub;
		const double Px = static_cast<double>(Fx) / static_cast<double>(Sub);
		for (int32 Hz = 0; Hz < FineDim; ++Hz)
		{
			const int32 Fz = Z0f - 1 + Hz;
			const int32 Nz = CubeWorldLayout::FloorDiv(Fz, Sub);
			const int32 B = Nz - (Z0n - 1);
			const float Tz = static_cast<float>(Fz - Nz * Sub) * InvSub;
			const double Pz = static_cast<double>(Fz) / static_cast<double>(Sub);

			const float LowHeight = FCubeTerrainGenerator::Bilinear(
				NativeLowHeight[A * NativeDim + B], NativeLowHeight[(A + 1) * NativeDim + B],
				NativeLowHeight[A * NativeDim + B + 1], NativeLowHeight[(A + 1) * NativeDim + B + 1], Tx, Tz);
			const float Macro = FCubeTerrainGenerator::Bilinear(
				ContHeight[A * NativeDim + B], ContHeight[(A + 1) * NativeDim + B],
				ContHeight[A * NativeDim + B + 1], ContHeight[(A + 1) * NativeDim + B + 1], Tx, Tz);
			const float Height = LowHeight
				+ Terrain.MicroDetail(Px, Pz) * FCubeTerrainGenerator::CoastFade(Macro);
			// height is in native voxels (metres); one native voxel is Sub render voxels tall.
			Heights[Hx * FineDim + Hz] = Height * static_cast<float>(Sub);
		}
	}

	auto SurfaceSlope = [&Heights, FineDim](int32 Index)
	{
		const float Gx = FMath::Abs(Heights[Index + FineDim] - Heights[Index - FineDim]);
		const float Gz = FMath::Abs(Heights[Index + 1] - Heights[Index - 1]);
		return 0.5f * FMath::Max(Gx, Gz);
	};

	// Distant ground follows the original height field. Share vertices across
	// triangles, keep 2 cm height quantisation and sample the world-space palette.
	// Section edges are duplicated so one tile can be replaced without touching
	// the collision or rebuilding its neighbours.
	if (Grid == EGrid::MeadowBase || Grid == EGrid::Horizon)
	{
		const int32 Side = Grid == EGrid::Horizon ? 1 : FCubeChunkMeshData::TilesPerEdge;
		const int32 Width = FineN / Side;
		const int32 Row = Width + 1;
		Out.GroundTiles.SetNum(Side * Side);
		Out.SurfaceTops.SetNumUninitialized(FineN * FineN);
		Out.Columns = FineN * FineN;
		Out.MinSurface = MAX_int32;
		Out.MaxSurface = MIN_int32;
		Out.VoxelHash = 1469598103934665603ull;
		auto TopCm = [&](int32 X, int32 Z)
		{
			return 200 + 2 * FMath::FloorToInt(Heights[(X + 1) * FineDim + Z + 1] * (50.f / Sub));
		};
		for (int32 Tx = 0; Tx < Side; ++Tx)
		for (int32 Tz = 0; Tz < Side; ++Tz)
		{
			TArray<uint8> Materials;
			if (Terrain.HasLandscape()) Materials.Reserve(Row * Row);
			FCubeMeshSectionData& Tile = Out.GroundTiles[Tx * Side + Tz];
			Tile.Positions.Reserve(Row * Row + Width * 16);
			Tile.Normals.Reserve(Row * Row + Width * 16);
			Tile.Colors.Reserve(Row * Row + Width * 16);
			Tile.Triangles.Reserve((Width * Width + Width * 4) * 6);
			for (int32 I = 0; I <= Width; ++I)
			for (int32 J = 0; J <= Width; ++J)
			{
				const int32 X = Tx * Width + I, Z = Tz * Width + J;
				const int32 H = TopCm(X, Z);
				const int32 L = FMath::Max(0, X - 1), R = FMath::Min(FineN, X + 1);
				const int32 B = FMath::Max(0, Z - 1), F = FMath::Min(FineN, Z + 1);
				const float Dx = (TopCm(R,Z) - TopCm(L,Z)) / ((R-L)*Pixel);
				const float Dz = (TopCm(X,F) - TopCm(X,B)) / ((F-B)*Pixel);
				const FCubeColumn& Native = NativeCols[(1 + X/Sub)*NativeDim + 1 + Z/Sub];
				uint32 Top, Band;
				Terrain.ComputeFineWords(Native, X0f + X, Z0f + Z, FMath::Max(FMath::Abs(Dx), FMath::Abs(Dz)), Top, Band,
					Out.Site(double(X)/Sub, double(Z)/Sub), (H - 200)*.01f);
				const FColor Color(CubeVoxel::R(Top), CubeVoxel::G(Top), CubeVoxel::B(Top));
				if (Terrain.HasLandscape()) Materials.Add(uint8(CubeVoxel::Material(Top)));
				Tile.Positions.Add(FVector(100.0 * X / Sub, 100.0 * Z / Sub, H));
				Tile.Normals.Add(FVector(-Dx * .28, -Dz * .28, 1).GetSafeNormal());
				// Bake some of the step shading into the resident grid. Sample
				// in world space so the fine grain stays fixed as the camera moves.
				const uint32 Grain = HashCombineFast(GetTypeHash(X0f+X), GetTypeHash(Z0f+Z));
				const float Recess = FMath::Clamp((TopCm(L,Z)+TopCm(R,Z)+TopCm(X,B)+TopCm(X,F)-4*H)*.012f, 0.f, .14f);
				const float Light = .94f + (Grain & 15) * .007f - Recess;
				Tile.Colors.Add((FLinearColor::FromSRGBColor(Color) * Light).ToFColor(false));
				if (I == Width || J == Width) continue;
				const int32 V = I * Row + J;
				Tile.Triangles.Append({V,V+1,V+Row+1, V,V+Row+1,V+Row});
				const int32 Center = (H + TopCm(X+1,Z+1)) / 2;
				Out.SurfaceTops[X*FineN + Z] = Center;
				Out.MinSurface = FMath::Min(Out.MinSurface, Center);
				Out.MaxSurface = FMath::Max(Out.MaxSurface, Center);
				Out.VoxelHash = (Out.VoxelHash ^ uint64(Center)) * 1099511628211ull;
				if (Center < 100)
				{
					const double Xc = X*100.0/Sub, Yc = Z*100.0/Sub;
					const FVector P[] = {{Xc,Yc,100},{Xc+Pixel,Yc,100},{Xc+Pixel,Yc+Pixel,100},{Xc,Yc+Pixel,100}};
					AppendQuad(Out.Water, P, FVector::UpVector, WaterColor);
				}
			}
			TArray<float> Weight;
			if (Grid == EGrid::MeadowBase && Terrain.HasLandscape()) StepRock(Tile, Out, Width, Weight);
			if (!Materials.IsEmpty()) SplitMaterials(Tile, Materials, Row);
			// Follow each tread to the boundary. Returning to the original smooth
			// heights here leaves bright stripes at four-metre intervals.
			auto Edge = [&](int32 A, int32 B, int32 Cell, const FVector& Normal)
			{
				const FVector Drop(0,0,200);
				FVector U = Tile.Positions[A], V = Tile.Positions[B];
				FColor EdgeColor = Tile.Colors[A];
				if (!Weight.IsEmpty() && Weight[A]+Weight[B] > 0)
				{
					const double H = 2.*FMath::RoundToDouble((Tile.Positions[Cell].Z + Tile.Positions[Cell+Row+1].Z)*.25);
					U.Z = FMath::Lerp(U.Z, H, double(Weight[A]));
					V.Z = FMath::Lerp(V.Z, H, double(Weight[B]));
					EdgeColor = Tile.Colors[Cell];
				}
				const FVector P[] = {U-Drop, V-Drop, V, U};
				const FVector Lit = Terrain.HasLandscape() ? (Normal + FVector::UpVector*.45).GetSafeNormal() : Normal;
				AppendQuad(Tile, P, Lit, EdgeColor);
			};
			for (int32 K = 0; K < Width; ++K)
			{
				Edge(Width*Row+K, Width*Row+K+1, (Width-1)*Row+K, FVector(1,0,0));
				Edge(K+1, K, K, FVector(-1,0,0));
				Edge((K+1)*Row+Width, K*Row+Width, K*Row+Width-1, FVector(0,1,0));
				Edge(K*Row, (K+1)*Row, K*Row, FVector(0,-1,0));
			}
		}
		Out.bPackedLinearColors = true;
		Out.BuildMilliseconds = (FPlatformTime::Seconds() - StartTime) * 1000.0;
		return true;
	}

	// --- first-biome surface path: no cave carving and no edit overlay. Every render column is a continuous solid
	// pillar from the bottom up to TopSolid (surface cap), so there are no suspended blocks by construction. Faces are
	// emitted directly from the column height field without allocating the dense 3D voxel grid (which scaled with
	// Sub³ and dominated build time/memory at fine voxel sizes). Geometry matches the dense path face for face.
	if (!Terrain.IsCaveCarvingEnabled() && EditSource == nullptr)
	{
		struct FSurfaceCell
		{
			int32 Surf = 0;
			int32 TopSolid = 0;
			uint32 TopWord = 0;
			uint32 BandWord = 0;
		};

		TArray<FSurfaceCell> Cells;
		if (bMeadow) Out.SurfaceTops.SetNumUninitialized(FineN * FineN);
		Cells.SetNumUninitialized(FineDim * FineDim);
		// In the transition band, widen only the horizontal footprint. Keep
		// the same 2 cm vertical steps across the path and hillside.
		const int32 VerticalSub = Grid == EGrid::DetailTile ? 50 : Sub;
		const double Step = Grid == EGrid::DetailTile ? 2. : double(Pixel);
		const int32 FineWaterTop = VerticalSub;
		int32 MinBand = MAX_int32;
		int32 MaxBand = MIN_int32;
		int32 MinSurface = MAX_int32;
		int32 MaxSurface = MIN_int32;

		for (int32 Ix = 0; Ix < FineDim; ++Ix)
		{
			const int32 Fx = X0f - 1 + Ix;
			const int32 Nx = CubeWorldLayout::FloorDiv(Fx, Sub);
			const int32 A = Nx - (X0n - 1);
			for (int32 Iz = 0; Iz < FineDim; ++Iz)
			{
				const int32 Fz = Z0f - 1 + Iz;
				const int32 Nz = CubeWorldLayout::FloorDiv(Fz, Sub);
				const int32 B = Nz - (Z0n - 1);
				const FCubeColumn& Native = NativeCols[A * NativeDim + B];

				const int32 HIndex = Ix * FineDim + Iz;
				const int32 Surf = FMath::FloorToInt(Heights[HIndex] * (float(VerticalSub) / Sub));
				FSurfaceCell& Cell = Cells[HIndex];
				Cell.Surf = Surf;
				Cell.TopSolid = Surf + 2 * VerticalSub - 1;
				if (Ix >= 1 && Ix <= FineN && Iz >= 1 && Iz <= FineN)
				{
					Terrain.ComputeFineWords(Native, Fx, Fz, SurfaceSlope(HIndex), Cell.TopWord, Cell.BandWord,
						Out.Site(double(Ix-1)/Sub, double(Iz-1)/Sub), Heights[HIndex]/Sub);
					if (bMeadow) Out.SurfaceTops[(Ix - 1) * FineN + Iz - 1] = Cell.TopSolid + 1;
					MinSurface = FMath::Min(MinSurface, Surf);
					MaxSurface = FMath::Max(MaxSurface, Surf);
				}
				MinBand = FMath::Min(MinBand, Surf);
				MaxBand = FMath::Max(MaxBand, FMath::Max(Cell.TopSolid + 2, FineWaterTop));
			}
		}

		if (MinBand == MAX_int32)
		{
			return false;
		}

		Out.MinSurface = MinSurface;
		Out.MaxSurface = MaxSurface;
		Out.Columns = FineN * FineN;
		Out.OpenCaves = 0;
		Out.FloatingVoxels = 0;
		const int32 MinBandLimit = FCubeTerrainGenerator::MinVoxelY * VerticalSub;
		const int32 MaxBandLimit = FCubeTerrainGenerator::MaxVoxelY * VerticalSub + 1;
		Out.VoxelMinY = FMath::Clamp(MinBand, MinBandLimit, MaxBandLimit - 1);
		Out.VoxelMaxY = FMath::Clamp(MaxBand, Out.VoxelMinY + 1, MaxBandLimit);

		// Deterministic hash over the column height field and its colour words (same role as the dense voxel hash).
		uint64 Hash = 1469598103934665603ull;
		auto Mix = [&Hash](uint32 Value)
		{
			Hash ^= static_cast<uint64>(Value);
			Hash *= 1099511628211ull;
		};
		for (int32 Ix = 1; Ix <= FineN; ++Ix)
		{
			for (int32 Iz = 1; Iz <= FineN; ++Iz)
			{
				const FSurfaceCell& Cell = Cells[Ix * FineDim + Iz];
				Mix(static_cast<uint32>(Cell.Surf));
				Mix(Cell.TopWord);
				Mix(Cell.BandWord);
				Mix(Cell.TopSolid < FineWaterTop - 1 ? 1u : 0u);
			}
		}
		Out.VoxelHash = Hash;

		const int32 ReserveQuads = FineN * FineN * 2;
		Out.Opaque.Positions.Reserve(ReserveQuads * 4);
		Out.Opaque.Normals.Reserve(ReserveQuads * 4);
		Out.Opaque.Colors.Reserve(ReserveQuads * 4);
		Out.Opaque.Triangles.Reserve(ReserveQuads * 6);

		auto FineToLocal = [Pixel, Step, X0f, Z0f](int32 Fx, int32 Fy, int32 Fz) -> FVector
		{
			return FVector(
				static_cast<double>(Fx - X0f) * static_cast<double>(Pixel),
				static_cast<double>(Fz - Z0f) * static_cast<double>(Pixel),
				static_cast<double>(Fy) * Step);
		};

		auto ColorOf = [](uint32 Word) -> FColor
		{
			return FColor(static_cast<uint8>(CubeVoxel::R(Word)), static_cast<uint8>(CubeVoxel::G(Word)),
				static_cast<uint8>(CubeVoxel::B(Word)), 255);
		};
		const FColor DefaultColor = ColorOf(CubeVoxel::DefaultSolid);

		auto EmitFaceQuad = [&](FCubeMeshSectionData& Section, int32 FaceIndex, int32 WorldFx, int32 WorldY, int32 WorldFz, const FColor& Color)
		{
			FVector Corners[4];
			for (int32 Corner = 0; Corner < 4; ++Corner)
			{
				const int32 Cx = WorldFx + FaceCorners[FaceIndex][Corner][0];
				const int32 Cy = WorldY + FaceCorners[FaceIndex][Corner][1];
				const int32 Cz = WorldFz + FaceCorners[FaceIndex][Corner][2];
				Corners[Corner] = FineToLocal(Cx, Cy, Cz);
			}
			const FFaceDef& Dir = FaceDirs[FaceIndex];
			FVector Normal(static_cast<double>(Dir.Dx), static_cast<double>(Dir.Dz), static_cast<double>(Dir.Dy));
			if (Grid == EGrid::DetailTile && FaceIndex < 4)
				Normal = (Normal + FVector::UpVector * (Terrain.HasLandscape() ? .45 : .65)).GetSafeNormal();
			AppendQuad(Section, Corners, Normal, Color);
		};

		// Adjacent level cells can use one top vertex at a grid corner. Keep
		// independent side normals and split the tops at every elevation step.
		TArray<int32> LastTop;
		TArray<uint8> LastMaterial;
		if (Grid == EGrid::DetailTile)
		{
			LastTop.Init(INDEX_NONE, FineDim * FineDim);
			LastMaterial.SetNumZeroed(FineDim * FineDim);
		}
		for (int32 Ix = 1; Ix <= FineN; ++Ix)
		{
			const int32 WorldFx = X0f + Ix - 1;
			for (int32 Iz = 1; Iz <= FineN; ++Iz)
			{
				const int32 WorldFz = Z0f + Iz - 1;
				const FSurfaceCell& Cell = Cells[Ix * FineDim + Iz];
				const FColor TopColor = ColorOf(Cell.TopWord);
				const FColor BandColor = ColorOf(Cell.BandWord);

				// Top face of the solid column (visible against air or water above).
				if (LastTop.IsEmpty()) EmitFaceQuad(Out.Opaque, 4, WorldFx, Cell.TopSolid, WorldFz, TopColor);

				// Contact shade only at recessed corners. The one-cell halo includes
				// diagonal neighbours, so a chunk boundary never acts as open sky.
				const int32 Center = Ix * FineDim + Iz;
				const int32 First = Out.Opaque.Colors.Num() - 4;
				int32 V[4];
				for (int32 Corner = 0; Corner < 4; ++Corner)
				{
					V[Corner] = First + Corner;
					if (!LastTop.IsEmpty())
					{
						const int32 A = FaceCorners[4][Corner][0], B = FaceCorners[4][Corner][2];
						const int32 CornerId = Center + A * FineDim + B;
						int32& Id = LastTop[CornerId];
						const uint8 Material = uint8(CubeVoxel::Material(Cell.TopWord));
						const FVector P = FineToLocal(WorldFx + A, Cell.TopSolid + 1, WorldFz + B);
						if (Id == INDEX_NONE || LastMaterial[CornerId] != Material || Out.Opaque.Positions[Id].Z != P.Z)
						{
							LastMaterial[CornerId] = Material;
							Id = Out.Opaque.Positions.Add(P);
							Out.Opaque.Normals.Add(FVector::UpVector);
							Out.Opaque.Colors.Add(TopColor);
						}
						V[Corner] = Id;
					}
					const int32 Dx = FaceCorners[4][Corner][0] ? FineDim : -FineDim;
					const int32 Dz = FaceCorners[4][Corner][2] ? 1 : -1;
					const int32 Sides = int32(Cells[Center + Dx].Surf > Cell.Surf) + int32(Cells[Center + Dz].Surf > Cell.Surf);
					const int32 Occlusion = Sides == 2 ? 3 : Sides + int32(Cells[Center + Dx + Dz].Surf > Cell.Surf);
					const int32 Light = 256 - 13 * Occlusion;
					Out.Opaque.Colors[V[Corner]] = FColor((TopColor.R * Light) >> 8,
						(TopColor.G * Light) >> 8, (TopColor.B * Light) >> 8);
				}
				if (!LastTop.IsEmpty()) Out.Opaque.Triangles.Append({V[0],V[2],V[1], V[0],V[3],V[2]});

				// Side faces: only the band where this column rises above its neighbour is exposed.
				for (int32 FaceIndex = 0; FaceIndex < 4; ++FaceIndex)
				{
					const FFaceDef& Dir = FaceDirs[FaceIndex];
					const FSurfaceCell& Neighbour = Cells[(Ix + Dir.Dx) * FineDim + (Iz + Dir.Dz)];
					// A coarser neighbour can have a lower edge than this grid's halo.
					// Extend each outward-facing perimeter strip below both sampled tops.
					// Two opposite strips meet at the same XY even during a live LOD swap.
					if (bMeadow && (Ix + Dir.Dx == 0 || Ix + Dir.Dx == FineN + 1 ||
						Iz + Dir.Dz == 0 || Iz + Dir.Dz == FineN + 1))
					{
						EmitFaceQuad(Out.Opaque, FaceIndex, WorldFx, Cell.TopSolid, WorldFz, TopColor);
						const double Bottom = (FMath::Min(Cell.TopSolid, Neighbour.TopSolid) + 1 - 2 * VerticalSub) * Step;
						for (int32 K = 0; K < 4; ++K)
						{
							if (!FaceCorners[FaceIndex][K][1]) Out.Opaque.Positions.Last(3 - K).Z = Bottom;
						}
						continue;
					}
					if (Grid == EGrid::DetailTile && Cell.TopSolid > Neighbour.TopSolid + 1)
					{
						// Shallow steps expose the turf mat, not isolated soil pixels.
						const bool bTurf = Terrain.HasLandscape() && CubeVoxel::Material(Cell.TopWord) == int32(CubeVoxel::EMaterial::Grass);
						const bool bShallow = Cell.TopSolid - Neighbour.TopSolid <= 6;
						EmitFaceQuad(Out.Opaque, FaceIndex, WorldFx, Cell.TopSolid, WorldFz, bTurf && bShallow ? TopColor : BandColor);
						const int32 FirstSide = Out.Opaque.Positions.Num() - 4;
						Out.Opaque.Positions[FirstSide].Z = Out.Opaque.Positions[FirstSide + 1].Z =
							(Neighbour.TopSolid + 1) * Step;
						continue;
					}
					for (int32 Y = Neighbour.TopSolid + 1; Y <= Cell.TopSolid; ++Y)
					{
						const FColor SideColor = (Y == Cell.TopSolid) ? TopColor : (Y >= Cell.Surf ? BandColor : DefaultColor);
						EmitFaceQuad(Out.Opaque, FaceIndex, WorldFx, Y, WorldFz, SideColor);
					}
				}

				// Water fills y < FineWaterTop; only its top face is exposed in a heightfield terrain.
				if (Cell.TopSolid < FineWaterTop - 1)
				{
					EmitFaceQuad(Out.Water, 4, WorldFx, FineWaterTop - 1, WorldFz, WaterColor);
				}
			}
		}

		if (bMeadow)
		{
			// Equivalent to CreateMeshSection_LinearColor(..., false), without a
			// second temporary full-size array of linear floats on the game thread.
			static const TArray<uint8> Linear = []()
			{
				TArray<uint8> Table;
				for (int32 C = 0; C < 256; ++C)
					Table.Add(FLinearColor::FromSRGBColor(FColor(C, C, C)).ToFColor(false).R);
				return Table;
			}();
			for (FColor& C : Out.Opaque.Colors)
				C = FColor(Linear[C.R], Linear[C.G], Linear[C.B], C.A);
			Out.bPackedLinearColors = true;
		}
		Out.BuildMilliseconds = (FPlatformTime::Seconds() - StartTime) * 1000.0;
		return true;
	}

	// --- per-column words and vertical band of the dense render-voxel grid.
	TArray<FFineColumnCells> Cells;
	Cells.SetNumUninitialized(FineDim * FineDim);
	const int32 FineWaterTop = Sub; // water fills render voxels y < Sub (native water level y <= 0)
	int32 MinBand = MAX_int32;
	int32 MaxBand = MIN_int32;
	int32 MinSurface = MAX_int32;
	int32 MaxSurface = MIN_int32;

	for (int32 Ix = 0; Ix < FineDim; ++Ix)
	{
		const int32 Fx = X0f - 1 + Ix;
		const int32 Nx = CubeWorldLayout::FloorDiv(Fx, Sub);
		const int32 A = Nx - (X0n - 1);
		for (int32 Iz = 0; Iz < FineDim; ++Iz)
		{
			const int32 Fz = Z0f - 1 + Iz;
			const int32 Nz = CubeWorldLayout::FloorDiv(Fz, Sub);
			const int32 B = Nz - (Z0n - 1);
			const FCubeColumn& Native = NativeCols[A * NativeDim + B];

			const int32 HIndex = Ix * FineDim + Iz;
			const int32 Surf = FMath::FloorToInt(Heights[HIndex]);
			float Slope = 0.0f;
			if (Ix >= 1 && Ix <= FineN && Iz >= 1 && Iz <= FineN)
			{
				Slope = SurfaceSlope(HIndex);
				MinSurface = FMath::Min(MinSurface, Surf);
				MaxSurface = FMath::Max(MaxSurface, Surf);
			}

			FFineColumnCells& Cell = Cells[HIndex];
			// The surface cap keeps the native two-metre thickness at every subdivision: it spans 2·Sub render voxels
			// from Surf to TopWord, so the top face sits at the same world height for 100/50/25 uu voxels.
			Cell.Surf = Surf;
			Cell.TopSolid = Surf + 2 * Sub - 1;
			Terrain.ComputeFineWords(Native, Fx, Fz, Slope, Cell.TopWord, Cell.BandWord,
				Out.Site(double(Ix-1)/Sub, double(Iz-1)/Sub), Heights[HIndex]/Sub);
			Cell.bCarve = false;
			Cell.FloorWord = Native.CaveFloorWord;
			Cell.CoverFlags = 0u;
			if (Native.bCaveOpen)
			{
				const int32 CarveBot = static_cast<int32>(FMath::FloorToFloat(Native.CaveBottomY * static_cast<float>(Sub)));
				const int32 CarveTop = static_cast<int32>(FMath::FloorToFloat(Native.CaveTopY * static_cast<float>(Sub)));
				if (CarveTop > CarveBot)
				{
					Cell.bCarve = true;
					Cell.CarveBot = CarveBot;
					Cell.CarveTop = CarveTop;
					Cell.CoverFlags = static_cast<uint32>(Native.CaveCoverFlags);
				}
			}

			MinBand = FMath::Min(MinBand, Cell.bCarve ? FMath::Min(Surf, Cell.CarveBot - 1) : Surf);
			MaxBand = FMath::Max(MaxBand, FMath::Max(Cell.TopSolid + 2, FineWaterTop));
			if (Cell.bCarve)
			{
				MaxBand = FMath::Max(MaxBand, Cell.CarveTop);
			}
		}
	}

	if (MinBand == MAX_int32)
	{
		return false;
	}

	Out.MinSurface = MinSurface;
	Out.MaxSurface = MaxSurface;
	Out.Columns = FineN * FineN;
	const int32 MinBandLimit = FCubeTerrainGenerator::MinVoxelY * Sub;
	const int32 MaxBandLimit = FCubeTerrainGenerator::MaxVoxelY * Sub + 1;
	Out.VoxelMinY = FMath::Clamp(MinBand, MinBandLimit, MaxBandLimit - 1);
	Out.VoxelMaxY = FMath::Clamp(MaxBand, Out.VoxelMinY + 1, MaxBandLimit);

	// --- dense render-voxel grid (air above the band, solid below it: the mesher only emits visible faces).
	const int32 Dy = Out.VoxelMaxY - Out.VoxelMinY;
	TArray<uint32> Voxels;
	Voxels.SetNumUninitialized(FineDim * FineDim * Dy);

	for (int32 Ix = 0; Ix < FineDim; ++Ix)
	{
		const int32 Fx = X0f - 1 + Ix;
		for (int32 Iz = 0; Iz < FineDim; ++Iz)
		{
			const int32 Fz = Z0f - 1 + Iz;
			const FFineColumnCells& Cell = Cells[Ix * FineDim + Iz];
			const int32 ColumnBase = (Ix * FineDim + Iz) * Dy;
			const int32 TopSolid = Cell.TopSolid;
			const int32 FloorY = Cell.CarveBot - 1;
			for (int32 Y = 0; Y < Dy; ++Y)
			{
				const int32 WorldY = Out.VoxelMinY + Y;
				uint32 Word;
				if (WorldY < Cell.Surf)
				{
					Word = CubeVoxel::DefaultSolid;
				}
				else if (WorldY < TopSolid)
				{
					Word = Cell.BandWord;
				}
				else if (WorldY == TopSolid)
				{
					Word = Cell.TopWord;
				}
				else if (WorldY < FineWaterTop)
				{
					Word = CubeVoxel::Water;
				}
				else
				{
					Word = CubeVoxel::Air;
				}

				if (Cell.bCarve)
				{
					if (WorldY >= Cell.CarveBot && WorldY < Cell.CarveTop)
					{
						Word = WorldY < 1 ? CubeVoxel::Pack(0, 0, 0, 2) : CubeVoxel::Pack(0, 0, 0, static_cast<int32>(Cell.CoverFlags));
					}
					if (WorldY == FloorY)
					{
						Word = Cell.FloorWord;
					}
				}

				Voxels[ColumnBase + Y] = Word;
			}

			if (EditSource && EditSource->HasEditsInColumns(Fx, Fz, Fx, Fz))
			{
				for (int32 Y = 0; Y < Dy; ++Y)
				{
					uint32 Edited = 0;
					if (EditSource->TryGetVoxel(Fx, Fz, Out.VoxelMinY + Y, Edited))
					{
						Voxels[ColumnBase + Y] = Edited;
					}
				}
			}
		}
	}

	uint64 Hash = 1469598103934665603ull;
	for (uint32 Word : Voxels)
	{
		Hash ^= static_cast<uint64>(Word);
		Hash *= 1099511628211ull;
	}
	Out.VoxelHash = Hash;

	int32 Floating = 0;
	for (int32 Column = 0; Column < FineDim * FineDim; ++Column)
	{
		const int32 ColumnBase = Column * Dy;
		for (int32 Y = 1; Y < Dy; ++Y)
		{
			if (CubeVoxel::IsSolid(Voxels[ColumnBase + Y]) && !CubeVoxel::IsSolid(Voxels[ColumnBase + Y - 1]))
			{
				++Floating;
			}
		}
	}
	Out.FloatingVoxels = Floating;

	// --- face emission over the interior render columns; faces are culled against the real neighbour voxel
	// (solid–solid never emitted, water faces only against air).
	const int32 ReserveQuads = FineN * FineN * 3;
	Out.Opaque.Positions.Reserve(ReserveQuads * 4);
	Out.Opaque.Normals.Reserve(ReserveQuads * 4);
	Out.Opaque.Colors.Reserve(ReserveQuads * 4);
	Out.Opaque.Triangles.Reserve(ReserveQuads * 6);

	auto VoxelAt = [&Voxels, FineDim, Dy](int32 Ix, int32 Iz, int32 Y) -> uint32
	{
		if (Y < 0)
		{
			return CubeVoxel::DefaultSolid;
		}
		if (Y >= Dy)
		{
			return CubeVoxel::Air;
		}
		return Voxels[(Ix * FineDim + Iz) * Dy + Y];
	};

	auto FineToLocal = [Pixel, X0f, Z0f](int32 Fx, int32 Fy, int32 Fz) -> FVector
	{
		return FVector(
			static_cast<double>(Fx - X0f) * static_cast<double>(Pixel),
			static_cast<double>(Fz - Z0f) * static_cast<double>(Pixel),
			static_cast<double>(Fy) * static_cast<double>(Pixel));
	};

	for (int32 Ix = 1; Ix <= FineN; ++Ix)
	{
		const int32 WorldFx = X0f + Ix - 1;
		for (int32 Iz = 1; Iz <= FineN; ++Iz)
		{
			const int32 WorldFz = Z0f + Iz - 1;
			for (int32 Y = 0; Y < Dy; ++Y)
			{
				const uint32 Voxel = Voxels[(Ix * FineDim + Iz) * Dy + Y];
				const bool bSolid = CubeVoxel::IsSolid(Voxel);
				const bool bWater = CubeVoxel::IsWater(Voxel);
				if (!bSolid && !bWater)
				{
					continue;
				}

				const int32 WorldY = Out.VoxelMinY + Y;
				const FColor VoxelColor = bWater
					? WaterColor
					: FColor(static_cast<uint8>(CubeVoxel::R(Voxel)), static_cast<uint8>(CubeVoxel::G(Voxel)),
						static_cast<uint8>(CubeVoxel::B(Voxel)), 255);

				for (int32 FaceIndex = 0; FaceIndex < FaceCount; ++FaceIndex)
				{
					const FFaceDef& Dir = FaceDirs[FaceIndex];
					const uint32 Neighbour = VoxelAt(Ix + Dir.Dx, Iz + Dir.Dz, Y + Dir.Dy);
					const bool bEmit = bSolid ? !CubeVoxel::IsSolid(Neighbour) : CubeVoxel::IsAir(Neighbour);
					if (!bEmit)
					{
						continue;
					}

					FVector Corners[4];
					for (int32 Corner = 0; Corner < 4; ++Corner)
					{
						const int32 Cx = WorldFx + FaceCorners[FaceIndex][Corner][0];
						const int32 Cy = WorldY + FaceCorners[FaceIndex][Corner][1];
						const int32 Cz = WorldFz + FaceCorners[FaceIndex][Corner][2];
						Corners[Corner] = FineToLocal(Cx, Cy, Cz);
					}

					// render voxel x → UE X, voxel z → UE Y, voxel y → UE Z
					const FVector Normal(static_cast<double>(Dir.Dx), static_cast<double>(Dir.Dz), static_cast<double>(Dir.Dy));
					AppendQuad(bWater ? Out.Water : Out.Opaque, Corners, Normal, VoxelColor);
				}
			}
		}
	}

	Out.BuildMilliseconds = (FPlatformTime::Seconds() - StartTime) * 1000.0;
	return true;
}

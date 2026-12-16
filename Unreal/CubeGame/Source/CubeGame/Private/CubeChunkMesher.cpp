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
		{ { 0, 0, 1 }, { 1, 0, 1 }, { 1, 1, 1 }, { 0, 1, 1 } },
		// -Z
		{ { 1, 0, 0 }, { 0, 0, 0 }, { 0, 1, 0 }, { 1, 1, 0 } },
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
	const ICubeVoxelEditSource* EditSource)
{
	const int32 N = CubeWorldLayout::ChunkSize;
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
				+ Terrain.ReliefBase(static_cast<double>(X), static_cast<double>(Z), Macro, MountainValue)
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
	// formula as FCubeTerrainGenerator::TotalHeight), floored to render voxels.
	TArray<int32> Heights;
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
			Heights[Hx * FineDim + Hz] = static_cast<int32>(FMath::FloorToFloat(Height * static_cast<float>(Sub)));
		}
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
				const int32 Surf = Heights[HIndex];
				FSurfaceCell& Cell = Cells[HIndex];
				Cell.Surf = Surf;
				Cell.TopSolid = Surf + 2 * Sub - 1;
				if (Ix >= 1 && Ix <= FineN && Iz >= 1 && Iz <= FineN)
				{
					const float Gx = 0.5f * FMath::Abs(static_cast<float>(Heights[(Ix + 1) * FineDim + Iz] - Heights[(Ix - 1) * FineDim + Iz]));
					const float Gz = 0.5f * FMath::Abs(static_cast<float>(Heights[Ix * FineDim + Iz + 1] - Heights[Ix * FineDim + Iz - 1]));
					const float Slope = FMath::Max(Gx, Gz);
					Terrain.ComputeFineWords(Native, Fx, Fz, Slope, Cell.TopWord, Cell.BandWord);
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
		const int32 MinBandLimit = FCubeTerrainGenerator::MinVoxelY * Sub;
		const int32 MaxBandLimit = FCubeTerrainGenerator::MaxVoxelY * Sub + 1;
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

		auto FineToLocal = [Pixel, X0f, Z0f](int32 Fx, int32 Fy, int32 Fz) -> FVector
		{
			return FVector(
				static_cast<double>(Fx - X0f) * static_cast<double>(Pixel),
				static_cast<double>(Fz - Z0f) * static_cast<double>(Pixel),
				static_cast<double>(Fy) * static_cast<double>(Pixel));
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
			const FVector Normal(static_cast<double>(Dir.Dx), static_cast<double>(Dir.Dz), static_cast<double>(Dir.Dy));
			AppendQuad(Section, Corners, Normal, Color);
		};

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
				EmitFaceQuad(Out.Opaque, 4, WorldFx, Cell.TopSolid, WorldFz, TopColor);

				// Side faces: only the band where this column rises above its neighbour is exposed.
				for (int32 FaceIndex = 0; FaceIndex < 4; ++FaceIndex)
				{
					const FFaceDef& Dir = FaceDirs[FaceIndex];
					const FSurfaceCell& Neighbour = Cells[(Ix + Dir.Dx) * FineDim + (Iz + Dir.Dz)];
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
			const int32 Surf = Heights[HIndex];
			float Slope = 0.0f;
			if (Ix >= 1 && Ix <= FineN && Iz >= 1 && Iz <= FineN)
			{
				const float Gx = 0.5f * FMath::Abs(static_cast<float>(Heights[(Ix + 1) * FineDim + Iz] - Heights[(Ix - 1) * FineDim + Iz]));
				const float Gz = 0.5f * FMath::Abs(static_cast<float>(Heights[Ix * FineDim + Iz + 1] - Heights[Ix * FineDim + Iz - 1]));
				Slope = FMath::Max(Gx, Gz);
				MinSurface = FMath::Min(MinSurface, Surf);
				MaxSurface = FMath::Max(MaxSurface, Surf);
			}

			FFineColumnCells& Cell = Cells[HIndex];
			// The surface cap keeps the native two-metre thickness at every subdivision: it spans 2·Sub render voxels
			// from Surf to TopWord, so the top face sits at the same world height for 100/50/25 uu voxels.
			Cell.Surf = Surf;
			Cell.TopSolid = Surf + 2 * Sub - 1;
			Terrain.ComputeFineWords(Native, Fx, Fz, Slope, Cell.TopWord, Cell.BandWord);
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

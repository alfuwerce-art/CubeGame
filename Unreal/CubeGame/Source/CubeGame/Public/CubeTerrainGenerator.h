// CubeTerrainGenerator.h — deterministic height field and voxel columns.
//
// Ported from CubeGame's Unity runtime (Assets/CubeGame/Features/World/AlphaTerrainGenerator.cs,
// AlphaZoneGenerator.cs, AlphaZoneFeatures.cs), landmark-free path:
//   * BaseCore  — region-blended base height (climate anchors, land/water mix, noise lobes);
//   * MountainCore — mountain mask, warped by terrain and edge weights;
//   * SampleTerrainHeight / NearestEdge / ClimateAverage / RareCellTerm — placement weights;
//   * GenerateColumnVoxels — the verified column loop: surface + soil + rock blend, caves with floor material and
//     water below the water level.
//
// Documented deviations from the Unity runtime (all deliberate, none of them touches determinism):
//   1. Landmark columns (villages, mountains, lakes, canyons, …) are not generated yet: structures and population are
//      later stages of the approved plan. The Unity generator already generates regions in isolation for the same
//      "one seed → one world" rule, so this only removes the landmark terms, exactly like its `landmarks = false`
//      path, which the validated oracle already covers.
//   2. Zone-level feature passes (roads, rivers, carved rock) and content providers are not ported yet.
// Everything else — noise, seed table, climate grid, colour functions, column read rule — is a direct port.
#pragma once

#include "CoreMinimal.h"
#include "CubeClimateGrid.h"
#include "CubeColors.h"
#include "CubeColumn.h"
#include "CubeRandom.h"

/** Surface description of one column (the Unity `TerrainColumn`). */
struct FCubeTerrainColumn
{
	int32 Surface = 0;
	bool bRock = false;
	float Mountain = 0.0f;
	float BaseHeight = 0.0f;
};

class FCubeTerrainGenerator
{
public:
	/** Vertical band the generator can produce; used to clamp chunk meshing. */
	static constexpr int32 MinVoxelY = -96;
	static constexpr int32 MaxVoxelY = 320;

	explicit FCubeTerrainGenerator(int32 InSeed);

	int32 GetSeed() const { return Seed; }
	const FCubeSeedTable& GetSeeds() const { return Seeds; }
	const FCubeColors& GetColors() const { return Colors; }
	const FCubeClimateGrid& GetClimate() const { return Climate; }

	// ---- climate
	float Temperature(int32 X, int32 Z) const;
	float Humidity(int32 X, int32 Z) const;
	float RareCellTerm(int32 X, int32 Z) const;
	float ClimateAverage(int32 X, int32 Z, bool bUseField4) const;

	// ---- height field
	float Base(int32 X, int32 Z) const;
	float Mountain(int32 X, int32 Z) const;
	float SampleTerrainHeight(int32 X, int32 Z) const;
	float NearestEdge(int32 X, int32 Z) const;
	bool NearestCellRegion(int32 X, int32 Z, int32& OutRx, int32& OutRz) const;

	/** Placement surface height in voxels (the Unity `Column(x, z)` surface). */
	FCubeTerrainColumn Column(int32 X, int32 Z) const;

	/** Surface voxel Y of a column (what a player stands on). */
	int32 SurfaceHeight(int32 X, int32 Z) const { return Column(X, Z).Surface; }

	/**
	 * Generates the sparse voxel column of (X, Z). BaseValue is Base(X, Z); bSteep is the Unity zone loop's steep
	 * test against the neighbour base heights. Also reports whether the column has an open cave and its vertical band.
	 */
	bool GenerateColumnVoxels(int32 X, int32 Z, float BaseValue, bool bSteep, FCubeColumn& Out,
		bool& bOutCaveOpen, float& OutCaveTop, float& OutCaveBottom) const;

	/** Column without cave/cave-spawn reporting (chunk generation path). */
	void GenerateColumnVoxels(int32 X, int32 Z, float BaseValue, bool bSteep, FCubeColumn& Out) const;

	/** Deterministic 64-bit hash of a generator's height field, used by the determinism checks. */
	uint64 ComputeTerrainHash(int32 X0, int32 Z0, int32 Count) const;

private:
	float BaseCore(int32 X, int32 Z) const;
	float MountainCore(int32 X, int32 Z) const;
	float HeightAtXY(int32 X, int32 Z) const;
	float RotateAndPlace(int32 X, int32 Z) const;

	bool GetCell(int32 Rx, int32 Rz, FCubeClimateCell& Out) const;
	void WarpedPoint(int32 X, int32 Z, double& OutX, double& OutZ) const;
	static void WarpedCellPoint(int32 X, int32 Z, int32& OutX, int32& OutZ);
	static int32 IntDistance(const FCubeClimateCell& Cell, int32 Wx, int32 Wz);

	static float Falloff(float D2) { const float F = 1.0f - D2; return F > 0.0f ? F * F : 0.0f; }
	static float Smooth(float F) { return F * 3.0f * F - F * 2.0f * F * F; }
	static double SmoothD(double F) { return F * 3.0 * F - F * 2.0 * F * F; }
	static float Clamp01(float Value) { return Value < 0.0f ? 0.0f : (Value > 1.0f ? 1.0f : Value); }

	/** tilemap_writeGlyphColumn: air below the water level becomes water, gaps below are filled with stone. */
	static void Write(const FCubeTerrainGenerator& Terrain, FCubeColumn& Column, int32 X, int32 Z, int32 Y, uint32 Value);

	int32 Seed = 0;
	FCubeSeedTable Seeds;
	FCubeClimateGrid Climate;
	FCubeColors Colors;
};

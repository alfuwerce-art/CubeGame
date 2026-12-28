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
#include "CubeWorldExtension.h"
#include "CubeWorldLayout.h"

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

	/**
	 * @param InSeed   world seed (deterministic macro terrain, climate, caves — unchanged from the Unity port)
	 * @param InSubdiv render-voxel subdivision of one native voxel: 1..64 → 100..1.5625 uu per render voxel. The macro
	 *                 terrain (and therefore the world shape) does not depend on it; the subdivision only decides how
	 *                 finely the continuous relief field is sampled into voxels.
	 * @param bInCaveCarving apply generated cave bands to the surface/voxel field. Disabled for the first biome: cave,
	 *                 overhang and roof structures are kept separate from ordinary open surface relief so no suspended
	 *                 blocks appear in the landscape. The generator still computes column data; the hook stays for
	 *                 a future dedicated biome/structure pass.
	 */
	explicit FCubeTerrainGenerator(int32 InSeed, int32 InSubdiv = 1, bool bInCaveCarving = false, bool bInLandscape = false);
	static constexpr float StoneExposure = .54f;
	bool HasLandscape() const { return bLandscape; }

	int32 GetSeed() const { return Seed; }
	int32 GetSubdiv() const { return VoxelSubdiv; }
	bool IsCaveCarvingEnabled() const { return bCaveCarvingEnabled; }
	/** Render-voxel edge in Unreal units for the active subdivision (100 / 50 / 25 / 12.5 / ... / 1.5625). */
	float GetPixelSizeUU() const { return CubeWorldLayout::PixelSizeUU(VoxelSubdiv); }
	/** Render voxels per chunk edge (16 × subdivision). */
	int32 GetChunkFineSize() const { return CubeWorldLayout::ChunkFineSize(VoxelSubdiv); }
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

	/** Continuous macro height (the float value `Column` truncates) used for bilinear interpolation of the fine grid. */
	float ContinuousHeight(int32 X, int32 Z) const;

	/** Same expression as ContinuousHeight() from precomputed Base and Mountain values (mesher avoids Base twice). */
	float MacroHeightAt(int32 X, int32 Z, float BaseValue, float MountainValue) const;

	/** Relief blend weights at a point given in native-voxel coordinates (metres). */
	FCubeReliefWeights ComputeReliefWeights(double Px, double Pz, float MountainWeight) const;

	/**
	 * Deterministic relief refinement layered on the macro height: regional provinces (extensive plains, gentle hills,
	 * lowlands, uplands, rare mountain crags) with smooth transitions, winding dry valleys, ravines and gullies plus
	 * voxel-pixel micro detail. `MacroHeight` fades the relief out near the water line so the coastline stays clean.
	 * Returns native voxels (metres).
	 */
	float Relief(double Px, double Pz, float MacroHeight, float MountainWeight) const;

	/** Low-frequency relief layers without micro detail or the coast fade (evaluated on the native grid). */
	float ReliefBase(double Px, double Pz, float MacroHeight, float MountainWeight, FVector3f* Habitat = nullptr) const;

	/** Voxel-pixel micro height detail (metres): sub-metre roughness evaluated per render column. */
	float MicroDetail(double Px, double Pz) const;

	/** Coast fade: relief disappears towards the water line so no random islands or puddles appear offshore. */
	static FORCEINLINE float CoastFade(float MacroHeight)
	{
		const float LandMask = Smooth01S((MacroHeight - 1.0f) / 9.0f);
		return 0.12f + 0.88f * LandMask;
	}

	/** Final continuous height of the native column (macro + relief) from precomputed Base and Mountain values. */
	float NativeHeightAt(int32 X, int32 Z, float BaseValue, float MountainValue) const;

	/** Bilinear interpolation of ContinuousHeight at a fractional native position. */
	float MacroBilinear(double Px, double Pz) const;

	/**
	 * Continuous final world height at a fractional native position: bilinear interpolation of the native-column
	 * low-frequency height plus the exact per-column micro detail. Chunk meshing uses the same formula, so
	 * single-point sampling, FineSurfaceTop() and the rendered mesh agree bit for bit and neighbouring chunks share
	 * identical edge heights.
	 */
	float TotalHeight(double Px, double Pz) const;

	/**
	 * Top solid render-voxel Y of the fine column (FineX, FineZ). The surface cap is 2 native voxels thick at every
	 * subdivision, so the top face is at world height (floor(Height·Sub)/Sub + 2) m — the same across 100/50/25 uu.
	 */
	int32 FineSurfaceTop(int32 FineX, int32 FineZ) const;

	/** Full terrain description for the extension hooks (biomes, vegetation, creatures). Heavier than Relief(). */
	FCubeTerrainSample SampleTerrain(double Px, double Pz) const;

	/** Fine render-voxel words (top surface and band under it) for one fine column, with voxel-pixel colour variation. */
	void ComputeFineWords(const FCubeColumn& Native, int32 FineX, int32 FineZ, float Slope, uint32& OutTopWord,
		uint32& OutBandWord, FVector3f Habitat = FVector3f::ZeroVector, float HeightM = 0) const;

	/** Shared bilinear expression so single-point sampling and chunk meshing produce bit-identical heights. */
	static FORCEINLINE float Bilinear(float H00, float H10, float H01, float H11, float Tx, float Tz)
	{
		const float A = H00 + (H10 - H00) * Tx;
		const float B = H01 + (H11 - H01) * Tx;
		return A + (B - A) * Tz;
	}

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
	static float Smooth01S(float T) { T = Clamp01(T); return T * T * (3.0f - 2.0f * T); }

	/** tilemap_writeGlyphColumn: air below the water level becomes water, gaps below are filled with stone. */
	static void Write(const FCubeTerrainGenerator& Terrain, FCubeColumn& Column, int32 X, int32 Z, int32 Y, uint32 Value);

	int32 Seed = 0;
	int32 VoxelSubdiv = 1;
	bool bCaveCarvingEnabled = false;
	bool bLandscape = false;
	FCubeSeedTable Seeds;
	FCubeClimateGrid Climate;
	FCubeColors Colors;
};

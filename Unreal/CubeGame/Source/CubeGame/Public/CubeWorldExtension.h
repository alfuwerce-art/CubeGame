// CubeWorldExtension.h — integration hooks for the systems that come after the terrain generator.
//
// Nothing here implements vegetation, biomes, weather, creatures or persistence: the header only fixes the data a
// later system reads from the terrain and the seam a later system plugs into, so those systems never have to change
// the generator or the mesher again.
#pragma once

#include "CoreMinimal.h"
#include "CubeRandom.h"

/** Landform class of a terrain sample; a biome pass will normally map landform + climate to a biome. */
enum class ECubeLandform : uint8
{
	Water,
	Shore,
	Plain,
	Lowland,
	Hill,
	Upland,
	Valley,
	Ravine,
	Mountain,
};

/** Blend weights of the relief layers at a point (all in 0..1; Plain + Hills + Lowland + Upland = 1). */
struct FCubeReliefWeights
{
	float Plain = 0.0f;
	float Hills = 0.0f;
	float Upland = 0.0f;
	float Lowland = 0.0f;
	float Valley = 0.0f;
	float Ravine = 0.0f;
	float Mountain = 0.0f;
};

/** Complete deterministic description of the terrain at one point — the input for biome/vegetation/creature placement. */
struct FCubeTerrainSample
{
	/** Continuous terrain height in native voxels (metres); the fine surface voxel is floor(Height). */
	float Height = 0.0f;
	/** Bilinear macro height before the relief layers. */
	float MacroHeight = 0.0f;
	/** Sum of the relief layers (hills, uplands, lowlands, ravines, crags, micro detail). */
	float Relief = 0.0f;
	/** Native-voxel surface index (floor(Height)). */
	int32 SurfaceVoxel = 0;
	/** Terrain gradient magnitude in metres per metre. */
	float Slope = 0.0f;
	/** Slope above the steep-slope threshold (rock tint, "крутой склон"). */
	bool bSteep = false;
	ECubeLandform Landform = ECubeLandform::Plain;
	float Temperature = 0.0f;
	float Humidity = 0.0f;
	float Rare = 0.0f;
	float Mountain = 0.0f;
	FCubeReliefWeights Weights;
};

/**
 * Overlay of player/script edits on top of the generated world (future world-edit persistence).
 * The mesher consults it per render voxel when an overlay is installed; the current runtime installs none, so
 * generation stays purely procedural. Fine coordinates: x and z are render voxels (native voxel × VoxelSubdiv),
 * y is the render voxel height.
 */
class ICubeVoxelEditSource
{
public:
	virtual ~ICubeVoxelEditSource() = default;

	/** True when an edit overrides the generated voxel word at (FineX, FineZ, FineY). */
	virtual bool TryGetVoxel(int32 FineX, int32 FineZ, int32 FineY, uint32& OutWord) const = 0;

	/** Optional coarse rejection query: true when [FineX0..FineX1] × [FineZ0..FineZ1] may contain edits. */
	virtual bool HasEditsInColumns(int32 FineX0, int32 FineZ0, int32 FineX1, int32 FineZ1) const
	{
		return true;
	}
};

/** Per-cell deterministic random stream for future scatter passes (vegetation, props, creatures). */
inline FCubeRandom MakePlacementRandom(int32 FineX, int32 FineZ, uint32 Salt)
{
	uint32 H = static_cast<uint32>(FineX) * 73856093u ^ static_cast<uint32>(FineZ) * 19349663u ^ Salt * 83492791u;
	H ^= H >> 13;
	H *= 0x5bd1e995u;
	H ^= H >> 15;
	return FCubeRandom(static_cast<int32>((H & 0x7FFFFFFFu) | 1u));
}

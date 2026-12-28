// CubeClimateGrid.h — one climate cell per region (global distribution layer).
//
// Ported from CubeGame's Unity runtime (Assets/CubeGame/Features/World/AlphaClimateGrid.cs): lazily generated cells on
// a 1024×1024 region grid, each with a snapped anchor voxel, a base terrain height (negative = water), two field
// values (temperature / humidity weights) and a rare flag. Cell generation uses its own deterministic stream
// `srand(rx + 0x108A + rz*0x400 + worldSeed*3)`, so any cell is reproducible in isolation and no generation order
// leaks into the world. This is the layer the terrain samples for smooth transitions between regions.
#pragma once

#include "CoreMinimal.h"
#include "CubeRandom.h"

struct FCubeClimateCell
{
	/** Anchor X in voxels, snapped to 0x400. */
	int32 AnchorX = 0;
	int32 AnchorZ = 0;

	/** Special "rare" flag (1 in 10 cells), cleared for water cells and by the spawn rule. */
	bool bFlag = false;

	/** Climate field weights (temperature / humidity usage in the Unity runtime). */
	float Field3 = 0.0f;
	float Field4 = 0.0f;

	/** Cell id = rz*0x400 + rx + worldSeed. */
	int32 Id = 0;

	/** Base terrain height in voxels (land 1…≈160, water < 1). */
	int32 BaseHeight = 0;

	bool IsWater() const { return BaseHeight < 1; }
};

class FCubeClimateGrid
{
public:
	FCubeClimateGrid(const FCubeSeedTable& InSeeds, int32 InSpawnX, int32 InSpawnZ);

	/** Returns false outside the 1024×1024 region grid (the Unity runtime returns null there). */
	bool Get(int32 Rx, int32 Rz, FCubeClimateCell& Out) const;

	int32 GetCachedCount() const;

private:
	FCubeClimateCell Generate(int32 Rx, int32 Rz) const;
	FCubeClimateCell Finish(FCubeClimateCell Cell, FCubeRandom& Random, int32 Rx, int32 Rz,
		int32 AnchorX, int32 AnchorZ, bool bSpawn) const;

	static int32 Snap(int32 Voxels) { return (Voxels & 0xFFFFF800) + 0x400; }
	static float Unit(int32 Random, float Span, float Offset) { return (static_cast<float>(Random) * Span) / 32767.0f + Offset; }

	const FCubeSeedTable& Seeds;
	int32 SpawnX = 0;
	int32 SpawnZ = 0;

	mutable FCriticalSection Lock;
	mutable TMap<int64, FCubeClimateCell> Cells;
};

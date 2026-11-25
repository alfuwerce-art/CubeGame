// CubeWorldLayout.h — world geometry of the CubeGame runtime in terrain voxels.
//
// Kept from the Unity runtime (Assets/CubeGame/Features/World/WorldLayout.cs): zone = 256 voxels, region = 64 zones =
// 16384 voxels, 1024×1024 regions, world edge 2^24 voxels, start in the centre region. The UE port streams
// 16×16-voxel render chunks inside that same world so both runtimes describe the same coordinates.
#pragma once

#include "CoreMinimal.h"

namespace CubeWorldLayout
{
	static constexpr int32 ZoneSize = 256;
	static constexpr int32 ZonesPerRegion = 64;
	static constexpr int32 RegionSize = ZoneSize * ZonesPerRegion;
	static constexpr int32 RegionGrid = 1024;
	static constexpr int32 WorldVoxels = RegionSize * RegionGrid;

	/** Render/stream chunk edge in voxels (CubeGame presentation unit). */
	static constexpr int32 ChunkSize = 16;

	/** Start voxel on both axes: centre of zone 32800 inside the centre region (512, 512). */
	static constexpr int32 StartVoxel = 32800 * ZoneSize + ZoneSize / 2;

	/** Water surface height in voxels; columns whose surface is below it are under water. */
	static constexpr int32 WaterLevel = 0;

	/** Height of one voxel in Unreal units (1 voxel = 1 m). */
	static constexpr float VoxelSizeUU = 100.0f;

	FORCEINLINE int32 FloorDiv(int32 Value, int32 Divisor)
	{
		const int32 Quotient = Value / Divisor;
		const int32 Remainder = Value % Divisor;
		if (Remainder != 0 && ((Value < 0) != (Divisor < 0)))
		{
			return Quotient - 1;
		}
		return Quotient;
	}

	FORCEINLINE int32 FloorMod(int32 Value, int32 Divisor)
	{
		return Value - FloorDiv(Value, Divisor) * Divisor;
	}

	FORCEINLINE bool IsInsideWorld(int32 X, int32 Z)
	{
		return X >= 0 && Z >= 0 && X < WorldVoxels && Z < WorldVoxels;
	}
}

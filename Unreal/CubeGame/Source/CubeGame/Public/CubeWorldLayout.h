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

	/** Height of one native voxel in Unreal units (1 native voxel = 1 m). */
	static constexpr float VoxelSizeUU = 100.0f;

	/** Allowed render-voxel subdivisions of one native voxel: 1..64 → 100 .. 1.5625 uu per render voxel. */
	static constexpr int32 MinVoxelSubdiv = 1;
	static constexpr int32 MaxVoxelSubdiv = 64;

	/** Maps an arbitrary subdivision to the supported range 1..64. */
	FORCEINLINE int32 NormalizeVoxelSubdiv(int32 Subdiv)
	{
		return FMath::Clamp(Subdiv, MinVoxelSubdiv, MaxVoxelSubdiv);
	}

	/** Nearest supported subdivision for a requested render-voxel edge in Unreal units (e.g. 12.5 → 8). */
	FORCEINLINE int32 SubdivForPixelSize(float SizeUU)
	{
		const int32 Subdiv = SizeUU > 0.0f ? FMath::RoundToInt(VoxelSizeUU / SizeUU) : MinVoxelSubdiv;
		return NormalizeVoxelSubdiv(Subdiv);
	}

	/** Edge of one render voxel in Unreal units for a subdivision: 100 / Subdiv uu. */
	FORCEINLINE float PixelSizeUU(int32 Subdiv)
	{
		return VoxelSizeUU / static_cast<float>(NormalizeVoxelSubdiv(Subdiv));
	}

	/** Render voxels per chunk edge for a subdivision (the chunk always covers 16 native voxels = 16 m). */
	FORCEINLINE int32 ChunkFineSize(int32 Subdiv)
	{
		return ChunkSize * NormalizeVoxelSubdiv(Subdiv);
	}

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

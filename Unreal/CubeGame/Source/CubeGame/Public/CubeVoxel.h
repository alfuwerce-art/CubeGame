// CubeVoxel.h — CubeGame voxel word.
//
// Direct port of the CubeGame/Unity voxel format (Assets/CubeGame/Features/World/VoxelColumn.cs, `Voxel`):
// one uint32 per voxel, R/G/B in the low three bytes and a flags byte on top:
//   flags & 0x1F  material: 0 air, 1 default solid, 2 water, 3 lake bed, 4 grass, 6 stone,
//                 9 snow/sand, 10 shore, 12 rare ground
//   flags & 0x20  surface voxel
//   flags & 0x40  covered cave air
//   flags & 0x80  explicitly placed / changed
// The format, the material ids and the sentinel words below are the existing CubeGame block definition: the UE port
// keeps them unchanged so the same world data means the same thing in both runtimes.
#pragma once

#include "CoreMinimal.h"

namespace CubeVoxel
{
	/** Air: material 0, colour 0. */
	static constexpr uint32 Air = 0u;

	/** Material ids of the existing block format. */
	enum class EMaterial : uint8
	{
		Air = 0,
		DefaultSolid = 1,
		Water = 2,
		LakeBed = 3,
		Grass = 4,
		Stone = 6,
		SandSnow = 9,
		Shore = 10,
		RareGround = 12,
	};

	static constexpr int32 MaterialMask = 0x1F;
	static constexpr int32 SurfaceFlag = 0x20;
	static constexpr int32 CoveredAirFlag = 0x40;
	static constexpr int32 PlacedFlag = 0x80;

	FORCEINLINE constexpr uint32 Pack(int32 R, int32 G, int32 B, int32 Flags)
	{
		return static_cast<uint32>(R & 0xFF)
			| (static_cast<uint32>(G & 0xFF) << 8)
			| (static_cast<uint32>(B & 0xFF) << 16)
			| (static_cast<uint32>(Flags & 0xFF) << 24);
	}

	FORCEINLINE constexpr int32 R(uint32 V) { return static_cast<int32>(V & 0xFFu); }
	FORCEINLINE constexpr int32 G(uint32 V) { return static_cast<int32>((V >> 8) & 0xFFu); }
	FORCEINLINE constexpr int32 B(uint32 V) { return static_cast<int32>((V >> 16) & 0xFFu); }
	FORCEINLINE constexpr int32 Flags(uint32 V) { return static_cast<int32>(V >> 24); }
	FORCEINLINE constexpr int32 Material(uint32 V) { return static_cast<int32>((V >> 24) & 0x1Fu); }

	/** Default solid ground below the stored column voxels: (200, 200, 200), material 1. */
	static constexpr uint32 DefaultSolid = Pack(200, 200, 200, 1);

	/** Water sentinel of the Unity runtime: (255, 255, 255), material 2 | 0x80. */
	static constexpr uint32 Water = Pack(255, 255, 255, 0x82);

	/** Air word Alpha writes when it clears roads / river banks: (255, 255, 255), material 0. */
	static constexpr uint32 ClearedAir = Pack(255, 255, 255, 0);

	FORCEINLINE constexpr bool IsSolid(uint32 V)
	{
		const int32 M = Material(V);
		return M != 0 && M != 2;
	}

	FORCEINLINE constexpr bool IsWater(uint32 V) { return Material(V) == 2; }

	FORCEINLINE constexpr bool IsAir(uint32 V) { return Material(V) == 0; }
}

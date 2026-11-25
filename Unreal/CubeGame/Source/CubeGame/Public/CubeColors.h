// CubeColors.h — voxel surface / soil / rock colours.
//
// Ported from CubeGame's Unity runtime (Assets/CubeGame/Features/World/AlphaColors.cs): the same noise-driven colour
// functions that produced the validated terrain palette (grass base, cold tint, dry tint, ice, soil, rock, surface
// blend). The colours are what the existing CubeGame blocks look like; the UE port keeps them so the world reads as
// the same voxel material set instead of a new placeholder palette.
#pragma once

#include "CoreMinimal.h"

class FCubeTerrainGenerator;

class FCubeColors
{
public:
	explicit FCubeColors(const FCubeTerrainGenerator& InTerrain);

	void GrassColor(int32 X, int32 Z, float& OutR, float& OutG, float& OutB) const;
	void SoilColor(int32 X, int32 Z, int32 Y, float Humidity, float Rare, float& OutR, float& OutG, float& OutB) const;
	void RockColor(int32 X, int32 Z, int32 Y, float Humidity, float Rare, float& OutR, float& OutG, float& OutB) const;

	/** Surface voxel word (RGB + material | 0x20) for a column with the given climate. */
	uint32 SurfaceColor(int32 X, int32 Z, int32 Y, float Temperature, float Humidity, float Rare, float FieldHumidity) const;

	static float Clamp255(float Value) { return Value < 0.0f ? 0.0f : (Value > 255.0f ? 255.0f : Value); }
	static float Clamp01(float Value) { return Value < 0.0f ? 0.0f : (Value > 1.0f ? 1.0f : Value); }

private:
	void ColdColor(int32 X, int32 Z, float& OutR, float& OutG, float& OutB) const;
	void DryColor(int32 X, int32 Z, float& OutR, float& OutG, float& OutB) const;
	static void IceColor(int32 X, int32 Z, float& OutR, float& OutG, float& OutB);

	const FCubeTerrainGenerator& Terrain;
};

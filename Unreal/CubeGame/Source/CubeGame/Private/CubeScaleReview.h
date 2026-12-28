#pragma once

#include "CoreMinimal.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

class FCubeTerrainGenerator;

namespace CubeScaleReview
{
	inline bool Enabled()
	{
		static const bool bRequested = FParse::Param(FCommandLine::Get(), TEXT("CubePlantTour"));
		return bRequested;
	}

	inline bool Uphill()
	{
		return FParse::Param(FCommandLine::Get(), TEXT("CubeSlope"));
	}

	// Chunks measured on seed 20261125. Offsets in native metres from spawn.
	inline FIntPoint Origin()
	{
		return Uphill() ? FIntPoint(176, 0) : FIntPoint(-400, 416);
	}

	void Place(UWorld& World, const FCubeTerrainGenerator& Terrain);
}

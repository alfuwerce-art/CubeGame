#include "CubeClimateGrid.h"
#include "CubeNoise.h"
#include "CubeWorldLayout.h"

FCubeClimateGrid::FCubeClimateGrid(const FCubeSeedTable& InSeeds, int32 InSpawnX, int32 InSpawnZ)
	: Seeds(InSeeds)
	, SpawnX(InSpawnX)
	, SpawnZ(InSpawnZ)
{
}

bool FCubeClimateGrid::Get(int32 Rx, int32 Rz, FCubeClimateCell& Out) const
{
	if (Rx < 0 || Rz < 0 || Rx >= CubeWorldLayout::RegionGrid || Rz >= CubeWorldLayout::RegionGrid)
	{
		return false;
	}

	const int64 Key = (static_cast<int64>(Rx) << 20) | static_cast<uint32>(Rz);
	FScopeLock ScopeLock(&Lock);
	if (const FCubeClimateCell* Found = Cells.Find(Key))
	{
		Out = *Found;
		return true;
	}

	const FCubeClimateCell Cell = Generate(Rx, Rz);
	Cells.Add(Key, Cell);
	Out = Cell;
	return true;
}

int32 FCubeClimateGrid::GetCachedCount() const
{
	FScopeLock ScopeLock(&Lock);
	return Cells.Num();
}

FCubeClimateCell FCubeClimateGrid::Generate(int32 Rx, int32 Rz) const
{
	const int32 Seed = Seeds.GetWorldSeed();
	FCubeRandom Random(static_cast<int32>(static_cast<uint32>(Rx + 0x108A + Rz * 0x400 + Seed * 3)));

	FCubeClimateCell Cell;
	Cell.Id = static_cast<int32>(static_cast<uint32>(Rz * 0x400 + Rx + Seed));
	Cell.bFlag = false;

	const bool bSpawn = Rx == ((SpawnX >> 8) >> 6) && Rz == ((SpawnZ >> 8) >> 6);
	const bool bEvenFirst = (Random.Next() & 1) == 0;
	if (bEvenFirst || bSpawn)
	{
		Cell.Field3 = Unit(Random.Next(), 0.4f, 0.3f);
		Cell.Field4 = Unit(Random.Next(), 0.4f, 0.4f);
		if (bSpawn)
		{
			return Finish(Cell, Random, Rx, Rz, SpawnX, SpawnZ, true);
		}

		if (Random.Next() % 10 == 0)
		{
			Cell.bFlag = true;
			Cell.Field4 = Unit(Random.Next(), 0.2f, 0.8f);
			Cell.Field3 = Unit(Random.Next(), 0.5f, 0.0f);
		}
	}
	else
	{
		Cell.Field3 = (Random.Next() & 1) == 0 ? Unit(Random.Next(), 0.1f, 0.0f) : Unit(Random.Next(), 0.1f, 0.9f);
		Cell.Field4 = (Random.Next() & 1) == 0 ? Unit(Random.Next(), 0.1f, 0.0f) : Unit(Random.Next(), 0.1f, 0.9f);
	}

	const int32 R1 = Random.Next();
	const int32 R2 = Random.Next();
	const int32 AnchorZ = Rz * CubeWorldLayout::RegionSize + R1 % 0x3C00 + 0x200;
	const int32 AnchorX = Rx * CubeWorldLayout::RegionSize + 0x200 + R2 % 0x3C00;
	return Finish(Cell, Random, Rx, Rz, AnchorX, AnchorZ, false);
}

FCubeClimateCell FCubeClimateGrid::Finish(FCubeClimateCell Cell, FCubeRandom& Random, int32 Rx, int32 Rz,
	int32 AnchorX, int32 AnchorZ, bool bSpawn) const
{
	Cell.AnchorX = Snap(AnchorX);
	Cell.AnchorZ = Snap(AnchorZ);

	const double Seed = static_cast<double>(Seeds.GetWorldSeed());
	const float N1 = CubeNoise::Sample(Rx * 1.4 + Seed, Rz * 1.4 + Seed + 843.0);
	const float N2 = CubeNoise::Sample(Rx * 4.0 + Seed, Rz * 4.0 + Seed + 843.0);
	int32 BaseHeight = static_cast<int32>(((N1 + 1.0f) * 100.0f - 70.0f) + N2 * 30.0f);
	Cell.BaseHeight = BaseHeight;
	if (BaseHeight >= 1)
	{
		return Cell;
	}

	Cell.bFlag = false;
	if (bSpawn)
	{
		Cell.BaseHeight = Random.Next() % 0x32 + 0x14;
		return Cell;
	}

	BaseHeight -= 100;
	Cell.BaseHeight = BaseHeight < -100 ? -100 : BaseHeight;
	if ((Random.Next() & 1) == 0)
	{
		Cell.Field3 = Unit(Random.Next(), 0.1f, 0.9f);
		Cell.Field4 = Unit(Random.Next(), 0.1f, 0.9f);
	}
	else
	{
		Cell.Field3 = Unit(Random.Next(), 0.4f, 0.3f);
		Cell.Field4 = Unit(Random.Next(), 0.4f, 0.4f);
	}

	return Cell;
}

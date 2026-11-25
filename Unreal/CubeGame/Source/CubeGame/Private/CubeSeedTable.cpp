#include "CubeRandom.h"

FCubeSeedTable::FCubeSeedTable(uint32 InMasterSeed)
	: MasterSeed(InMasterSeed)
{
	FCubeRandom Random(static_cast<int32>(InMasterSeed));
	WorldSeed = Random.Next() % 100000;
	Fill(Random, 0x800168, 4);
	Fill(Random, 0x80018C, 64);
	Fill(Random, 0x800178, 4);
	Fill(Random, 0x80028C, 4);
	bComplete = true;
}

void FCubeSeedTable::Fill(FCubeRandom& Random, int32 Offset, int32 Count)
{
	const int32 Base = (Offset - FirstOffset) / 4;
	for (int32 Index = 0; Index < Count; ++Index)
	{
		const int32 Slot = Base + Index;
		if (Slot >= 0 && Slot < SlotCount)
		{
			Fields[Slot] = Random.Next() % 100000;
		}
	}
}

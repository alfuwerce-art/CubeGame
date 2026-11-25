// CubeRandom.h — deterministic generation random and the per-world seed table.
//
// Ported from CubeGame's Unity runtime (Assets/CubeGame/Features/World/AlphaCrtRandom.cs and AlphaWorldSeeds.cs):
// the CRT `srand/rand` generator (state = state*214013 + 2531011; rand = (state >> 16) & 0x7FFF) and the per-world
// seed table derived from the master seed with rand() % 100000 into fixed slots. The world generator uses these as
// its only source of randomness, so one seed produces one world regardless of build, thread or platform.
#pragma once

#include "CoreMinimal.h"

/** MSVC CRT rand() stream. One instance per generation stream. */
struct FCubeRandom
{
	static constexpr int32 RandMax = 0x7FFF;

	uint32 State = 0u;

	FCubeRandom() = default;

	explicit FCubeRandom(int32 InSeed)
		: State(static_cast<uint32>(InSeed))
	{
	}

	void Seed(int32 InSeed) { State = static_cast<uint32>(InSeed); }

	int32 Next()
	{
		State = State * 214013u + 2531011u;
		return static_cast<int32>((State >> 16) & 0x7FFFu);
	}
};

/**
 * Per-world seed table derived from the master seed exactly like the Unity runtime (itself a port of the reference
 * table at struct offsets 0x800168…0x800298).
 *
 * Construction order: srand(master); world seed = rand() % 100000 (slot 0x800188); then the 4-value block at
 * 0x800168, the 64 contiguous values at 0x80018C, the 4-value block at 0x800178 and the 4-value block at 0x80028C.
 * Values are addressed by their table offset, which keeps the generator code identical to the validated Unity code.
 */
class FCubeSeedTable
{
public:
	static constexpr int32 FirstOffset = 0x800168;
	static constexpr int32 LastOffset = 0x800298;
	static constexpr int32 SlotCount = (LastOffset - FirstOffset) / 4 + 1;

	explicit FCubeSeedTable(uint32 InMasterSeed);

	uint32 GetMasterSeed() const { return MasterSeed; }

	/** Slot 0x800188 — the seed every climate/terrain stream is derived from. */
	int32 GetWorldSeed() const { return WorldSeed; }

	/** Value at a table offset (4-byte aligned inside 0x800168…0x800298); 0 outside the manufactured slots. */
	int32 At(int32 Offset) const
	{
		const int32 Delta = Offset - FirstOffset;
		if (Offset == 0x800188)
		{
			return WorldSeed;
		}
		if (Delta < 0 || (Delta % 4) != 0)
		{
			return 0;
		}
		const int32 Index = Delta / 4;
		return (Index >= 0 && Index < SlotCount) ? Fields[Index] : 0;
	}

	/** True when the whole table is defined (used by the determinism self-check). */
	bool IsComplete() const { return bComplete; }

private:
	void Fill(FCubeRandom& Random, int32 Offset, int32 Count);

	uint32 MasterSeed = 0u;
	int32 WorldSeed = 0;
	int32 Fields[SlotCount] = {};
	bool bComplete = false;
};

#include "CubeTerrainGenerator.h"

#include "CubeGameLog.h"
#include "CubeNoise.h"
#include "CubeVoxel.h"
#include "CubeWorldLayout.h"

namespace
{
	FORCEINLINE float N(double X, double Y) { return CubeNoise::Sample(X, Y); }

	FORCEINLINE int32 Byte(float Value) { return static_cast<int32>(Value) & 0xFF; }

	/** Per-thread cache of climate cells: the height field samples the same 3×3 anchor neighbourhood thousands of times. */
	struct FCachedCell
	{
		int64 Key = 0;
		FCubeClimateCell Cell;
		bool bValid = false;
	};

	struct FCellCache
	{
		static constexpr int32 Size = 64;
		int32 Tag = -1;
		FCachedCell Slots[Size];
	};

	thread_local FCellCache GCellCache;

	FORCEINLINE int32 CellSlot(int32 Rx, int32 Rz)
	{
		const uint32 Hash = static_cast<uint32>(Rx * 73856093) ^ static_cast<uint32>(Rz * 19349663);
		return static_cast<int32>(Hash & static_cast<uint32>(FCellCache::Size - 1));
	}

	/** 0x5EF5A0: squared distance from B to the segment P→A. */
	float SegmentDistance2(double Px, double Pz, double Ax, double Az, double Bx, double Bz)
	{
		double Dx3 = Bx - Px;
		double Dy2 = Bz - Pz;
		double Dx4 = Ax - Px;
		double Dy5 = Az - Pz;
		const double Len = Dx4 * Dx4 + Dy5 * Dy5;
		if (Len < 9.999999682655225e-21)
		{
			return static_cast<float>(Dy2 * Dy2 + Dx3 * Dx3);
		}

		const double T = (Dy2 * Dy5 + Dx3 * Dx4) / Len;
		if (T <= 0.0)
		{
			return static_cast<float>(Dy2 * Dy2 + Dx3 * Dx3);
		}

		if (T >= 1.0)
		{
			const double Ex = Bx - Ax;
			const double Ey = Bz - Az;
			return static_cast<float>(Ey * Ey + Ex * Ex);
		}

		Dx3 -= Dx4 * T;
		Dy2 -= Dy5 * T;
		return static_cast<float>(Dy2 * Dy2 + Dx3 * Dx3);
	}

	void Consider(const FCubeClimateCell* Neighbour, double Px, double Pz, double Bx, double Bz, float& Best)
	{
		if (Neighbour == nullptr)
		{
			return;
		}

		const float D = SegmentDistance2(Px, Pz, Neighbour->AnchorX, Neighbour->AnchorZ, Bx, Bz);
		if (Best < 0.0f || D < Best)
		{
			Best = D;
		}
	}
}

FCubeTerrainGenerator::FCubeTerrainGenerator(int32 InSeed)
	: Seed(InSeed)
	, Seeds(static_cast<uint32>(InSeed))
	, Climate(Seeds, CubeWorldLayout::StartVoxel, CubeWorldLayout::StartVoxel)
	, Colors(*this)
{
}

bool FCubeTerrainGenerator::GetCell(int32 Rx, int32 Rz, FCubeClimateCell& Out) const
{
	if (Rx < 0 || Rz < 0 || Rx >= CubeWorldLayout::RegionGrid || Rz >= CubeWorldLayout::RegionGrid)
	{
		return false;
	}

	if (GCellCache.Tag != Seed)
	{
		for (FCachedCell& Slot : GCellCache.Slots)
		{
			Slot.bValid = false;
		}
		GCellCache.Tag = Seed;
	}

	const int64 Key = (static_cast<int64>(Rx) << 20) | static_cast<uint32>(Rz);
	FCachedCell& Slot = GCellCache.Slots[CellSlot(Rx, Rz)];
	if (Slot.bValid && Slot.Key == Key)
	{
		Out = Slot.Cell;
		return true;
	}

	if (!Climate.Get(Rx, Rz, Out))
	{
		Slot.bValid = false;
		return false;
	}

	Slot.Key = Key;
	Slot.Cell = Out;
	Slot.bValid = true;
	return true;
}

// ------------------------------------------------------------------ climate fields

float FCubeTerrainGenerator::Temperature(int32 X, int32 Z) const
{
	return ClimateAverage(X, Z, false);
}

float FCubeTerrainGenerator::Humidity(int32 X, int32 Z) const
{
	return ClimateAverage(X, Z, true);
}

float FCubeTerrainGenerator::ClimateAverage(int32 X, int32 Z, bool bUseField4) const
{
	int32 Px = 0;
	int32 Pz = 0;
	WarpedCellPoint(X, Z, Px, Pz);
	const int32 Rx0 = (X - 0x4000) >> 14;
	const int32 Rx1 = (X + 0x4000) >> 14;
	const int32 Rz0 = (Z - 0x4000) >> 14;
	const int32 Rz1 = (Z + 0x4000) >> 14;

	int32 Best = MAX_int32;
	for (int32 Rx = Rx0; Rx <= Rx1; ++Rx)
	{
		for (int32 Rz = Rz0; Rz <= Rz1; ++Rz)
		{
			FCubeClimateCell Cell;
			if (!GetCell(Rx, Rz, Cell))
			{
				return 0.0f; // the reference implementation bails out at the world edge
			}
			Best = FMath::Min(Best, IntDistance(Cell, Px, Pz));
		}
	}

	float TotalWeight = 0.0f;
	float TotalValue = 0.0f;
	for (int32 Rx = Rx0; Rx <= Rx1; ++Rx)
	{
		for (int32 Rz = Rz0; Rz <= Rz1; ++Rz)
		{
			FCubeClimateCell Cell;
			if (!GetCell(Rx, Rz, Cell))
			{
				continue;
			}

			const float W = 1.0f - FMath::Min(1.0f, (IntDistance(Cell, Px, Pz) - Best) * 5e-07f);
			TotalWeight += W;
			TotalValue += (bUseField4 ? Cell.Field4 : Cell.Field3) * W;
		}
	}

	return TotalWeight > 0.0f ? TotalValue / TotalWeight : 0.0f;
}

float FCubeTerrainGenerator::RareCellTerm(int32 X, int32 Z) const
{
	const int32 Rx0 = (X - 0x4000) >> 14;
	const int32 Rx1 = (X + 0x4000) >> 14;
	const int32 Rz0 = (Z - 0x4000) >> 14;
	const int32 Rz1 = (Z + 0x4000) >> 14;

	bool bAnyFlag = false;
	for (int32 Rx = Rx0; Rx <= Rx1; ++Rx)
	{
		for (int32 Rz = Rz0; Rz <= Rz1; ++Rz)
		{
			FCubeClimateCell Cell;
			if (!GetCell(Rx, Rz, Cell))
			{
				return 0.0f;
			}
			bAnyFlag |= Cell.bFlag;
		}
	}

	if (!bAnyFlag)
	{
		return 0.0f;
	}

	int32 Px = 0;
	int32 Pz = 0;
	WarpedCellPoint(X, Z, Px, Pz);

	int32 Best = MAX_int32;
	for (int32 Rx = Rx0; Rx <= Rx1; ++Rx)
	{
		for (int32 Rz = Rz0; Rz <= Rz1; ++Rz)
		{
			FCubeClimateCell Cell;
			if (!GetCell(Rx, Rz, Cell))
			{
				continue;
			}
			Best = FMath::Min(Best, IntDistance(Cell, Px, Pz));
		}
	}

	float Total = 0.0f;
	float Flagged = 0.0f;
	for (int32 Rx = Rx0; Rx <= Rx1; ++Rx)
	{
		for (int32 Rz = Rz0; Rz <= Rz1; ++Rz)
		{
			FCubeClimateCell Cell;
			if (!GetCell(Rx, Rz, Cell))
			{
				continue;
			}
			const float W = 1.0f - FMath::Min(1.0f, (IntDistance(Cell, Px, Pz) - Best) * 5e-07f);
			Total += W;
			if (Cell.bFlag)
			{
				Flagged += W;
			}
		}
	}

	return Total > 0.0f ? Flagged / Total : 0.0f;
}

void FCubeTerrainGenerator::WarpedCellPoint(int32 X, int32 Z, int32& OutX, int32& OutZ)
{
	const float N1 = N(Z * 0.0005, 3423.0);
	const float N2 = N(X * 0.0005, 23421.0);
	OutX = static_cast<int32>(static_cast<float>(static_cast<float>(X) + static_cast<float>(N1 * 3.0f * 256.0f)));
	OutZ = static_cast<int32>(static_cast<float>(static_cast<float>(Z) + static_cast<float>(N2 * 3.0f * 256.0f)));
}

int32 FCubeTerrainGenerator::IntDistance(const FCubeClimateCell& Cell, int32 Wx, int32 Wz)
{
	const float Dx = static_cast<float>(Cell.AnchorX - Wx);
	const float Dz = static_cast<float>(Cell.AnchorZ - Wz);
	return static_cast<int32>(Dz * Dz + Dx * Dx);
}

void FCubeTerrainGenerator::WarpedPoint(int32 X, int32 Z, double& OutX, double& OutZ) const
{
	const double Nx = X * 0.01;
	const double Nz = Z * 0.01;
	const double Nx2 = X * 0.0005;
	const double Nz2 = Z * 0.0005;
	float A = N(Seeds.At(0x800204) + Nx, Seeds.At(0x800208) + Nz);
	float B = N(Seeds.At(0x8001FC) + Nx2, Seeds.At(0x800200) + Nz2);
	double Hx = (static_cast<double>(A) * 0.1 + B) * 500.0 * 6.103515625e-05 + X * 6.103515625e-05;
	A = N(Seeds.At(0x800214) + Nx, Seeds.At(0x800218) + Nz);
	B = N(Seeds.At(0x80020C) + Nx2, Seeds.At(0x800210) + Nz2);
	const double Hz = (static_cast<double>(A) * 0.1 + B) * 500.0 * 6.103515625e-05 + Z * 6.103515625e-05;
	OutX = Hx * 16384.0;
	OutZ = Hz * 16384.0;
}

// ------------------------------------------------------------------ height field

float FCubeTerrainGenerator::NearestEdge(int32 X, int32 Z) const
{
	int32 Rx = 0;
	int32 Rz = 0;
	if (!NearestCellRegion(X, Z, Rx, Rz))
	{
		return 0.0f;
	}

	FCubeClimateCell Center;
	if (!GetCell(Rx, Rz, Center))
	{
		return 0.0f;
	}

	const double Px = Center.AnchorX;
	const double Pz = Center.AnchorZ;
	double Bx = 0.0;
	double Bz = 0.0;
	WarpedPoint(X, Z, Bx, Bz);

	float Best = -1.0f;
	FCubeClimateCell Neighbour;
	if (GetCell(Rx - 1, Rz, Neighbour)) { Consider(&Neighbour, Px, Pz, Bx, Bz, Best); }
	if (GetCell(Rx + 1, Rz, Neighbour)) { Consider(&Neighbour, Px, Pz, Bx, Bz, Best); }
	if (GetCell(Rx, Rz - 1, Neighbour)) { Consider(&Neighbour, Px, Pz, Bx, Bz, Best); }
	if (GetCell(Rx, Rz + 1, Neighbour)) { Consider(&Neighbour, Px, Pz, Bx, Bz, Best); }
	return Best < 0.0f ? 0.0f : Best * 0.0002f;
}

bool FCubeTerrainGenerator::NearestCellRegion(int32 X, int32 Z, int32& OutRx, int32& OutRz) const
{
	int32 Wx = 0;
	int32 Wz = 0;
	WarpedCellPoint(X, Z, Wx, Wz);
	OutRx = OutRz = -1;
	bool bFound = false;
	int32 BestDistance = 0;

	for (int32 Rx = (X - 0x4000) >> 14; Rx <= (X + 0x4000) >> 14; ++Rx)
	{
		for (int32 Rz = (Z - 0x4000) >> 14; Rz <= (Z + 0x4000) >> 14; ++Rz)
		{
			FCubeClimateCell Cell;
			if (!GetCell(Rx, Rz, Cell))
			{
				continue;
			}

			const int32 Distance = IntDistance(Cell, Wx, Wz);
			if (!bFound || Distance < BestDistance)
			{
				bFound = true;
				BestDistance = Distance;
				OutRx = Rx;
				OutRz = Rz;
			}
		}
	}

	return bFound;
}

float FCubeTerrainGenerator::HeightAtXY(int32 X, int32 Z) const
{
	// Landmark-free path: the village weight of the Unity runtime is 0 without landmark columns.
	return 0.0f;
}

float FCubeTerrainGenerator::RotateAndPlace(int32 X, int32 Z) const
{
	const float R = HeightAtXY(X, Z);
	float Near = NearestEdge(X, Z);
	if (R > 0.0f)
	{
		double Hx = 0.0;
		double Hz = 0.0;
		WarpedPoint(X, Z, Hx, Hz);
		float F = FMath::Min(R * 3.0f, 1.0f);
		F = 1.0f - F * F;
		const float W = 1.0f - F * F;
		float C = static_cast<float>(FMath::Cos(Hx / 16384.0 * 360.0) * W + 1.0);
		if (C < Near) { Near = C; }
		C = static_cast<float>(FMath::Cos(Hz / 16384.0 * 360.0) * W + 1.0);
		if (C < Near) { Near = C; }
	}

	if (R > 0.65f)
	{
		const float F = (0.7f - R) / 0.05f;
		Near = (F > 0.0f ? F : 0.0f) * Near;
	}

	return Near;
}

float FCubeTerrainGenerator::SampleTerrainHeight(int32 X, int32 Z) const
{
	const float A = N(Seeds.At(0x800170) + X * 0.01, Seeds.At(0x800174) + Z * 0.01);
	const float B = N(Seeds.At(0x800168) + X * 0.001, Seeds.At(0x80016C) + Z * 0.001);
	float V = A * 0.1f + B;
	const float C = N(X * 0.001, Z * 0.001);
	V = FMath::Abs(V) * ((C + 1.0f) * 0.1f + 0.8f);
	const float Near = NearestEdge(X, Z);
	const float K = 1.0f - Near * 0.75f;
	if (K > 0.0f)
	{
		V = K * K * 0.05f + V;
	}

	return RareCellTerm(X, Z) + V;
}

float FCubeTerrainGenerator::MountainCore(int32 X, int32 Z) const
{
	const double Nx = X * 0.01;
	const double Nz = Z * 0.01;
	const double Ox = Seeds.At(0x8001DC);
	const double Oz = Seeds.At(0x8001E0);

	const float N0 = N(Nx, Nz);
	const float K = 1.0f - N0 * N0;
	const float N1 = N(Ox + Nx + 843.0, Oz + Nz + 984.0) * 0.1f;
	const float N2 = N(X * 0.0025 + Ox, Z * 0.0025 + Oz);
	float V = 1.0f - FMath::Abs(N1 + N2) * ((1.0f - K * K) * 1.3f + 2.0f);
	const float N3 = N(X * 0.005 + 94.0, Z * 0.005 + 874.0);
	V *= N3 * 0.4f + 0.6f;

	if (V >= 0.0f)
	{
		const float S = FMath::Min(SampleTerrainHeight(X, Z) * 2.0f, 1.0f);
		V = Smooth(S) * V;
		const float Q = FMath::Min(RotateAndPlace(X, Z), 1.0f);
		V = Smooth(Q) * V;
		const float R = 1.0f - Smooth(FMath::Min(HeightAtXY(X, Z) * 2.0f, 1.0f));
		V = R * R * R * V;
	}
	else
	{
		V = 0.0f;
	}

	return Smooth(V);
}

float FCubeTerrainGenerator::Mountain(int32 X, int32 Z) const
{
	return MountainCore(X, Z);
}

float FCubeTerrainGenerator::Base(int32 X, int32 Z) const
{
	return BaseCore(X, Z);
}

float FCubeTerrainGenerator::BaseCore(int32 X, int32 Z) const
{
	const double Fx = X;
	const double Fz = Z;

	auto SquaredHalf = [this](int32 OffsetA, int32 OffsetB, double InX, double InZ, double ScaleFactor)
	{
		const float V = N(Seeds.At(OffsetA) + InX * ScaleFactor, Seeds.At(OffsetB) + InZ * ScaleFactor);
		const float H = (V + 1.0f) * 0.5f;
		return H * H;
	};

	const float L14C = SquaredHalf(0x80018C, 0x800190, Fx, Fz, 0.0001);
	const float L148 = SquaredHalf(0x800194, 0x800198, Fx, Fz, 0.0001);
	const float L160 = SquaredHalf(0x80019C, 0x8001A0, Fx, Fz, 0.001);
	const float L158 = SquaredHalf(0x8001A4, 0x8001A8, Fx, Fz, 0.001);
	const float L140 = SquaredHalf(0x8001AC, 0x8001B0, Fx, Fz, 0.002);

	const float S = FMath::Min(SampleTerrainHeight(X, Z) * 4.0f, 1.0f);
	float L150 = Smooth(S);
	L150 = L150 * L150;
	const float Le4 = L150 * L160;
	const float L174 = L150 * L158;
	L150 = L150 * L140;

	float L148Mut = L148;
	float L14CMut = L14C;

	const float N1 = N(Fz * 0.0005, 3423.0);
	const float N2 = N(Fx * 0.0005, 23421.0);
	const double Px = X + static_cast<int32>((N1 * 3.0f * 256.0f) * 65536.0f) / 65536.0;
	const double Pz = Z + static_cast<int32>((N2 * 3.0f * 256.0f) * 65536.0f) / 65536.0;
	const int32 Rx0 = (X - 0x4000) >> 14;
	const int32 Rx1 = (X + 0x4000) >> 14;
	const int32 Rz0 = (Z - 0x4000) >> 14;
	const int32 Rz1 = (Z + 0x4000) >> 14;

	bool bFound = false;
	float DMin = 0.0f;
	for (int32 Rx = Rx0; Rx <= Rx1; ++Rx)
	{
		for (int32 Rz = Rz0; Rz <= Rz1; ++Rz)
		{
			FCubeClimateCell Cell;
			if (!GetCell(Rx, Rz, Cell))
			{
				continue;
			}

			const float Dx = static_cast<float>(Cell.AnchorX - Px);
			const float Dz = static_cast<float>(Cell.AnchorZ - Pz);
			const float D2 = Dz * Dz + Dx * Dx;
			if (!bFound || D2 < DMin)
			{
				bFound = true;
				DMin = D2;
			}
		}
	}

	float Weighted = 0.0f;
	float Land = 1.0f;
	if (bFound)
	{
		float WeightSum = 0.0f;
		float BaseSum = 0.0f;
		float LandSum = 0.0f;
		for (int32 Rx = Rx0; Rx <= Rx1; ++Rx)
		{
			for (int32 Rz = Rz0; Rz <= Rz1; ++Rz)
			{
				FCubeClimateCell Cell;
				if (!GetCell(Rx, Rz, Cell))
				{
					continue;
				}

				const float Dx = static_cast<float>(Cell.AnchorX - Px);
				const float Dz = static_cast<float>(Cell.AnchorZ - Pz);
				const float T = FMath::Min((Dz * Dz + Dx * Dx - DMin) * 5e-08f, 1.0f);
				const float W = (1.0f - T) * (1.0f - T);
				WeightSum += W;
				BaseSum += Cell.BaseHeight * W;
				if (Cell.BaseHeight > 0)
				{
					LandSum += W;
				}
			}
		}

		Weighted = BaseSum / WeightSum;
		Land = LandSum / WeightSum;
	}

	const float A = N(Seeds.At(0x8001BC) + Fx * 0.0002, Seeds.At(0x8001C0) + Fz * 0.0002);
	float L154 = (A + 1.0f) * 100.0f * L148Mut;
	const float B = N(Seeds.At(0x8001B4) + Fx * 0.0002, Seeds.At(0x8001B8) + Fz * 0.0002);
	L154 = (L154 + (B + 1.0f) * 100.0f * L14CMut) * Land + Weighted;

	const float R = HeightAtXY(X, Z);
	if (R > 0.5f)
	{
		const float F = FMath::Min((R - 0.5f) * 2.0f, 1.0f);
		L150 = (1.0f - Smooth(F)) * L150;
	}

	const float Q = FMath::Min(FMath::Max(RotateAndPlace(X, Z), 0.02f) * 2.0f, 1.0f);
	const float G = 1.0f - Q;
	const float F4 = 1.0f - G * G * G * G;
	const float K = F4 * 0.1f + 0.9f;
	L150 = (F4 * 0.5f + 0.5f) * L150;
	L148Mut = K * Le4;
	L14CMut = K * L174;

	const float C1 = N(Seeds.At(0x8001CC) + Fx * 0.002, Seeds.At(0x8001D0) + Fz * 0.002);
	float Result = (C1 + 1.0f) * 50.0f * L14CMut;
	const float C2 = N(Seeds.At(0x8001C4) + Fx * 0.002, Seeds.At(0x8001C8) + Fz * 0.002);
	Result += (C2 + 1.0f) * 50.0f * L148Mut;
	const float C3 = N(Seeds.At(0x8001D4) + Fx * 0.01, Seeds.At(0x8001D8) + Fz * 0.01);
	Result = Result + (C3 + 1.0f) * 20.0f * L150 + L154;

	return Result;
}

FCubeTerrainColumn FCubeTerrainGenerator::Column(int32 X, int32 Z) const
{
	const double Dx = X;
	const double Dz = Z;
	const float BaseHeight = Base(X, Z);
	const float M = Mountain(X, Z);

	const float A = N(Dx * 0.04 + 432.0, Dz * 0.04 + 432.0);
	const float B = N(Dx * 0.08 + 432.0, Dz * 0.08 + 432.0);
	float R1 = 1.0f - FMath::Abs(A + B * 0.05f);
	R1 = 1.0f - R1 * R1 * R1;
	const float T1 = R1 * R1;

	const double C = N(Dx * 0.08 + 4234.0, Dz * 0.08 + 234.0) * 0.05;
	const float D = N(Dx * 0.05 + 423432.0, Dz * 0.05 + 54352.0);
	float R2 = static_cast<float>(1.0 - FMath::Abs(C + D));
	R2 = 1.0f - R2 * R2 * R2;
	const float T2 = R2 * R2 + T1;

	const float Domed = M;
	const float MT = Domed * T2;
	const float RockWeight = Smooth(Clamp01(MT * 1.25f));
	const float Nv = N(Dx * 0.01 + 34432.0, Dz * 0.01 + 8992.0);
	const float Height = (Nv + 1.5f) * 60.0f * M + MT * 8.0f + BaseHeight;

	FCubeTerrainColumn Result;
	Result.Surface = static_cast<int32>(Height);
	Result.bRock = RockWeight > 0.5f;
	Result.Mountain = M;
	Result.BaseHeight = BaseHeight;
	return Result;
}

// ------------------------------------------------------------------ voxel columns

void FCubeTerrainGenerator::Write(const FCubeTerrainGenerator& Terrain, FCubeColumn& Column, int32 X, int32 Z, int32 Y, uint32 Value)
{
	if (!(CubeVoxel::Flags(Value) != 0 || Y < Column.Bottom + Column.Count))
	{
		return;
	}

	const int32 OldBottom = Column.Bottom;
	if (Y < 1 && (CubeVoxel::Flags(Value) & 0x5F) == 0)
	{
		Value = CubeVoxel::Water;
	}

	Column.SetAt(Y - OldBottom, Value);
	for (int32 YY = Y + 1; YY < OldBottom; ++YY)
	{
		float R = 0.0f, G = 0.0f, B = 0.0f;
		Terrain.GetColors().SoilColor(X, Z, YY, Column.Humidity, Column.Rare, R, G, B);
		Column.SetAt(YY - Column.Bottom, CubeVoxel::Pack(Byte(R), Byte(G), Byte(B), 6));
	}
}

void FCubeTerrainGenerator::GenerateColumnVoxels(int32 X, int32 Z, float BaseValue, bool bSteep, FCubeColumn& Out) const
{
	bool bCaveOpen = false;
	float CaveTop = 0.0f;
	float CaveBottom = 0.0f;
	GenerateColumnVoxels(X, Z, BaseValue, bSteep, Out, bCaveOpen, CaveTop, CaveBottom);
}

bool FCubeTerrainGenerator::GenerateColumnVoxels(int32 X, int32 Z, float BaseValue, bool bSteep, FCubeColumn& Out,
	bool& bOutCaveOpen, float& OutCaveTop, float& OutCaveBottom) const
{
	const FCubeColors& Cols = Colors;
	const double Dx = X;
	const double Dz = Z;
	const float M = Mountain(X, Z);

	Out.Temperature = Temperature(X, Z);
	Out.Humidity = Humidity(X, Z);
	Out.Rare = RareCellTerm(X, Z);

	const float A = N(Dx * 0.04 + 432.0, Dz * 0.04 + 432.0);
	const float Bb = N(Dx * 0.08 + 432.0, Dz * 0.08 + 432.0);
	float R1 = static_cast<float>(1.0f - FMath::Abs(static_cast<float>(A + static_cast<float>(Bb * 0.05f))));
	R1 = static_cast<float>(1.0f - static_cast<float>(R1 * R1) * R1);
	const float T1 = static_cast<float>(R1 * R1);
	const double C = N(Dx * 0.08 + 4234.0, Dz * 0.08 + 234.0) * 0.05;
	const float D = N(Dx * 0.05 + 423432.0, Dz * 0.05 + 54352.0);
	float R2 = static_cast<float>(1.0 - FMath::Abs(C + D));
	R2 = static_cast<float>(1.0f - R2 * R2 * R2);
	const float T2 = static_cast<float>(static_cast<float>(R2 * R2) + T1);

	const float MD = M;
	const float MT = static_cast<float>(MD * T2);
	const float KK = Clamp01(MT * 1.25f);
	const float RockW = static_cast<float>(SmoothD(KK));
	const float Nv = N(Dx * 0.01 + 34432.0, Dz * 0.01 + 8992.0);
	const float Height = static_cast<float>(static_cast<float>(static_cast<float>((Nv + 1.5f) * 60.0f) * M) + static_cast<float>(MT * 8.0f)) + BaseValue;
	const int32 Surf = static_cast<int32>(Height);

	const uint32 SurfaceWord = Cols.SurfaceColor(X, Z, Surf, Out.Temperature, Out.Humidity, Out.Rare, Out.Humidity);
	int32 Mat = CubeVoxel::Flags(SurfaceWord);
	if (RockW > 0.5f)
	{
		Mat = static_cast<int32>(CubeVoxel::EMaterial::Stone);
	}

	float SR = 0.0f, SG = 0.0f, SB = 0.0f;
	Cols.SoilColor(X, Z, Surf, Out.Humidity, Out.Rare, SR, SG, SB);
	const float Inv = 1.0f - RockW;
	const int32 Tr = Byte(CubeVoxel::R(SurfaceWord) * Inv + SR * RockW);
	const int32 Tg = Byte(CubeVoxel::G(SurfaceWord) * Inv + SG * RockW);
	const int32 Tb = Byte(CubeVoxel::B(SurfaceWord) * Inv + SB * RockW);

	float MDScaled = MD * 8.0f;
	if (MDScaled > 1.0f)
	{
		MDScaled = 1.0f;
	}

	uint32 V0 = 0;
	if (!bSteep)
	{
		float RR = 0.0f, RG = 0.0f, RB = 0.0f;
		Cols.RockColor(X, Z, Surf, Out.Humidity, Out.Rare, RR, RG, RB);
		const float KM = 1.0f - MDScaled;
		const float Half = MDScaled * 0.5f;
		V0 = CubeVoxel::Pack(
			Byte(static_cast<float>(Tr + SR) * Half + RR * KM),
			Byte(static_cast<float>(Tg + SG) * Half + RG * KM),
			Byte(static_cast<float>(Tb + SB) * Half + RB * KM),
			static_cast<int32>(CubeVoxel::EMaterial::Stone));
	}
	else
	{
		V0 = CubeVoxel::Pack(Tr, Tg, Tb, Mat);
	}

	Out.Reset(Surf, V0, CubeVoxel::Pack(Tr, Tg, Tb, Mat));
	bOutCaveOpen = false;
	OutCaveTop = 0.0f;
	OutCaveBottom = 0.0f;

	// ---- caves: roof/floor noise, water below the water level, covered-air flag, floor material
	const float Roof = (N(Dx * 0.01 + 435.0, Dz * 0.01 + 847.0) + 1.0f) * 20.0f + BaseValue;
	if (Roof < Height)
	{
		const float Ca = N(Dx * 0.005 + Seeds.At(0x800178), Dz * 0.005 + Seeds.At(0x80017C));
		const float Cb = N(Seeds.At(0x800178) + Dx * 0.01, Seeds.At(0x80017C) + Dz * 0.01);
		const float Fv = 1.0f - FMath::Abs(Ca + Cb) * 4.0f;
		if (Fv < 0.0f)
		{
			return true;
		}

		const float G = 1.0f - Fv * Fv;
		const float S1 = 1.0f - G * G;
		const float S2 = 1.0f - G * G * G * G;
		const float C3 = N(Dx * 0.03 + 7635.0, Dz * 0.03 + 123847.0);
		float TT = (C3 * 10.0f + ((Height - Roof) - 20.0f)) / 10.0f;
		TT = Clamp01(TT);
		const float Q = 1.0f - TT * TT;
		const float Rocky = 1.0f - Q * Q;
		float U = 1.0f - TT;
		U = U * U * U * U * U * U * U;
		const float Top = ((M * 20.0f + 4.0f) * S1 + Roof) * (1.0f - U) + (Height + 2.0f) * U;
		const float FloorRaw = T2 * M * 6.0f + Roof;
		const float BottomV = (1.0f - S2) * Height + S2 * FloorRaw + 2.0f;

		if (FloorRaw < Height - 2.0f)
		{
			const float Inv2 = 1.0f - Rocky;
			int32 Y = Surf;
			for (int32 I = 0; I < 2; ++I)
			{
				const uint32 V = Out.Read(Y);
				float PR = 0.0f, PG = 0.0f, PB = 0.0f;
				Cols.SoilColor(X, Z, static_cast<int32>(I + Height), Out.Humidity, Out.Rare, PR, PG, PB);
				Write(*this, Out, X, Z, Y, CubeVoxel::Pack(
					Byte(CubeVoxel::R(V) * Rocky + PR * Inv2),
					Byte(CubeVoxel::G(V) * Rocky + PG * Inv2),
					Byte(CubeVoxel::B(V) * Rocky + PB * Inv2),
					CubeVoxel::Flags(V)));
				++Y;
			}
		}

		if (Top <= BottomV)
		{
			return true;
		}

		const int32 CoverFlag = Top < Height ? CubeVoxel::CoveredAirFlag : 0;
		for (int32 Y = static_cast<int32>(BottomV); Y < static_cast<int32>(Top); ++Y)
		{
			Write(*this, Out, X, Z, Y, Y < 1 ? CubeVoxel::Pack(0, 0, 0, 2) : CubeVoxel::Pack(0, 0, 0, CoverFlag));
		}

		const int32 Fy = static_cast<int32>(BottomV - 1.0f);
		const uint32 SC2 = Cols.SurfaceColor(X, Z, Fy, Out.Temperature, Out.Humidity, Out.Rare, Out.Humidity);
		int32 Mat2 = CubeVoxel::Flags(SC2);
		if (RockW > 0.5f || Rocky > 0.5f)
		{
			Mat2 = static_cast<int32>(CubeVoxel::EMaterial::Stone);
		}

		const float K74 = 1.0f - Rocky;
		float QR = 0.0f, QG = 0.0f, QB = 0.0f;
		Cols.SoilColor(X, Z, Fy, Out.Humidity, Out.Rare, QR, QG, QB);
		float KR = 0.0f, KG = 0.0f, KB = 0.0f;
		Cols.RockColor(X, Z, Fy, Out.Humidity, Out.Rare, KR, KG, KB);
		const float K98 = Rocky * 0.4f;
		const int32 MR = Byte((QR + KR) * K98 + CubeVoxel::R(SC2) * K74);
		const int32 MG = Byte((QG + KG) * K98 + CubeVoxel::G(SC2) * K74);
		const int32 MB = Byte((QB + KB) * K98 + CubeVoxel::B(SC2) * K74);
		Write(*this, Out, X, Z, Fy, CubeVoxel::Pack(
			Byte(static_cast<float>(MR) * Inv + QR * RockW),
			Byte(static_cast<float>(MG) * Inv + QG * RockW),
			Byte(static_cast<float>(MB) * Inv + QB * RockW),
			Mat2));

		bOutCaveOpen = true;
		OutCaveTop = Top;
		OutCaveBottom = BottomV;
	}

	return true;
}

uint64 FCubeTerrainGenerator::ComputeTerrainHash(int32 X0, int32 Z0, int32 Count) const
{
	uint64 Hash = 1469598103934665603ull;
	auto Mix = [&Hash](uint32 Value)
	{
		Hash ^= static_cast<uint64>(Value);
		Hash *= 1099511628211ull;
	};

	for (int32 Index = 0; Index < Count; ++Index)
	{
		const int32 X = X0 + Index;
		const int32 Z = Z0 + Index;
		const float BaseHeight = Base(X, Z);
		const int32 Surface = Column(X, Z).Surface;
		Mix(static_cast<uint32>(Surface));
		uint32 BaseBits = 0;
		FMemory::Memcpy(&BaseBits, &BaseHeight, sizeof(BaseBits));
		Mix(BaseBits);
		Mix(static_cast<uint32>(static_cast<int32>(Mountain(X, Z) * 100000.0f)));
		Mix(static_cast<uint32>(static_cast<int32>(Temperature(X, Z) * 100000.0f)));
		Mix(static_cast<uint32>(static_cast<int32>(Humidity(X, Z) * 100000.0f)));
		Mix(static_cast<uint32>(static_cast<int32>(RareCellTerm(X, Z) * 100000.0f)));
	}

	return Hash;
}

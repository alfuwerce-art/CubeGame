#include "CubeColors.h"

#include "CubeNoise.h"
#include "CubeTerrainGenerator.h"
#include "CubeVoxel.h"

namespace
{
	FORCEINLINE float N(double X, double Y) { return CubeNoise::Sample(X, Y); }
}

FCubeColors::FCubeColors(const FCubeTerrainGenerator& InTerrain)
	: Terrain(InTerrain)
{
}

void FCubeColors::GrassColor(int32 X, int32 Z, float& OutR, float& OutG, float& OutB) const
{
	const float F3 = (N(X * 0.04, Z * 0.04) + 1.0f) * 0.5f;
	const float NB = N(X * 0.005 + 45645.0, Z * 0.005 + 456456.0);
	float RR = -(NB * 120.0f);
	if (RR > 0.0f)
	{
		RR = 0.0f;
	}

	const float F4 = N(X * 0.02 + 89648.0, Z * 0.02 + 1649.0) * 80.0f + 1.0f;
	const float ND = N(X * 0.005 + 342.0, Z * 0.005 + 23423.0);
	const float F6 = 1.0f - F3;
	const float F5 = F4 * F3;
	OutR = Clamp255(F5 + F6 * 200.0f + RR);
	OutG = Clamp255(F3 * 120.0f + F6 * 230.0f + ND * 30.0f);
	OutB = Clamp255(F5 + F6 * F4 + NB * 120.0f);
}

void FCubeColors::ColdColor(int32 X, int32 Z, float& OutR, float& OutG, float& OutB) const
{
	const FCubeSeedTable& Seeds = Terrain.GetSeeds();
	const float A = N(Seeds.At(0x800274) + X * 0.03, Seeds.At(0x800278) + Z * 0.03);
	const float B = N(Seeds.At(0x80027C) + X * 0.003, Seeds.At(0x800280) + Z * 0.003);
	const float F4 = (A + 1.0f) * 0.5f * 80.0f;
	const float F3 = (B + 1.0f) * 0.5f;
	const float C = N(X * 0.01 + 493.0, Z * 0.01 + 789.0);
	const float F5 = 1.0f - F3;
	OutR = Clamp255(F5 * 255.0f + F3 * 255.0f + F4);
	OutG = Clamp255(F5 * (C * 40.0f + 200.0f) + F3 * 150.0f + F4);
	OutB = Clamp255(F5 * 100.0f + F3 * 50.0f + F4);
}

void FCubeColors::DryColor(int32 X, int32 Z, float& OutR, float& OutG, float& OutB) const
{
	const FCubeSeedTable& Seeds = Terrain.GetSeeds();
	const float A = N(Seeds.At(0x800274) + X * 0.03, Seeds.At(0x800278) + Z * 0.03);
	const float B = N(Seeds.At(0x80027C) + X * 0.01, Seeds.At(0x800280) + Z * 0.01);
	const float F5 = (A + 1.0f) * 0.5f * 80.0f;
	const float F4 = (B + 1.0f) * 0.5f;
	const float F6 = (1.0f - F4) * 240.0f;
	OutR = Clamp255(F6 + F4 * 240.0f + F5);
	OutG = Clamp255(F6 + F4 * 180.0f + F5);
	OutB = Clamp255((1.0f - F4) * 100.0f + F4 * 50.0f + F5);
}

void FCubeColors::IceColor(int32 X, int32 Z, float& OutR, float& OutG, float& OutB)
{
	const float F3 = (N(X * 0.04, Z * 0.04) + 1.0f) * 0.5f;
	const float F2 = 1.0f - F3;
	OutR = Clamp255(F3 * 190.0f + F2 * 100.0f);
	OutG = Clamp255(F3 * 220.0f + F2 * 180.0f);
	OutB = Clamp255(F3 * 255.0f + F2 * 255.0f);
}

void FCubeColors::SoilColor(int32 X, int32 Z, int32 Y, float Humidity, float Rare, float& OutR, float& OutG, float& OutB) const
{
	const FCubeSeedTable& Seeds = Terrain.GetSeeds();
	const float A = N(Z * 0.1 + 98984.0, Y * 0.4);
	const float B = N(X * 0.1, Y * 0.4);
	float H = Humidity;
	float R0 = 120.0f;
	float G0 = 120.0f;
	float B0 = 130.0f;
	if (H >= 0.5f)
	{
		if (H > 0.75f)
		{
			H = (H - 0.75f) * 4.0f;
			const float NN = N(H * 0.001 + 6544.0, Z * 0.001 + 123.0);
			G0 = (1.0f - H) * 120.0f;
			B0 = (1.0f - H) * 130.0f + H * 100.0f;
			R0 = G0 + H * 200.0f;
			G0 = G0 + (NN * 20.0f + 130.0f) * H;
		}
	}
	else
	{
		H *= 2.0f;
		const float K = 1.0f - H;
		R0 = K * 10.0f + H * 160.0f;
		G0 = K * 20.0f + H * 160.0f;
		B0 = K * 50.0f + H * 170.0f;
	}

	const float N5 = N(Seeds.At(0x80022C) + X * 0.005, Seeds.At(0x800230) + Z * 0.005);
	const float BaseV = (((A + B) * 0.5f) + 1.0f) * 0.5f * 160.0f;
	OutR = Clamp255(BaseV + R0);
	OutG = Clamp255(BaseV + G0);
	OutB = Clamp255(BaseV + B0 + (N5 + 1.0f) * 10.0f);
	if (Rare > 0.0f)
	{
		float V = N(X * 0.05, Z * 0.05) * 0.1f + N(X * 0.02, Z * 0.02);
		if (V > 1.0f)
		{
			V = 1.0f;
		}

		float K7 = 1.0f - FMath::Abs(V);
		K7 = K7 * K7 * K7 * K7 * K7;
		const float Inv = 1.0f - Rare;
		const float S = N(X * 0.1, Z * 0.1);
		OutR = OutR * Inv + (K7 * 200.0f + 10.0f) * Rare;
		OutG = OutG * Inv + ((S + 1.0f) * K7 * 50.0f + 10.0f) * Rare;
		OutB = OutB * Inv + Rare * 10.0f;
	}
}

void FCubeColors::RockColor(int32 X, int32 Z, int32 Y, float Humidity, float Rare, float& OutR, float& OutG, float& OutB) const
{
	const FCubeSeedTable& Seeds = Terrain.GetSeeds();
	const float A = N(Z * 0.1 + 98984.0, Y * 0.4 + 8437.0);
	const float B = N(X * 0.1, Y * 0.4);
	const float K = ((A + B) * 0.5f + 1.0f) * 0.5f;
	const double DX = X * 0.01;
	const double DZ = Z * 0.01;
	const float N7 = N(Seeds.At(0x80025C) + DX, Seeds.At(0x800260) + DZ);
	const float N8 = N(Seeds.At(0x800264) + DX, Seeds.At(0x800268) + DZ);
	const float N9 = N(Seeds.At(0x80026C) + DX, Seeds.At(0x800270) + DZ);
	const float K60 = K * 60.0f;
	const float N10 = N(Seeds.At(0x80024C) + DX, Seeds.At(0x800250) + DZ);
	const float N11 = N(Seeds.At(0x800254) + DX, Seeds.At(0x800258) + DZ);
	OutB = Clamp255(K * 0.0f + 60.0f + N9 * 20.0f);
	OutR = Clamp255(K60 + N10 * 20.0f + 180.0f + N7 * 20.0f);
	OutG = Clamp255(K60 + N11 * 20.0f + 100.0f + N8 * 20.0f);

	const float H = Humidity;
	if (H > 0.75f)
	{
		const float T = (H - 0.75f) * 4.0f;
		const float Inv = 1.0f - T;
		float SR = 0.0f, SG = 0.0f, SB = 0.0f;
		SoilColor(X, Z, Y, Humidity, Rare, SR, SG, SB);
		OutR = SR * T * 0.9f + OutR * Inv;
		OutG = SG * T * 0.9f + OutG * Inv;
		OutB = SB * T * 0.9f + OutB * Inv;
	}

	if (H < 0.2f)
	{
		const float T = 1.0f - H * 4.0f;
		const float Inv = 1.0f - T;
		float SR = 0.0f, SG = 0.0f, SB = 0.0f;
		SoilColor(X, Z, Y, Humidity, Rare, SR, SG, SB);
		float IR = 0.0f, IG = 0.0f, IB = 0.0f;
		IceColor(X, Z, IR, IG, IB);
		const float Half = T * 0.5f;
		OutR = (IR + SR) * Half + OutR * Inv;
		OutG = (IG + SG) * Half + OutG * Inv;
		OutB = (IB + SB) * Half + OutB * Inv;
	}

	if (Rare > 0.0f)
	{
		const float Inv = 1.0f - Rare;
		float SR = 0.0f, SG = 0.0f, SB = 0.0f;
		SoilColor(X, Z, Y, Humidity, Rare, SR, SG, SB);
		OutR = OutR * Inv + SR * Rare;
		OutG = OutG * Inv + SG * Rare;
		OutB = OutB * Inv + SB * Rare;
	}
}

uint32 FCubeColors::SurfaceColor(int32 X, int32 Z, int32 Y, float Temperature, float Humidity, float Rare, float FieldHumidity) const
{
	int32 Material = static_cast<int32>(CubeVoxel::EMaterial::Grass);
	float R = 0.0f, G = 0.0f, B = 0.0f;
	GrassColor(X, Z, R, G, B);

	const float K2C = Clamp01((Terrain.SampleTerrainHeight(X, Z) * 10.0f - 0.3f) * 1.5f);

	if (Humidity > 0.8f)
	{
		const float T = FMath::Min((Humidity - 0.8f) / 0.1f, 1.0f);
		float NN = Clamp01(N(X * 0.03, Z * 0.03));
		NN = 1.0f - NN * NN;
		const float MixAmount = (1.0f - NN * NN) * 0.8f * T;
		const float Inv = 1.0f - MixAmount;
		float SR = 0.0f, SG = 0.0f, SB = 0.0f;
		SoilColor(X, Z, Y, FieldHumidity, Rare, SR, SG, SB);
		R = SR * MixAmount + R * Inv;
		G = SG * MixAmount + G * Inv;
		B = SB * MixAmount + B * Inv;
	}

	if (Temperature < 0.2f && Humidity > 0.75f)
	{
		Material = static_cast<int32>(CubeVoxel::EMaterial::SandSnow);
		float T = Clamp01((1.0f - Temperature / 0.2f) * (Humidity - 0.75f) * 4.0f * 10.0f);
		T *= K2C;
		if (T <= 1.0f)
		{
			if (T < 0.5f)
			{
				Material = static_cast<int32>(CubeVoxel::EMaterial::Grass);
			}
		}
		else
		{
			T = 1.0f;
		}

		const float Inv = 1.0f - T;
		float CR = 0.0f, CG = 0.0f, CB = 0.0f;
		ColdColor(X, Z, CR, CG, CB);
		R = CR * T + R * Inv;
		G = CG * T + G * Inv;
		B = CB * T + B * Inv;
	}

	float F = Clamp01((N(X * 0.01 + 854.0, Z * 0.01 + 985.0) + (0xF - Y) / 10.0f) - 0.5f);
	F = 1.0f - F * F;
	float K = 1.0f - F * F;
	if (Humidity < 0.2f)
	{
		K *= Humidity / 0.2f;
	}

	if (K > 0.0f)
	{
		const float Inv = 1.0f - K;
		float DR = 0.0f, DG = 0.0f, DB = 0.0f;
		DryColor(X, Z, DR, DG, DB);
		R = DR * K + R * Inv;
		G = DG * K + G * Inv;
		B = DB * K + B * Inv;
		Material = static_cast<int32>(CubeVoxel::EMaterial::SandSnow);
	}

	if (Humidity < 0.3f)
	{
		Material = static_cast<int32>(CubeVoxel::EMaterial::Shore);
		const float T = FMath::Min(1.0f - (Humidity - 0.29f) / 0.01f, 1.0f);
		const float Inv = 1.0f - T;
		float IR = 0.0f, IG = 0.0f, IB = 0.0f;
		IceColor(X, Z, IR, IG, IB);
		R = IR * T + R * Inv;
		G = IG * T + G * Inv;
		B = IB * T + B * Inv;
	}

	if (Rare > 0.0f)
	{
		const float Inv = 1.0f - Rare;
		float SR = 0.0f, SG = 0.0f, SB = 0.0f;
		SoilColor(X, Z, Y, FieldHumidity, Rare, SR, SG, SB);
		R = SR * Rare + R * Inv;
		G = SG * Rare + G * Inv;
		B = SB * Rare + B * Inv;
		if (Rare > 0.5f)
		{
			Material = static_cast<int32>(CubeVoxel::EMaterial::RareGround);
		}
	}

	return CubeVoxel::Pack(static_cast<int32>(R), static_cast<int32>(G), static_cast<int32>(B),
		Material | CubeVoxel::SurfaceFlag);
}

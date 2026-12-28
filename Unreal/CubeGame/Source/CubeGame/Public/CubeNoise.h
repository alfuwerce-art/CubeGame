// CubeNoise.h — value noise with cosine interpolation, ported 1:1 from CubeGame's Unity runtime
// (Assets/CubeGame/Features/World/AlphaNoise.cs, itself the Cube World Alpha `perlinNoise2D_cosInterp` port).
//
// The port keeps the exact integer lattice hash, the polynomial node value, the float constant of pi and the C
// truncation of lattice coordinates, so a seed produces the same height field in the UE runtime as in the Unity
// runtime that was validated against the reference fixture.
#pragma once

#include "CoreMinimal.h"

namespace CubeNoise
{
	constexpr double Pi = 3.1415927410125732;        // (double)(float)3.1415927
	constexpr double Scale = 9.313225746154785e-10;  // 2^-30

	FORCEINLINE uint32 Mix(uint32 H) { return H ^ (H * 0x2000u); }

	FORCEINLINE double Node(uint32 H)
	{
		const uint32 V = ((H * H * 0xEC4Du + 0x131071Fu) * H + 0xD208DD0Du) & 0x7FFFFFFFu;
		return 1.0 - static_cast<double>(V) * Scale;
	}

	/** Value noise in [-1, 1]. Lattice coordinates truncate toward zero, exactly like the reference code. */
	inline float Sample(double X, double Y)
	{
		const int32 IX = static_cast<int32>(X);
		const int32 IY = static_cast<int32>(Y);
		const double FX = static_cast<double>(IX);
		const double FY = static_cast<double>(IY);

		const int32 Row0 = IY * 0x39;
		const int32 Row1 = static_cast<int32>(FY + 1.0) * 0x39;
		const int32 X1 = static_cast<int32>(FX + 1.0);

		const uint32 G00 = Mix(static_cast<uint32>(IX + Row0));
		const uint32 G10 = Mix(static_cast<uint32>(Row0 + X1));
		const uint32 G01 = Mix(static_cast<uint32>(IX + Row1));
		const uint32 G11 = Mix(static_cast<uint32>(Row1 + X1));

		const double WX = (1.0 - FMath::Cos((X - FX) * Pi)) * 0.5;
		const double WY = (1.0 - FMath::Cos((Y - FY) * Pi)) * 0.5;

		const double Top = Node(G00) * (1.0 - WX) + Node(G10) * WX;
		const double Bottom = Node(G01) * (1.0 - WX) + Node(G11) * WX;
		return static_cast<float>(Top * (1.0 - WY) + Bottom * WY);
	}
}

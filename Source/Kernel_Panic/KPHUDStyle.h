#pragma once

#include "CoreMinimal.h"

// Colors and small helpers that all parts of the screen use.
namespace KPStyle
{
	inline const FLinearColor Cyan(0.21f, 0.82f, 0.91f);
	inline const FLinearColor Gold(0.94f, 0.72f, 0.31f);
	inline const FLinearColor White(0.93f, 0.92f, 0.87f);
	inline const FLinearColor Muted(0.59f, 0.61f, 0.62f);
	inline const FLinearColor Red(1.f, 0.25f, 0.23f);
	inline const FLinearColor Ink(0.012f, 0.014f, 0.018f, 0.88f); // dark panels

	inline FLinearColor Fade(const FLinearColor& Color, float Alpha) { return Color.CopyWithNewOpacity(Color.A * Alpha); }

	// Fast at the start, slow at the end. 0..1
	inline float Ease(float Time) { return 1.f - FMath::Cube(1.f - FMath::Clamp(Time, 0.f, 1.f)); }

	inline float Fraction(float Value, float Max) { return Max > 0.f ? FMath::Clamp(Value / Max, 0.f, 1.f) : 0.f; }

	inline FString Clock(float Seconds) { return FString::Printf(TEXT("%02d:%02d"), (int32)Seconds / 60, (int32)Seconds % 60); }

	constexpr float LowHealth = 0.3f;     // bars turn red below this
	constexpr float NarrowScreen = 1400.f; // design units: the top bar needs two rows
	constexpr float SmallScreen = 1000.f;  // design units: cards lie below each other
	constexpr float Margin = 28.f;
}

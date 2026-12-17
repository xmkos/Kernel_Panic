#include "KPHUD.h"
#include "CanvasItem.h"
#include "Engine/Canvas.h"
#include "Engine/Font.h"
#include "Engine/GameViewportClient.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "Rendering/SlateRenderer.h"

AKPHUD::AKPHUD()
{
	PrimaryActorTick.bTickEvenWhenPaused = true;
	InputPriority = 100; // menu keys come before the pawn and controller
}

float AKPHUD::PixelScale() const { return Canvas && UIFont ? Canvas->ClipY / 1080.f : 0.f; }
float AKPHUD::DesignWidth() const { const float S = PixelScale(); return S > 0.f ? Canvas->ClipX / S : 0.f; }

// Runtime-cached font rasterized at the exact on-screen size: sharp at any resolution
// (scaling the small engine bitmap font is what made the text blurry).
// Canvas needs a real UFont object here; a plain Slate style font draws nothing.
FSlateFontInfo AKPHUD::FontFor(float Size) const
{
	const int32 Points = FMath::Max(6, FMath::RoundToInt(Size * PixelScale() * 0.72f)); // design px -> Slate points
	return FSlateFontInfo(UIFont, Points, Size >= 28.f ? FName("Bold") : FName("Regular"));
}

float AKPHUD::TextWidth(const FString& Text, float Size) const
{
	if (!FSlateApplication::IsInitialized() || PixelScale() <= 0.f) return Text.Len() * Size * 0.55f;
	return FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(Text, FontFor(Size)).X / PixelScale();
}

void AKPHUD::Box(float X, float Y, float Width, float Height, FLinearColor Color)
{
	const float S = PixelScale();
	if (S > 0.f) DrawRect(Color, X * S, Y * S, Width * S, Height * S);
}

void AKPHUD::Line(float X, float Y, float X2, float Y2, FLinearColor Color, float Thickness)
{
	const float S = PixelScale();
	if (S > 0.f) DrawLine(X * S, Y * S, X2 * S, Y2 * S, Color, Thickness * S);
}

void AKPHUD::Label(const FString& Text, float X, float Y, float Size, FLinearColor Color, float MaxWidth, float Align)
{
	const float S = PixelScale();
	if (S <= 0.f) return;
	if (MaxWidth > 0.f) Size *= FMath::Min(1.f, MaxWidth / FMath::Max(1.f, TextWidth(Text, Size)));
	if (Align > 0.f) X -= TextWidth(Text, Size) * Align;
	FCanvasTextItem Item(FVector2D(X * S, Y * S), FText::FromString(Text), FontFor(Size), Color);
	Item.EnableShadow(FLinearColor(0.f, 0.f, 0.f, Color.A * 0.8f), FVector2D(S, S));
	Canvas->DrawItem(Item);
}

void AKPHUD::Picture(UTexture2D* Texture, float X, float Y, float Width, float Height, FLinearColor Color)
{
	const float S = PixelScale();
	if (S > 0.f && Texture && Color.A > 0.f)
		Canvas->K2_DrawTexture(Texture, FVector2D(X * S, Y * S), FVector2D(Width * S, Height * S), FVector2D::ZeroVector, FVector2D(1.f, 1.f), Color, BLEND_Translucent);
}

void AKPHUD::SetCursorVisible(bool bVisible, bool bForce)
{
	if (!PlayerOwner || (bCursorShown == bVisible && !bForce)) return;
	bCursorShown = bVisible;
	PlayerOwner->bShowMouseCursor = bVisible;
	UGameViewportClient* Viewport = GetWorld()->GetGameViewport();
	if (bVisible)
	{
		FInputModeGameAndUI Mode;
		Mode.SetHideCursorDuringCapture(false);
		PlayerOwner->SetInputMode(Mode);
		if (Viewport) Viewport->SetMouseCaptureMode(EMouseCaptureMode::CaptureDuringMouseDown);
	}
	else
	{
		FInputModeGameOnly Mode;
		Mode.SetConsumeCaptureMouseDown(false);
		PlayerOwner->SetInputMode(Mode);
		if (Viewport) Viewport->SetMouseCaptureMode(EMouseCaptureMode::CapturePermanently_IncludingInitialMouseDown);
	}
}

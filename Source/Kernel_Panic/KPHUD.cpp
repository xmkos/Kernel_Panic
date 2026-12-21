// The frame of the screen: which page is open, the mouse cursor, and the drawing tools.

#include "KPHUD.h"
#include "KPGameMode.h"
#include "KPHUDStyle.h"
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
	InputPriority = 100; // the keys of a page come before the keys of the player
}

void AKPHUD::BeginPlay()
{
	Super::BeginPlay();
	Game = GetWorld()->GetAuthGameMode<AKPGameMode>();
	if (!PlayerOwner) return;

	SetCursorVisible(false, true);
	EnableInput(PlayerOwner);
	if (Game && !Game->HasStarted()) // nobody moves before a kit is chosen
	{
		PlayerOwner->SetIgnoreMoveInput(true);
		PlayerOwner->SetIgnoreLookInput(true);
	}
}

void AKPHUD::DrawHUD()
{
	Super::DrawHUD();
	if (!Game || !Canvas || !UIFont || Canvas->ClipY <= 0.f) return;
	Game->UpdateMusicVolume(); // the game mode does not tick while paused, and the volume is changed in the pause menu

	PixelsPerUnit = Canvas->ClipY / 1080.f;
	ScreenWidth = Canvas->ClipX / PixelsPerUnit;
	Now = AKPGameMode::RealNow();
	FrameTime = LastDrawAt > 0.0 ? FMath::Clamp((float)(Now - LastDrawAt), 0.f, 0.1f) : 0.f;
	LastDrawAt = Now;

	if (FindPage() != Page) OpenPage(FindPage());
	SetCursorVisible(Page != EKPPage::None);
	HoveredButton = EKPButton::None;

	TrackHealth();
	if (Game->HasStarted()) DrawFight();
	if (Page != EKPPage::None) DrawPage();
}

EKPPage AKPHUD::FindPage() const
{
	if (!Game->HasStarted()) return EKPPage::Start;
	if (Game->IsRunLost()) return EKPPage::Lost;
	if (Game->IsRunWon()) return EKPPage::Won;
	if (Game->IsRunPaused()) return EKPPage::Paused;
	return Game->bChoosingUpgrade ? EKPPage::Cards : EKPPage::None;
}

void AKPHUD::OpenPage(EKPPage NewPage)
{
	Page = NewPage;
	PageOpenedAt = Now;
	CardRects.Reset();
	HoveredCard = -1;
	HoveredButton = EKPButton::None;
	for (float& Hover : CardHover) Hover = 0.f;
}

// The cursor shows only on pages. In a fight the mouse stays inside the window.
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

FVector2f AKPHUD::GetMouse() const
{
	float X = 0.f, Y = 0.f;
	if (!PlayerOwner || !PlayerOwner->GetMousePosition(X, Y)) return FVector2f(-10000.f);
	return FVector2f(X, Y) / PixelsPerUnit;
}

// ---------------------------------------------------------------- drawing tools

// The font is made at the exact size on the screen, so the text is sharp at every resolution.
// The canvas needs a real UFont here; a plain Slate font draws nothing.
FSlateFontInfo AKPHUD::GetFont(float Size) const
{
	constexpr float PointsPerPixel = 0.72f;
	const int32 Points = FMath::Max(6, FMath::RoundToInt(Size * PixelsPerUnit * PointsPerPixel));
	return FSlateFontInfo(UIFont, Points, Size >= 28.f ? FName("Bold") : FName("Regular"));
}

float AKPHUD::TextWidth(const FString& Text, float Size) const
{
	if (!FSlateApplication::IsInitialized()) return Text.Len() * Size * 0.55f; // about right, for tests without a window
	return FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(Text, GetFont(Size)).X / PixelsPerUnit;
}

void AKPHUD::Box(float X, float Y, float Width, float Height, const FLinearColor& Color)
{
	DrawRect(Color, X * PixelsPerUnit, Y * PixelsPerUnit, Width * PixelsPerUnit, Height * PixelsPerUnit);
}

void AKPHUD::Line(float X, float Y, float EndX, float EndY, const FLinearColor& Color, float Thickness)
{
	DrawLine(X * PixelsPerUnit, Y * PixelsPerUnit, EndX * PixelsPerUnit, EndY * PixelsPerUnit, Color, Thickness * PixelsPerUnit);
}

void AKPHUD::Label(const FString& Text, float X, float Y, float Size, const FLinearColor& Color, float MaxWidth, float Align)
{
	if (MaxWidth > 0.f) Size *= FMath::Min(1.f, MaxWidth / FMath::Max(1.f, TextWidth(Text, Size)));
	// The font has a smallest size. If the text is still too long then, squeeze it.
	const float Squeeze = MaxWidth > 0.f ? FMath::Min(1.f, MaxWidth / FMath::Max(1.f, TextWidth(Text, Size))) : 1.f;
	if (Align > 0.f) X -= TextWidth(Text, Size) * Squeeze * Align;

	FCanvasTextItem Item(FVector2D(X, Y) * PixelsPerUnit, FText::FromString(Text), GetFont(Size), Color);
	Item.Scale = FVector2D(Squeeze, 1.0);
	Item.EnableShadow(FLinearColor(0.f, 0.f, 0.f, Color.A * 0.8f), FVector2D(PixelsPerUnit));
	Canvas->DrawItem(Item);
}

void AKPHUD::Paragraph(const FString& Text, float X, float Y, float Width, float Size, const FLinearColor& Color)
{
	TArray<FString> Words;
	Text.ParseIntoArray(Words, TEXT(" "));

	FString Row;
	for (const FString& Word : Words)
	{
		const FString LongerRow = Row.IsEmpty() ? Word : Row + TEXT(" ") + Word;
		if (!Row.IsEmpty() && TextWidth(LongerRow, Size) > Width)
		{
			Label(Row, X, Y, Size, Color, Width);
			Y += Size * 1.5f;
			Row = Word;
		}
		else Row = LongerRow;
	}
	Label(Row, X, Y, Size, Color, Width);
}

void AKPHUD::Picture(UTexture2D* Texture, float X, float Y, float Width, float Height, const FLinearColor& Color)
{
	if (!Texture || Color.A <= 0.f) return;
	Canvas->K2_DrawTexture(Texture, FVector2D(X, Y) * PixelsPerUnit, FVector2D(Width, Height) * PixelsPerUnit, FVector2D::ZeroVector, FVector2D::UnitVector, Color, BLEND_Translucent);
}

// A bar with one or more parts. Trail is the pale part behind the fill.
void AKPHUD::Bar(float X, float Y, float Width, float Height, float Fill, const FLinearColor& Color, int32 Parts, float Trail)
{
	const float Step = Width / Parts;
	const float PartWidth = Step - (Parts > 1 ? 2.f : 0.f);
	for (int32 i = 0; i < Parts; ++i)
	{
		const float PartX = X + i * Step;
		Box(PartX, Y, PartWidth, Height, FLinearColor(0.15f, 0.17f, 0.18f, 0.85f));
		Box(PartX, Y, PartWidth * FMath::Clamp(Trail * Parts - i, 0.f, 1.f), Height, KPStyle::Fade(KPStyle::White, 0.45f));
		Box(PartX, Y, PartWidth * FMath::Clamp(Fill * Parts - i, 0.f, 1.f), Height, Color);
	}
}

void AKPHUD::Button(EKPButton Button, const FString& Text, float X, float Y, float Size)
{
	const FBox2f Area(FVector2f(X - 10.f, Y - 6.f), FVector2f(X + TextWidth(Text, Size) + 10.f, Y + Size * 1.4f));
	const bool bHovered = Area.IsInside(GetMouse());
	if (bHovered)
	{
		HoveredButton = Button;
		Box(Area.Min.X, Area.Min.Y, Area.GetSize().X, Area.GetSize().Y, KPStyle::Fade(KPStyle::Cyan, 0.25f));
	}
	Label(Text, X, Y, Size, bHovered ? KPStyle::Cyan : KPStyle::White);
}

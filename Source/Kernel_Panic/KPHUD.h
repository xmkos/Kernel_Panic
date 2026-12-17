#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "KPHUD.generated.h"

class UFont;
class UTexture2D;
struct FSlateFontInfo;

// C++ shell of the HUD: drawing helpers in 1080-high design units, sharp text and mouse capture (no Blueprint nodes exist for those).
// The layout, overlays, cards and keys are in /Game/KernelPanic/Blueprints/BP_KPHUD.
UCLASS()
class KERNEL_PANIC_API AKPHUD : public AHUD
{
	GENERATED_BODY()

public:
	AKPHUD();
	int32 NumCards() const { return CardRects.Num(); } // kit / upgrade cards drawn last frame (UI automation)

	UPROPERTY(Transient, BlueprintReadWrite, Category = "Kernel Panic|HUD") TArray<FVector4> CardRects; // x0, y0, x1, y1: kit / upgrade cards in screen pixels, rebuilt every frame they are drawn
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Kernel Panic|HUD") TObjectPtr<UFont> UIFont;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Kernel Panic|HUD") TObjectPtr<UTexture2D> CardFrame;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Kernel Panic|HUD") TObjectPtr<UTexture2D> CardAccent;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Kernel Panic|HUD") TObjectPtr<UTexture2D> CardGlow;

	// All layout is in 1080-high design units; only these primitives touch pixels. Valid only while the HUD draws.
	UFUNCTION(BlueprintPure, Category = "Kernel Panic|HUD") float PixelScale() const; // pixels per design unit, 0 = nothing to draw on
	UFUNCTION(BlueprintPure, Category = "Kernel Panic|HUD") float DesignWidth() const;
	UFUNCTION(BlueprintPure, Category = "Kernel Panic|HUD") float TextWidth(const FString& Text, float Size) const;
	UFUNCTION(BlueprintCallable, Category = "Kernel Panic|HUD") void Box(float X, float Y, float Width, float Height, FLinearColor Color);
	UFUNCTION(BlueprintCallable, Category = "Kernel Panic|HUD") void Line(float X, float Y, float X2, float Y2, FLinearColor Color, float Thickness = 1.f);
	// Align: 0 = X is the left edge, 0.5 = the centre, 1 = the right edge. MaxWidth > 0 shrinks long text to fit.
	UFUNCTION(BlueprintCallable, Category = "Kernel Panic|HUD") void Label(const FString& Text, float X, float Y, float Size, FLinearColor Color, float MaxWidth = 0.f, float Align = 0.f);
	UFUNCTION(BlueprintCallable, Category = "Kernel Panic|HUD") void Picture(UTexture2D* Texture, float X, float Y, float Width, float Height, FLinearColor Color); // a missing texture draws nothing

	// Cursor only while picking a card; otherwise the mouse stays captured for aiming. Does nothing when the state is unchanged.
	UFUNCTION(BlueprintCallable, Category = "Kernel Panic|HUD") void SetCursorVisible(bool bVisible, bool bForce = false);

private:
	FSlateFontInfo FontFor(float Size) const;
	bool bCursorShown = false;
};

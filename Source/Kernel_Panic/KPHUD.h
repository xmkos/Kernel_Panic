#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "KPTypes.h"
#include "KPHUD.generated.h"

class AKPGameMode;
class UFont;
class UTexture2D;
struct FSlateFontInfo;

// Full-screen pages over the game.
UENUM(BlueprintType)
enum class EKPPage : uint8 { None, Start, Lost, Paused, Cards, Won };

// Things the player can click on a page.
UENUM(BlueprintType)
enum class EKPButton : uint8 { None, Resume, NewRun, Quit, MouseSlower, MouseFaster, SoundQuieter, SoundLouder, MusicQuieter, MusicLouder };

/**
 * Draws everything on the screen.
 *  - BP_KPHUD (Blueprint) decides what a key or a click does.
 *  - KPHUD.cpp has the frame and the drawing tools, KPHUDCombat.cpp the fight screen, KPHUDPages.cpp the pages and the cards.
 *
 * All positions are in design units: the screen is always 1080 units high, and ScreenWidth units wide.
 */
UCLASS()
class KERNEL_PANIC_API AKPHUD : public AHUD
{
	GENERATED_BODY()

public:
	AKPHUD();
	virtual void BeginPlay() override;
	virtual void DrawHUD() override;

	UPROPERTY(Transient, BlueprintReadOnly, Category = "Kernel Panic|HUD")
	TObjectPtr<AKPGameMode> Game;

	/** The page that is open now. None = the fight. */
	UPROPERTY(Transient, BlueprintReadOnly, Category = "Kernel Panic|HUD")
	EKPPage Page = EKPPage::None;

	/** False for the first moment of a page, so a click that was meant for the fight does not pick a card. */
	UFUNCTION(BlueprintPure, Category = "Kernel Panic|HUD")
	bool IsPageReady() const { return Now - PageOpenedAt > 0.35; }

	/** The card under the mouse, -1 = none. */
	UPROPERTY(Transient, BlueprintReadOnly, Category = "Kernel Panic|HUD")
	int32 HoveredCard = -1;

	/** The button under the mouse. */
	UPROPERTY(Transient, BlueprintReadOnly, Category = "Kernel Panic|HUD")
	EKPButton HoveredButton = EKPButton::None;

	int32 NumCards() const { return CardRects.Num(); } // cards on the screen now (tests)

	UPROPERTY(EditAnywhere, Category = "Kernel Panic|HUD") TObjectPtr<UFont> UIFont;
	UPROPERTY(EditAnywhere, Category = "Kernel Panic|HUD") TObjectPtr<UTexture2D> CardFrame;
	UPROPERTY(EditAnywhere, Category = "Kernel Panic|HUD") TObjectPtr<UTexture2D> CardAccent;
	UPROPERTY(EditAnywhere, Category = "Kernel Panic|HUD") TObjectPtr<UTexture2D> CardGlow;

private:
	struct FCardText
	{
		FString Name, Description;
		UTexture2D* Icon = nullptr;
		EKPCardKind Kind = EKPCardKind::Ranged;
	};

	// Frame (KPHUD.cpp)
	EKPPage FindPage() const;
	void OpenPage(EKPPage NewPage);
	void SetCursorVisible(bool bVisible, bool bForce = false);
	FVector2f GetMouse() const; // design units, far outside the screen if there is no mouse

	// Drawing tools (KPHUD.cpp). Align: 0 = X is the left edge, 0.5 = the middle, 1 = the right edge. MaxWidth > 0 makes long text smaller.
	void Box(float X, float Y, float Width, float Height, const FLinearColor& Color);
	void Line(float X, float Y, float EndX, float EndY, const FLinearColor& Color, float Thickness = 2.f);
	void Label(const FString& Text, float X, float Y, float Size, const FLinearColor& Color, float MaxWidth = 0.f, float Align = 0.f);
	void Paragraph(const FString& Text, float X, float Y, float Width, float Size, const FLinearColor& Color);
	void Picture(UTexture2D* Texture, float X, float Y, float Width, float Height, const FLinearColor& Color);
	void Bar(float X, float Y, float Width, float Height, float Fill, const FLinearColor& Color, int32 Parts = 1, float Trail = 0.f);
	void Button(EKPButton Button, const FString& Text, float X, float Y, float Size);
	float TextWidth(const FString& Text, float Size) const;
	FSlateFontInfo GetFont(float Size) const;

	// Fight screen (KPHUDCombat.cpp)
	void TrackHealth();
	void DrawFight();
	void DrawHurtEdges();
	void DrawRunInfo();
	void DrawCoreBar();
	void DrawBossBar();
	void DrawHealth();
	void DrawAbilities();
	void DrawAbility(int32 Ability, float X, float Y, float Width);
	void DrawCrosshair();
	void DrawBanner();

	// Pages (KPHUDPages.cpp)
	void DrawPage();
	void DrawStartPage();
	void DrawPausedPage();
	void DrawLostPage();
	void DrawWonPage();
	void DrawCardsPage();
	void DrawSettings(float X, float Y);
	void DrawControls(float X, float Y, float Width);
	float DrawSummary(float X, float Y, float Width); // returns the used width

	// Cards (KPHUDPages.cpp)
	FVector2f DrawCards(int32 Count, float StackY, float Top = 326.f); // returns the left edge and the width of the group
	void DrawCard(int32 Slot, float X, float Y, float Scale, float Reveal);
	void DrawFlatCard(int32 Slot, float X, float Y, float Width, float Height, float Reveal);
	void UpdateHoveredCard();
	FCardText GetCardText(int32 Slot) const;

	double PageOpenedAt = 0.0;
	float PageSlide = 0.f;  // the page comes in from a little below
	float PageLeft = 0.f, PageWidth = 0.f;

	float PixelsPerUnit = 1.f;
	float ScreenWidth = 1920.f;
	double Now = 0.0, LastDrawAt = 0.0;
	float FrameTime = 0.f;
	bool bCursorShown = false;

	TArray<FBox2f> CardRects;      // design units, from the last frame
	float CardHover[3] = {};       // 0..1, grows while the mouse is on the card

	float LastHealth = -1.f, LastCoreHealth = -1.f;
	float TrailHealth = 0.f;       // the white part of the health bar that shrinks slowly after a hit
	float TrailDelay = 0.f;
	float CoreWarningLeft = 0.f;
};

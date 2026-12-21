// The pages over the game: start, pause, cards, lost and won.

#include "KPHUD.h"
#include "KPGameMode.h"
#include "KPHUDStyle.h"
#include "KPSettings.h"

using namespace KPStyle;

namespace
{
	// Size of a card picture in design units
	constexpr float CardWidth = 360.f, CardHeight = 504.f, CardGap = 48.f;
	constexpr float FlatCardHeight = 196.f;

	FLinearColor KindColor(EKPCardKind Kind)
	{
		switch (Kind)
		{
		case EKPCardKind::Ranged: return Cyan;
		case EKPCardKind::Melee: return FLinearColor(0.48f, 0.64f, 0.94f);
		case EKPCardKind::Offense: return FLinearColor(0.95f, 0.49f, 0.22f);
		case EKPCardKind::Defense: return Gold;
		default: return FLinearColor(0.49f, 0.76f, 0.57f);
		}
	}

	const TCHAR* KindName(EKPCardKind Kind)
	{
		const TCHAR* Names[] = { TEXT("RANGED WEAPON"), TEXT("MELEE WEAPON"), TEXT("OFFENSE"), TEXT("DEFENSE"), TEXT("UTILITY") };
		return Names[(int32)Kind];
	}
}

void AKPHUD::DrawPage()
{
	PageLeft = FMath::Clamp(ScreenWidth * 0.1f, Margin, 160.f);
	PageWidth = FMath::Min(740.f, ScreenWidth - PageLeft * 2.f);
	PageSlide = (1.f - Ease((Now - PageOpenedAt) / 0.32f)) * 12.f;

	Box(0.f, 0.f, ScreenWidth, 1080.f, FLinearColor(0.008f, 0.01f, 0.014f, Page == EKPPage::Cards ? 0.86f : 0.93f));
	switch (Page)
	{
	case EKPPage::Start: DrawStartPage(); break;
	case EKPPage::Paused: DrawPausedPage(); break;
	case EKPPage::Cards: DrawCardsPage(); break;
	case EKPPage::Lost: DrawLostPage(); break;
	case EKPPage::Won: DrawWonPage(); break;
	default: break;
	}
}

// ---------------------------------------------------------------- start

void AKPHUD::DrawStartPage()
{
	const bool bSmall = ScreenWidth < SmallScreen;
	Label(TEXT("KERNEL PANIC"), PageLeft, (bSmall ? 40.f : 64.f) + PageSlide, bSmall ? 56.f : 72.f, White, PageWidth);
	Label(TEXT("Viruses are inside this computer. You are its last anti-malware drone."), PageLeft, (bSmall ? 115.f : 156.f) + PageSlide, 21.f, White, PageWidth);

	const TCHAR* Goals[] = { TEXT("Protect the gold core. If it breaks, the run is over."), TEXT("Kill every virus of a wave. Then install one upgrade."), TEXT("Beat the boss of each level: motherboard, graphics card, processor.") };
	for (int32 i = 0; i < 3; ++i)
	{
		const float Y = (bSmall ? 165.f : 205.f) + i * 31.f + PageSlide;
		Label(FString::Printf(TEXT("[%d]"), i + 1), PageLeft, Y, 16.f, Gold);
		Label(Goals[i], PageLeft + 40.f, Y, 17.f, i == 0 ? Gold : White, PageWidth - 40.f);
	}

	const FKPStrain Strain = Game->GetStrain();
	if (Game->Strain > 0) Label(FString::Printf(TEXT("Virus strain of this run:  %s.  %s"), *Strain.Name, *Strain.Desc), PageLeft, (bSmall ? 265.f : 298.f) + PageSlide, 18.f, Cyan, ScreenWidth - PageLeft - Margin);

	// The controls stand left of the two kit cards if there is room. The pause page always has them.
	const float ControlsWidth = FMath::Min(PageWidth, ScreenWidth * 0.5f - CardWidth - CardGap - PageLeft);
	if (!bSmall && ControlsWidth >= 240.f) DrawControls(PageLeft, 350.f + PageSlide, ControlsWidth);

	DrawCards(2, 330.f, 348.f); // the strain text needs the room above
	const float Middle = ScreenWidth * 0.5f;
	const float Y = (bSmall ? 770.f : 862.f) + PageSlide;
	Label(TEXT("Choose your kit to start"), Middle, Y, 27.f, White, ScreenWidth - 2.f * Margin, 0.5f);
	Label(TEXT("Press 1 / 2, or click a card"), Middle, Y + 43.f, 16.f, Muted, ScreenWidth - 2.f * Margin, 0.5f);
	Button(EKPButton::Quit, TEXT("[ Q ]  Quit"), PageLeft, 1010.f, 18.f);
}

void AKPHUD::DrawControls(float X, float Y, float Width)
{
	const TCHAR* Rows[][2] = { { TEXT("W A S D"), TEXT("Move") }, { TEXT("MOUSE"), TEXT("Aim") }, { TEXT("SPACE"), TEXT("Jump") }, { TEXT("LMB"), TEXT("Shoot") },
		{ TEXT("RMB / F"), TEXT("Melee") }, { TEXT("E"), TEXT("Firewall: protects the core") }, { TEXT("1 / 2 / 3"), TEXT("Choose upgrade") }, { TEXT("ESC / P"), TEXT("Pause and settings") } };
	const int32 Columns = Width >= 600.f ? 2 : 1;
	const float ColumnWidth = Width / Columns;
	const float KeyWidth = FMath::Min(110.f, ColumnWidth * 0.42f);
	const int32 RowsPerColumn = UE_ARRAY_COUNT(Rows) / Columns;
	for (int32 i = 0; i < UE_ARRAY_COUNT(Rows); ++i)
	{
		const float RowX = X + i / RowsPerColumn * ColumnWidth;
		const float RowY = Y + i % RowsPerColumn * 30.f;
		Label(Rows[i][0], RowX, RowY, 15.f, White, KeyWidth - 8.f);
		Label(Rows[i][1], RowX + KeyWidth, RowY, 16.f, Muted, ColumnWidth - KeyWidth - 12.f);
	}
}

// ---------------------------------------------------------------- pause

void AKPHUD::DrawPausedPage()
{
	Label(TEXT("Paused"), PageLeft, 120.f + PageSlide, 60.f, White, PageWidth);
	Label(FString::Printf(TEXT("%s   /   wave %d of %d   /   %s"), *Game->GetLevelInfo(Game->GetShownWave()).Name, Game->GetShownWave(), Game->FinalWave, *Clock(Game->GetRunTime())), PageLeft, 205.f + PageSlide, 20.f, Muted, PageWidth);
	if (Game->Strain > 0) Label(FString::Printf(TEXT("Strain:  %s.  %s"), *Game->GetStrain().Name, *Game->GetStrain().Desc), PageLeft, 238.f + PageSlide, 17.f, Cyan, PageWidth);
	DrawControls(PageLeft, 280.f + PageSlide, PageWidth);

	const float SettingsY = (PageWidth >= 600.f ? 435.f : 555.f) + PageSlide;
	DrawSettings(PageLeft, SettingsY);
	Button(EKPButton::Resume, TEXT("[ ENTER ]  Resume"), PageLeft, SettingsY + 170.f, 27.f);
	Button(EKPButton::NewRun, TEXT("[ N ]  Give up and start a new run"), PageLeft, SettingsY + 225.f, 20.f);
	Button(EKPButton::Quit, TEXT("[ Q ]  Quit the game"), PageLeft, SettingsY + 270.f, 20.f);
}

void AKPHUD::DrawSettings(float X, float Y)
{
	struct FRow { const TCHAR* Name; float Value; EKPButton Less, More; };
	const UKPSettings* Settings = UKPSettings::Get();
	const FRow Rows[] = {
		{ TEXT("Mouse speed"), Settings->MouseSpeed, EKPButton::MouseSlower, EKPButton::MouseFaster },
		{ TEXT("Sound"), Settings->SoundVolume, EKPButton::SoundQuieter, EKPButton::SoundLouder },
		{ TEXT("Music"), Settings->MusicVolume, EKPButton::MusicQuieter, EKPButton::MusicLouder } };
	for (const FRow& Row : Rows)
	{
		Label(Row.Name, X, Y, 20.f, White);
		Button(Row.Less, TEXT("  -  "), X + 180.f, Y, 20.f);
		Label(FString::Printf(TEXT("%.0f%%"), Row.Value * 100.f), X + 275.f, Y, 20.f, Cyan, 0.f, 0.5f);
		Button(Row.More, TEXT("  +  "), X + 325.f, Y, 20.f);
		Y += 46.f;
	}
}

// ---------------------------------------------------------------- end of the run

void AKPHUD::DrawLostPage()
{
	const float SecondsLeft = Game->GetRestartTimeLeft();
	Label(TEXT("KERNEL PANIC"), PageLeft, 221.f + PageSlide, 68.f, Red, PageWidth);
	Label(Game->GetFailureReason(), PageLeft, 316.f + PageSlide, 24.f, White, PageWidth);
	Label(TEXT("Run stopped. Crash dump follows."), PageLeft, 363.f + PageSlide, 17.f, Muted, PageWidth);
	const float Width = DrawSummary(PageLeft, 405.f + PageSlide, PageWidth);
	Button(EKPButton::NewRun, TEXT("[ R ]  Restart now"), PageLeft, 680.f + PageSlide, 27.f);
	Label(FString::Printf(TEXT("Automatic reboot in %.1fs"), SecondsLeft), PageLeft, 730.f + PageSlide, 20.f, Red, PageWidth);
	Bar(PageLeft, 768.f + PageSlide, Width, 3.f, SecondsLeft / 10.f, Red);
	Label(TEXT("All upgrades of this run are lost."), PageLeft, 788.f + PageSlide, 16.f, Muted, PageWidth);
}

void AKPHUD::DrawWonPage()
{
	Label(TEXT("SYSTEM CLEAN"), PageLeft, 181.f + PageSlide, 68.f, Cyan, PageWidth);
	Label(TEXT("The Rootkit is gone. Motherboard, graphics card and processor are free of viruses."), PageLeft, 276.f + PageSlide, 22.f, White, PageWidth);
	Label(TEXT("The computer starts again. Its user never noticed. Good drone."), PageLeft, 318.f + PageSlide, 18.f, Muted, PageWidth);
	DrawSummary(PageLeft, 385.f + PageSlide, PageWidth);
	Button(EKPButton::NewRun, TEXT("[ R ]  New run"), PageLeft, 680.f + PageSlide, 27.f);
	Button(EKPButton::Quit, TEXT("[ Q ]  Quit the game"), PageLeft, 735.f + PageSlide, 20.f);
}

float AKPHUD::DrawSummary(float X, float Y, float Width)
{
	const float* Dealt = Game->Stats.DamageDealt;
	const float Ranged = Dealt[(int32)EKPDealt::Ranged], Melee = Dealt[(int32)EKPDealt::Melee];
	float Other = -Ranged - Melee;
	for (const float Damage : Game->Stats.DamageDealt) Other += Damage;

	struct FRow { const TCHAR* Name; FString Value; bool bRecord = false; };
	const FRow Rows[] = {
		{ TEXT("waves reached"), FString::FromInt(Game->Wave), Game->bNewRecordWave },
		{ TEXT("viruses killed"), FString::FromInt(Game->Kills), Game->bNewRecordKills },
		{ TEXT("run time"), Clock(Game->GetRunTime()), Game->bNewRecordTime },
		{ TEXT("upgrades installed"), FString::FromInt(Game->PickedCards.Num()) },
		{ TEXT("best card"), Game->BestCard() },
		{ TEXT("damage / ranged"), FString::Printf(TEXT("%.0f"), Ranged) },
		{ TEXT("damage / melee"), FString::Printf(TEXT("%.0f"), Melee) },
		{ TEXT("damage / other"), FString::Printf(TEXT("%.0f"), Other) } };

	Width = FMath::Min(460.f, Width);
	for (const FRow& Row : Rows)
	{
		Label(Row.Name, X, Y, 17.f, Muted, Width * 0.5f);
		Label(Row.Value, X + Width, Y - 2.f, 22.f, White, 0.f, 1.f);
		if (Row.bRecord) Label(TEXT("NEW RECORD"), X + Width + 16.f, Y + 1.f, 16.f, Gold);
		Y += 32.f;
	}
	return Width;
}

// ---------------------------------------------------------------- cards

void AKPHUD::DrawCardsPage()
{
	const bool bSmall = ScreenWidth < SmallScreen;
	const int32 Count = FMath::Min(3, Game->UpgradeOffer.Num());
	const FVector2f Group = DrawCards(Count, 250.f);
	Label(TEXT("Install a patch"), Group.X, bSmall ? 128.f : 158.f, 44.f, White, Group.Y);
	const FString Cleared = Game->IsBossWave() ? Game->GetLevelInfo(Game->Wave).Name + TEXT(" IS CLEAN - the infection spreads.") : FString::Printf(TEXT("Wave %02d cleared."), Game->Wave);
	Label(Cleared + TEXT("  Install one upgrade."), Group.X, bSmall ? 193.f : 222.f, 20.f, Muted, Group.Y);
	Label(TEXT("[ 1 / 2 / 3 ] or click a card.  Time is frozen until you choose."), Group.X, bSmall ? 262.f + Count * 214.f : 886.f, 18.f, Muted, Group.Y);
}

// The kit cards and the upgrade cards look the same. They stand side by side, or below each other on a small screen.
FVector2f AKPHUD::DrawCards(int32 Count, float StackY, float Top)
{
	const bool bStacked = ScreenWidth < SmallScreen;
	const float SideBySideWidth = Count * CardWidth + (Count - 1) * CardGap;
	const float Scale = FMath::Min(1.f, (ScreenWidth - 2.f * Margin) / SideBySideWidth);
	const float GroupWidth = bStacked ? FMath::Min(650.f, ScreenWidth - 2.f * Margin) : SideBySideWidth * Scale;
	const float Left = (ScreenWidth - GroupWidth) * 0.5f;

	UpdateHoveredCard();
	CardRects.SetNum(Count);
	for (int32 i = 0; i < Count; ++i)
	{
		const FVector2f Corner = bStacked ? FVector2f(Left, StackY + i * (FlatCardHeight + 18.f)) : FVector2f(Left + i * (CardWidth + CardGap) * Scale, Top);
		const FVector2f Size = bStacked ? FVector2f(GroupWidth, FlatCardHeight) : FVector2f(CardWidth, CardHeight) * Scale;
		CardRects[i] = FBox2f(Corner, Corner + Size);

		const float Reveal = Ease((Now - PageOpenedAt - i * 0.055f) / 0.18f); // the cards come in one after the other
		if (bStacked) DrawFlatCard(i, Corner.X, Corner.Y, Size.X, Size.Y, Reveal);
		else DrawCard(i, Corner.X, Corner.Y, Scale, Reveal);
	}
	return FVector2f(Left, GroupWidth);
}

void AKPHUD::UpdateHoveredCard()
{
	const FVector2f Mouse = GetMouse();
	HoveredCard = CardRects.IndexOfByPredicate([&Mouse](const FBox2f& Rect) { return Rect.IsInside(Mouse); });
	for (int32 i = 0; i < 3; ++i)
	{
		const float Change = i == HoveredCard ? FrameTime / 0.14f : -FrameTime / 0.11f;
		CardHover[i] = FMath::Clamp(CardHover[i] + Change, 0.f, 1.f);
	}
}

AKPHUD::FCardText AKPHUD::GetCardText(int32 Slot) const
{
	FCardText Text;
	if (Page == EKPPage::Cards && Game->Cards.IsValidIndex(Game->UpgradeOffer[Slot]))
	{
		const FKPCard& Card = Game->Cards[Game->UpgradeOffer[Slot]];
		Text = { Card.Name, Card.Desc, Card.Icon, Card.Kind };
	}
	else if (Page == EKPPage::Start && Game->Kits.IsValidIndex(Slot))
	{
		const FKPKit& Kit = Game->Kits[Slot];
		const FString StartWeapon = Slot == 0 ? Game->RangedWeapons[Game->StartRangedWeapon].Name : Game->MeleeWeapons[Game->StartMeleeWeapon].Name;
		Text = { Kit.Name, TEXT("Starts with: ") + StartWeapon + TEXT(". ") + Kit.Desc, Kit.Icon, Slot == 0 ? EKPCardKind::Ranged : EKPCardKind::Melee };
	}
	return Text;
}

void AKPHUD::DrawCard(int32 Slot, float X, float Y, float Scale, float Reveal)
{
	const FCardText Text = GetCardText(Slot);
	const FLinearColor Tint = Fade(KindColor(Text.Kind), Reveal);
	const bool bHovered = Slot == HoveredCard;

	// Under the mouse the card grows around its middle and lifts up.
	const float Hover = Ease(CardHover[Slot]);
	const float Size = Scale * (1.f + 0.03f * Hover);
	X -= (Size - Scale) * CardWidth * 0.5f;
	Y -= (Size - Scale) * CardHeight * 0.5f + 10.f * Scale * Hover - (1.f - Reveal) * 18.f;

	const float TextX = X + 32.f * Size, TextWidthMax = 296.f * Size;
	Picture(CardFrame, X, Y, CardWidth * Size, CardHeight * Size, Fade(FLinearColor::White, Reveal));
	Picture(CardAccent, X, Y, CardWidth * Size, CardHeight * Size, Tint);
	Picture(CardGlow, X, Y, CardWidth * Size, CardHeight * Size, Fade(Tint, 0.85f * Hover));
	Label(KindName(Text.Kind), TextX, Y + 35.f * Size, 16.f * Size, Tint, TextWidthMax);
	Picture(Text.Icon, X + 116.f * Size, Y + 88.f * Size, 128.f * Size, 128.f * Size, Tint);
	Label(Text.Name, TextX, Y + 263.f * Size, 28.f * Size, Fade(White, Reveal), TextWidthMax);
	Paragraph(Text.Description, TextX, Y + 318.f * Size, TextWidthMax, 17.f * Size, Fade(White, Reveal));
	Label(FString::Printf(TEXT("[%d]"), Slot + 1), TextX, Y + 445.f * Size, 18.f * Size, Tint);
	Label(bHovered ? TEXT("Click to install") : TEXT("Press to install"), TextX + 50.f * Size, Y + 445.f * Size, 16.f * Size, Fade(Muted, Reveal), TextWidthMax - 50.f * Size);
}

void AKPHUD::DrawFlatCard(int32 Slot, float X, float Y, float Width, float Height, float Reveal)
{
	const FCardText Text = GetCardText(Slot);
	const FLinearColor Tint = Fade(KindColor(Text.Kind), Reveal);
	const bool bHovered = Slot == HoveredCard;

	Y += (1.f - Reveal) * 18.f;
	Box(X, Y, Width, Height, Fade(Ink, Reveal));
	Line(X, Y, X + Width, Y, bHovered ? Tint : Fade(Muted, 0.45f * Reveal));
	if (bHovered) Line(X, Y + Height, X + Width, Y + Height, Tint);
	Label(FString::Printf(TEXT("[ %d ]"), Slot + 1), X + 20.f, Y + 19.f, 23.f, Fade(White, Reveal));
	Picture(Text.Icon, X + 20.f, Y + 58.f, 40.f, 40.f, Tint);
	Label(KindName(Text.Kind), X + 70.f, Y + 70.f, 13.f, Tint);
	Label(Text.Name, X + 20.f, Y + 104.f, 26.f, Fade(White, Reveal), Width - 40.f);
	Paragraph(Text.Description, X + 20.f, Y + 147.f, Width - 40.f, 17.f, Fade(White, Reveal));
}

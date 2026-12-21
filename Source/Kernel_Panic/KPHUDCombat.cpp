// The screen during a fight: health, core, boss, abilities, crosshair and banner.

#include "KPHUD.h"
#include "KPGameMode.h"
#include "KPHUDStyle.h"

using namespace KPStyle;

// Health shown on the screen is the real health. This only moves the pale trail behind it and the core warning.
void AKPHUD::TrackHealth()
{
	const float Health = FMath::Max(0.f, Game->PlayerHealth);
	const bool bFrozen = Page == EKPPage::Paused || Page == EKPPage::Cards;

	if (!Game->HasStarted() || LastHealth < 0.f)
	{
		TrailHealth = Health;
		LastCoreHealth = Game->CoreHealth;
	}
	else if (!bFrozen)
	{
		const bool bNewHit = Health < LastHealth && TrailHealth <= LastHealth;
		if (bNewHit) TrailDelay = 0.14f;
		TrailDelay = FMath::Max(0.f, TrailDelay - FrameTime);
		if (TrailDelay <= 0.f) TrailHealth = FMath::FInterpConstantTo(TrailHealth, Health, FrameTime, Game->PlayerMaxHealth * 1.5f);

		CoreWarningLeft = Game->CoreHealth < LastCoreHealth ? 0.8f : FMath::Max(0.f, CoreWarningLeft - FrameTime);
	}
	TrailHealth = FMath::Max(TrailHealth, Health);
	LastHealth = Health;
	LastCoreHealth = Game->CoreHealth;
}

void AKPHUD::DrawFight()
{
	if (Page != EKPPage::Paused) DrawHurtEdges();
	DrawRunInfo();
	DrawCoreBar();
	DrawBossBar();
	DrawHealth();
	DrawAbilities();
	if (Page != EKPPage::None) return;
	DrawCrosshair();
	DrawBanner();
}

// Red edges after a hit. The middle stays clear for aiming.
void AKPHUD::DrawHurtEdges()
{
	const float Flash = FMath::Clamp((float)(Game->HurtFlashUntil - Now) / 0.15f, 0.f, 1.f) * Game->HurtFlashAlpha;
	if (Flash <= 0.f) return;

	constexpr int32 Steps = 24;
	constexpr float SideStep = 5.f, TopStep = 3.f;
	constexpr float SideWidth = Steps * SideStep;
	const float MiddleWidth = FMath::Max(0.f, ScreenWidth - 2.f * SideWidth);
	for (int32 i = 0; i < Steps; ++i)
	{
		const FLinearColor Color = Fade(Red, Flash * FMath::Square(1.f - (float)i / Steps));
		Box(i * SideStep, 0.f, SideStep, 1080.f, Color);
		Box(ScreenWidth - (i + 1) * SideStep, 0.f, SideStep, 1080.f, Color);
		Box(SideWidth, i * TopStep, MiddleWidth, TopStep, Color);
		Box(SideWidth, 1080.f - (i + 1) * TopStep, MiddleWidth, TopStep, Color);
	}
}

void AKPHUD::DrawRunInfo()
{
	const bool bNarrow = ScreenWidth < NarrowScreen;
	const float Y = bNarrow ? 116.f : 28.f;
	const FString Info = FString::Printf(TEXT("WAVE %d/%d   /   %02d alive   /   %d kills   /   %s"),
		AKPGameMode::WaveInLevel(Game->GetShownWave()), AKPGameMode::WavesPerLevel, Game->EnemiesAlive, Game->Kills, *Clock(Game->GetRunTime()));
	Label(Info, Margin, Y, 16.f, White, ScreenWidth - 2.f * Margin);
	Label(TEXT("ESC / P  pause"), Margin, Y + 25.f, 13.f, Muted);

	if (bNarrow) return;
	const FString Level = FString::Printf(TEXT("%s / LEVEL %02d"), *Game->GetLevelInfo(Game->GetShownWave()).Name, AKPGameMode::LevelOf(Game->GetShownWave()) + 1);
	Label(Level, ScreenWidth - Margin, 28.f, 13.f, Muted, 0.f, 1.f);
	if (Game->Strain > 0) Label(FString::Printf(TEXT("STRAIN / %s"), *Game->GetStrain().Name), ScreenWidth - Margin, 48.f, 13.f, Gold, 0.f, 1.f);
}

void AKPHUD::DrawCoreBar()
{
	const float Width = FMath::Min(320.f, ScreenWidth - 2.f * Margin);
	const float X = (ScreenWidth - Width) * 0.5f;
	const float Health = Fraction(Game->CoreHealth, Game->CoreMaxHealth);
	const bool bAttacked = CoreWarningLeft > 0.f;
	const bool bCritical = Health <= LowHealth;
	const FLinearColor Color = bAttacked || bCritical ? Red : Gold;

	Label(bAttacked ? TEXT("CORE / UNDER ATTACK") : bCritical ? TEXT("CORE / CRITICAL") : TEXT("CORE"), X, 28.f, 16.f, Color);
	Label(FString::Printf(TEXT("%.0f%%"), Health * 100.f), X + Width, 26.f, 20.f, Color, 0.f, 1.f);
	Bar(X, 55.f, Width, 5.f, Health, Color);

	const float Cooldown = Game->GetFirewallCooldown();
	if (Game->IsFirewallUp()) Label(FString::Printf(TEXT("FIREWALL ACTIVE / CORE PROTECTED  %.0fs"), FMath::CeilToFloat(Game->GetFirewallTimeLeft())), X, 70.f, 13.f, Cyan, Width);
	else if (Game->IsLocked(2)) Label(TEXT("FIREWALL LOCKED / SEE [ E ]"), X, 70.f, 13.f, Gold, Width);
	else if (Cooldown > 0.f) Label(FString::Printf(TEXT("FIREWALL / %.1fs"), Cooldown), X, 70.f, 13.f, Muted, Width);
	else Label(TEXT("[ E ] FIREWALL READY"), X, 70.f, 13.f, Muted, Width);
}

void AKPHUD::DrawBossBar()
{
	const AKPEnemy* Boss = Game->GetBoss();
	if (!AKPGameMode::IsEnemyAlive(Boss)) return;

	FString Name = TEXT("CORRUPTED FILE");
	FLinearColor Color(0.1f, 1.f, 0.2f);
	if (Boss->Type == EKPEnemyType::Ransomware)
	{
		Name = TEXT("RANSOMWARE");
		Color = FLinearColor(1.f, 0.8f, 0.f);
	}
	else if (Boss->Type == EKPEnemyType::Rootkit)
	{
		const TCHAR* Phases[] = { TEXT("RESIDENT"), TEXT("FORKED"), TEXT("EXPOSED") };
		Name = FString::Printf(TEXT("ROOTKIT / %s"), Phases[FMath::Clamp(Boss->GetPhase() - 1, 0, 2)]);
		Color = FLinearColor(0.6f, 0.8f, 1.f);
	}

	const float Width = FMath::Min(440.f, ScreenWidth - 2.f * Margin);
	const float X = (ScreenWidth - Width) * 0.5f;
	const float Y = ScreenWidth < NarrowScreen ? 192.f : 112.f;
	Label(Name, X, Y, 18.f, Color, Width * 0.65f);
	Label(FString::Printf(TEXT("%.0f / %.0f"), Boss->GetHealth(), Boss->GetMaxHealth()), X + Width, Y + 2.f, 15.f, White, 0.f, 1.f);
	Bar(X, Y + 30.f, Width, 6.f, Fraction(Boss->GetHealth(), Boss->GetMaxHealth()), Color);
}

void AKPHUD::DrawHealth()
{
	const float Width = FMath::Min(226.f, ScreenWidth - 2.f * Margin);
	const float Health = FMath::Max(0.f, Game->PlayerHealth);
	const float Filled = Fraction(Health, Game->PlayerMaxHealth);
	const FLinearColor Color = Filled <= LowHealth ? Red : Cyan;
	const FString Number = FString::Printf(TEXT("%.0f"), Health);

	Box(18.f, 930.f, Width + 20.f, 112.f, Fade(Ink, 0.48f));
	Label(Number, Margin, 938.f, 42.f, Color);
	Label(FString::Printf(TEXT("/ %.0f HP"), Game->PlayerMaxHealth), 38.f + TextWidth(Number, 42.f), 959.f, 15.f, White);
	Bar(Margin, 993.f, Width, 8.f, Filled, Color, 10, Fraction(TrailHealth, Game->PlayerMaxHealth));

	const bool bHasShield = Game->MaxShield > 0.f;
	const FString ShieldText = bHasShield ? FString::Printf(TEXT("SHIELD  %.0f / %.0f"), FMath::Max(0.f, Game->Shield), Game->MaxShield) : TEXT("SHIELD  /  not installed");
	Label(ShieldText, Margin, 1011.f, 13.f, bHasShield ? Cyan : Muted, Width);
	Bar(Margin, 1034.f, Width, 3.f, Fraction(Game->Shield, Game->MaxShield), Fade(Cyan, 0.65f), 10);

	if (Game->IsOverheated())
	{
		Label(FString::Printf(TEXT("OVERHEATED - find a fan  %.1fs"), Game->OverheatLeft()), Margin, 910.f, 16.f, Red, FMath::Min(360.f, ScreenWidth - 2.f * Margin));
	}
}

// Three boxes next to the health, or above it on a small screen.
void AKPHUD::DrawAbilities()
{
	const float HealthWidth = FMath::Min(226.f, ScreenWidth - 2.f * Margin);
	const float Width = FMath::Min(128.f, (ScreenWidth - 80.f) / 3.f);
	const bool bAbove = ScreenWidth < 112.f + HealthWidth + Width * 3.f;
	const float X = bAbove ? Margin : 60.f + HealthWidth;
	const float Y = bAbove ? 826.f : 956.f;
	for (int32 Ability = 0; Ability < 3; ++Ability) DrawAbility(Ability, X + Ability * (Width + 12.f), Y, Width);
}

void AKPHUD::DrawAbility(int32 Ability, float X, float Y, float Width)
{
	const TCHAR* Keys[] = { TEXT("LMB"), TEXT("RMB / F"), TEXT("E") };
	const FString Names[] = { Game->GetWeaponName(), Game->GetMeleeWeaponName(), TEXT("Firewall") };
	UTexture2D* Icons[] = { Game->GetRangedStats().Icon, Game->GetMeleeStats().Icon, nullptr };

	const bool bLocked = Game->IsLocked(Ability);
	const bool bEmpty = (Ability == 0 && !Game->HasRangedWeapon()) || (Ability == 1 && !Game->HasMeleeWeapon());
	const bool bFirewallUp = Ability == 2 && Game->IsFirewallUp();
	const float Cooldown = Game->GetAbilityCooldown(Ability);
	const float IconX = X + Width - 26.f, IconY = Y - 4.f;

	Box(X - 5.f, Y - 5.f, Width + 10.f, 90.f, Fade(Ink, 0.38f));
	Label(Keys[Ability], X, Y, 14.f, bLocked ? Gold : White, Width - 25.f);
	Label(bEmpty ? TEXT("Empty") : *Names[Ability], X, Y + 24.f, 17.f, bEmpty ? Muted : White, Width);

	FString State = TEXT("Ready");
	FLinearColor StateColor = Cyan;
	if (bLocked)
	{
		State = FString::Printf(TEXT("LOCK %.1fs"), Game->LockTimeLeft(Ability));
		StateColor = Gold;
		Box(IconX + 6.f, IconY + 11.f, 18.f, 14.f, Gold); // a small padlock
		Line(IconX + 10.f, IconY + 11.f, IconX + 10.f, IconY + 4.f, Gold);
		Line(IconX + 10.f, IconY + 4.f, IconX + 20.f, IconY + 4.f, Gold);
		Line(IconX + 20.f, IconY + 4.f, IconX + 20.f, IconY + 11.f, Gold);
	}
	else if (bEmpty)
	{
		State = TEXT("find a driver");
		StateColor = Muted;
	}
	else
	{
		Picture(Icons[Ability], IconX, IconY, 26.f, 26.f, Cyan);
		if (bFirewallUp) State = TEXT("CORE PROTECTED");
		else if (Cooldown > 0.f)
		{
			State = FString::Printf(TEXT("%.1fs"), Cooldown);
			StateColor = Muted;
		}
	}
	Label(State, X, Y + 51.f, 13.f, StateColor, Width);
	Bar(X, Y + 76.f, Width, 3.f, bLocked || bEmpty ? 0.f : Game->GetAbilityReadyFraction(Ability), bLocked ? Gold : Cyan);
}

void AKPHUD::DrawCrosshair()
{
	const float X = ScreenWidth * 0.5f;
	constexpr float Y = 540.f;
	Line(X - 12.f, Y, X - 5.f, Y, Cyan);
	Line(X + 5.f, Y, X + 12.f, Y, Cyan);
	Line(X, Y - 12.f, X, Y - 5.f, Cyan);
	Line(X, Y + 5.f, X, Y + 12.f, Cyan);

	if (Now >= Game->HitMarkerUntil) return;
	const FLinearColor Color = Game->bHitMarkerKill ? Red : White;
	for (const FVector2f& Corner : { FVector2f(-1, -1), FVector2f(1, -1), FVector2f(-1, 1), FVector2f(1, 1) })
	{
		Line(X + Corner.X * 15.f, Y + Corner.Y * 15.f, X + Corner.X * 8.f, Y + Corner.Y * 8.f, Color);
	}
}

void AKPHUD::DrawBanner()
{
	if (Now >= Game->BannerUntil) return;
	const float FadeIn = Ease((Now - Game->BannerStartedAt) / 0.3f);
	const float FadeOut = Ease((Game->BannerUntil - Now) / 0.35f);
	const float Y = (ScreenWidth < NarrowScreen ? 290.f : 216.f) - (1.f - FadeIn) * 18.f - (1.f - FadeOut) * 10.f;
	Label(Game->Banner, ScreenWidth * 0.5f, Y, 27.f, Fade(White, FMath::Min(FadeIn, FadeOut)), FMath::Min(680.f, ScreenWidth - 2.f * Margin), 0.5f);
}

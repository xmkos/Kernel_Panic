// Feedback helpers of the game mode: sound, effects, camera shake and hit-stop.

#include "KPGameMode.h"
#include "KPFx.h"
#include "KPSettings.h"
#include "Camera/CameraComponent.h"
#include "Components/AudioComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/SpringArmComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/App.h"

namespace
{
	constexpr float ShakeFade = 1.5f;          // trauma per second
	constexpr float KickFade = 14.f;           // how fast the camera jump ends
	constexpr float MaxKick = 40.f;            // cm
	constexpr float KillZoomDegrees = 3.f;     // the view widens for a moment after a kill
	constexpr float KillZoomTime = 0.15f;
	constexpr float BigHit = 15.f;             // damage that shakes at once
	constexpr float SmallHitInterval = 0.25f;  // seconds between shakes of small hits
	constexpr float LowHealth = 0.3f;          // heartbeat below this part of the health
	constexpr float SphereMeshRadius = 50.f;   // cm
	constexpr float CylinderMeshSize = 100.f;  // cm

	// A slow wave plus a fast one, so the shake does not look like a swing.
	float ShakeNoise(float Time, float Speed, float Phase)
	{
		return 0.65f * FMath::Sin(Time * Speed + Phase) + 0.35f * FMath::Sin(Time * Speed * 2.9f + Phase * 1.7f);
	}

	float RealFrameTime() { return FMath::Min((float)FApp::GetDeltaTime(), 0.1f); }
}

// ---------------------------------------------------------------- every frame

void AKPGameMode::TickFeedback(APawn* Player)
{
	if (CoreMaterial && CoreFlashUntil > 0.0 && RealNow() >= CoreFlashUntil)
	{
		CoreMaterial->SetVectorParameterValue(TEXT("Flash"), FLinearColor::Black);
		CoreFlashUntil = 0.0;
	}
	UpdateShake(Player);
	UpdateHeroHover(Player);
	if (!bRunLost && !bRunWon) UpdateHeartbeat();
}

void AKPGameMode::UpdateShake(APawn* Player)
{
	USpringArmComponent* Arm = Player->FindComponentByClass<USpringArmComponent>();
	if (!Arm) return;

	const float Seconds = RealFrameTime();
	Trauma = FMath::Max(0.f, Trauma - ShakeFade * Seconds);
	ShakeTime += Seconds * 30.f;
	CameraKick = CameraKick.GetClampedToMaxSize(MaxKick) * FMath::Exp(-KickFade * Seconds);

	const float Strength = Trauma * Trauma; // small hits nearly do not move the camera, big ones do
	const FVector Sway(10.f * ShakeNoise(ShakeTime, 0.6f, 2.f), 40.f * ShakeNoise(ShakeTime, 1.7f, 0.f), 28.f * ShakeNoise(ShakeTime, 2.3f, 1.1f));
	Arm->SocketOffset = BaseSocketOffset + Sway * Strength + Arm->GetTargetRotation().UnrotateVector(CameraKick);

	if (UCameraComponent* Camera = Player->FindComponentByClass<UCameraComponent>())
	{
		Camera->SetRelativeRotation(FRotator(2.5f * ShakeNoise(ShakeTime, 1.9f, 4.f), 0.f, 4.f * ShakeNoise(ShakeTime, 1.3f, 2.2f)) * Strength);
		const float ZoomLeft = 1.f - FMath::Min(1.f, (float)(RealNow() - LastKillAt) / KillZoomTime);
		Camera->SetFieldOfView(FieldOfView + KillZoomDegrees * FMath::Square(ZoomLeft));
	}
}

// The drone floats up and down and leans into its movement. Only the look; the collision does not move.
void AKPGameMode::UpdateHeroHover(APawn* Player)
{
	if (!HeroBody) return;
	const FVector Speed = Player->GetActorRotation().UnrotateVector(Player->GetVelocity());
	HeroBody->SetRelativeLocation(FVector(0.f, 0.f, 8.f * FMath::Sin(RealNow() * 3.0)));
	HeroBody->SetRelativeRotation(FRotator(-0.02f * Speed.X, 0.f, 0.02f * Speed.Y));
}

// Low health: two quick camera pulses, then a pause.
void AKPGameMode::UpdateHeartbeat()
{
	if (PlayerHealth >= PlayerMaxHealth * LowHealth || RealNow() < NextHeartbeatAt) return;
	const bool bSecondBeat = HeartbeatCount++ % 2 == 1;
	AddCameraShake(bSecondBeat ? 0.14f : 0.2f);
	NextHeartbeatAt = RealNow() + (bSecondBeat ? 0.8 : 0.22);
}

void AKPGameMode::UpdateHitStop(double Now)
{
	if (HitStopUntil <= 0.0 || Now < HitStopUntil || bRunLost) return;
	UGameplayStatics::SetGlobalTimeDilation(this, 1.f);
	HitStopUntil = 0.0;
}

// ---------------------------------------------------------------- nodes for the rules

void AKPGameMode::PlaySfx(EKPSfx Sound, float Volume, float Pitch)
{
	if (!Sounds.IsValidIndex((int32)Sound)) return;
	const bool bWeaponSound = Sound <= EKPSfx::BoltFire || Sound == EKPSfx::Scatter || Sound == EKPSfx::Lance;
	if (Pitch <= 0.f) Pitch = bWeaponSound ? FMath::FRandRange(0.96f, 1.04f) : 1.f;
	UGameplayStatics::PlaySound2D(this, Sounds[(int32)Sound], Volume * UKPSettings::Get()->SoundVolume, Pitch);
}

void AKPGameMode::PlayMusic(USoundBase* Track)
{
	if (Music && Music->Sound == Track) return;
	if (Music) Music->FadeOut(1.5f, 0.f);
	Music = Track ? UGameplayStatics::CreateSound2D(this, Track) : nullptr;
	if (!Music) return;
	Music->bIsUISound = true; // plays on while the game is paused
	Music->FadeIn(1.5f);
}

// Every frame, so the volume in the pause menu works at once.
void AKPGameMode::UpdateMusicVolume()
{
	if (Music) Music->SetVolumeMultiplier(FMath::Max(0.001f, UKPSettings::Get()->MusicVolume)); // 0 would stop the track
}

void AKPGameMode::PlayDenied()
{
	if (RealNow() - LastDeniedAt < 0.4) return;
	LastDeniedAt = RealNow();
	PlaySfx(EKPSfx::Lock, 0.3f);
}

void AKPGameMode::ShowBanner(const FString& Text, double Seconds)
{
	Banner = Text;
	BannerStartedAt = RealNow();
	BannerUntil = BannerStartedAt + Seconds;
}

void AKPGameMode::HitStop(double Seconds, float Speed)
{
	if (bRunLost || Seconds <= 0.0) return; // the slow motion of a lost run must stay
	UGameplayStatics::SetGlobalTimeDilation(this, Speed);
	HitStopUntil = FMath::Max(HitStopUntil, RealNow() + Seconds);
}

void AKPGameMode::AddCameraShake(float Amount, const FVector& Kick)
{
	Trauma = FMath::Clamp(Trauma + Amount, 0.f, 1.f);
	CameraKick += Kick * (Amount * MaxKick);
}

void AKPGameMode::ShowPlayerHurt(float Amount, const FVector& From)
{
	const double Now = RealNow();
	LastHurtTime = Now;
	HurtFlashUntil = Now + 0.15;
	if (Now - LastHurtSoundAt > 0.3)
	{
		PlaySfx(EKPSfx::PlayerHurt, 0.7f);
		LastHurtSoundAt = Now;
	}

	// Touching an enemy hurts a little in every frame: collect it and shake only now and then.
	HurtSinceShake += Amount;
	if (Amount < BigHit && Now - LastHurtShakeAt < SmallHitInterval) return;

	const APawn* Hero = GetHero();
	const FVector AwayFromHit = Hero && !From.IsZero() ? (Hero->GetActorLocation() - From).GetSafeNormal2D() : FVector::ZeroVector;
	AddCameraShake(FMath::Min(0.12f + HurtSinceShake * 0.02f, 0.7f), AwayFromHit);
	HurtFlashAlpha = FMath::Min(0.3f + HurtSinceShake * 0.02f, 0.7f);
	if (Amount >= BigHit) HitStop(0.06);
	HurtSinceShake = 0.f;
	LastHurtShakeAt = Now;
}

void AKPGameMode::ShowCoreHurt()
{
	if (RealNow() - LastCoreSoundAt > 0.5)
	{
		PlaySfx(EKPSfx::CoreHit, 0.6f);
		LastCoreSoundAt = RealNow();
	}
	if (!CoreMaterial) return;
	CoreMaterial->SetVectorParameterValue(TEXT("Flash"), FLinearColor(3.f, 0.2f, 0.2f));
	CoreFlashUntil = RealNow() + 0.1;
}

void AKPGameMode::ShowKill(AKPEnemy* Enemy)
{
	// Kills within half a second of each other climb in pitch.
	KillStreak = RealNow() - LastKillAt < 0.5 ? KillStreak + 1 : 0;
	LastKillAt = RealNow();
	PlaySfx(EKPSfx::Kill, 0.7f, KillStreak > 0 ? 1.f + 0.06f * FMath::Min(KillStreak, 6) : 0.f);

	// A white flash, then a ring in the color of the enemy.
	const float Radius = Enemy->GetBodyRadius();
	const FVector At = Enemy->GetAimPoint();
	const FLinearColor Color = Enemy->GetColor() * 4.f;
	SpawnSphere(At, Radius * 0.4f, Radius * 1.6f, FLinearColor(6.f, 6.f, 6.f), 1.f, 0.1f);
	if (Enemy->IsBossType()) SpawnBurst(At, Radius * 0.8f, Radius * 2.4f, Color, 0.3f);
	else SpawnSphere(At, Radius * 0.8f, Radius * 2.4f, Color, 0.8f, 0.3f);

	// A bigger enemy freezes the game a little longer.
	const FKPEnemyStats& Row = EnemyStats[(int32)Enemy->Type];
	HitStop(Row.KillHitStop);
	AddCameraShake(Row.KillTrauma);
}

void AKPGameMode::ShowFirewall()
{
	const FVector DomeScale(FirewallRadius / SphereMeshRadius);
	SpawnFx(true, Core->GetActorLocation(), FRotator::ZeroRotator, DomeScale, DomeScale, FLinearColor(0.1f, 1.2f, 2.f), FirewallDuration, 0.25f, true);
	ShowBanner(TEXT("FIREWALL UP - core protected, heal near it"), 2.0);
	PlaySfx(EKPSfx::Firewall);
	AddCameraShake(0.5f);
}

void AKPGameMode::ShowShot(const FKPRanged& WeaponStats)
{
	// Beams
	if (WeaponStats.BeamStyle == EKPBeamStyle::Lightning)
	{
		for (const FVector& End : Shot.BeamEnds) DrawLightning(Shot.Muzzle, End, WeaponStats);
		for (const FVector& End : Shot.LightningEnds) DrawLightning(Shot.FirstHitAt, End, WeaponStats);
	}
	else
	{
		for (const FVector& End : Shot.BeamEnds)
		{
			SpawnBeam(Shot.Muzzle, End, WeaponStats.BeamWidth, WeaponStats.BeamWidth * 0.2f, WeaponStats.BeamColor, WeaponStats.BeamOpacity, WeaponStats.BeamLife);
			if (WeaponStats.BeamStyle == EKPBeamStyle::Heavy) SpawnBeam(Shot.Muzzle, End, 22.f, 11.f, FLinearColor(0.6f, 1.5f, 1.8f), 0.25f, WeaponStats.BeamLife); // soft glow around it
		}
	}

	// Muzzle flash
	const FKPImp& Muzzle = WeaponStats.Muzzle;
	SpawnSphere(Shot.Muzzle, Muzzle.StartRadius, Muzzle.EndRadius, Muzzle.Color, Muzzle.Opacity, Muzzle.Life);
	if (WeaponStats.BeamStyle == EKPBeamStyle::Heavy)
	{
		const FVector Side = Shot.Shooter->GetActorRightVector() * 18.f;
		SpawnBeam(Shot.Muzzle - Side, Shot.Muzzle + Side, 4.f, 0.8f, WeaponStats.BeamColor, 0.8f, 0.1f);
	}

	const bool bMiddleOfBurst = BurstShot == 1;
	if (!bMiddleOfBurst) ShowImpacts(WeaponStats.Attack, Shot.Contacts);

	// One shake per trigger pull: a later burst shot only adds what is missing.
	const int32 Outcome = Shot.Hits == 0 ? 0 : Shot.bKilled ? 2 : 1;
	ShakeFor(WeaponStats.Attack, Outcome, Shot.Direction * -WeaponStats.CameraKick, BurstTrauma);
	if (WeaponStats.BurstShots > 1) BurstTrauma = FMath::Max(BurstTrauma, (float)WeaponStats.Attack.Trauma[Outcome]);

	if (Shot.Hits > 0)
	{
		if (!bBurstHit) RecordStat(EKPStat::ShotHits);
		bBurstHit = WeaponStats.BurstShots > 1;
		MarkHit(Shot.bKilled, 0.12);
		if (Shot.bWounded) PlaySfx(EKPSfx::Hit, 0.6f);
	}
	if (Shot.bAssisted) RecordStat(EKPStat::AssistedShots);
}

void AKPGameMode::ShowSwing(APawn* Player, float Reach, int32 Step)
{
	const FKPMelee WeaponStats = GetMeleeStats();
	const bool bFinisher = Step == 3;
	const FKPMelee& Look = bFinisher ? ComboFinisher : WeaponStats;
	const FVector At = Player->GetActorLocation();
	const FVector Forward = Player->GetActorForwardVector().GetSafeNormal2D();
	const float Yaw = Forward.Rotation().Yaw;

	if (WeaponStats.Style == EKPMeleeStyle::Slam)
	{
		const FVector Floor = At - FVector(0.f, 0.f, Player->GetSimpleCollisionHalfHeight());
		SpawnRibbon(Floor + FVector(0.f, 0.f, 5.f), FRotator::ZeroRotator, Reach, 360.f, Look.ArcColor);
		SpawnSphere(Floor + FVector(0.f, 0.f, 12.f), 12.f, 42.f, FLinearColor(3.5f, 4.5f, 5.f), 0.8f, 0.14f);
	}
	else if (bFinisher) // from top to bottom; two ribbons, so it shows from both sides
	{
		SpawnRibbon(At, FRotator(0.f, Yaw, 90.f), Reach, 120.f, Look.ArcColor);
		SpawnRibbon(At, FRotator(0.f, Yaw, -90.f), Reach, 120.f, Look.ArcColor);
	}
	else if (Step > 0) // short cut from the left or from the right
	{
		const float Side = Step == 1 ? -1.f : 1.f;
		const FVector SideOffset = Player->GetActorRightVector() * (Side * Reach * 0.12f);
		SpawnRibbon(At + SideOffset - FVector(0.f, 0.f, 20.f), FRotator(0.f, Yaw - Side * 25.f, 0.f), Reach * 0.8f, 55.f, Look.ArcColor);
	}
	else
	{
		SpawnRibbon(At - FVector(0.f, 0.f, 30.f), FRotator(0.f, Yaw, 0.f), Reach, WeaponStats.Arc, Look.ArcColor);
	}

	ShowImpacts(Look.Attack, Strike.Contacts);
	ShakeFor(Look.Attack, Strike.Outcome(), Forward * (Strike.Hits > 0 ? 1.f : 0.5f));
	if (Strike.Hits > 0)
	{
		MarkHit(Strike.bKilled, 0.15);
		if (!Strike.bKilled) PlaySfx(EKPSfx::Hit);
	}
	PlaySfx(EKPSfx::Melee);
}

// ---------------------------------------------------------------- parts of an attack effect

// A few impact spheres: kills first, then the nearest hits.
void AKPGameMode::ShowImpacts(const FKPAtk& Attack, TArray<FKPContact> Contacts)
{
	Contacts.Sort([](const FKPContact& A, const FKPContact& B) { return A.bKill != B.bKill ? A.bKill : A.Key < B.Key; });
	for (int32 i = 0; i < FMath::Min(Attack.MaxSpheres, Contacts.Num()); ++i)
	{
		const FKPImp& Impact = Contacts[i].bKill ? Attack.Kill : Attack.Hit;
		const float Opacity = Contacts[i].bWall ? Impact.Opacity * 0.5f : Impact.Opacity;
		SpawnSphere(Contacts[i].At, Impact.StartRadius, Impact.EndRadius, Impact.Color, Opacity, Impact.Life);
	}
}

// Outcome: 0 = miss, 1 = hit, 2 = kill.
void AKPGameMode::ShakeFor(const FKPAtk& Attack, int32 Outcome, const FVector& Kick, float AlreadyShaken)
{
	AddCameraShake(FMath::Max(0.f, (float)Attack.Trauma[Outcome] - AlreadyShaken), Kick);
	HitStop(Attack.HitStop[Outcome]);
}

// Two beams with a random bend between them.
void AKPGameMode::DrawLightning(const FVector& From, const FVector& To, const FKPRanged& WeaponStats)
{
	const float Length = FVector::Dist(From, To);
	if (Length < 1.f) return;

	FVector Side = FVector::CrossProduct(To - From, FVector::UpVector).GetSafeNormal();
	if (Side.IsNearlyZero()) Side = FVector::ForwardVector; // straight up or down
	const float Bend = FMath::FRandRange(FMath::Min(12.f, 0.08f * Length), FMath::Min(28.f, 0.16f * Length));
	const FVector Middle = (From + To) * 0.5f + Side * (FMath::RandBool() ? Bend : -Bend);

	SpawnBeam(From, Middle, WeaponStats.BeamWidth, WeaponStats.BeamWidth * 0.2f, WeaponStats.BeamColor, WeaponStats.BeamOpacity, WeaponStats.BeamLife);
	SpawnBeam(Middle, To, WeaponStats.BeamWidth, WeaponStats.BeamWidth * 0.2f, WeaponStats.BeamColor, WeaponStats.BeamOpacity, WeaponStats.BeamLife);
}

void AKPGameMode::SpawnRibbon(const FVector& At, const FRotator& Rotation, float Radius, float ArcDegrees, const FLinearColor& Color)
{
	AKPFx* Ribbon = SpawnFx(false, At, FRotator::ZeroRotator, FVector::OneVector, FVector::OneVector, Color, 0.22f, 1.f, false);
	if (Ribbon) Ribbon->PlayArc(At, Rotation, Radius, ArcDegrees, Color);
}

// ---------------------------------------------------------------- basic shapes

AKPFx* AKPGameMode::SpawnFx(bool bSphere, const FVector& At, const FRotator& Rotation, const FVector& StartScale, const FVector& EndScale, const FLinearColor& Color, float Life, float Opacity, bool bDome)
{
	AKPFx* Fx = nullptr;
	if (bDome)
	{
		Fx = GetWorld()->SpawnActor<AKPFx>(FxClass, At, Rotation);
	}
	else if (FxPool.Num() < MaxFx)
	{
		Fx = GetWorld()->SpawnActor<AKPFx>(FxClass, At, Rotation);
		if (Fx) FxPool.Add(Fx);
	}
	else
	{
		// A free effect first, so a long warning on the floor is not taken away in the middle of a fight.
		for (int32 i = 0; i < MaxFx && !Fx; ++i)
		{
			AKPFx* Next = FxPool[(NextFx + i) % MaxFx];
			if (IsValid(Next) && !Next->IsActorTickEnabled()) Fx = Next;
		}
		if (!Fx) Fx = FxPool[NextFx % MaxFx];
		++NextFx;
	}
	if (IsValid(Fx)) Fx->Play(bSphere, At, Rotation, StartScale, EndScale, Color, Life, Opacity, bDome);
	return Fx;
}

AKPFx* AKPGameMode::SpawnSphere(const FVector& At, float StartRadius, float EndRadius, const FLinearColor& Color, float Opacity, float Life)
{
	return SpawnFx(true, At, FRotator::ZeroRotator, FVector(StartRadius / SphereMeshRadius), FVector(EndRadius / SphereMeshRadius), Color, Life, Opacity, false);
}

AKPFx* AKPGameMode::SpawnBeam(const FVector& From, const FVector& To, float StartWidth, float EndWidth, const FLinearColor& Color, float Opacity, float Life)
{
	const float Length = FVector::Dist(From, To);
	if (Length < 1.f) return nullptr;
	const FRotator AlongBeam = FRotationMatrix::MakeFromZ(To - From).Rotator();
	const FVector StartScale(StartWidth / CylinderMeshSize, StartWidth / CylinderMeshSize, Length / CylinderMeshSize);
	const FVector EndScale(EndWidth / CylinderMeshSize, EndWidth / CylinderMeshSize, Length / CylinderMeshSize);
	return SpawnFx(false, (From + To) * 0.5f, AlongBeam, StartScale, EndScale, Color, Life, Opacity, false);
}

// A thin bright beam. Wide ones also get a soft glow around them.
void AKPGameMode::SpawnGlowBeam(const FVector& From, const FVector& To, float Width, const FLinearColor& Color, float Life)
{
	if (Width >= 7.f)
	{
		SpawnBeam(From, To, Width, Width * 0.5f, Color * 0.3f, 0.25f, Life);
		Width *= 0.32f;
	}
	SpawnBeam(From, To, Width, Width * 0.2f, Color, 1.f, Life);
}

void AKPGameMode::SpawnBurst(const FVector& At, float StartRadius, float EndRadius, const FLinearColor& Color, float Life)
{
	SpawnSphere(At, StartRadius, EndRadius, Color, 0.8f, Life);
	if (EndRadius < SphereMeshRadius) return;
	for (int32 i = 0; i < 6; ++i)
	{
		const FVector Direction = FRotator(i % 2 ? 25.f : -15.f, i * 60.f, 0.f).Vector();
		SpawnGlowBeam(At + Direction * StartRadius, At + Direction * EndRadius * 1.2f, 3.f, Color, Life * 0.7f);
	}
}

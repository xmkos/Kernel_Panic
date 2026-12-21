// Combat helpers of the game mode: aiming, finding enemies, melee and dash.

#include "KPGameMode.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"

namespace
{
	constexpr float BurstDelay = 0.07f;      // seconds between the shots of one burst
	constexpr float LightningRange = 500.f;  // cm from the first enemy hit
	constexpr float AssistRange = 6000.f;    // cm, no aim assist beyond this
	constexpr float ComboResetTime = 1.2f;   // seconds without a swing
	constexpr float MaxHeightGap = 200.f;    // cm, melee does not reach other floors
	constexpr float DashTime = 0.18f;        // seconds
	constexpr float DashGraceTime = 0.25f;   // seconds without damage
	constexpr float DashHitWidth = 110.f;    // cm left and right of the line
	constexpr float DashTrailPart = 233.33f; // cm, the trail appears in parts of this length

	const FCollisionObjectQueryParams WallsAndFloor(ECC_WorldStatic);
}

// ---------------------------------------------------------------- finding enemies

TArray<AKPEnemy*> AKPGameMode::FindEnemiesNear(const FVector& Center, float Radius) const
{
	TArray<AKPEnemy*> Found;
	for (TActorIterator<AKPEnemy> It(GetWorld()); It; ++It)
	{
		if (!It->IsDead() && FVector::Dist2D(It->GetActorLocation(), Center) <= Radius) Found.Add(*It);
	}
	return Found;
}

TArray<AKPEnemy*> AKPGameMode::FindEnemiesInSwing(APawn* Player, float Reach, float ArcDegrees) const
{
	TArray<AKPEnemy*> Found;
	const FVector Forward = Player->GetActorForwardVector().GetSafeNormal2D();
	const float MinCosine = FMath::Cos(FMath::DegreesToRadians(ArcDegrees * 0.5f)) - 0.001f; // a full circle must also hit straight behind

	for (TActorIterator<AKPEnemy> It(GetWorld()); It; ++It)
	{
		const FVector ToEnemy = It->GetActorLocation() - Player->GetActorLocation();
		const bool bInReach = ToEnemy.Size2D() <= Reach + It->GetSimpleCollisionRadius() && FMath::Abs(ToEnemy.Z) <= MaxHeightGap;
		const bool bInArc = FVector::DotProduct(ToEnemy.GetSafeNormal2D(), Forward) >= MinCosine;
		if (!It->IsDead() && bInReach && bInArc) Found.Add(*It);
	}
	return Found;
}

// The visible enemy closest to the crosshair, inside a cone that grows with AimAssist.
// The camera is behind the player, so enemies between the camera and the player do not count.
AKPEnemy* AKPGameMode::FindAssistTarget(const FVector& CameraAt, const FVector& LookDirection, float MinDistance) const
{
	const float ConeDegrees = AimAssist * MaxAssistDegrees;
	if (ConeDegrees <= 0.f) return nullptr;

	AKPEnemy* Best = nullptr;
	float BestCosine = FMath::Cos(FMath::DegreesToRadians(ConeDegrees));
	for (TActorIterator<AKPEnemy> It(GetWorld()); It; ++It)
	{
		const FVector ToEnemy = It->GetAimPoint() - CameraAt;
		const float Cosine = FVector::DotProduct(ToEnemy.GetSafeNormal(), LookDirection);
		if (It->IsDead() || ToEnemy.Size() > AssistRange || Cosine <= BestCosine || FVector::DotProduct(ToEnemy, LookDirection) <= MinDistance) continue;

		FHitResult Wall;
		const bool bBehindWall = GetWorld()->LineTraceSingleByObjectType(Wall, CameraAt, It->GetAimPoint(), WallsAndFloor);
		if (bBehindWall) continue;

		Best = *It;
		BestCosine = Cosine;
	}
	return Best;
}

// ---------------------------------------------------------------- damage

bool AKPGameMode::ApplyEnemyDamage(AKPEnemy* Enemy, float Damage, AController* Attacker, AActor* Causer, EKPDealt Source)
{
	if (!IsEnemyAlive(Enemy)) return false;
	const float HealthBefore = Enemy->GetHealth();
	UGameplayStatics::ApplyDamage(Enemy, Damage, Attacker, Causer, nullptr);
	Stats.DamageDealt[(int32)Source] += HealthBefore - FMath::Max(0.f, Enemy->GetHealth());
	return Enemy->IsDead();
}

void AKPGameMode::MarkHit(bool bKill, double Seconds)
{
	HitMarkerUntil = RealNow() + Seconds;
	bHitMarkerKill = bKill;
}

void AKPGameMode::UnlockAllAbilities()
{
	for (double& Until : LockedUntil) Until = 0.0;
}

// ---------------------------------------------------------------- shooting

void AKPGameMode::AimShot(APlayerController* Shooter, bool bBurstShot)
{
	if (!bBurstShot)
	{
		RecordStat(EKPStat::ShotsFired); // one per trigger pull
		BurstShot = 0;
		BurstTrauma = 0.f;
		bBurstHit = false;
	}

	APawn* Player = Shooter->GetPawn();
	Shot = FKPShot();
	Shot.Controller = Shooter;
	Shot.Shooter = Player;

	// The shot leaves from the right shoulder.
	Shot.Muzzle = Player->GetActorLocation() + Player->GetActorRightVector() * 35.f + Player->GetActorForwardVector() * 40.f + FVector(0.f, 0.f, 50.f);

	// What is under the crosshair? The search starts next to the muzzle: things behind the player are no target.
	FVector CameraAt;
	FRotator Look;
	Shooter->GetPlayerViewPoint(CameraAt, Look);
	const float ToMuzzle = FMath::Max(0.f, FVector::DotProduct(Shot.Muzzle - CameraAt, Look.Vector()));
	FVector AimPoint = CameraAt + Look.Vector() * 10000.f;
	FHitResult Seen;
	const FCollisionQueryParams IgnorePlayer(TEXT("KPShot"), false, Player);
	if (GetWorld()->LineTraceSingleByChannel(Seen, CameraAt + Look.Vector() * ToMuzzle, AimPoint, ECC_Visibility, IgnorePlayer)) AimPoint = Seen.ImpactPoint;

	// An enemy close to the crosshair pulls the shot to its middle.
	Shot.AssistTarget = FindAssistTarget(CameraAt, Look.Vector(), ToMuzzle);
	if (Shot.AssistTarget) AimPoint = Shot.AssistTarget->GetAimPoint();

	Shot.Direction = (AimPoint - Shot.Muzzle).GetSafeNormal();
	if (FVector::DotProduct(Shot.Direction, Look.Vector()) <= 0.f) Shot.Direction = Look.Vector(); // a wall right at the muzzle
}

// Walls stop a thin line. Enemies are hit by a thick tube around it, so a near miss on a small fast enemy still counts.
void AKPGameMode::FireRay(const FKPRanged& WeaponStats)
{
	const FVector Direction = WeaponStats.Spread > 0.f ? FMath::VRandCone(Shot.Direction, FMath::DegreesToRadians(WeaponStats.Spread)) : Shot.Direction;
	const float TubeRadius = ShotRadius * WeaponStats.Thickness;
	const int32 MaxHits = WeaponStats.MaxHits > 0 ? WeaponStats.MaxHits : Pierce + 1;

	FHitResult Wall;
	const bool bHitWall = GetWorld()->LineTraceSingleByObjectType(Wall, Shot.Muzzle, Shot.Muzzle + Direction * WeaponStats.Range, WallsAndFloor,
		FCollisionQueryParams(TEXT("KPShot"), false, Shot.Shooter));
	float Length = bHitWall ? Wall.Distance : WeaponStats.Range;

	TArray<TPair<float, AKPEnemy*>> OnLine; // distance, enemy
	for (TActorIterator<AKPEnemy> It(GetWorld()); It; ++It)
	{
		const FVector Center = It->GetAimPoint();
		const float Distance = FVector::DotProduct(Center - Shot.Muzzle, Direction);
		const float SideGap = FVector::Dist(Center, Shot.Muzzle + Direction * Distance);
		if (!It->IsDead() && Distance >= 0.f && Distance <= Length && SideGap <= TubeRadius + It->GetBodyRadius()) OnLine.Add({ Distance, *It });
	}
	OnLine.Sort([](const TPair<float, AKPEnemy*>& A, const TPair<float, AKPEnemy*>& B) { return A.Key < B.Key; });

	int32 HitsOfThisRay = 0;
	for (const TPair<float, AKPEnemy*>& Target : OnLine)
	{
		if (HitsOfThisRay == MaxHits) break;
		if (!IsEnemyAlive(Target.Value)) continue; // a chain explosion of this shot was faster

		const bool bCritical = FMath::FRand() < CritChance;
		AddShotHit(Target.Value, Shot.Muzzle + Direction * Target.Key, Target.Key, ShotDamage * WeaponStats.Damage * (bCritical ? 2.f : 1.f));
		if (++HitsOfThisRay == MaxHits) Length = Target.Key; // the beam ends in the last enemy
	}

	if (bHitWall && HitsOfThisRay < MaxHits)
	{
		FKPContact Contact;
		Contact.At = Wall.ImpactPoint + Wall.ImpactNormal * 3.f;
		Contact.Key = Length;
		Contact.bWall = true;
		Shot.Contacts.Add(Contact);
	}
	Shot.BeamEnds.Add(Shot.Muzzle + Direction * Length);
}

void AKPGameMode::AddShotHit(AKPEnemy* Enemy, const FVector& At, float Distance, float Damage)
{
	if (!Shot.FirstEnemyHit)
	{
		Shot.FirstEnemyHit = Enemy;
		Shot.FirstHitAt = Enemy->GetAimPoint();
	}
	if (Enemy == Shot.AssistTarget) Shot.bAssisted = true;

	DealEnemyDamage(Enemy, Damage, Shot.Controller, Shot.Shooter, EKPDealt::Ranged);

	const bool bKilled = !IsEnemyAlive(Enemy);
	(bKilled ? Shot.bKilled : Shot.bWounded) = true;
	++Shot.Hits;

	FKPContact Contact;
	Contact.At = At;
	Contact.Key = Distance;
	Contact.bKill = bKilled;
	Shot.Contacts.Add(Contact);
}

void AKPGameMode::JumpLightning(const FKPRanged& WeaponStats)
{
	if (!Shot.FirstEnemyHit) return;

	// All targets are chosen before any damage, so a chain explosion does not change them.
	const FVector Start = Shot.FirstHitAt;
	TArray<AKPEnemy*> Near = FindEnemiesNear(Start, LightningRange);
	Near.Remove(Shot.FirstEnemyHit);
	Near.Sort([&Start](const AKPEnemy& A, const AKPEnemy& B) { return FVector::DistSquared(A.GetActorLocation(), Start) < FVector::DistSquared(B.GetActorLocation(), Start); });
	if (Near.Num() > WeaponStats.LightningJumps) Near.SetNum(WeaponStats.LightningJumps);

	for (AKPEnemy* Enemy : Near)
	{
		if (!IsEnemyAlive(Enemy)) continue;
		const FVector At = Enemy->GetAimPoint();
		AddShotHit(Enemy, At, FVector::Dist(Shot.Muzzle, At), ShotDamage * WeaponStats.Damage);
		Shot.LightningEnds.Add(At);
	}
}

void AKPGameMode::QueueBurst(int32 ExtraShots)
{
	BurstLeft = ExtraShots;
	BurstNextAt = GameNow() + BurstDelay;
}

void AKPGameMode::TickBurst(APlayerController* Shooter)
{
	if (BurstLeft <= 0) return;
	if (GetRangedStats().BurstShots <= 1 || IsLocked(0) || bRunLost) // the weapon was locked or changed: forget the rest
	{
		BurstLeft = 0;
		return;
	}
	if (GameNow() < BurstNextAt) return;

	--BurstLeft;
	++BurstShot;
	BurstNextAt += BurstDelay;
	Shoot(Shooter, true);
}

void AKPGameMode::PushPlayerBack(float Speed)
{
	ACharacter* Hero = GetHero();
	if (Hero && Speed > 0.f) Hero->LaunchCharacter(Shot.Direction.GetSafeNormal2D() * -Speed, true, false);
}

// ---------------------------------------------------------------- melee

void AKPGameMode::StartMeleeAttack(APawn* Player, float LungeSpeed)
{
	Strike = FStrike();
	RecordStat(EKPStat::MeleeSwings);
	ACharacter* Hero = Cast<ACharacter>(Player);
	if (Hero && LungeSpeed > 0.f) Hero->LaunchCharacter(Hero->GetActorForwardVector().GetSafeNormal2D() * LungeSpeed, true, false);
}

void AKPGameMode::StrikeEnemy(AKPEnemy* Enemy, float Damage, APawn* Player, float Knockback)
{
	if (!IsEnemyAlive(Enemy)) return; // a chain explosion of this swing was faster

	const FVector EnemyAt = Enemy->GetActorLocation();
	FKPContact Contact;
	Contact.At = Enemy->GetAimPoint();
	Contact.Key = FVector::Dist(Player->GetActorLocation(), EnemyAt);

	// Without knockback there is no causer: the enemy must stay where it is (dash).
	AActor* Causer = Knockback > 0.f ? Player : nullptr;
	DealEnemyDamage(Enemy, Damage, Player->GetController(), Causer, EKPDealt::Melee);

	Contact.bKill = !IsEnemyAlive(Enemy);
	if (!Contact.bKill && Knockback > 0.f) Enemy->Knockback(EnemyAt - Player->GetActorLocation(), Knockback);

	if (Strike.Hits == 0) RecordStat(EKPStat::MeleeSwingsHit);
	RecordStat(EKPStat::MeleeHits);
	++Strike.Hits;
	Strike.bKilled |= Contact.bKill;
	Strike.Contacts.Add(Contact);
}

int32 AKPGameMode::NextComboStep()
{
	const bool bTooLate = GameNow() - ComboLastAt > ComboResetTime; // game time: a pause does not break the combo
	ComboLastAt = GameNow();
	ComboStep = bTooLate || ComboStep >= 3 ? 1 : ComboStep + 1;
	return ComboStep;
}

// ---------------------------------------------------------------- dash

TArray<AKPEnemy*> AKPGameMode::StartDash(APawn* Player, float Length)
{
	TArray<AKPEnemy*> Found;
	ACharacter* Hero = Cast<ACharacter>(Player);
	if (!Hero) return Found;

	const FVector Start = Hero->GetActorLocation();
	const FVector Direction = Hero->GetActorForwardVector().GetSafeNormal2D();
	UCapsuleComponent* Capsule = Hero->GetCapsuleComponent();
	const float Radius = Capsule->GetScaledCapsuleRadius();
	const float HalfHeight = Capsule->GetScaledCapsuleHalfHeight();

	// Stop at the first wall. The test shape is 6 cm above the floor, so the floor is not a wall.
	const FVector Lift(0.f, 0.f, 6.f);
	const FCollisionShape Shape = FCollisionShape::MakeCapsule(Radius, FMath::Max(Radius, HalfHeight - Lift.Z));
	FHitResult Wall;
	if (GetWorld()->SweepSingleByObjectType(Wall, Start + Lift, Start + Lift + Direction * Length, FQuat::Identity, WallsAndFloor, Shape, FCollisionQueryParams(TEXT("KPDash"), false, Hero)))
	{
		Length = FMath::Max(0.f, Wall.Distance);
	}
	const FVector End = Start + Direction * Length;

	for (TActorIterator<AKPEnemy> It(GetWorld()); It; ++It)
	{
		const FVector At = It->GetActorLocation();
		const float SideGap = FMath::PointDistToSegment(FVector(At.X, At.Y, 0.f), FVector(Start.X, Start.Y, 0.f), FVector(End.X, End.Y, 0.f));
		if (!It->IsDead() && SideGap <= DashHitWidth + It->GetSimpleCollisionRadius() * 0.5f && FMath::Abs(At.Z - Start.Z) <= MaxHeightGap) Found.Add(*It);
	}

	Dash = FDash();
	Dash.bActive = true;
	Dash.StartedAt = GameNow();
	Dash.Length = Length;
	Dash.TrailParts = FMath::Min(3, FMath::CeilToInt(Length / DashTrailPart));
	Dash.From = Start + FVector(0.f, 0.f, 10.f);
	Dash.To = End + FVector(0.f, 0.f, 10.f);
	DashGraceUntil = GameNow() + DashGraceTime;

	// The player flies through enemies until TickDash ends the dash.
	Capsule->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
	Hero->LaunchCharacter(Direction * (Length / DashTime) + FVector(0.f, 0.f, 150.f), true, true);
	return Found;
}

void AKPGameMode::ShowDash()
{
	Dash.Strike = Strike;
	SpawnSphere(Dash.From, 8.f, 22.f, FLinearColor(0.4f, 3.f, 4.f), 0.65f, 0.1f);
	if (Strike.Hits > 0)
	{
		MarkHit(Strike.bKilled, 0.15);
		if (!Strike.bKilled) PlaySfx(EKPSfx::Hit);
	}
	PlaySfx(EKPSfx::Melee);
}

void AKPGameMode::TickDash(bool bForceEnd)
{
	if (!Dash.bActive) return;
	const float Progress = bForceEnd ? 1.f : (float)(GameNow() - Dash.StartedAt) / DashTime;
	const FVector Direction = (Dash.To - Dash.From).GetSafeNormal();

	// A part of the trail appears as soon as the player has flown past it.
	for (; Dash.TrailPartsDone < Dash.TrailParts; ++Dash.TrailPartsDone)
	{
		const float PartStart = Dash.TrailPartsDone * DashTrailPart;
		const float PartEnd = FMath::Min(PartStart + DashTrailPart, Dash.Length);
		if (Progress < PartEnd / Dash.Length) break;
		SpawnBeam(Dash.From + Direction * PartStart, Dash.From + Direction * PartEnd, 12.f, 2.4f, FLinearColor(0.35f, 3.2f, 4.5f), 0.75f, 0.28f);
	}
	if (Progress < 1.f) return;

	// The end: collision back on, and the player stops at once.
	Dash.bActive = false;
	if (ACharacter* Hero = GetHero())
	{
		Hero->GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
		FVector& Velocity = Hero->GetCharacterMovement()->Velocity;
		Velocity = FVector(0.f, 0.f, Velocity.Z);
		// With few frames per second the flight is too long: back to the planned end.
		if (FVector::Dist2D(Hero->GetActorLocation(), Dash.From) > Dash.Length) Hero->SetActorLocation(FVector(Dash.To.X, Dash.To.Y, Hero->GetActorLocation().Z), true);
	}

	// Arrow head at the end point
	const float ArrowSize = FMath::Min(1.f, Dash.Length / 35.f);
	const FVector Right = FVector::CrossProduct(FVector::UpVector, Direction);
	for (const float Side : { -1.f, 1.f })
	{
		const FVector Back = Dash.To - Direction * (35.f * ArrowSize) + Right * (Side * 22.f * ArrowSize);
		SpawnBeam(Back, Dash.To, 5.f, 1.f, FLinearColor(2.5f, 4.f, 5.f), 0.9f, 0.16f);
	}

	const FKPMelee WeaponStats = GetMeleeStats();
	if (Dash.Strike.Hits > 0) ShowImpacts(WeaponStats.Attack, Dash.Strike.Contacts);
	else SpawnSphere(Dash.To, 8.f, 20.f, FLinearColor(1.5f, 3.f, 4.f), 0.6f, 0.1f);
	ShakeFor(WeaponStats.Attack, Dash.Strike.Outcome(), Direction); // only now, so the flight itself stays smooth
}

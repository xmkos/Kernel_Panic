// The Rootkit, boss of the CPU level. Five attacks, each with a warning on the floor, and three phases.
// Colors on the floor: red = this will hurt, white-blue = this comes from the boss.

#include "KPEnemy.h"
#include "KPFx.h"
#include "KPGameMode.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	const FLinearColor DangerColor(5.f, 0.3f, 0.2f);
	const FLinearColor SourceColor(2.5f, 4.f, 6.f);

	// Seconds from the start of an attack
	constexpr float BlinkMovesAt = 1.f, BlinkHitsAt = 1.6f, BlinkEndsAt = 1.8f;
	constexpr float RingStartsAt = 1.2f;
	constexpr float LanesHitAt = 1.1f, LanesEndAt = 1.45f;
	constexpr float HookStartsAt = 1.5f, HookEndsAt = 4.5f;
	constexpr float ForkSpawnsAt = 1.2f;

	// Sizes in cm
	constexpr float StripHalfWidth = 75.f;
	constexpr float CrossHalfLength = 600.f;
	constexpr float LaneMaxLength = 1600.f, LaneGap = 400.f;
	constexpr float RingMinRadius = 250.f, RingMaxRadius = 1200.f, RingSpeed = 800.f;

	constexpr float HookDamagePerSecond = 8.f, HookMaxDamage = 24.f;
	constexpr int32 MaxChildren = 6;
	constexpr float PhaseChangeTime = 1.2f;
	constexpr float CapsuleHalfHeight = 150.f;

	enum EPart { CrownA, CrownB, CrownC, CrownD, MainBody, RootA, RootB, RootC, RootD, Pins, Kernel };
}

// ---------------------------------------------------------------- geometry

FVector AKPEnemy::BlinkSpot(int32 Index)
{
	const FVector Spots[] = { FVector(1000.f, 0.f, 0.f), FVector(0.f, 1000.f, 0.f), FVector(-1000.f, 0.f, 0.f), FVector(0.f, -1000.f, 0.f) };
	return Spots[Index];
}

int32 AKPEnemy::PickBlinkSpot(const FVector& PlayerAt, const FVector& Here, uint8 FreeSpots, int32 Roll)
{
	TArray<int32> Good;
	for (int32 i = 0; i < 4; ++i)
	{
		const bool bFree = (FreeSpots >> i) & 1;
		const bool bFarFromPlayer = FVector::Dist2D(BlinkSpot(i), PlayerAt) >= 400.f;
		const bool bNotHere = FVector::Dist2D(BlinkSpot(i), Here) > 200.f;
		if (bFree && bFarFromPlayer && bNotHere) Good.Add(i);
	}
	return Good.Num() > 0 ? Good[Roll % Good.Num()] : -1;
}

// The ring is 60 cm wide. It is checked from the old to the new radius, so a low frame rate cannot jump over the player.
bool AKPEnemy::DidRingCross(float RadiusBefore, float RadiusNow, float Distance, float PlayerRadius)
{
	return Distance + PlayerRadius >= RadiusBefore - 30.f && Distance - PlayerRadius <= RadiusNow + 30.f;
}

bool AKPEnemy::IsInStrip(const FVector& Point, const FVector& Start, const FVector& Direction, float Length, float HalfWidth, float PlayerRadius)
{
	const FVector Offset = Point - Start;
	const float Along = Offset.X * Direction.X + Offset.Y * Direction.Y;
	const float Side = Offset.X * Direction.Y - Offset.Y * Direction.X;
	return Along >= -PlayerRadius && Along <= Length + PlayerRadius && FMath::Abs(Side) <= HalfWidth + PlayerRadius;
}

float AKPEnemy::ClipLaneAtCover(const FVector& Start, const FVector& Direction, float Length)
{
	// Note: the four boxes of the CPU map are written here (300 cm wide, at +-1000 / +-1000); read them from the map if it changes.
	const FVector2D From(Start);
	const FVector2D Step(Direction);
	for (const FVector2D Center : { FVector2D(-1000, -1000), FVector2D(1000, -1000), FVector2D(-1000, 1000), FVector2D(1000, 1000) })
	{
		float Enter = 0.f, Leave = Length;
		for (int32 Axis = 0; Axis < 2; ++Axis)
		{
			const float Low = Center[Axis] - 150.f, High = Center[Axis] + 150.f;
			if (FMath::IsNearlyZero(Step[Axis])) // the lane runs along this side: inside or never
			{
				if (From[Axis] < Low || From[Axis] > High) Leave = -1.f;
				continue;
			}
			const float ToLow = (Low - From[Axis]) / Step[Axis], ToHigh = (High - From[Axis]) / Step[Axis];
			Enter = FMath::Max(Enter, FMath::Min(ToLow, ToHigh));
			Leave = FMath::Min(Leave, FMath::Max(ToLow, ToHigh));
		}
		if (Enter <= Leave) Length = FMath::Min(Length, Enter);
	}
	return Length;
}

bool AKPEnemy::IsSpotFree(const FVector& Center, float Radius, float HalfHeight) const
{
	return !GetWorld()->OverlapBlockingTestByChannel(Center, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(Radius, HalfHeight), FCollisionQueryParams(NAME_None, false, this));
}

uint8 AKPEnemy::FindFreeBlinkSpots() const
{
	if (TestFreeSpots >= 0) return TestFreeSpots;
	const float HalfHeight = GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	uint8 Free = 0;
	for (int32 i = 0; i < 4; ++i)
	{
		const FVector Center = BlinkSpot(i) + FVector(0.f, 0.f, GetFloorZ() + HalfHeight + 5.f);
		if (IsSpotFree(Center, GetCapsuleComponent()->GetScaledCapsuleRadius(), HalfHeight)) Free |= 1 << i;
	}
	return Free;
}

bool AKPEnemy::IsPlayerOnFloor() const
{
	const float FeetZ = Player->GetActorLocation().Z - Player->GetSimpleCollisionHalfHeight();
	return !AKPGameMode::IsAboveClockWall(FeetZ - GetFloorZ()); // the same jump height as for the clock walls
}

// ---------------------------------------------------------------- every frame

void AKPEnemy::TickRootkit(float DeltaTime)
{
	UpdatePhase();
	if (Game->IsClockActive() && Attack != ERootkitAttack::None && !IsAttackCommitted()) EndAttack(0.3f); // never two floor attacks at once

	const bool bFolding = Attack == ERootkitAttack::Blink && AttackTime < BlinkMovesAt;
	Folded = FMath::Max(bFolding ? AttackTime : 0.f, FMath::FInterpConstantTo(Folded, 0.f, DeltaTime, 4.f));
	PoseRootkit(DeltaTime);

	const float TimeBefore = AttackTime;
	AttackTime += DeltaTime;
	switch (Attack)
	{
	case ERootkitAttack::None: TickRootkitWaiting(DeltaTime); break;
	case ERootkitAttack::Blink: TickBlink(TimeBefore); break;
	case ERootkitAttack::Ring: TickRing(TimeBefore, DeltaTime); break;
	case ERootkitAttack::Lanes: TickLanes(TimeBefore); break;
	case ERootkitAttack::Hook: TickHook(TimeBefore, DeltaTime); break;
	case ERootkitAttack::Fork: TickFork(); break;
	}
}

// A new phase at 66% and at 33% health. One big hit can skip a phase, but there is only one Fork.
void AKPEnemy::UpdatePhase()
{
	const int32 NewPhase = PhaseForHealth(Health / MaxHealth);
	if (NewPhase <= Phase) return;
	Phase = NewPhase;
	bForkPending = true;
	PhaseLookSpeed = FMath::Abs(Phase - 1.f - ShownPhase) / PhaseChangeTime;
	if (Attack != ERootkitAttack::None && !IsAttackCommitted()) EndAttack(0.f);
	RestLeft = FMath::Max(RestLeft, PhaseChangeTime);
}

// Between two attacks: rest, follow the player, then choose the next attack.
void AKPEnemy::TickRootkitWaiting(float DeltaTime)
{
	if (RestLeft > 0.f)
	{
		RestLeft -= DeltaTime;
		return;
	}

	const FVector Here = GetActorLocation();
	const AActor* Core = Game->GetCore();
	bool bAtBlinkSpot = false;
	for (int32 i = 0; i < 4; ++i) bAtBlinkSpot |= FVector::Dist2D(Here, BlinkSpot(i)) < 200.f;
	const bool bCanHook = Phase >= 2 && bAtBlinkSpot && Core;
	const bool bClock = Game->IsClockActive();

	const bool bStillChasing = !bClock && !bForkPending && ChaseLeft > 0.f && !bAtBlinkSpot && PlayerDistance > 350.f;
	if (bStillChasing) ChaseLeft -= DeltaTime;
	if (bStillChasing || (bClock && !bCanHook))
	{
		const bool bTooFarFromCore = Core && FVector::Dist2D(Here, Core->GetActorLocation()) > 1800.f;
		MoveToward(bTooFarFromCore ? Core->GetActorLocation() : Player->GetActorLocation());
		return;
	}

	if (bClock) StartAttack(ERootkitAttack::Hook); // the only attack that does not use the floor
	else if (bForkPending) StartAttack(ERootkitAttack::Fork);
	else StartAttack(PickAttack(bCanHook));
}

// Phase 1 has two attacks, later phases have four. Never the same one twice.
ERootkitAttack AKPEnemy::PickAttack(bool bCanHook) const
{
	TArray<ERootkitAttack> Options = { ERootkitAttack::Blink, ERootkitAttack::Ring };
	if (Phase >= 2) Options.Add(ERootkitAttack::Lanes);
	if (bCanHook) Options.Add(ERootkitAttack::Hook);
	Options.Remove(LastAttack);
	return Options[FMath::RandHelper(Options.Num())];
}

bool AKPEnemy::IsAttackCommitted() const
{
	switch (Attack)
	{
	case ERootkitAttack::Blink: return AttackTime >= BlinkMovesAt;
	case ERootkitAttack::Ring: return AttackTime >= RingStartsAt;
	case ERootkitAttack::Lanes: return AttackTime >= LanesHitAt;
	case ERootkitAttack::Hook: return true;
	default: return false;
	}
}

// ---------------------------------------------------------------- start of an attack: the warning

void AKPEnemy::StartAttack(ERootkitAttack NewAttack)
{
	if (NewAttack == ERootkitAttack::Blink)
	{
		BlinkIndex = PickBlinkSpot(Player->GetActorLocation(), GetActorLocation(), FindFreeBlinkSpots(), FMath::RandRange(0, 3));
		if (BlinkIndex < 0) NewAttack = ERootkitAttack::Ring; // no good spot: stay here
	}

	Attack = LastAttack = NewAttack;
	AttackTime = 0.f;
	bAttackHit = false;
	AttackStart = FVector(GetActorLocation().X, GetActorLocation().Y, GetFloorZ());
	switch (Attack)
	{
	case ERootkitAttack::Blink: StartBlink(); break;
	case ERootkitAttack::Ring: StartRing(); break;
	case ERootkitAttack::Lanes: StartLanes(); break;
	case ERootkitAttack::Hook: StartHook(); break;
	case ERootkitAttack::Fork: StartFork(); break;
	default: break;
	}
}

void AKPEnemy::StartBlink()
{
	AttackTarget = BlinkSpot(BlinkIndex) + FVector(0.f, 0.f, GetFloorZ());
	DrawOutline(AttackTarget, FVector::ForwardVector, 200.f, 200.f, 2.f);
	DrawDisc(AttackStart, 90.f, SourceColor, 2.f);
}

void AKPEnemy::StartRing()
{
	RingRadius = RingMinRadius;
	DrawDisc(AttackStart, RingMinRadius, DangerColor, 2.4f);
	DrawDisc(AttackStart, 60.f, SourceColor, 2.4f);
}

void AKPEnemy::StartLanes()
{
	LaneDirection = (Player->GetActorLocation() - GetActorLocation()).GetSafeNormal2D(); // does not follow the player after this
	if (LaneDirection.IsNearlyZero()) LaneDirection = FVector::ForwardVector;
	for (int32 Lane = 0; Lane < 3; ++Lane)
	{
		LaneLength[Lane] = ClipLaneAtCover(GetLaneStart(Lane), LaneDirection, LaneMaxLength);
		const float Half = LaneLength[Lane] * 0.5f;
		DrawOutline(GetLaneStart(Lane) + LaneDirection * Half, LaneDirection, Half, StripHalfWidth, 2.2f);
	}
	DrawDisc(AttackStart, 90.f, SourceColor, 2.2f);
}

FVector AKPEnemy::GetLaneStart(int32 Lane) const
{
	const FVector Side(-LaneDirection.Y, LaneDirection.X, 0.f);
	return AttackStart + Side * ((Lane - 1) * LaneGap);
}

void AKPEnemy::StartHook()
{
	HookDamageDone = 0.f;
	AttackTarget = AttackStart;
	if (const AActor* Core = Game->GetCore())
	{
		const FVector CoreAt = Core->GetActorLocation();
		AttackTarget = FVector((AttackStart.X + CoreAt.X) * 0.5f, (AttackStart.Y + CoreAt.Y) * 0.5f, AttackStart.Z);
		Game->SpawnBeam(GetActorLocation() + FVector(0.f, 0.f, 150.f), CoreAt, 8.f, 8.f, SourceColor, 1.f, HookEndsAt);
	}

	// A square with a cross: here the anchor will stand.
	DrawOutline(AttackTarget, FVector::ForwardVector, 100.f, 100.f, HookEndsAt);
	Game->SpawnBeam(AttackTarget + FVector(-100.f, -100.f, 8.f), AttackTarget + FVector(100.f, 100.f, 8.f), 10.f, 10.f, DangerColor, 1.f, HookEndsAt);
	Game->SpawnBeam(AttackTarget + FVector(-100.f, 100.f, 8.f), AttackTarget + FVector(100.f, -100.f, 8.f), 10.f, 10.f, DangerColor, 1.f, HookEndsAt);
	Game->ShowBanner(TEXT("THE ROOTKIT TAPS THE CORE - destroy the blue anchor!"), 2.5);
}

// Three spots around the boss. If one is blocked, the next free place on the circle is used.
void AKPEnemy::StartFork()
{
	ForkSpots.Reset();
	for (int32 i = 0; i < 3; ++i)
	{
		for (int32 Try = 0; Try < 12; ++Try)
		{
			const FVector Spot = AttackStart + FRotator(0.f, i * 120.f + Try * 30.f, 0.f).Vector() * 400.f;
			if (!IsSpotFree(Spot + FVector(0.f, 0.f, 57.f), 35.f, 55.f)) continue;
			ForkSpots.Add(Spot);
			DrawDisc(Spot, 100.f, DangerColor, 2.4f);
			break;
		}
	}
	DrawDisc(AttackStart, 60.f, SourceColor, 2.4f);
}

// ---------------------------------------------------------------- attacks

void AKPEnemy::TickBlink(float TimeBefore)
{
	if (AttackTime < BlinkMovesAt)
	{
		if (FlashTime <= 0.f) SetGlow(BaseColor * 4.f);
		return;
	}

	if (TimeBefore < BlinkMovesAt) // jump to the new place and warn with a cross
	{
		const float Radius = GetBodyRadius();
		Game->SpawnBurst(GetAimPoint(), Radius * 0.8f, Radius * 2.5f, BaseColor * 4.f, 0.35f);
		SetActorLocation(AttackTarget + FVector(0.f, 0.f, GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 2.f), false, nullptr, ETeleportType::TeleportPhysics);
		GetCharacterMovement()->Velocity = FVector::ZeroVector;
		PathPoints.Reset();
		RepathTimer = 0.f;
		SetGlow(RestGlow);
		Game->SpawnBurst(GetAimPoint(), Radius * 0.8f, Radius * 2.5f, BaseColor * 4.f, 0.35f);
		Game->PlaySfx(EKPSfx::BoltFire, 0.7f);
		DrawOutline(AttackTarget, FVector::ForwardVector, CrossHalfLength, StripHalfWidth, 1.6f);
		DrawOutline(AttackTarget, FVector::RightVector, CrossHalfLength, StripHalfWidth, 1.6f);
	}

	if (AttackTime < BlinkHitsAt) return;
	for (const FVector& Direction : { FVector::ForwardVector, FVector::RightVector })
	{
		if (TimeBefore < BlinkHitsAt) DrawSlab(AttackTarget, Direction, CrossHalfLength, StripHalfWidth);
		const FVector Start = AttackTarget - Direction * CrossHalfLength;
		const bool bInside = IsInStrip(Player->GetActorLocation(), Start, Direction, CrossHalfLength * 2.f, StripHalfWidth, Player->GetSimpleCollisionRadius());
		if (bInside && AttackTime < BlinkEndsAt) HitPlayerOnce(18.f);
	}
	if (AttackTime >= BlinkEndsAt) EndAttack(GetRestSeconds());
}

void AKPEnemy::TickRing(float TimeBefore, float DeltaTime)
{
	if (AttackTime < RingStartsAt) return;

	const FVector RingAt(GetActorLocation().X, GetActorLocation().Y, GetFloorZ() + 22.f);
	const float RadiusBefore = RingRadius;
	RingRadius = FMath::Min(RingRadius + RingSpeed * DeltaTime, RingMaxRadius);
	const bool bCrossed = DidRingCross(RadiusBefore, RingRadius, FVector::Dist2D(Player->GetActorLocation(), RingAt), Player->GetSimpleCollisionRadius());
	if (bCrossed && IsPlayerOnFloor()) HitPlayerOnce(16.f);

	// One flat sphere that is started again in every frame with the new size.
	const FVector Scale(RingRadius / 50.f, RingRadius / 50.f, 0.45f);
	if (TimeBefore < RingStartsAt) RingFx = Game->SpawnFx(true, RingAt, FRotator::ZeroRotator, Scale, Scale, DangerColor, 0.3f, 0.85f, false);
	else if (AKPFx* Ring = RingFx.Get()) Ring->Play(true, RingAt, FRotator::ZeroRotator, Scale, Scale, DangerColor, 0.3f, 0.85f, false);

	if (RingRadius >= RingMaxRadius) EndAttack(GetRestSeconds());
}

void AKPEnemy::TickLanes(float TimeBefore)
{
	if (AttackTime < LanesHitAt) return;
	if (AttackTime >= LanesEndAt)
	{
		EndAttack(GetRestSeconds());
		return;
	}
	for (int32 Lane = 0; Lane < 3; ++Lane)
	{
		const float Half = LaneLength[Lane] * 0.5f;
		if (TimeBefore < LanesHitAt) DrawSlab(GetLaneStart(Lane) + LaneDirection * Half, LaneDirection, Half, StripHalfWidth);
		if (IsInStrip(Player->GetActorLocation(), GetLaneStart(Lane), LaneDirection, LaneLength[Lane], StripHalfWidth, Player->GetSimpleCollisionRadius())) HitPlayerOnce(20.f);
	}
}

// Drains the core as long as the anchor stands. The player breaks it with one melee hit or two shots.
void AKPEnemy::TickHook(float TimeBefore, float DeltaTime)
{
	if (Game->GetCore() && AttackTime < HookStartsAt) return;
	if (Game->GetCore() && TimeBefore < HookStartsAt)
	{
		FActorSpawnParameters Parameters;
		Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		HookAnchor = GetWorld()->SpawnActor<AKPEnemy>(AttackTarget + FVector(0.f, 0.f, 45.f), FRotator::ZeroRotator, Parameters);
		if (HookAnchor) HookAnchor->BecomeHookAnchor();
	}

	const bool bBroken = !IsValid(HookAnchor) || HookAnchor->IsDead();
	if (bBroken || AttackTime >= HookEndsAt)
	{
		EndAttack(GetRestSeconds());
		return;
	}
	const float Damage = FMath::Min(HookDamagePerSecond * DeltaTime, HookMaxDamage - HookDamageDone);
	if (Damage <= 0.f) return;
	HookDamageDone += Damage;
	Game->HurtCore(Damage, EKPDmgSrc::Rootkit);
}

void AKPEnemy::TickFork()
{
	if (AttackTime < ForkSpawnsAt) return;
	MyRushers.RemoveAll([](const TWeakObjectPtr<AKPEnemy>& Child) { return !Child.IsValid() || Child->IsDead(); });
	for (const FVector& Spot : ForkSpots)
	{
		if (MyRushers.Num() >= MaxChildren) break;
		if (AKPEnemy* Child = Game->SpawnEnemy(EKPEnemyType::Rusher, Spot)) MyRushers.Add(Child);
	}
	bForkPending = false;
	EndAttack(GetRestSeconds());
}

void AKPEnemy::HitPlayerOnce(float Damage)
{
	if (bAttackHit) return;
	bAttackHit = true;
	Game->HurtPlayer(Damage, EKPDmgSrc::Rootkit, GetActorLocation());
}

void AKPEnemy::EndAttack(float RestSeconds)
{
	Attack = ERootkitAttack::None;
	RestLeft = RestSeconds;
	ChaseLeft = 2.f;
	RingFx.Reset();
	if (IsValid(HookAnchor)) HookAnchor->Destroy();
	HookAnchor = nullptr;
	if (FlashTime <= 0.f) SetGlow(RestGlow);
}

void AKPEnemy::BecomeHookAnchor()
{
	bIsHookAnchor = true;
	Health = MaxHealth = 2.f;
	BaseColor = FLinearColor(0.55f, 0.8f, 1.f);
	RestGlow = FLinearColor(1.5f, 2.5f, 4.f);
	Body->SetRelativeScale3D(FVector(0.8f));
	Materials = { Body->CreateDynamicMaterialInstance(0) };
	SetGlow(RestGlow);
}

// ---------------------------------------------------------------- death, 2 seconds

void AKPEnemy::BeginRootkitDeath()
{
	bDying = true;
	DyingTime = 0.f;
	if (Game && Game->Wave >= Game->FinalWave) Game->bFinalBossDying = true;
	bForkPending = false;
	EndAttack(0.f);
	GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	GetCharacterMovement()->DisableMovement();
	for (const TWeakObjectPtr<AKPEnemy>& Child : MyRushers)
	{
		if (Child.IsValid() && !Child->IsDead()) Child->Die(false);
	}
	MyRushers.Reset();
}

void AKPEnemy::TickRootkitDeath(float DeltaTime)
{
	DyingTime += DeltaTime;
	PoseRootkit(DeltaTime);
	if (DyingTime >= 2.f) Die(true); // only now the kill counts and the run is won
}

// ---------------------------------------------------------------- body

void AKPEnemy::LoadRootkitParts()
{
	static const TCHAR* Names[NumParts] = { TEXT("CrownA"), TEXT("CrownB"), TEXT("CrownC"), TEXT("CrownD"), TEXT("Body"), TEXT("RootA"), TEXT("RootB"), TEXT("RootC"), TEXT("RootD"), TEXT("Pins"), TEXT("Kernel") };
	static UStaticMesh* Loaded[NumParts] = {};
	for (int32 i = 0; i < NumParts; ++i)
	{
		if (!Loaded[i])
		{
			const FString Path = FString::Printf(TEXT("/Game/KernelPanic/Meshes/Characters/SM_KP_RootkitFinal_%s.SM_KP_RootkitFinal_%s"), Names[i], Names[i]);
			ConstructorHelpers::FObjectFinder<UStaticMesh> Finder(*Path);
			Loaded[i] = Finder.Object;
		}
		PartMeshes[i] = Loaded[i];
	}
}

void AKPEnemy::BuildRootkitBody()
{
	for (const UStaticMesh* PartMesh : PartMeshes)
	{
		if (!PartMesh) return; // keep the simple body
	}
	bHasParts = true;
	BodySize = 1.f;
	GetCapsuleComponent()->SetCapsuleSize(120.f, CapsuleHalfHeight);

	// All parts have the same zero point: the middle of the feet.
	Body->SetStaticMesh(PartMeshes[MainBody]);
	Body->SetRelativeScale3D(FVector::OneVector);
	Body->SetRelativeLocation(FVector(0.f, 0.f, -CapsuleHalfHeight));
	Materials = { Body->CreateDynamicMaterialInstance(0) };
	Parts[MainBody] = Body;
	for (int32 i = 0; i < NumParts; ++i)
	{
		if (i == MainBody) continue;
		UStaticMeshComponent* Part = NewObject<UStaticMeshComponent>(this);
		Part->SetStaticMesh(PartMeshes[i]);
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetCastShadow(false);
		Part->SetupAttachment(Body);
		Part->RegisterComponent();
		Materials.Add(Part->CreateDynamicMaterialInstance(0));
		Parts[i] = Part;
	}
}

// The crown opens with every phase, folds for a blink, and flies apart at the end.
void AKPEnemy::PoseRootkit(float DeltaTime)
{
	ShownPhase = FMath::FInterpConstantTo(ShownPhase, Phase - 1.f, DeltaTime, PhaseLookSpeed);
	if (!bHasParts)
	{
		Body->SetRelativeScale3D(FVector(BodySize * (1.f - 0.5f * Folded) * (1.f - FMath::Min(DyingTime / 2.f, 0.95f))));
		return;
	}

	const float Opening = ShownPhase <= 1.f ? 20.f * ShownPhase : 20.f + 60.f * (ShownPhase - 1.f); // cm: 0, 20, 80
	const float FlyApart = FMath::Clamp((DyingTime - 0.4f) / 0.8f, 0.f, 1.f);
	const float Shrink = FMath::Clamp((DyingTime - 1.2f) / 0.8f, 0.f, 1.f);
	for (const int32 Crown : { CrownA, CrownB, CrownC, CrownD })
	{
		const float Side = Crown == CrownB || Crown == CrownD ? 1.f : -1.f;
		const bool bUpper = Crown == CrownA || Crown == CrownB;
		const float Lift = Crown == CrownB ? 60.f * FMath::Max(0.f, ShownPhase - 1.f) : 0.f;
		Parts[Crown]->SetRelativeLocation(FVector(0.f, Side * (Opening + 350.f * FlyApart), Lift + (bUpper ? 150.f * FlyApart : 0.f)));
		Parts[Crown]->SetRelativeScale3D(FVector(1.f - 0.7f * Folded));
	}
	for (const int32 Root : { RootA, RootB, RootC, RootD }) Parts[Root]->SetRelativeScale3D(FVector(FMath::Max(1.f - Shrink, 0.01f)));
	Parts[Pins]->AddRelativeRotation(FRotator(0.f, 20.f * DeltaTime, 0.f));
	Parts[Pins]->SetVisibility(DyingTime < 0.4f);
	Parts[Kernel]->SetRelativeScale3D(FVector(1.f, 1.f, 1.f - 0.85f * Shrink));
}

// ---------------------------------------------------------------- marks on the floor

void AKPEnemy::DrawOutline(const FVector& Center, const FVector& Direction, float HalfLength, float HalfWidth, float Life) const
{
	const FVector Along = Direction.GetSafeNormal2D() * HalfLength;
	const FVector Side = FVector(-Direction.Y, Direction.X, 0.f).GetSafeNormal2D() * HalfWidth;
	const FVector AboveFloor(0.f, 0.f, 8.f);
	const FVector Corners[] = { Center + Along + Side, Center + Along - Side, Center - Along - Side, Center - Along + Side };
	for (int32 i = 0; i < 4; ++i) Game->SpawnBeam(Corners[i] + AboveFloor, Corners[(i + 1) % 4] + AboveFloor, 12.f, 12.f, DangerColor, 1.f, Life);
}

void AKPEnemy::DrawSlab(const FVector& Center, const FVector& Direction, float HalfLength, float HalfWidth) const
{
	const FVector Scale(HalfLength / 50.f, HalfWidth / 50.f, 0.05f);
	Game->SpawnFx(true, Center + FVector(0.f, 0.f, 8.f), Direction.Rotation(), Scale, Scale, DangerColor, 0.4f, 0.8f, false);
}

void AKPEnemy::DrawDisc(const FVector& Center, float Radius, const FLinearColor& Color, float Life) const
{
	const FVector Scale(Radius / 50.f, Radius / 50.f, 0.05f);
	Game->SpawnFx(true, Center + FVector(0.f, 0.f, 8.f), FRotator::ZeroRotator, Scale, Scale, Color, Life, 0.55f, false);
}

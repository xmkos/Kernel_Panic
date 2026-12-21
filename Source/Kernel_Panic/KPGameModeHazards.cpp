// Hazard helpers of the game mode: finding the danger zones of a map, their glow, and who stands in them.

#include "KPGameMode.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
	constexpr float FirstHazardDelay = 12.f;             // seconds after the run starts
	const FVector2f HazardPause(10.f, 18.f);             // seconds between two hazards
	constexpr float HeatSlowdown = 0.75f;                // walk speed while overheated
	constexpr int32 MaxFlashes = 8;                      // effects when a hazard goes live
	constexpr float SurgeMargin = 60.f;                  // cm added around a circuit line

	// The CPU floor has four tiles, two in X and two in Y, with a safe cross between them.
	constexpr float ClockTileStart[2] = { -2600.f, 600.f };
	constexpr float ClockTileSize = 2000.f;

	float Pulse(float Seconds, float TimesPerSecond) { return 0.5f - 0.5f * FMath::Cos(2.f * PI * TimesPerSecond * Seconds); }

	FVector GetFeet(const ACharacter* Character)
	{
		return Character->GetActorLocation() - FVector(0.f, 0.f, Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
	}
}

// ---------------------------------------------------------------- zones of the map

// The zones are normal level meshes, found by their mesh name.
void AKPGameMode::FindHazardZones()
{
	HazardNextAt = GameNow() + FirstHazardDelay;
	for (TActorIterator<AStaticMeshActor> It(GetWorld()); It; ++It)
	{
		UStaticMeshComponent* Part = It->GetStaticMeshComponent();
		if (!Part || !Part->GetStaticMesh()) continue;

		const FString MeshName = Part->GetStaticMesh()->GetName();
		const FBoxSphereBounds& Bounds = Part->Bounds;
		// Note: the radius is the smaller side, so oval plates are a little small; fine for round plates.
		const FFloorDisc Disc{ Bounds.Origin + FVector(0.f, 0.f, Bounds.BoxExtent.Z), (float)FMath::Min(Bounds.BoxExtent.X, Bounds.BoxExtent.Y) };

		if (MeshName == TEXT("SM_KP_CPU_ClockRail5"))
		{
			ClockMaterials.Add(Part->CreateDynamicMaterialInstance(0));
		}
		else if (MeshName.StartsWith(TEXT("SM_KP_GPU_HotZone_")))
		{
			HeatPlates.Add(Disc);
			HeatMaterials.Add(Part->CreateDynamicMaterialInstance(0));
		}
		else if (MeshName.StartsWith(TEXT("SM_KP_GPU_FanPad")))
		{
			FanPads.Add(Disc);
		}
		else if (MeshName.StartsWith(TEXT("SM_KP_MB_Trace_")) && !MeshName.Contains(TEXT("SpawnMark"))) // enemies spawn on the marks
		{
			// Note: straight boxes, so diagonal lines are a little too big; use turned boxes if that feels unfair.
			SurgeLines.Add(Bounds.GetBox().ExpandBy(FVector(SurgeMargin, SurgeMargin, 0.f)));
			SurgeMaterials.Add(Part->CreateDynamicMaterialInstance(0));
		}
	}
}

EKPHazard AKPGameMode::PickHazard() const
{
	if (Hazard != EKPHazard::None) return EKPHazard::None;
	if (ClockMaterials.Num() > 0) return EKPHazard::Clock;
	if (HeatPlates.Num() > 0) return SurgeLines.Num() > 0 && FMath::RandBool() ? EKPHazard::Surge : EKPHazard::Heat;
	return SurgeLines.Num() > 0 ? EKPHazard::Surge : EKPHazard::None;
}

FKPHazardStats AKPGameMode::GetHazardStats() const
{
	return HazardStats.IsValidIndex((int32)Hazard) ? HazardStats[(int32)Hazard] : FKPHazardStats();
}

bool AKPGameMode::IsHazardDue() const
{
	return Hazard == EKPHazard::None && HazardNextAt >= 0.0 && GameNow() >= HazardNextAt && EnemiesAlive > 0 && !bChoosingUpgrade && !bFinalBossDying;
}

bool AKPGameMode::IsHazardLive() const
{
	return Hazard != EKPHazard::None && GameNow() >= HazardLiveAt && GameNow() < HazardEndAt;
}

// ---------------------------------------------------------------- one event: warning, live, end

void AKPGameMode::BeginHazard(EKPHazard Kind)
{
	Hazard = Kind;
	const FKPHazardStats Row = GetHazardStats();
	HazardStartedAt = GameNow();
	HazardLiveAt = HazardStartedAt + Row.WarnSeconds;
	HazardEndAt = HazardLiveAt + Row.LiveSeconds;
	bHazardFlashed = false;
	RecordStat(Kind == EKPHazard::Surge ? EKPStat::SurgeUses : Kind == EKPHazard::Heat ? EKPStat::HeatEvents : EKPStat::ClockEvents);
	if (Kind != EKPHazard::Clock) return;

	ClockDirection = FMath::RandBool() ? 1.f : -1.f;
	ClockTimeBefore = ClockTimeNow = 0.f;
	ClockHits[0].Reset();
	ClockHits[1].Reset();
	while (ClockWalls.Num() < 4) // one wall per floor tile, used again by later events
	{
		AStaticMeshActor* Wall = GetWorld()->SpawnActor<AStaticMeshActor>();
		Wall->GetStaticMeshComponent()->SetMobility(EComponentMobility::Movable);
		Wall->GetStaticMeshComponent()->SetStaticMesh(ClockWallMesh);
		Wall->GetStaticMeshComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Wall->SetActorHiddenInGame(true);
		ClockWalls.Add(Wall);
	}
}

void AKPGameMode::UpdateHazardLook()
{
	if (Hazard == EKPHazard::None) return;

	const TArray<TObjectPtr<UMaterialInstanceDynamic>>& Materials = Hazard == EKPHazard::Clock ? ClockMaterials : Hazard == EKPHazard::Heat ? HeatMaterials : SurgeMaterials;
	const FLinearColor Color = GetHazardColor();
	for (UMaterialInstanceDynamic* Material : Materials)
	{
		if (Material) Material->SetVectorParameterValue(TEXT("Flash"), Color);
	}

	if (Hazard == EKPHazard::Clock) MoveClockWalls();
	if (IsHazardLive() && !bHazardFlashed)
	{
		bHazardFlashed = true;
		FlashHazardZones();
	}
	if (GameNow() >= HazardEndAt)
	{
		Hazard = EKPHazard::None;
		HazardNextAt = GameNow() + FMath::FRandRange(HazardPause.X, HazardPause.Y) * GetStrain().HazardPauseFactor;
	}
}

// A slow gold pulse is the warning. A fast bright one means it hurts.
FLinearColor AKPGameMode::GetHazardColor() const
{
	if (GameNow() >= HazardEndAt) return FLinearColor::Black;

	const bool bWarning = GameNow() < HazardLiveAt;
	const float Seconds = GameNow() - (bWarning ? HazardStartedAt : HazardLiveAt);
	switch (Hazard)
	{
	case EKPHazard::Surge:
		return bWarning ? FLinearColor(2.4f, 1.1f, 0.08f) * (0.25f + 0.75f * Pulse(Seconds, 2.f)) : FLinearColor(6.f, 2.7f, 0.12f) * (0.8f + 0.2f * Pulse(Seconds, 5.f));
	case EKPHazard::Heat:
		return bWarning ? FLinearColor(2.4f, 0.55f, 0.04f) * (0.3f + 0.7f * Pulse(Seconds, 1.f)) : FLinearColor(6.f, 0.3f, 0.025f) * (0.9f + 0.1f * Pulse(Seconds, 2.f));
	default:
		return bWarning ? FLinearColor(2.4f, 1.44f, 0.24f) * (0.3f + 0.7f * Pulse(Seconds, 2.f)) : FLinearColor(6.f, 0.5f, 0.3f) * (0.9f + 0.1f * Pulse(Seconds, 5.f));
	}
}

// One short beam per circuit line, or one pop per heat plate.
void AKPGameMode::FlashHazardZones()
{
	if (Hazard == EKPHazard::Surge)
	{
		for (int32 i = 0; i < FMath::Min(MaxFlashes, SurgeLines.Num()); ++i)
		{
			const FBox Line = SurgeLines[i].ExpandBy(FVector(-SurgeMargin, -SurgeMargin, 0.f));
			const FVector Size = Line.GetSize();
			const bool bAlongX = Size.X >= Size.Y;
			const float HalfLength = FMath::Clamp(FMath::Max(Size.X, Size.Y), 1.f, 60.f) * 0.5f;
			const float Width = FMath::Clamp(FMath::Min(Size.X, Size.Y), 1.f, 4.f);
			const FVector Middle(Line.GetCenter().X, Line.GetCenter().Y, Line.Max.Z + 6.f);
			const FVector Along = (bAlongX ? FVector::ForwardVector : FVector::RightVector) * HalfLength;
			SpawnBeam(Middle - Along, Middle + Along, Width, Width * 0.2f, FLinearColor(6.f, 3.5f, 0.25f), 0.9f, 0.12f);
		}
	}
	else if (Hazard == EKPHazard::Heat)
	{
		for (int32 i = 0; i < FMath::Min(MaxFlashes, HeatPlates.Num()); ++i)
		{
			const FFloorDisc& Plate = HeatPlates[i];
			SpawnSphere(Plate.Center + FVector(0.f, 0.f, 6.f), FMath::Min(6.f, Plate.Radius * 0.5f), FMath::Min(24.f, Plate.Radius), FLinearColor(5.f, 1.f, 0.05f), 0.65f, 0.16f);
		}
	}
}

// ---------------------------------------------------------------- who is hit

float AKPGameMode::GetHazardTouch(ACharacter* Character)
{
	if (!Character || !IsHazardLive()) return 0.f;
	if (Hazard == EKPHazard::Clock) return CountClockHits(Character);
	return IsInHazardZone(GetFeet(Character)) ? GetWorld()->GetDeltaSeconds() : 0.f;
}

bool AKPGameMode::IsInHazardZone(const FVector& Feet) const
{
	if (Hazard == EKPHazard::Heat) return HeatPlates.ContainsByPredicate([&Feet](const FFloorDisc& Plate) { return Plate.Contains(Feet); });
	return SurgeLines.ContainsByPredicate([&Feet](const FBox& Line) { return Line.IsInsideXY(Feet) && Feet.Z < Line.Max.Z + 60.f; }); // a jump clears it
}

void AKPGameMode::UpdateOverheat()
{
	ACharacter* Hero = GetHero();
	if (!Hero) return;

	const FVector Feet = GetFeet(Hero);
	if (FanPads.ContainsByPredicate([&Feet](const FFloorDisc& Pad) { return Pad.Contains(Feet); }))
	{
		OverheatUntil = 0.0;
		LastHurtTime = 0.0; // the shield starts to recharge at once
	}

	// Multiply and divide by the same number, so speed cards picked in between stay correct.
	if (IsOverheated() == bHeatSlowed) return;
	bHeatSlowed = IsOverheated();
	MultiplyWalkSpeed(bHeatSlowed ? HeatSlowdown : 1.f / HeatSlowdown);
}

// ---------------------------------------------------------------- clock walls (CPU)

void AKPGameMode::MoveClockWalls()
{
	const bool bLive = IsHazardLive();
	ClockTimeBefore = ClockTimeNow;
	ClockTimeNow = bLive ? GameNow() - HazardLiveAt : 0.f;

	// Where the wall goes, as the player sees it.
	const FRotator Look(0.f, GetPlayer() ? GetPlayer()->GetControlRotation().Yaw : 0.f, 0.f);
	const FVector Seen = Look.UnrotateVector(FVector(ClockDirection, 0.f, 0.f));
	const TCHAR* Way = FMath::Abs(Seen.Y) > 0.7f ? (Seen.Y > 0.f ? TEXT("TO THE RIGHT >>>") : TEXT("<<< TO THE LEFT")) : Seen.X > 0.f ? TEXT("FROM BEHIND") : TEXT("FROM THE FRONT");
	const bool bFree = BannerUntil <= RealNow() || Banner.StartsWith(TEXT("CLOCK EDGE")); // do not wipe out the text of a boss
	if (bFree && GameNow() < HazardLiveAt) ShowBanner(FString::Printf(TEXT("CLOCK EDGE / JUMP  %s  %.1f"), Way, HazardLiveAt - GameNow()), 0.5);
	else if (bFree && bLive) ShowBanner(FString::Printf(TEXT("CLOCK EDGE / LIVE  %s"), Way), 0.5);
	if (bFree) BannerStartedAt = RealNow() - 1.0; // the text changes every frame and must not fade in each time

	for (int32 Tile = 0; Tile < ClockWalls.Num(); ++Tile)
	{
		const float Low = ClockTileStart[Tile % 2];
		const float CenterY = ClockTileStart[Tile / 2] + ClockTileSize * 0.5f;
		bool bMoving = false;
		for (int32 Pass = 0; Pass < 2; ++Pass)
		{
			const float PassTime = ClockTimeNow - ClockPassStart(Pass);
			if (!bLive || PassTime < 0.f || PassTime > ClockPassSeconds(Low, Low + ClockTileSize)) continue;
			bMoving = true;
			ClockWalls[Tile]->SetActorLocationAndRotation(FVector(ClockWallX(Low, Low + ClockTileSize, ClockDirection, PassTime), CenterY, 0.f), FRotator(0.f, -90.f * ClockDirection, 0.f));
		}
		ClockWalls[Tile]->SetActorHiddenInGame(!bMoving);
	}
}

// Counts new hits since the last frame. Each pass hits everybody at most once, at any frame rate.
int32 AKPGameMode::CountClockHits(ACharacter* Character)
{
	if (IsAboveClockWall(GetFeet(Character).Z)) return 0;

	const FVector At = Character->GetActorLocation();
	const float Radius = Character->GetCapsuleComponent()->GetScaledCapsuleRadius();
	int32 NewHits = 0;
	for (int32 Pass = 0; Pass < 2; ++Pass)
	{
		for (int32 Tile = 0; Tile < 4 && !ClockHits[Pass].Contains(Character); ++Tile)
		{
			const float LowX = ClockTileStart[Tile % 2];
			const float LowY = ClockTileStart[Tile / 2];
			const bool bInLane = At.Y >= LowY - Radius && At.Y <= LowY + ClockTileSize + Radius;
			if (!bInLane || !DidClockWallCross(LowX, LowX + ClockTileSize, ClockDirection, ClockTimeBefore, ClockTimeNow, Pass, At.X, Radius)) continue;
			ClockHits[Pass].Add(Character);
			++NewHits;
		}
	}
	return NewHits;
}

bool AKPGameMode::DidClockWallCross(float Low, float High, float Direction, float TimeBefore, float TimeNow, int32 Pass, float X, float Radius)
{
	const float Start = ClockPassStart(Pass);
	const float Duration = ClockPassSeconds(Low, High);
	if (TimeNow < Start || TimeBefore > Start + Duration) return false; // this pass did not move in this frame

	const float WallBefore = ClockWallX(Low, High, Direction, FMath::Clamp(TimeBefore - Start, 0.f, Duration));
	const float WallNow = ClockWallX(Low, High, Direction, FMath::Clamp(TimeNow - Start, 0.f, Duration));
	const float Reach = 30.f + Radius; // half the wall and the size of the character
	return X >= FMath::Min(WallBefore, WallNow) - Reach && X <= FMath::Max(WallBefore, WallNow) + Reach;
}

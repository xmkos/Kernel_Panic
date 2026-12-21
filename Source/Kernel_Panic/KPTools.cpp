#include "KPTools.h"
#include "KPEnemy.h"
#include "KPGameMode.h"
#include "Components/CapsuleComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"

bool UKPTools::HitsWall(const UObject* WorldContext, const FVector& From, const FVector& To, FVector& HitPoint)
{
	FHitResult Hit;
	const bool bHit = WorldContext->GetWorld()->LineTraceSingleByObjectType(Hit, From, To, FCollisionObjectQueryParams(ECC_WorldStatic));
	HitPoint = bHit ? Hit.ImpactPoint : To;
	return bHit;
}

bool UKPTools::IsNearPlayer(const UObject* WorldContext, const FVector& Point, float Distance)
{
	const APawn* Player = UGameplayStatics::GetPlayerPawn(WorldContext, 0);
	if (!Player) return false;
	const FVector Middle = Player->GetActorLocation();
	const FVector HalfBody(0.f, 0.f, 80.f);
	return FMath::PointDistToSegment(Point, Middle - HalfBody, Middle + HalfBody) < Distance;
}

bool UKPTools::DoesFlightHitPlayer(const UObject* WorldContext, const FVector& From, const FVector& To, float Distance)
{
	const APawn* Player = UGameplayStatics::GetPlayerPawn(WorldContext, 0);
	if (!Player) return false;
	const FVector Middle = Player->GetActorLocation();
	const FVector HalfBody(0.f, 0.f, 80.f);
	FVector OnFlight, OnBody;
	FMath::SegmentDistToSegmentSafe(From, To, Middle - HalfBody, Middle + HalfBody, OnFlight, OnBody);
	return FVector::Dist(OnFlight, OnBody) < Distance;
}

void UKPTools::PlaceRing(UInstancedStaticMeshComponent* Ring, float Radius, int32 Parts)
{
	constexpr float MeshLength = 100.f, Overlap = 1.3f;
	const float PartLength = FMath::Clamp(2.f * PI * Radius / Parts / MeshLength * Overlap, 0.4f, 2.f);

	TArray<FTransform> Places;
	for (int32 i = 0; i < Parts; ++i)
	{
		const FRotator Direction(0.f, 360.f * i / Parts, 0.f);
		const FVector Place = Direction.Vector() * Radius + FVector(0.f, 0.f, 15.f);
		Places.Add(FTransform(Direction + FRotator(0.f, 90.f, 0.f), Place, FVector(PartLength, 0.5f, 0.45f)));
	}
	if (Ring->GetInstanceCount() == 0) Ring->AddInstances(Places, false);
	else Ring->BatchUpdateInstancesTransforms(0, Places, false, true, false);
}

bool UKPTools::DidRingHitPlayer(const UObject* WorldContext, const FVector& Center, float RadiusBefore, float RadiusNow)
{
	const ACharacter* Player = UGameplayStatics::GetPlayerCharacter(WorldContext, 0);
	if (!Player) return false;
	const FVector At = Player->GetActorLocation();
	const float FeetZ = At.Z - Player->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	if (AKPGameMode::IsAboveClockWall(FeetZ - Center.Z)) return false;
	return AKPEnemy::DidRingCross(RadiusBefore, RadiusNow, FVector::Dist2D(At, Center), Player->GetCapsuleComponent()->GetScaledCapsuleRadius());
}

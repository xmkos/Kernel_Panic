#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "KPTools.generated.h"

class UInstancedStaticMeshComponent;

// Helper nodes for the small Blueprints: the bolt, the shockwave and the logic bomb.
UCLASS()
class KERNEL_PANIC_API UKPTools : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** True if a wall, the floor or the core is between two points. HitPoint: where. */
	UFUNCTION(BlueprintCallable, Category = "Kernel Panic|Tools", meta = (WorldContext = "WorldContext"))
	static bool HitsWall(const UObject* WorldContext, const FVector& From, const FVector& To, FVector& HitPoint);

	/** True if the point is closer to the body of the player than Distance (cm). */
	UFUNCTION(BlueprintPure, Category = "Kernel Panic|Tools", meta = (WorldContext = "WorldContext"))
	static bool IsNearPlayer(const UObject* WorldContext, const FVector& Point, float Distance);

	/** True if something that flies from one point to the other comes closer to the body of the player than Distance (cm). */
	UFUNCTION(BlueprintPure, Category = "Kernel Panic|Tools", meta = (WorldContext = "WorldContext"))
	static bool DoesFlightHitPlayer(const UObject* WorldContext, const FVector& From, const FVector& To, float Distance);

	/** Puts the parts of a ring in a circle. They get longer when the ring grows, so it has no gaps. */
	UFUNCTION(BlueprintCallable, Category = "Kernel Panic|Tools")
	static void PlaceRing(UInstancedStaticMeshComponent* Ring, float Radius, int32 Parts);

	/** True if a ring on the floor reached the player in this frame. A jump is safe. */
	UFUNCTION(BlueprintPure, Category = "Kernel Panic|Tools", meta = (WorldContext = "WorldContext"))
	static bool DidRingHitPlayer(const UObject* WorldContext, const FVector& Center, float RadiusBefore, float RadiusNow);
};

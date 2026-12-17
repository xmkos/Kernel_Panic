#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "KPFx.generated.h"

class UStaticMeshComponent;
class UProceduralMeshComponent;

/**
 * One glowing shape (a cylinder, a sphere or the ribbon of a swing) that grows and fades.
 * BP_KPFx (Blueprint) plays it. AKPGameMode::SpawnFx keeps old ones and uses them again.
 */
UCLASS()
class KERNEL_PANIC_API AKPFx : public AActor
{
	GENERATED_BODY()

public:
	AKPFx();

	/** Starts the effect. The meshes are 100 cm big, so a scale of 2 is 200 cm. A dome pulses and destroys itself at the end. */
	UFUNCTION(BlueprintCallable, BlueprintImplementableEvent, Category = "Kernel Panic|Effects", meta = (ForceAsFunction))
	void Play(bool bSphere, const FVector& Location, const FRotator& Rotation, const FVector& FromScale, const FVector& ToScale, const FLinearColor& Color, float LifeSeconds, float StartOpacity, bool bIsDome);

	/** Shows the effect as the ribbon of a melee swing. */
	UFUNCTION(BlueprintCallable, BlueprintImplementableEvent, Category = "Kernel Panic|Effects", meta = (ForceAsFunction))
	void PlayArc(const FVector& Location, const FRotator& Rotation, float Radius, float ArcDegrees, const FLinearColor& Color);

	/** Builds the flat ribbon mesh: a part of a ring, its outer edge is the reach of the swing. */
	UFUNCTION(BlueprintCallable, Category = "Kernel Panic|Effects")
	void BuildArcMesh(float Radius, float ArcDegrees);

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Kernel Panic|Effects") TObjectPtr<UStaticMeshComponent> Mesh;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Kernel Panic|Effects") TObjectPtr<UProceduralMeshComponent> Arc;
};

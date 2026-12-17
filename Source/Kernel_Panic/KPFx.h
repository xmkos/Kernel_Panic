#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "KPFx.generated.h"

class UStaticMeshComponent;
class UProceduralMeshComponent;

// One glowing basic shape (cylinder, sphere or melee arc) that scales and fades over its life. Recycled by AKPGameMode::PlayFx.
// C++ shell so the enemies and tests can call it; the logic is in /Game/KernelPanic/Blueprints/BP_KPFx.
UCLASS()
class KERNEL_PANIC_API AKPFx : public AActor
{
	GENERATED_BODY()

public:
	AKPFx();
	// Scales are in mesh units (the engine shapes are 100 cm). bInDome: pulses, holds, fades at the end, and destroys itself instead of being recycled.
	UFUNCTION(BlueprintCallable, BlueprintImplementableEvent, Category = "Kernel Panic|FX", meta = (ForceAsFunction)) void Play(bool bSphere, const FVector& At, const FRotator& Rot, const FVector& S0, const FVector& S1, const FLinearColor& Color, float InLife, float InOpacity, bool bInDome);
	UFUNCTION(BlueprintCallable, BlueprintImplementableEvent, Category = "Kernel Panic|FX", meta = (ForceAsFunction)) void PlayArc(const FVector& At, const FRotator& Rot, float Radius, float ArcDeg, const FLinearColor& Color);

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Kernel Panic|FX") TObjectPtr<UStaticMeshComponent> Mesh;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Kernel Panic|FX") TObjectPtr<UProceduralMeshComponent> Arc;
};

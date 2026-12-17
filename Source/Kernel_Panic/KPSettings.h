#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "KPSettings.generated.h"

// Settings of the player. Saved in Saved/Config/.../GameUserSettings.ini.
UCLASS(config = GameUserSettings)
class KERNEL_PANIC_API UKPSettings : public UObject
{
	GENERATED_BODY()

public:
	UPROPERTY(config) float MouseSpeed = 1.f;  // 1 = normal
	UPROPERTY(config) float SoundVolume = 1.f; // 0..1
	UPROPERTY(config) float MusicVolume = 0.6f; // 0..1
	UPROPERTY(config) int32 RunsStarted = 0;

	static UKPSettings* Get() { return GetMutableDefault<UKPSettings>(); }

	UFUNCTION(BlueprintPure, Category = "Kernel Panic|Settings")
	static float GetMouseSpeed() { return Get()->MouseSpeed; }

	/** Remembers that this player knows the game. From the second run on there are virus strains. */
	UFUNCTION(BlueprintCallable, Category = "Kernel Panic|Settings")
	static void RememberRun()
	{
		if (GIsAutomationTesting) return;
		++Get()->RunsStarted;
		Get()->SaveConfig();
	}

	UFUNCTION(BlueprintCallable, Category = "Kernel Panic|Settings")
	static void ChangeMouseSpeed(float Change) { Set(Get()->MouseSpeed, Change, 0.2f, 3.f); }

	UFUNCTION(BlueprintCallable, Category = "Kernel Panic|Settings")
	static void ChangeSoundVolume(float Change) { Set(Get()->SoundVolume, Change, 0.f, 1.f); }

	UFUNCTION(BlueprintCallable, Category = "Kernel Panic|Settings")
	static void ChangeMusicVolume(float Change) { Set(Get()->MusicVolume, Change, 0.f, 1.f); }

private:
	static void Set(float& Value, float Change, float Min, float Max)
	{
		Value = FMath::Clamp(FMath::RoundToFloat((Value + Change) * 10.f) / 10.f, Min, Max);
		Get()->SaveConfig();
	}
};

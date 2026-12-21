#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "KPEnemy.h"
#include "KPRunStats.h"
#include "KPTypes.h"
#include "KPGameMode.generated.h"

class ACharacter;
class AKPFx;
class AStaticMeshActor;
class UAudioComponent;
class UMaterialInstanceDynamic;
class USoundBase;
class UStaticMesh;
class UStaticMeshComponent;

// One shot while it is being worked out: aim, hits so far, and where to draw the beams.
struct FKPShot
{
	APlayerController* Controller = nullptr;
	APawn* Shooter = nullptr;
	FVector Muzzle = FVector::ZeroVector;
	FVector Direction = FVector::ForwardVector;
	AKPEnemy* AssistTarget = nullptr;
	AKPEnemy* FirstEnemyHit = nullptr;
	FVector FirstHitAt = FVector::ZeroVector;
	int32 Hits = 0;
	bool bAssisted = false;
	bool bKilled = false;
	bool bWounded = false; // hit an enemy that is still alive
	TArray<FKPContact> Contacts;
	TArray<FVector> BeamEnds;
	TArray<FVector> LightningEnds;
};

/**
 * Rules of one run: defend the core through waves, pick 1 of 3 cards after each wave, beat a boss at the end of each level.
 * If the player or the core dies, the whole run starts again.
 *
 * How the work is split:
 *  - BP_KPGameMode (Blueprint) holds the rules and every number: what happens on a shot, a hit, a kill, a new wave, a card.
 *  - This class holds the state and the helper nodes the Blueprint uses: aiming maths, searching enemies, effects, camera shake, files.
 *
 * The helpers are in KPGameModeCombat.cpp, KPGameModeFeedback.cpp, KPGameModeHazards.cpp, KPGameModeStats.cpp and KPGameModeConsole.cpp.
 */
UCLASS()
class KERNEL_PANIC_API AKPGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	AKPGameMode();
	virtual void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) override;
	virtual void SetPlayerDefaults(APawn* PlayerPawn) override;
	virtual void Tick(float DeltaTime) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	enum { WavesPerLevel = 4 }; // three normal waves and the boss

	// ------------------------------------------------------------------------------------------------
	// Rules. Written in BP_KPGameMode.
	// ------------------------------------------------------------------------------------------------

	/** Before the start screen: picks the virus strain and the start weapons of this run. */
	UFUNCTION(BlueprintCallable, BlueprintImplementableEvent, Category = "1 Run", meta = (ForceAsFunction))
	void RollNewRun();

	/** Starts the run with kit 0 (ranged) or kit 1 (close). */
	UFUNCTION(BlueprintCallable, BlueprintImplementableEvent, Category = "1 Run", meta = (ForceAsFunction))
	void StartRun(int32 ChosenKit = 0);

	/** Gives the start weapon and the bonus of a kit. */
	UFUNCTION(BlueprintCallable, BlueprintImplementableEvent, Category = "1 Run", meta = (ForceAsFunction))
	void ApplyKit(int32 NewKit);

	/** After a map change: brings back the kit, the cards and the health. */
	UFUNCTION(BlueprintCallable, BlueprintImplementableEvent, Category = "1 Run", meta = (ForceAsFunction))
	void RestoreRun();

	UFUNCTION(BlueprintCallable, BlueprintImplementableEvent, Category = "1 Run", meta = (ForceAsFunction))
	void TravelToNextLevel();

	UFUNCTION(BlueprintCallable, BlueprintImplementableEvent, Category = "1 Run", meta = (ForceAsFunction))
	void WinRun();

	UFUNCTION(BlueprintCallable, BlueprintImplementableEvent, Category = "1 Run", meta = (ForceAsFunction))
	void LoseRun(const FString& Reason);

	/** Starts a new run on the first map. */
	UFUNCTION(BlueprintCallable, BlueprintImplementableEvent, Category = "1 Run", meta = (ForceAsFunction))
	void RestartRun();

	UFUNCTION(BlueprintCallable, BlueprintImplementableEvent, Category = "2 Waves", meta = (ForceAsFunction))
	void StartNextWave();

	/** An enemy is gone. bKilled is false when it only fell out of the map. */
	UFUNCTION(BlueprintCallable, BlueprintImplementableEvent, Category = "2 Waves", meta = (ForceAsFunction))
	void OnEnemyRemoved(AKPEnemy* Enemy, bool bKilled);

	/** Shows three upgrade cards and freezes the game. */
	UFUNCTION(BlueprintCallable, BlueprintImplementableEvent, Category = "3 Cards", meta = (ForceAsFunction))
	void OfferUpgrades();

	UFUNCTION(BlueprintCallable, BlueprintImplementableEvent, Category = "3 Cards", meta = (ForceAsFunction))
	void ChooseUpgrade(int32 Slot);

	/** Applies the effect of one card from the Cards table. */
	UFUNCTION(BlueprintCallable, BlueprintImplementableEvent, Category = "3 Cards", meta = (ForceAsFunction))
	void ApplyUpgrade(int32 CardIndex);

	/** One shot of the held ranged weapon. bBurstShot: a later shot of the same trigger pull. */
	UFUNCTION(BlueprintCallable, BlueprintImplementableEvent, Category = "4 Combat", meta = (ForceAsFunction))
	void Shoot(APlayerController* Shooter, bool bBurstShot = false);

	/** One attack with the held melee weapon. */
	UFUNCTION(BlueprintCallable, BlueprintImplementableEvent, Category = "4 Combat", meta = (ForceAsFunction))
	void Melee(APawn* Player);

	/** All damage to enemies goes through here. */
	UFUNCTION(BlueprintCallable, BlueprintImplementableEvent, Category = "4 Combat", meta = (ForceAsFunction))
	void DealEnemyDamage(AKPEnemy* Enemy, float Damage, AController* Attacker, AActor* Causer, EKPDealt Source = EKPDealt::Other);

	/** All damage to the player goes through here. From: where the hit came from. */
	UFUNCTION(BlueprintCallable, BlueprintImplementableEvent, Category = "4 Combat", meta = (ForceAsFunction))
	void HurtPlayer(float Amount, EKPDmgSrc Source = EKPDmgSrc::Other, const FVector& From = FVector::ZeroVector);

	/** All damage to the core goes through here. */
	UFUNCTION(BlueprintCallable, BlueprintImplementableEvent, Category = "4 Combat", meta = (ForceAsFunction))
	void HurtCore(float Amount, EKPDmgSrc Source = EKPDmgSrc::Other);

	/** Protects the core for a few seconds and pushes enemies away. */
	UFUNCTION(BlueprintCallable, BlueprintImplementableEvent, Category = "4 Combat", meta = (ForceAsFunction))
	void ActivateFirewall(APawn* Player);

	/** Ransomware attack. Ability 0 = shoot, 1 = melee, 2 = firewall. */
	UFUNCTION(BlueprintCallable, BlueprintImplementableEvent, Category = "4 Combat", meta = (ForceAsFunction))
	void LockAbility(int32 Ability, float Seconds);

	/** Sound, shake and jump hint when the Corrupted File hits the floor. */
	UFUNCTION(BlueprintCallable, BlueprintImplementableEvent, Category = "4 Combat", meta = (ForceAsFunction))
	void OnBossSlam();

	/** Starts the danger zone event of this map. */
	UFUNCTION(BlueprintCallable, BlueprintImplementableEvent, Category = "5 Hazards", meta = (ForceAsFunction))
	void StartHazard();

	// ------------------------------------------------------------------------------------------------
	// Helper nodes: run
	// ------------------------------------------------------------------------------------------------

	/** True while the player can fight: started, not paused, not won, not lost. */
	UFUNCTION(BlueprintPure, Category = "Kernel Panic|Run")
	bool IsFighting() const;

	/** Pauses or continues the run. Also shifts the real-time timers, so nothing runs out during a pause. */
	UFUNCTION(BlueprintCallable, Category = "Kernel Panic|Run")
	void TogglePause();

	/** Freezes the game and the run clock while the player chooses a card. */
	UFUNCTION(BlueprintCallable, Category = "Kernel Panic|Run")
	void FreezeForCards(bool bFreeze);

	/** Lets the player move and look again after the start screen. */
	UFUNCTION(BlueprintCallable, Category = "Kernel Panic|Run")
	void UnlockPlayerControls();

	/** The run is over: the drone stays where it is. */
	UFUNCTION(BlueprintCallable, Category = "Kernel Panic|Run")
	void LockPlayerControls();

	UFUNCTION(BlueprintCallable, Category = "Kernel Panic|Run")
	void MultiplyWalkSpeed(float Factor);

	/** Adds health, up to the maximum. */
	UFUNCTION(BlueprintCallable, Category = "Kernel Panic|Run")
	void HealPlayer(float Amount);

	/** Keeps the run in memory while the next map loads. */
	UFUNCTION(BlueprintCallable, Category = "Kernel Panic|Run")
	void SaveRunForNextLevel();

	/** Reads back what SaveRunForNextLevel kept. Also sets the wave, the kills and the picked cards. */
	UFUNCTION(BlueprintCallable, Category = "Kernel Panic|Run")
	void LoadSavedRun(int32& CarriedKit, float& CarriedHealth, float& CarriedCoreHealth, float& CarriedRunTime);

	UFUNCTION(BlueprintCallable, Category = "Kernel Panic|Run")
	void ClearSavedRun();

	// ------------------------------------------------------------------------------------------------
	// Helper nodes: waves and cards
	// ------------------------------------------------------------------------------------------------

	/** Counts the wave up. On a later map it starts at the first wave of that map. */
	UFUNCTION(BlueprintCallable, Category = "Kernel Panic|Waves")
	void BeginWave();

	/** Puts the core at the KP_Core marker of the map, or in front of the player. */
	UFUNCTION(BlueprintCallable, Category = "Kernel Panic|Waves")
	void SpawnCore(APawn* Player);

	/** Adds one enemy to the wave. The result is empty if there was no room. */
	UFUNCTION(BlueprintCallable, Category = "Kernel Panic|Waves")
	AKPEnemy* SpawnEnemy(EKPEnemyType Type, const FVector& Location);

	/** Random free floor point near a spawn marker and away from the player. */
	UFUNCTION(BlueprintCallable, BlueprintPure = false, Category = "Kernel Panic|Waves")
	FVector FindSpawnPoint() const;

	/** Takes an enemy out of the wave count. The boss bar moves to the next boss, if there is one. */
	UFUNCTION(BlueprintCallable, Category = "Kernel Panic|Waves")
	void RemoveEnemy(AKPEnemy* Enemy);

	UFUNCTION(BlueprintPure, Category = "Kernel Panic|Waves")
	bool IsBossWave() const { return Wave > 0 && Wave % WavesPerLevel == 0; }

	/** The level of a wave: waves 1-4, 5-8 and 9-12. */
	UFUNCTION(BlueprintPure, Category = "Kernel Panic|Waves")
	FKPLevel GetLevelInfo(int32 WaveNumber) const;

	/** Picks three different cards. Cards that fit the kit come more often; an empty weapon slot gets help. */
	UFUNCTION(BlueprintCallable, Category = "Kernel Panic|Cards")
	void DrawCards();

	UFUNCTION(BlueprintPure, Category = "Kernel Panic|Cards")
	bool IsWeaponCard(int32 CardIndex) const { return UpgradeKind(CardIndex) <= EKPCardKind::Melee; }

	/** True for the first run of a player and for tests: no virus strain, normal start weapons. */
	UFUNCTION(BlueprintPure, Category = "Kernel Panic|Run")
	static bool WantsPlainRun();

	/** The virus strain of this run. */
	UFUNCTION(BlueprintPure, Category = "Kernel Panic|Run")
	FKPStrain GetStrain() const { return Strains.IsValidIndex(Strain) ? Strains[Strain] : FKPStrain(); }

	/** Puts the card's weapon in the ranged or melee slot. */
	UFUNCTION(BlueprintCallable, Category = "Kernel Panic|Cards")
	void EquipWeapon(const FKPCard& Card);

	// ------------------------------------------------------------------------------------------------
	// Helper nodes: shooting
	// ------------------------------------------------------------------------------------------------

	UFUNCTION(BlueprintPure, Category = "Kernel Panic|Shooting")
	bool HasRangedWeapon() const { return RangedWeapons.IsValidIndex(RangedWeapon); }

	UFUNCTION(BlueprintPure, Category = "Kernel Panic|Shooting")
	FKPRanged GetRangedStats() const { return HasRangedWeapon() ? RangedWeapons[RangedWeapon] : FKPRanged(); }

	/** Step 1 of a shot: aims from the shoulder to the crosshair, with soft aim assist. */
	UFUNCTION(BlueprintCallable, Category = "Kernel Panic|Shooting")
	void AimShot(APlayerController* Shooter, bool bBurstShot);

	/** Step 2: one ray. Damages the enemies on its line. */
	UFUNCTION(BlueprintCallable, Category = "Kernel Panic|Shooting")
	void FireRay(const FKPRanged& WeaponStats);

	/** Step 3, only some weapons: lightning from the first enemy hit to its nearest neighbours. */
	UFUNCTION(BlueprintCallable, Category = "Kernel Panic|Shooting")
	void JumpLightning(const FKPRanged& WeaponStats);

	/** Step 4: beams, muzzle flash, hit marker, camera kick and hit sound. */
	UFUNCTION(BlueprintCallable, Category = "Kernel Panic|Shooting")
	void ShowShot(const FKPRanged& WeaponStats);

	/** The other shots of a burst weapon follow on a timer. */
	UFUNCTION(BlueprintCallable, Category = "Kernel Panic|Shooting")
	void QueueBurst(int32 ExtraShots);

	UFUNCTION(BlueprintCallable, Category = "Kernel Panic|Shooting")
	void PushPlayerBack(float Speed);

	// ------------------------------------------------------------------------------------------------
	// Helper nodes: melee
	// ------------------------------------------------------------------------------------------------

	UFUNCTION(BlueprintPure, Category = "Kernel Panic|Melee")
	bool HasMeleeWeapon() const { return MeleeWeapons.IsValidIndex(MeleeWeapon); }

	UFUNCTION(BlueprintPure, Category = "Kernel Panic|Melee")
	FKPMelee GetMeleeStats() const { return HasMeleeWeapon() ? MeleeWeapons[MeleeWeapon] : FKPMelee(); }

	/** Starts one attack: counts it and throws the player forward. */
	UFUNCTION(BlueprintCallable, Category = "Kernel Panic|Melee")
	void StartMeleeAttack(APawn* Player, float LungeSpeed);

	/** Living enemies in front of the player, inside the reach (cm) and the arc of a swing. */
	UFUNCTION(BlueprintCallable, BlueprintPure = false, Category = "Kernel Panic|Melee")
	TArray<AKPEnemy*> FindEnemiesInSwing(APawn* Player, float Reach, float ArcDegrees) const;

	/** One melee hit: damage, statistics and the place for the impact effect. */
	UFUNCTION(BlueprintCallable, Category = "Kernel Panic|Melee")
	void StrikeEnemy(AKPEnemy* Enemy, float Damage, APawn* Player, float Knockback);

	/** Swing ribbon, impacts, hit marker, camera kick and sounds. ComboStep is 0 for weapons without a combo. */
	UFUNCTION(BlueprintCallable, Category = "Kernel Panic|Melee")
	void ShowSwing(APawn* Player, float Reach, int32 ComboStep);

	/** Moves the combo one step: 1 = left cut, 2 = right cut, 3 = finisher. Starts again after 1.2 s without a swing. */
	UFUNCTION(BlueprintCallable, Category = "Kernel Panic|Melee")
	int32 NextComboStep();

	/** Throws the player forward, up to the first wall. Returns the living enemies on the line. */
	UFUNCTION(BlueprintCallable, Category = "Kernel Panic|Melee")
	TArray<AKPEnemy*> StartDash(APawn* Player, float Length);

	/** Hit marker and sounds of a dash. The trail appears while the player flies. */
	UFUNCTION(BlueprintCallable, Category = "Kernel Panic|Melee")
	void ShowDash();

	// ------------------------------------------------------------------------------------------------
	// Helper nodes: damage
	// ------------------------------------------------------------------------------------------------

	/** Living enemies around a point. The height does not count. */
	UFUNCTION(BlueprintCallable, BlueprintPure = false, Category = "Kernel Panic|Damage")
	TArray<AKPEnemy*> FindEnemiesNear(const FVector& Center, float Radius) const;

	/** Takes health from an enemy and counts the damage. Returns true if this hit killed it. Use DealEnemyDamage for attacks. */
	UFUNCTION(BlueprintCallable, Category = "Kernel Panic|Damage")
	bool ApplyEnemyDamage(AKPEnemy* Enemy, float Damage, AController* Attacker, AActor* Causer, EKPDealt Source);

	UFUNCTION(BlueprintPure, Category = "Kernel Panic|Damage")
	static bool IsEnemyAlive(const AKPEnemy* Enemy) { return IsValid(Enemy) && !Enemy->IsDead(); }

	/** False during a pause, after the run, with kp.God, and for a short time after a dash. */
	UFUNCTION(BlueprintPure, Category = "Kernel Panic|Damage")
	bool CanPlayerBeHurt() const;

	/** Several bolts of one fan can arrive together. Only the first one counts, for a moment. */
	UFUNCTION(BlueprintCallable, Category = "Kernel Panic|Damage")
	bool CanBoltHurt();

	/** False during a pause, after the run, with kp.God, and under the firewall. */
	UFUNCTION(BlueprintPure, Category = "Kernel Panic|Damage")
	bool CanCoreBeHurt() const;

	UFUNCTION(BlueprintCallable, Category = "Kernel Panic|Damage")
	void UnlockAllAbilities();

	// ------------------------------------------------------------------------------------------------
	// Helper nodes: hazards
	// ------------------------------------------------------------------------------------------------

	/** Finds the danger zones that are placed in this map. */
	UFUNCTION(BlueprintCallable, Category = "Kernel Panic|Hazards")
	void FindHazardZones();

	/** The kind of hazard this map can start now. None = the map has none, or one is already active. */
	UFUNCTION(BlueprintCallable, BlueprintPure = false, Category = "Kernel Panic|Hazards")
	EKPHazard PickHazard() const;

	/** The table row of the active hazard. */
	UFUNCTION(BlueprintPure, Category = "Kernel Panic|Hazards")
	FKPHazardStats GetHazardStats() const;

	/** Makes a hazard active and starts its warning glow. */
	UFUNCTION(BlueprintCallable, Category = "Kernel Panic|Hazards")
	void BeginHazard(EKPHazard Kind);

	/** True when the next hazard should start now. */
	UFUNCTION(BlueprintPure, Category = "Kernel Panic|Hazards")
	bool IsHazardDue() const;

	/** Glow, moving clock walls, and the end of the event. */
	UFUNCTION(BlueprintCallable, Category = "Kernel Panic|Hazards")
	void UpdateHazardLook();

	/** True while the zones hurt, after the warning. */
	UFUNCTION(BlueprintPure, Category = "Kernel Panic|Hazards")
	bool IsHazardLive() const;
	bool IsInHazardZone(const FVector& Feet) const;
	void UpdateMusicVolume();

	/** How much hazard damage someone takes in this frame: seconds in a zone, or the number of clock walls that hit. 0 = safe. */
	UFUNCTION(BlueprintCallable, Category = "Kernel Panic|Hazards")
	float GetHazardTouch(ACharacter* Character);

	/** Slows the player while overheated. A fan pad cools the player down. */
	UFUNCTION(BlueprintCallable, Category = "Kernel Panic|Hazards")
	void UpdateOverheat();

	// ------------------------------------------------------------------------------------------------
	// Helper nodes: sound, effects and camera
	// ------------------------------------------------------------------------------------------------

	/** Pitch 0 = normal pitch, with a small random change for weapon sounds. */
	UFUNCTION(BlueprintCallable, Category = "Kernel Panic|Feedback")
	void PlaySfx(EKPSfx Sound, float Volume = 1.f, float Pitch = 0.f);

	/** Changes the music with a short fade. Empty = silence. */
	UFUNCTION(BlueprintCallable, Category = "Kernel Panic|Feedback")
	void PlayMusic(USoundBase* Track);

	/** Big text in the upper middle of the screen. */
	UFUNCTION(BlueprintCallable, Category = "Kernel Panic|Feedback")
	void ShowBanner(const FString& Text, double Seconds);

	/** Nearly freezes the game for a moment, so a hit feels heavy. */
	UFUNCTION(BlueprintCallable, Category = "Kernel Panic|Feedback")
	void HitStop(double Seconds, float Speed = 0.05f);

	/** Camera shake from 0 to 1. Kick: the direction in which the camera jumps. */
	UFUNCTION(BlueprintCallable, Category = "Kernel Panic|Feedback")
	void AddCameraShake(float Amount, const FVector& Kick = FVector::ZeroVector);

	/** Red edges, shake and sound. Small hits are collected, so touching an enemy does not shake every frame. */
	UFUNCTION(BlueprintCallable, Category = "Kernel Panic|Feedback")
	void ShowPlayerHurt(float Amount, const FVector& From);

	UFUNCTION(BlueprintCallable, Category = "Kernel Panic|Feedback")
	void ShowCoreHurt();

	/** Flash, ring, freeze and sound when an enemy dies. Fast kills in a row get a higher sound. */
	UFUNCTION(BlueprintCallable, Category = "Kernel Panic|Feedback")
	void ShowKill(AKPEnemy* Enemy);

	/** The blue dome around the core. */
	UFUNCTION(BlueprintCallable, Category = "Kernel Panic|Feedback")
	void ShowFirewall();

	/** Quiet click for an empty weapon slot. */
	UFUNCTION(BlueprintCallable, Category = "Kernel Panic|Feedback")
	void PlayDenied();

	UFUNCTION(BlueprintCallable, Category = "Kernel Panic|Feedback")
	AKPFx* SpawnSphere(const FVector& At, float StartRadius, float EndRadius, const FLinearColor& Color, float Opacity, float Life);

	UFUNCTION(BlueprintCallable, Category = "Kernel Panic|Feedback")
	AKPFx* SpawnBeam(const FVector& From, const FVector& To, float StartWidth, float EndWidth, const FLinearColor& Color, float Opacity, float Life);

	/** Sphere that grows and fades. Big ones also throw out six short beams. */
	UFUNCTION(BlueprintCallable, Category = "Kernel Panic|Feedback")
	void SpawnBurst(const FVector& At, float StartRadius, float EndRadius, const FLinearColor& Color, float Life);

	// One effect from a pool of MaxFx actors; when all are in use, the oldest one starts again. A dome is always a new actor.
	AKPFx* SpawnFx(bool bSphere, const FVector& At, const FRotator& Rotation, const FVector& StartScale, const FVector& EndScale, const FLinearColor& Color, float Life, float Opacity, bool bDome);
	void SpawnGlowBeam(const FVector& From, const FVector& To, float Width, const FLinearColor& Color, float Life);

	void TickBurst(APlayerController* Shooter);
	void TickDash(bool bForceEnd = false);
	void UpdateHitStop(double Now);

	// ------------------------------------------------------------------------------------------------
	// Questions about the run (rules, screen, enemies, tests)
	// ------------------------------------------------------------------------------------------------

	UFUNCTION(BlueprintPure, Category = "Kernel Panic|Query") AActor* GetCore() const { return Core; }
	UFUNCTION(BlueprintPure, Category = "Kernel Panic|Query") bool HasStarted() const { return bStarted; }
	UFUNCTION(BlueprintPure, Category = "Kernel Panic|Query") bool IsRunPaused() const; // the pause menu, not the card screen
	UFUNCTION(BlueprintPure, Category = "Kernel Panic|Query") bool IsRunLost() const { return bRunLost; }
	UFUNCTION(BlueprintPure, Category = "Kernel Panic|Query") bool IsRunWon() const { return bRunWon; }
	UFUNCTION(BlueprintPure, Category = "Kernel Panic|Query") bool IsFirewallUp() const;
	UFUNCTION(BlueprintPure, Category = "Kernel Panic|Query") bool IsLocked(int32 Ability) const;
	UFUNCTION(BlueprintPure, Category = "Kernel Panic|Query") float GetShotInterval() const;  // seconds between two shots
	UFUNCTION(BlueprintPure, Category = "Kernel Panic|Query") float GetMeleeInterval() const; // seconds between two swings
	UFUNCTION(BlueprintPure, Category = "Kernel Panic|Query") float GetRunTime() const;
	UFUNCTION(BlueprintPure, Category = "Kernel Panic|Query") static double RealNow(); // keeps running during pause and hit-stop
	UFUNCTION(BlueprintPure, Category = "Kernel Panic|Query") FString GetWeaponName() const { return HasRangedWeapon() ? RangedWeapons[RangedWeapon].Name : TEXT("none"); }
	UFUNCTION(BlueprintPure, Category = "Kernel Panic|Query") FString GetMeleeWeaponName() const { return HasMeleeWeapon() ? MeleeWeapons[MeleeWeapon].Name : TEXT("none"); }

	// The wave number keeps counting over all levels, so the game gets harder.
	UFUNCTION(BlueprintPure, Category = "Kernel Panic|Query") static int32 LevelOf(int32 WaveNumber) { return FMath::Clamp((WaveNumber - 1) / WavesPerLevel, 0, 2); }
	UFUNCTION(BlueprintPure, Category = "Kernel Panic|Query") static int32 WaveInLevel(int32 WaveNumber) { return (FMath::Max(WaveNumber, 1) - 1) % WavesPerLevel + 1; }

	// The wave for the screen. After a map change the next wave already counts, or the old level name would stay for two seconds.
	int32 GetShownWave() const { return Wave == 0 || (IsBossWave() && EnemiesAlive == 0 && !bChoosingUpgrade && !bRunWon && !bRunLost) ? Wave + 1 : Wave; }

	float LockTimeLeft(int32 Ability) const;
	float GetAbilityCooldown(int32 Ability) const;
	float GetAbilityReadyFraction(int32 Ability) const;
	float GetFirewallTimeLeft() const { return FMath::Max(0.f, (float)(FirewallUntil - GameNow())); }
	float GetFirewallCooldown() const { return FMath::Max(0.f, FirewallCooldown); }
	float OverheatLeft() const; // seconds, 0 = cool
	bool IsOverheated() const { return OverheatLeft() > 0.f; }
	bool IsClockActive() const { return Hazard == EKPHazard::Clock; } // the Rootkit waits with its floor attacks
	float GetRestartTimeLeft() const;
	const FString& GetFailureReason() const { return FailureReason; }
	AKPEnemy* GetBoss() const { return Boss.Get(); }
	int32 GetRangedWeapon() const { return RangedWeapon; }
	int32 GetMeleeWeapon() const { return MeleeWeapon; }
	FString BestCard() const; // first weapon card, else the first card, else "none"
	int32 NumUpgrades() const { return Cards.Num(); }
	FString UpgradeName(int32 Index) const { return Cards.IsValidIndex(Index) ? Cards[Index].Name : FString(); }
	EKPCardKind UpgradeKind(int32 Index) const { return Cards.IsValidIndex(Index) ? Cards[Index].Kind : EKPCardKind::Utility; }
	int32 UpgradeAffinity(int32 Index) const { return Cards.IsValidIndex(Index) ? Cards[Index].Affinity : 0; }

	// Clock hazard, in cm and seconds. A 60 cm thick wall crosses a floor tile [Low, High] in X at 10 m/s. The second pass starts 2.5 s after the first.
	static float ClockPassSeconds(float Low, float High) { return (High - Low + 60.f) / 1000.f; }
	static float ClockPassStart(int32 Pass) { return 2.5f * Pass; }
	static float ClockWallX(float Low, float High, float Direction, float PassTime) { return Direction > 0.f ? Low - 30.f + 1000.f * PassTime : High + 30.f - 1000.f * PassTime; }
	static bool IsAboveClockWall(float FeetZ) { return FeetZ > 45.f; }
	static bool DidClockWallCross(float Low, float High, float Direction, float TimeBefore, float TimeNow, int32 Pass, float X, float Radius);

	// ------------------------------------------------------------------------------------------------
	// Statistics of the run
	// ------------------------------------------------------------------------------------------------

	UFUNCTION(BlueprintCallable, Category = "Kernel Panic|Stats") void RecordStat(EKPStat Which, int32 Amount = 1);
	UFUNCTION(BlueprintCallable, Category = "Kernel Panic|Stats") void RecordPlayerDamage(EKPDmgSrc Source, float Amount) { Stats.DamageTaken[(int32)Source] += Amount; }
	UFUNCTION(BlueprintCallable, Category = "Kernel Panic|Stats") void RecordCoreDamage(EKPDmgSrc Source, float Amount) { Stats.CoreDamage[(int32)Source] += Amount; }
	UFUNCTION(BlueprintCallable, Category = "Kernel Panic|Stats") void RecordKill(EKPEnemyType Type) { ++Kills; ++Stats.KillsByType[(int32)Type]; }
	UFUNCTION(BlueprintCallable, Category = "Kernel Panic|Stats") void RecordWaveEnd();
	UFUNCTION(BlueprintCallable, Category = "Kernel Panic|Stats") void RecordCard(int32 CardIndex);

	/** Stops the run clock, writes the run to Saved/Analytics and updates the best-runs list. */
	UFUNCTION(BlueprintCallable, Category = "Kernel Panic|Stats") void SaveRunResult(const FString& Result, bool bWon);

	static void InsertRecord(TArray<FKPRecord>& Records, const FKPRecord& Run); // best run first, at most KPMaxRecords

	// ------------------------------------------------------------------------------------------------
	// Console commands for testing
	// ------------------------------------------------------------------------------------------------

	void DebugJumpToWave(int32 NewWave);
	void DebugKillAll();
	void DebugHazard();
	static bool bGodMode; // kp.God: no damage to the player and the core

	/** Test: start the run at this wave. 4, 8 and 12 are the bosses. */
	UPROPERTY(EditAnywhere, Category = "Debug")
	int32 DebugStartWave = 0;

	// ------------------------------------------------------------------------------------------------
	// Tables. The values are in the class defaults of BP_KPGameMode.
	// ------------------------------------------------------------------------------------------------

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tables") TArray<FKPLevel> Levels;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tables") TArray<FKPKit> Kits;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tables") TArray<FKPCard> Cards;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tables") TArray<FKPRanged> RangedWeapons;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tables") TArray<FKPMelee> MeleeWeapons;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tables") FKPMelee ComboFinisher;             // only ArcColor and Attack are used
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tables") TArray<FKPEnemyStats> EnemyStats;   // one row per EKPEnemyType
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tables") TArray<FKPHazardStats> HazardStats; // one row per EKPHazard
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tables") TArray<FKPStrain> Strains;          // row 0 = no strain
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tables") float EnemyHealthPerWave = 0.15f;   // 0.15 = +15% per wave
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tables") int32 FinalWave = 12;                // the run is won after this wave

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Assets") TArray<TObjectPtr<USoundBase>> Sounds; // one row per EKPSfx
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Assets") TObjectPtr<UStaticMesh> HeroMesh;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Assets") TObjectPtr<UStaticMesh> CoreMesh;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Assets") TObjectPtr<UStaticMesh> ClockWallMesh;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Assets") TSubclassOf<AKPFx> FxClass;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Assets") TSubclassOf<AActor> BoltClass;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Assets") TSubclassOf<AActor> ShockwaveClass;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Assets") TSubclassOf<AActor> LogicBombClass;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Assets") TObjectPtr<USoundBase> MenuMusic;
	UPROPERTY(EditAnywhere, Category = "Assets") int32 MaxFx = 96;

	// ------------------------------------------------------------------------------------------------
	// Player numbers. These are the start values; kits and cards change them during a run.
	// ------------------------------------------------------------------------------------------------

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Player|Health") float PlayerHealth = 100.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Player|Health") float PlayerMaxHealth = 100.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Player|Health") float Shield = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Player|Health") float MaxShield = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Player|Health") float RegenPerSec = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Player|Health") float HealPerKill = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Player|Health") float HealPerHit = 0.f; // melee hits

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Player|Shooting") float ShotDamage = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Player|Shooting") float FireInterval = 0.25f; // seconds
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Player|Shooting") float ShotRadius = 20.f;    // cm, near misses still hit
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Player|Shooting") int32 Pierce = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Player|Shooting") float CritChance = 0.f;     // 0..1, double damage
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Player|Shooting") float ChainDamage = 0.f;    // damage around a killed enemy
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Player|Shooting") float AimAssist = 0.5f;     // 0..1
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Player|Shooting") float MaxAssistDegrees = 9.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Player|Melee") float MeleeDamage = 4.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Player|Melee") float MeleeRange = 220.f;     // cm
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Player|Melee") float MeleeInterval = 0.55f;  // seconds

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Player|Firewall") float FirewallDuration = 6.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Player|Firewall") float FirewallCooldownTime = 30.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Player|Firewall") float FirewallRadius = 600.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Player|Firewall") float FirewallHealPerSec = 12.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Player|Firewall") float FirewallBurstDamage = 2.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Core") float CoreHealth = 400.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Core") float CoreMaxHealth = 400.f;

	UPROPERTY(EditAnywhere, Category = "Camera") FVector BaseSocketOffset = FVector(0.f, 80.f, 40.f); // over the right shoulder
	UPROPERTY(EditAnywhere, Category = "Camera") float FieldOfView = 70.f;

	// ------------------------------------------------------------------------------------------------
	// State that the rules read and write
	// ------------------------------------------------------------------------------------------------

	UPROPERTY(Transient, BlueprintReadWrite, Category = "State") int32 Wave = 0;
	UPROPERTY(Transient, BlueprintReadWrite, Category = "State") int32 EnemiesAlive = 0;       // enemies left in this wave
	UPROPERTY(Transient, BlueprintReadWrite, Category = "State") int32 Kills = 0;
	UPROPERTY(Transient, BlueprintReadWrite, Category = "State") int32 Kit = -1;        // -1 = not chosen, 0 = ranged, 1 = close
	UPROPERTY(Transient, BlueprintReadWrite, Category = "State") int32 RangedWeapon = 0;      // row in RangedWeapons, -1 = empty slot
	UPROPERTY(Transient, BlueprintReadWrite, Category = "State") int32 MeleeWeapon = 0; // row in MeleeWeapons, -1 = empty slot
	UPROPERTY(Transient, BlueprintReadWrite, Category = "State") int32 Strain = 0;             // row in Strains
	UPROPERTY(Transient, BlueprintReadWrite, Category = "State") int32 StartRangedWeapon = 0;  // row in RangedWeapons, for kit 0
	UPROPERTY(Transient, BlueprintReadWrite, Category = "State") int32 StartMeleeWeapon = 0;   // row in MeleeWeapons, for kit 1
	UPROPERTY(Transient, BlueprintReadWrite, Category = "State") double StrainRuleReadyAt = 0.0; // game time, some strain rules need a pause
	UPROPERTY(Transient, BlueprintReadWrite, Category = "State") TArray<int32> UpgradeOffer; // the three cards on the screen
	UPROPERTY(Transient, BlueprintReadWrite, Category = "State") TArray<int32> PickedCards;
	UPROPERTY(Transient, BlueprintReadWrite, Category = "State") TObjectPtr<AActor> Core;

	UPROPERTY(Transient, BlueprintReadWrite, Category = "State") bool bStarted = false;
	UPROPERTY(Transient, BlueprintReadWrite, Category = "State") bool bRunWon = false;
	UPROPERTY(Transient, BlueprintReadWrite, Category = "State") bool bRunLost = false;
	UPROPERTY(Transient, BlueprintReadWrite, Category = "State") bool bChoosingUpgrade = false;
	UPROPERTY(Transient, BlueprintReadWrite, Category = "State") bool bWaitForTriggerRelease = false; // the click on a card must not shoot
	UPROPERTY(Transient, BlueprintReadWrite, Category = "State") bool bSlamHintShown = false;
	UPROPERTY(Transient, BlueprintReadOnly, Category = "State") bool bTraveling = false; // the next map is opening
	UPROPERTY(Transient, BlueprintReadWrite, Category = "State") FString FailureReason;

	UPROPERTY(Transient, BlueprintReadWrite, Category = "State|Timers") float WaveDelay = 2.f;       // seconds until the next wave
	UPROPERTY(Transient, BlueprintReadWrite, Category = "State|Timers") float FireCooldown = 0.f;
	UPROPERTY(Transient, BlueprintReadWrite, Category = "State|Timers") float MeleeCooldown = 0.f;
	UPROPERTY(Transient, BlueprintReadWrite, Category = "State|Timers") float FirewallCooldown = 0.f;
	UPROPERTY(Transient, BlueprintReadWrite, Category = "State|Timers") double FirewallUntil = -1.0; // game time
	UPROPERTY(Transient, BlueprintReadWrite, Category = "State|Timers") double OverheatUntil = 0.0;  // game time
	UPROPERTY(Transient, BlueprintReadWrite, Category = "State|Timers") TArray<double> LockedUntil = { 0.0, 0.0, 0.0 }; // game time, per ability
	UPROPERTY(Transient, BlueprintReadWrite, Category = "State|Timers") double LastHurtTime = 0.0;   // real time
	UPROPERTY(Transient, BlueprintReadWrite, Category = "State|Timers") double RunStartedAt = 0.0;   // real time
	UPROPERTY(Transient, BlueprintReadWrite, Category = "State|Timers") double RestartAt = 0.0;      // real time, after a lost run
	UPROPERTY(Transient, BlueprintReadWrite, Category = "State|Timers") int32 ChainDepth = 0;        // chain explosions inside chain explosions

	// ------------------------------------------------------------------------------------------------
	// State that only C++ uses
	// ------------------------------------------------------------------------------------------------

	FKPRunStats Stats;
	TWeakObjectPtr<AKPEnemy> Boss; // the boss bar shows this one
	/** This run comes from the level before, so there is no start page. */
	UPROPERTY(Transient, BlueprintReadOnly, Category = "State") bool bCarryPending = false; // this map was opened by TravelToNextLevel
	float FinalRunTime = 0.f;

	// Screen
	FString Banner;
	double BannerStartedAt = 0.0, BannerUntil = 0.0;
	double HitMarkerUntil = 0.0;
	bool bHitMarkerKill = false;
	double HurtFlashUntil = 0.0;
	float HurtFlashAlpha = 0.42f;
	bool bNewRecordWave = false, bNewRecordKills = false, bNewRecordTime = false;

	// Camera shake and hit-stop use real time, so they also work while the game is frozen.
	float Trauma = 0.f;
	double HitStopUntil = 0.0;

	// Attacks that last longer than one frame
	int32 BurstLeft = 0;
	double BurstNextAt = 0.0;
	int32 ComboStep = 0;         // last step of the melee combo, 0 = none
	bool bFinalBossDying = false; // the run is as good as won: nothing can hurt any more
	double LastBoltHitAt = -1.0;
	double DashGraceUntil = 0.0; // the player takes no damage until then

	/** The hazard that runs now: warning or live. */
	UPROPERTY(Transient, BlueprintReadOnly, Category = "State") EKPHazard Hazard = EKPHazard::None;
	double HazardNextAt = -1.0;

	UPROPERTY(Transient) TArray<TObjectPtr<AKPFx>> FxPool;

private:
	APlayerController* GetPlayer() const;
	ACharacter* GetHero() const;
	double GameNow() const;

	// Run (KPGameMode.cpp)
	void SetupHero(ACharacter* Hero);
	void TickPlayerTimers(float DeltaTime);
	void ShiftRealTimers(double Seconds);

	// Combat (KPGameModeCombat.cpp)
	AKPEnemy* FindAssistTarget(const FVector& CameraAt, const FVector& LookDirection, float MinDistance) const;
	void AddShotHit(AKPEnemy* Enemy, const FVector& At, float Distance, float Damage);
	void DrawLightning(const FVector& From, const FVector& To, const FKPRanged& WeaponStats);
	void MarkHit(bool bKill, double Seconds);

	// Feedback (KPGameModeFeedback.cpp)
	void TickFeedback(APawn* Player);
	void UpdateShake(APawn* Player);
	void UpdateHeroHover(APawn* Player);
	void UpdateHeartbeat();
	void ShowImpacts(const FKPAtk& Attack, TArray<FKPContact> Contacts);
	void ShakeFor(const FKPAtk& Attack, int32 Outcome, const FVector& Kick, float AlreadyShaken = 0.f);
	void SpawnRibbon(const FVector& At, const FRotator& Rotation, float Radius, float ArcDegrees, const FLinearColor& Color);

	// Hazards (KPGameModeHazards.cpp)
	FLinearColor GetHazardColor() const;
	void MoveClockWalls();
	void FlashHazardZones();
	int32 CountClockHits(ACharacter* Character);

	// Statistics (KPGameModeStats.cpp)
	void WriteRunLine(const FString& Result);
	void SaveRecord(bool bWon);

	// One melee attack while it is being worked out
	struct FStrike
	{
		TArray<FKPContact> Contacts;
		int32 Hits = 0;
		bool bKilled = false;
		int32 Outcome() const { return Hits == 0 ? 0 : bKilled ? 2 : 1; } // 0 miss, 1 hit, 2 kill
	};

	struct FDash
	{
		bool bActive = false;
		double StartedAt = 0.0;
		float Length = 0.f;
		int32 TrailParts = 0, TrailPartsDone = 0;
		FVector From = FVector::ZeroVector, To = FVector::ZeroVector;
		FStrike Strike;
	};

	// A round danger zone or fan pad on the floor
	struct FFloorDisc
	{
		FVector Center = FVector::ZeroVector; // Z = top of the plate
		float Radius = 0.f;
		bool Contains(const FVector& Feet) const { return FVector::Dist2D(Feet, Center) <= Radius && Feet.Z < Center.Z + 60.f; } // a jump clears it
	};

	FKPShot Shot;
	FStrike Strike;
	FDash Dash;
	int32 BurstShot = 0;     // 0, 1, 2 inside one burst
	float BurstTrauma = 0.f; // shake this burst already made
	bool bBurstHit = false;
	double ComboLastAt = 0.0;

	float ShakeTime = 0.f;
	FVector CameraKick = FVector::ZeroVector;
	double LastKillAt = 0.0;
	int32 KillStreak = 0;
	double NextHeartbeatAt = 0.0;
	int32 HeartbeatCount = 0;
	float HurtSinceShake = 0.f;
	double LastHurtShakeAt = 0.0, LastHurtSoundAt = 0.0, LastCoreSoundAt = 0.0, LastDeniedAt = 0.0, CoreFlashUntil = 0.0;
	double PauseStartedAt = -1.0, PausedSeconds = 0.0;
	int32 NextFx = 0;

	TArray<FBox> SurgeLines;
	TArray<FFloorDisc> HeatPlates, FanPads;
	UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> SurgeMaterials;
	UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> HeatMaterials;
	UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> ClockMaterials;
	UPROPERTY(Transient) TArray<TObjectPtr<AStaticMeshActor>> ClockWalls;
	TSet<TWeakObjectPtr<ACharacter>> ClockHits[2]; // who was already hit, per pass
	float ClockDirection = 1.f;                    // 1 = east, -1 = west
	float ClockTimeBefore = 0.f, ClockTimeNow = 0.f;
	double HazardStartedAt = 0.0, HazardLiveAt = 0.0, HazardEndAt = 0.0;
	bool bHazardFlashed = false, bHeatSlowed = false;

	UPROPERTY(Transient) TObjectPtr<UAudioComponent> Music;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> HeroBody;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> CoreMaterial;
};

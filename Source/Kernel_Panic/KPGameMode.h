#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "KPTypes.h"
#include "KPEnemy.h"
#include "KPGameMode.generated.h"

class UMaterialInstanceDynamic;
class USoundBase;
class UStaticMesh;
class UStaticMeshComponent;
class AKPFx;
class AStaticMeshActor;
class ACharacter;

// Balance analytics for one run, written as one JSON line to Saved/Analytics/runs.jsonl.
struct FKPRunStats
{
	float DamageDealt[(int32)EKPDealt::Count] = {}; // health actually removed from enemies, not overkill
	int32 MeleeSwingsHit = 0; // swings that hit at least one enemy (MeleeHits counts enemies)
	bool bSynthetic = false;  // a debug command (kp.God / Wave / KillAll / Pick / Hazard, DebugStartWave) touched this run
	float DamageTaken[(int32)EKPDmgSrc::Count] = {};
	float CoreDamage[(int32)EKPDmgSrc::Count] = {};
	int32 KillsByType[6] = {}; // indexed by EKPEnemyType
	int32 ShotsFired = 0, ShotHits = 0, AssistedShots = 0;
	int32 MeleeSwings = 0, MeleeHits = 0, FirewallUses = 0, AbilityLocks = 0, SurgeUses = 0, HeatEvents = 0, ClockEvents = 0; // SurgeUses/HeatEvents/ClockEvents count hazard events
	TArray<FString> Picks;      // "wave:name"
	TArray<FString> Offers;     // "wave:a|b|c"
	TArray<float> WaveSeconds;  // time each wave took to clear
	double WaveStartedAt = 0.0;
	int32 SlotFilledWave = 0; // wave whose card filled the empty weapon slot, 0 = never
	bool bWritten = false;
};

// One finished run in Saved/Analytics/records.json (best NumRecords kept).
struct FKPRecord { int32 Wave = 0, Kills = 0; float Seconds = 0.f; bool bWon = false; };

// One run: defend the core through waves, pick 1 of 3 upgrades after each wave,
// boss every 4th wave. Player or core dies = the whole run restarts (design doc: failure rule).
//
// This class is the C++ shell: shared state, read-only queries, text-file analytics and kp.* console commands.
// The game logic (every BlueprintImplementableEvent below) and all numbers live in /Game/KernelPanic/Blueprints/BP_KPGameMode.
UCLASS()
class KERNEL_PANIC_API AKPGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	AKPGameMode();
	virtual void SetPlayerDefaults(APawn* PlayerPawn) override;
	virtual void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	enum { NumRanged = 5, NumMelee = 4, NumRecords = 5 }; // enum, not static constexpr: MSVC C2487 in a dll-exported class

	// ---------------------------------------------------------------- Logic, implemented in BP_KPGameMode
	UFUNCTION(BlueprintCallable, BlueprintImplementableEvent, Category = "Kernel Panic|Run", meta = (ForceAsFunction)) void StartRun(int32 InKit = 0); // InKit applies once per run: 0 = Ranged kit, 1 = Close kit
	UFUNCTION(BlueprintCallable, BlueprintImplementableEvent, Category = "Kernel Panic|Run", meta = (ForceAsFunction)) void TogglePause();
	UFUNCTION(BlueprintCallable, BlueprintImplementableEvent, Category = "Kernel Panic|Run", meta = (ForceAsFunction)) void RestartRun(); // new run from component 0, nothing carried
	UFUNCTION(BlueprintCallable, BlueprintImplementableEvent, Category = "Kernel Panic|Run", meta = (ForceAsFunction)) void RestoreRun(); // after a level load: carried wave, kit, cards and health
	UFUNCTION(BlueprintCallable, BlueprintImplementableEvent, Category = "Kernel Panic|Run", meta = (ForceAsFunction)) void LoseRun(const FString& Reason);
	UFUNCTION(BlueprintCallable, BlueprintImplementableEvent, Category = "Kernel Panic|Run", meta = (ForceAsFunction)) void WinRun();
	UFUNCTION(BlueprintCallable, BlueprintImplementableEvent, Category = "Kernel Panic|Run", meta = (ForceAsFunction)) void TravelToNextComponent();
	UFUNCTION(BlueprintCallable, BlueprintImplementableEvent, Category = "Kernel Panic|Run", meta = (ForceAsFunction)) void SetupHero(ACharacter* Hero); // camera, movement and drone look of a new player pawn
	UFUNCTION(BlueprintCallable, BlueprintImplementableEvent, Category = "Kernel Panic|Run", meta = (ForceAsFunction)) void SpawnCore(APawn* Player);
	UFUNCTION(BlueprintCallable, BlueprintImplementableEvent, Category = "Kernel Panic|Waves", meta = (ForceAsFunction)) void StartNextWave(APawn* Player);
	UFUNCTION(BlueprintCallable, BlueprintImplementableEvent, Category = "Kernel Panic|Waves", meta = (ForceAsFunction)) AKPEnemy* SpawnEnemy(EKPEnemyType Type, const FVector& Location); // null when blocked
	UFUNCTION(BlueprintCallable, BlueprintImplementableEvent, Category = "Kernel Panic|Waves", meta = (ForceAsFunction)) void OnEnemyRemoved(AKPEnemy* Enemy, bool bKilled);
	UFUNCTION(BlueprintCallable, BlueprintImplementableEvent, Category = "Kernel Panic|Upgrades", meta = (ForceAsFunction)) void OfferUpgrades();
	UFUNCTION(BlueprintCallable, BlueprintImplementableEvent, Category = "Kernel Panic|Upgrades", meta = (ForceAsFunction)) void ChooseUpgrade(int32 Slot); // 0..2, from keys or mouse (HUD); the game is frozen while choosing
	UFUNCTION(BlueprintCallable, BlueprintImplementableEvent, Category = "Kernel Panic|Upgrades", meta = (ForceAsFunction)) void ApplyUpgrade(int32 Index);
	UFUNCTION(BlueprintCallable, BlueprintImplementableEvent, Category = "Kernel Panic|Upgrades", meta = (ForceAsFunction)) void ApplyKit(int32 NewKit);
	UFUNCTION(BlueprintCallable, BlueprintImplementableEvent, Category = "Kernel Panic|Combat", meta = (ForceAsFunction)) void Shoot(APlayerController* PC, bool bFollow = false); // bFollow: later packet of a Burst
	UFUNCTION(BlueprintCallable, BlueprintImplementableEvent, Category = "Kernel Panic|Combat", meta = (ForceAsFunction)) void Melee(APawn* Pawn);
	UFUNCTION(BlueprintCallable, BlueprintImplementableEvent, Category = "Kernel Panic|Combat", meta = (ForceAsFunction)) void Dash(APawn* Pawn);
	UFUNCTION(BlueprintCallable, BlueprintImplementableEvent, Category = "Kernel Panic|Combat", meta = (ForceAsFunction)) void TickDash(bool bForceEnd = false);
	UFUNCTION(BlueprintCallable, BlueprintImplementableEvent, Category = "Kernel Panic|Combat", meta = (ForceAsFunction)) void TickBurst(APlayerController* PC);
	UFUNCTION(BlueprintCallable, BlueprintImplementableEvent, Category = "Kernel Panic|Combat", meta = (ForceAsFunction)) void ActivateFirewall(APawn* Pawn);
	UFUNCTION(BlueprintCallable, BlueprintImplementableEvent, Category = "Kernel Panic|Combat", meta = (ForceAsFunction)) void DealEnemyDamage(AKPEnemy* Enemy, float Damage, AController* DamageInstigator, AActor* Causer, EKPDealt Src = EKPDealt::Other);
	UFUNCTION(BlueprintCallable, BlueprintImplementableEvent, Category = "Kernel Panic|Combat", meta = (ForceAsFunction)) void HurtPlayer(float Amount, EKPDmgSrc Src = EKPDmgSrc::Other, const FVector& From = FVector::ZeroVector); // From: hit source, for the camera jolt
	UFUNCTION(BlueprintCallable, BlueprintImplementableEvent, Category = "Kernel Panic|Combat", meta = (ForceAsFunction)) void HurtCore(float Amount, EKPDmgSrc Src = EKPDmgSrc::Other);
	UFUNCTION(BlueprintCallable, BlueprintImplementableEvent, Category = "Kernel Panic|Combat", meta = (ForceAsFunction)) void LockAbility(int32 Ability, float Seconds); // Ability index: 0 = shoot, 1 = melee, 2 = firewall
	UFUNCTION(BlueprintCallable, BlueprintImplementableEvent, Category = "Kernel Panic|Combat", meta = (ForceAsFunction)) void OnBossSlam(); // sound, shake, and a one-time "jump" hint
	UFUNCTION(BlueprintCallable, BlueprintImplementableEvent, Category = "Kernel Panic|Hazards", meta = (ForceAsFunction)) void CollectTraces();
	UFUNCTION(BlueprintCallable, BlueprintImplementableEvent, Category = "Kernel Panic|Hazards", meta = (ForceAsFunction)) void StartHazard(APlayerController* PC);
	UFUNCTION(BlueprintCallable, BlueprintImplementableEvent, Category = "Kernel Panic|Hazards", meta = (ForceAsFunction)) void UpdateHazards(APlayerController* PC, float DeltaTime);
	UFUNCTION(BlueprintCallable, BlueprintImplementableEvent, Category = "Kernel Panic|Feel", meta = (ForceAsFunction)) void PlaySfx(EKPSfx Id, float Volume = 1.f, float Pitch = 0.f); // Pitch 0 = small random
	UFUNCTION(BlueprintCallable, BlueprintImplementableEvent, Category = "Kernel Panic|Feel", meta = (ForceAsFunction)) void ShowBanner(const FString& Text, double Seconds);
	UFUNCTION(BlueprintCallable, BlueprintImplementableEvent, Category = "Kernel Panic|Feel", meta = (ForceAsFunction)) void HitStop(double Seconds, float Slow);
	UFUNCTION(BlueprintCallable, BlueprintImplementableEvent, Category = "Kernel Panic|Feel", meta = (ForceAsFunction)) void UpdateHitStop(double Now);
	UFUNCTION(BlueprintCallable, BlueprintImplementableEvent, Category = "Kernel Panic|Feel", meta = (ForceAsFunction)) void AddTrauma(float Amount, const FVector& Kick = FVector::ZeroVector); // Kick: world direction the camera jolts
	UFUNCTION(BlueprintCallable, BlueprintImplementableEvent, Category = "Kernel Panic|Feel", meta = (ForceAsFunction)) void UpdateShake(APawn* Pawn, float RealDt);
	UFUNCTION(BlueprintCallable, BlueprintImplementableEvent, Category = "Kernel Panic|Feel", meta = (ForceAsFunction)) AKPFx* PlayFx(bool bSphere, const FVector& At, const FRotator& Rot, const FVector& S0, const FVector& S1, const FLinearColor& Color, float Life, float Opacity, bool bDome); // 48 pooled actors, the oldest is recycled; the firewall dome is its own actor
	UFUNCTION(BlueprintCallable, BlueprintImplementableEvent, Category = "Kernel Panic|Feel", meta = (ForceAsFunction)) AKPFx* Sp(const FVector& At, float R0, float R1, const FLinearColor& Color, float Opacity, float Life); // sphere
	UFUNCTION(BlueprintCallable, BlueprintImplementableEvent, Category = "Kernel Panic|Feel", meta = (ForceAsFunction)) AKPFx* Bm(const FVector& A, const FVector& B, float W0, float W1, const FLinearColor& Color, float Opacity, float Life); // beam
	UFUNCTION(BlueprintCallable, BlueprintImplementableEvent, Category = "Kernel Panic|Feel", meta = (ForceAsFunction)) void FxBeam(const FVector& A, const FVector& B, float Width, const FLinearColor& Color, float Life);
	UFUNCTION(BlueprintCallable, BlueprintImplementableEvent, Category = "Kernel Panic|Feel", meta = (ForceAsFunction)) void FxBurst(const FVector& At, float R0, float R1, const FLinearColor& Color, float Life); // expanding fading sphere (death, blink, impact)
	UFUNCTION(BlueprintCallable, BlueprintImplementableEvent, Category = "Kernel Panic|Feel", meta = (ForceAsFunction)) void Cues(const FKPAtk& Atk, const TArray<FKPContact>& Contacts); // up to MaxSpheres impact spheres: kills first, then nearest
	UFUNCTION(BlueprintCallable, BlueprintImplementableEvent, Category = "Kernel Panic|Feel", meta = (ForceAsFunction)) void Feel(const FKPAtk& Atk, int32 Outcome, const FVector& Kick, float Already = 0.f); // shake + hit-stop for outcome 0 miss / 1 hit / 2 kill

	// ---------------------------------------------------------------- Read-only queries (HUD, enemies, tests)
	UFUNCTION(BlueprintPure, Category = "Kernel Panic|Query") AActor* GetCore() const { return Core; }
	UFUNCTION(BlueprintPure, Category = "Kernel Panic|Query") bool IsFirewallUp() const;
	UFUNCTION(BlueprintPure, Category = "Kernel Panic|Query") bool IsClockActive() const { return HazardKind == 3; } // CLOCK EDGE tell or live (the Rootkit stops starting Blink / Ring / Lanes / Fork)
	UFUNCTION(BlueprintPure, Category = "Kernel Panic|Query") float GetFirewallCooldown() const { return FMath::Max(0.f, FirewallCooldown); }
	UFUNCTION(BlueprintPure, Category = "Kernel Panic|Query") bool HasStarted() const { return bStarted; }
	UFUNCTION(BlueprintPure, Category = "Kernel Panic|Query") bool IsRunPaused() const;
	UFUNCTION(BlueprintPure, Category = "Kernel Panic|Query") bool IsRunLost() const { return bRunLost; }
	UFUNCTION(BlueprintPure, Category = "Kernel Panic|Query") bool IsRunWon() const { return bRunWon; }
	UFUNCTION(BlueprintPure, Category = "Kernel Panic|Query") float OverheatLeft() const;     // GPU Overheat debuff: seconds left, 0 = fine
	UFUNCTION(BlueprintPure, Category = "Kernel Panic|Query") bool IsOverheated() const { return OverheatLeft() > 0.f; }
	// Run = 3 components x (3 waves + boss). Wave stays global so difficulty keeps scaling.
	UFUNCTION(BlueprintPure, Category = "Kernel Panic|Query") static int32 ComponentOf(int32 W) { return FMath::Clamp((W - 1) / 4, 0, 2); }
	UFUNCTION(BlueprintPure, Category = "Kernel Panic|Query") static int32 WaveInComponent(int32 W) { return (FMath::Max(W, 1) - 1) % 4 + 1; }
	UFUNCTION(BlueprintPure, Category = "Kernel Panic|Query") float GetAbilityCooldown(int32 Ability) const;
	UFUNCTION(BlueprintPure, Category = "Kernel Panic|Query") float GetAbilityReadyFraction(int32 Ability) const;
	UFUNCTION(BlueprintPure, Category = "Kernel Panic|Query") float WeaponInterval() const;    // seconds between shots: base x weapon multiplier x Overheat debuff
	UFUNCTION(BlueprintPure, Category = "Kernel Panic|Query") float MeleeIntervalNow() const;  // base x weapon multiplier
	UFUNCTION(BlueprintPure, Category = "Kernel Panic|Query") float GetRunTime() const;
	UFUNCTION(BlueprintPure, Category = "Kernel Panic|Query") int32 GetUpgradesTaken() const { return UpgradesTaken; }
	UFUNCTION(BlueprintPure, Category = "Kernel Panic|Query") float GetRestartTimeLeft() const;
	UFUNCTION(BlueprintPure, Category = "Kernel Panic|Query") const FString& GetFailureReason() const { return FailureReason; }
	UFUNCTION(BlueprintPure, Category = "Kernel Panic|Query") AKPEnemy* GetBoss() const { return Boss.Get(); }
	UFUNCTION(BlueprintPure, Category = "Kernel Panic|Query") float GetBossHealth() const { return Boss.IsValid() ? FMath::Max(0.f, Boss->GetHealth()) : 0.f; }
	UFUNCTION(BlueprintPure, Category = "Kernel Panic|Query") float GetBossMaxHealth() const { return Boss.IsValid() ? Boss->GetMaxHealth() : 0.f; }
	UFUNCTION(BlueprintPure, Category = "Kernel Panic|Query") int32 GetRangedWeapon() const { return Weapon; }
	UFUNCTION(BlueprintPure, Category = "Kernel Panic|Query") int32 GetMeleeWeapon() const { return MeleeWeapon; }
	UFUNCTION(BlueprintPure, Category = "Kernel Panic|Query") FString WeaponName() const { return RangedWeapons.IsValidIndex(Weapon) ? RangedWeapons[Weapon].Name : TEXT("none"); }
	UFUNCTION(BlueprintPure, Category = "Kernel Panic|Query") FString MeleeWeaponName() const { return MeleeWeapons.IsValidIndex(MeleeWeapon) ? MeleeWeapons[MeleeWeapon].Name : TEXT("none"); }
	UFUNCTION(BlueprintPure, Category = "Kernel Panic|Query") FString BestCard() const; // first weapon card picked, else the first pick, else "none"
	UFUNCTION(BlueprintPure, Category = "Kernel Panic|Query") bool IsLocked(int32 Ability) const;
	UFUNCTION(BlueprintPure, Category = "Kernel Panic|Query") float LockTimeLeft(int32 Ability) const;
	// CLOCK EDGE sweep maths (cm, seconds; Tools/Plans/CPU_LEVEL.md): a 60 cm front crosses a tile [Lo,Hi] in X at 10 m/s, starting and ending 30 cm outside it; pass 2 starts 2.5 s after pass 1.
	UFUNCTION(BlueprintPure, Category = "Kernel Panic|Query") static float ClockPassSeconds(float Lo, float Hi) { return (Hi - Lo + 60.f) / 1000.f; }
	UFUNCTION(BlueprintPure, Category = "Kernel Panic|Query") static float ClockPassStart(int32 Pass) { return 2.5f * Pass; }
	UFUNCTION(BlueprintPure, Category = "Kernel Panic|Query") static float ClockFrontX(float Lo, float Hi, float Dir, float PassT) { return Dir > 0.f ? Lo - 30.f + 1000.f * PassT : Hi + 30.f - 1000.f * PassT; }
	UFUNCTION(BlueprintPure, Category = "Kernel Panic|Query") static bool ClockSafeFeet(float FeetZ) { return FeetZ > 45.f; } // the front is 45 cm high: a jump or a refuge clears it
	UFUNCTION(BlueprintPure, Category = "Kernel Panic|Query") static bool ClockPassSwept(float Lo, float Hi, float Dir, float T0, float T1, int32 Pass, float X, float R); // T0..T1 = live time at the previous / current tick; did the front cross an actor at X with radius R
	// Real time: keeps running during pause and hit-stop. No engine node for it exists in packaged games.
	UFUNCTION(BlueprintPure, Category = "Kernel Panic|Query") static double RealNow();
	UFUNCTION(BlueprintPure, Category = "Kernel Panic|Query") static float RealDelta(); // last frame, at most 0.1 s
	UFUNCTION(BlueprintPure, Category = "Kernel Panic|Query") static bool IsGod();      // kp.God
	UFUNCTION(BlueprintPure, Category = "Kernel Panic|Query") float GetDealt(EKPDealt Src) const { return Stats.DamageDealt[FMath::Min((int32)Src, (int32)EKPDealt::Other)]; }
	int32 NumUpgrades() const { return Cards.Num(); }
	FString UpgradeName(int32 Index) const { return Cards.IsValidIndex(Index) ? Cards[Index].Name : FString(); }
	EKPCardKind UpgradeKind(int32 Index) const { return Cards.IsValidIndex(Index) ? Cards[Index].Kind : EKPCardKind::Utility; }
	int32 UpgradeAffinity(int32 Index) const { return Cards.IsValidIndex(Index) ? Cards[Index].Affinity : 0; }
	static void InsertRecord(TArray<FKPRecord>& List, const FKPRecord& Run); // best first: more waves, a win beats a loss, then faster win / longer loss; trimmed to NumRecords

	// ---------------------------------------------------------------- Analytics and carry-over (text files and static memory: no Blueprint nodes exist)
	UFUNCTION(BlueprintCallable, Category = "Kernel Panic|Analytics") void StatAdd(EKPStat Which, int32 N = 1);
	UFUNCTION(BlueprintCallable, Category = "Kernel Panic|Analytics") void StatDealt(EKPDealt Src, float Amount) { Stats.DamageDealt[(int32)Src] += Amount; }
	UFUNCTION(BlueprintCallable, Category = "Kernel Panic|Analytics") void StatTaken(EKPDmgSrc Src, float Amount) { Stats.DamageTaken[(int32)Src] += Amount; }
	UFUNCTION(BlueprintCallable, Category = "Kernel Panic|Analytics") void StatCore(EKPDmgSrc Src, float Amount) { Stats.CoreDamage[(int32)Src] += Amount; }
	UFUNCTION(BlueprintCallable, Category = "Kernel Panic|Analytics") void StatKill(EKPEnemyType Type) { ++Stats.KillsByType[(int32)Type]; }
	UFUNCTION(BlueprintCallable, Category = "Kernel Panic|Analytics") void StatWaveStart();
	UFUNCTION(BlueprintCallable, Category = "Kernel Panic|Analytics") void StatWaveEnd();
	UFUNCTION(BlueprintCallable, Category = "Kernel Panic|Analytics") void StatOffer(); // logs UpgradeOffer
	UFUNCTION(BlueprintCallable, Category = "Kernel Panic|Analytics") void StatPick(int32 Card);
	UFUNCTION(BlueprintCallable, Category = "Kernel Panic|Analytics") void StatSlotFilled() { if (Stats.SlotFilledWave == 0) Stats.SlotFilledWave = Wave; }
	UFUNCTION(BlueprintCallable, Category = "Kernel Panic|Analytics") void MarkSynthetic() { Stats.bSynthetic = true; } // debug commands call this so the run is flagged in the analytics
	UFUNCTION(BlueprintCallable, Category = "Kernel Panic|Analytics") void WriteRunStats(const FString& Result);
	UFUNCTION(BlueprintCallable, Category = "Kernel Panic|Analytics") void SaveRecord(bool bWon);
	UFUNCTION(BlueprintCallable, Category = "Kernel Panic|Analytics") void StoreCarry(); // before OpenLevel with ?KPCarry=1
	UFUNCTION(BlueprintCallable, Category = "Kernel Panic|Analytics") void TakeCarry(int32& OutKit, float& OutHealth, float& OutRunTime); // sets Wave, Kills, PickIdx and the analytics
	UFUNCTION(BlueprintCallable, Category = "Kernel Panic|Analytics") void ClearCarry();
	UFUNCTION(BlueprintCallable, Category = "Kernel Panic|Analytics") void SetBoss(AKPEnemy* NewBoss) { Boss = NewBoss; }
	const FKPRunStats& GetStats() const { return Stats; }

	// Dev testing: start the run at this wave (0/1 = normal). Wave 4 = Corrupted File, wave 8 = Ransomware, wave 12 = Rootkit.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Debug") int32 DebugStartWave = 0;
	// Dev console (~): "kp.Wave N" jumps to wave N now, "kp.KillAll" kills every enemy (shows upgrade cards).
	void DebugJumpToWave(int32 NewWave);
	void DebugKillAll();
	void DebugHazard(); // "kp.Hazard": start a random hazard event now

	// ---------------------------------------------------------------- Data tables (values in BP_KPGameMode)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Kernel Panic|Data") TArray<FKPCard> Cards;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Kernel Panic|Data") TArray<FKPRanged> RangedWeapons;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Kernel Panic|Data") TArray<FKPMelee> MeleeWeapons;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Kernel Panic|Data") FKPMelee ShifterFinisher; // only ArcColor and Attack are used
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Kernel Panic|Data") TArray<FKPKit> Kits;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Kernel Panic|Data") TArray<FKPEnemyStats> EnemyStats; // indexed by EKPEnemyType
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Kernel Panic|Data") TArray<FName> Maps;               // component index -> map
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Kernel Panic|Data") TArray<FString> ComponentNames;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Kernel Panic|Data") int32 FinalWave = 4;              // the run is won after this wave. 12 = all 3 components x (3 waves + boss)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Kernel Panic|Data") int32 MaxFx = 48;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Kernel Panic|Data") TArray<TObjectPtr<USoundBase>> Sounds; // indexed by EKPSfx
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Kernel Panic|Data") TObjectPtr<UStaticMesh> HeroMesh;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Kernel Panic|Data") TObjectPtr<UStaticMesh> CoreMesh;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Kernel Panic|Data") TObjectPtr<UStaticMesh> ClockFrontMesh;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Kernel Panic|Data") TSubclassOf<AKPFx> FxClass;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Kernel Panic|Data") TSubclassOf<AActor> BoltClass;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Kernel Panic|Data") TSubclassOf<AActor> ShockwaveClass;

	// ---------------------------------------------------------------- Tuning (start values; cards change them during a run)
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kernel Panic|Tuning") float PlayerHealth = 100.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kernel Panic|Tuning") float PlayerMaxHealth = 100.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kernel Panic|Tuning") float Shield = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kernel Panic|Tuning") float MaxShield = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kernel Panic|Tuning") float CoreHealth = 400.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kernel Panic|Tuning") float CoreMaxHealth = 400.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kernel Panic|Tuning") float ShotDamage = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kernel Panic|Tuning") float FireInterval = 0.25f; // 4 shots/s; Multithreading upgrade speeds it up
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kernel Panic|Tuning") int32 Pierce = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kernel Panic|Tuning") float CritChance = 0.f; // Crit Handler: chance per ray to deal double damage
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kernel Panic|Tuning") float HealPerHit = 0.f; // Defrag: HP per melee hit
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kernel Panic|Tuning") float RegenPerSec = 0.f; // Uptime
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kernel Panic|Tuning") float ChainDamage = 0.f; // Chain Exploit: burst damage to enemies within 300 cm of a kill
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kernel Panic|Tuning") float HealPerKill = 0.f; // Garbage Collector
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kernel Panic|Tuning") float AimAssist = 0.5f; // 0..1, raised by the "Targeting Daemon" card
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kernel Panic|Tuning") float MaxAssistDeg = 9.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kernel Panic|Tuning") float ShotRadius = 20.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kernel Panic|Tuning") float MeleeDamage = 4.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kernel Panic|Tuning") float MeleeRange = 220.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kernel Panic|Tuning") float MeleeInterval = 0.55f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kernel Panic|Tuning") float FirewallDuration = 6.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kernel Panic|Tuning") float FirewallCooldownTime = 30.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kernel Panic|Tuning") float FirewallRadius = 600.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kernel Panic|Tuning") float FirewallHealPerSec = 12.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kernel Panic|Tuning") float FirewallBurstDamage = 2.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kernel Panic|Tuning") FVector BaseSocketOffset = FVector(0.f, 80.f, 40.f);

	// ---------------------------------------------------------------- Run state
	UPROPERTY(Transient, BlueprintReadWrite, Category = "Kernel Panic|State") int32 Wave = 0;
	UPROPERTY(Transient, BlueprintReadWrite, Category = "Kernel Panic|State") int32 Alive = 0;
	UPROPERTY(Transient, BlueprintReadWrite, Category = "Kernel Panic|State") int32 Kills = 0;
	UPROPERTY(Transient, BlueprintReadWrite, Category = "Kernel Panic|State") int32 Kit = -1; // start kit: -1 not chosen, 0 Ranged, 1 Close
	UPROPERTY(Transient, BlueprintReadWrite, Category = "Kernel Panic|State") bool bChoosingUpgrade = false;
	UPROPERTY(Transient, BlueprintReadWrite, Category = "Kernel Panic|State") TArray<int32> UpgradeOffer;
	UPROPERTY(Transient, BlueprintReadWrite, Category = "Kernel Panic|State") FString Banner;
	UPROPERTY(Transient, BlueprintReadWrite, Category = "Kernel Panic|State") double BannerStartedAt = 0.0;
	UPROPERTY(Transient, BlueprintReadWrite, Category = "Kernel Panic|State") double BannerUntil = 0.0;
	UPROPERTY(Transient, BlueprintReadWrite, Category = "Kernel Panic|State") double HitMarkerUntil = 0.0;
	UPROPERTY(Transient, BlueprintReadWrite, Category = "Kernel Panic|State") bool bHitMarkerKill = false;
	UPROPERTY(Transient, BlueprintReadWrite, Category = "Kernel Panic|State") double HurtFlashUntil = 0.0;
	UPROPERTY(Transient, BlueprintReadWrite, Category = "Kernel Panic|State") float HurtFlashAlpha = 0.42f; // HUD edge alpha, scales with the last beat of damage
	UPROPERTY(Transient, BlueprintReadWrite, Category = "Kernel Panic|State") bool bNewRecWave = false; // this run beat the stored best (set when it ends, shown on the lost / won screen)
	UPROPERTY(Transient, BlueprintReadWrite, Category = "Kernel Panic|State") bool bNewRecKills = false;
	UPROPERTY(Transient, BlueprintReadWrite, Category = "Kernel Panic|State") bool bNewRecTime = false;
	UPROPERTY(Transient, BlueprintReadWrite, Category = "Kernel Panic|State") bool bStarted = false;
	UPROPERTY(Transient, BlueprintReadWrite, Category = "Kernel Panic|State") bool bCarryPending = false;
	UPROPERTY(Transient, BlueprintReadWrite, Category = "Kernel Panic|State") bool bTraveling = false; // EndPlay must not log this run as "quit"
	UPROPERTY(Transient, BlueprintReadWrite, Category = "Kernel Panic|State") bool bRunWon = false;
	UPROPERTY(Transient, BlueprintReadWrite, Category = "Kernel Panic|State") bool bRunLost = false;
	UPROPERTY(Transient, BlueprintReadWrite, Category = "Kernel Panic|State") bool bBlockFireUntilRelease = false; // the click that picks an upgrade / starts the run must not shoot
	UPROPERTY(Transient, BlueprintReadWrite, Category = "Kernel Panic|State") bool bSlamHintShown = false;
	UPROPERTY(Transient, BlueprintReadWrite, Category = "Kernel Panic|State") double RunStartedAt = 0.0;
	UPROPERTY(Transient, BlueprintReadWrite, Category = "Kernel Panic|State") double PauseStartedAt = -1.0;
	UPROPERTY(Transient, BlueprintReadWrite, Category = "Kernel Panic|State") double PausedSeconds = 0.0;
	UPROPERTY(Transient, BlueprintReadWrite, Category = "Kernel Panic|State") float FinalRunTime = 0.f;
	UPROPERTY(Transient, BlueprintReadWrite, Category = "Kernel Panic|State") int32 UpgradesTaken = 0;
	UPROPERTY(Transient, BlueprintReadWrite, Category = "Kernel Panic|State") TArray<int32> PickIdx; // upgrade indices taken this run, replayed after a level load
	UPROPERTY(Transient, BlueprintReadWrite, Category = "Kernel Panic|State") FString FailureReason;
	UPROPERTY(Transient, BlueprintReadWrite, Category = "Kernel Panic|State") double RestartAt = 0.0;
	UPROPERTY(Transient, BlueprintReadWrite, Category = "Kernel Panic|State") float WaveDelay = 2.f;
	UPROPERTY(Transient, BlueprintReadWrite, Category = "Kernel Panic|State") int32 Weapon = 0; // held ranged weapon, -1 = empty slot (CLOSE kit)
	UPROPERTY(Transient, BlueprintReadWrite, Category = "Kernel Panic|State") int32 MeleeWeapon = 0; // held melee weapon, -1 = empty slot (RANGED kit)
	UPROPERTY(Transient, BlueprintReadWrite, Category = "Kernel Panic|State") float FireCooldown = 0.f;
	UPROPERTY(Transient, BlueprintReadWrite, Category = "Kernel Panic|State") float MeleeCooldown = 0.f;
	UPROPERTY(Transient, BlueprintReadWrite, Category = "Kernel Panic|State") float FirewallCooldown = 0.f;
	UPROPERTY(Transient, BlueprintReadWrite, Category = "Kernel Panic|State") double FirewallUntil = -1.0;
	UPROPERTY(Transient, BlueprintReadWrite, Category = "Kernel Panic|State") int32 ChainDepth = 0; // bursts nest (a burst kill bursts too); capped in DealEnemyDamage
	UPROPERTY(Transient, BlueprintReadWrite, Category = "Kernel Panic|State") int32 BurstLeft = 0; // Burst: packets queued after the pull (world time)
	UPROPERTY(Transient, BlueprintReadWrite, Category = "Kernel Panic|State") int32 BurstShot = 0;
	UPROPERTY(Transient, BlueprintReadWrite, Category = "Kernel Panic|State") double BurstNextAt = 0.0;
	UPROPERTY(Transient, BlueprintReadWrite, Category = "Kernel Panic|State") float BurstTrauma = 0.f;
	UPROPERTY(Transient, BlueprintReadWrite, Category = "Kernel Panic|State") bool bBurstHit = false;
	UPROPERTY(Transient, BlueprintReadWrite, Category = "Kernel Panic|State") int32 ShifterChain = 0;
	UPROPERTY(Transient, BlueprintReadWrite, Category = "Kernel Panic|State") double ShifterLastAt = 0.0;
	UPROPERTY(Transient, BlueprintReadWrite, Category = "Kernel Panic|State") double DashT0 = 0.0; // Pointer dash, world time
	UPROPERTY(Transient, BlueprintReadWrite, Category = "Kernel Panic|State") double DashUntil = 0.0;
	UPROPERTY(Transient, BlueprintReadWrite, Category = "Kernel Panic|State") double DashGraceUntil = 0.0;
	UPROPERTY(Transient, BlueprintReadWrite, Category = "Kernel Panic|State") float DashTravel = 0.f;
	UPROPERTY(Transient, BlueprintReadWrite, Category = "Kernel Panic|State") int32 DashSecs = 0;
	UPROPERTY(Transient, BlueprintReadWrite, Category = "Kernel Panic|State") int32 DashSecDone = 0;
	UPROPERTY(Transient, BlueprintReadWrite, Category = "Kernel Panic|State") int32 DashOutcome = 0;
	UPROPERTY(Transient, BlueprintReadWrite, Category = "Kernel Panic|State") bool bDashTip = false;
	UPROPERTY(Transient, BlueprintReadWrite, Category = "Kernel Panic|State") FVector DashFrom = FVector::ZeroVector;
	UPROPERTY(Transient, BlueprintReadWrite, Category = "Kernel Panic|State") FVector DashTo = FVector::ZeroVector;
	UPROPERTY(Transient, BlueprintReadWrite, Category = "Kernel Panic|State") FVector DashTipAt = FVector::ZeroVector;
	UPROPERTY(Transient, BlueprintReadWrite, Category = "Kernel Panic|State") TArray<double> LockedUntil = { 0.0, 0.0, 0.0 };
	UPROPERTY(Transient, BlueprintReadWrite, Category = "Kernel Panic|State") double LastHurtTime = 0.0;
	UPROPERTY(Transient, BlueprintReadWrite, Category = "Kernel Panic|State") float Trauma = 0.f; // camera shake and beats run in real time, so they work during hit-stop
	UPROPERTY(Transient, BlueprintReadWrite, Category = "Kernel Panic|State") float ShakeTime = 0.f;
	UPROPERTY(Transient, BlueprintReadWrite, Category = "Kernel Panic|State") double HitStopUntil = 0.0;
	UPROPERTY(Transient, BlueprintReadWrite, Category = "Kernel Panic|State") FVector KickVec = FVector::ZeroVector; // camera jolt, decays fast
	UPROPERTY(Transient, BlueprintReadWrite, Category = "Kernel Panic|State") double FovPunchAt = 0.0;
	UPROPERTY(Transient, BlueprintReadWrite, Category = "Kernel Panic|State") double NextBeatAt = 0.0;
	UPROPERTY(Transient, BlueprintReadWrite, Category = "Kernel Panic|State") double LastKillAt = 0.0;
	UPROPERTY(Transient, BlueprintReadWrite, Category = "Kernel Panic|State") double LastHurtBeat = 0.0;
	UPROPERTY(Transient, BlueprintReadWrite, Category = "Kernel Panic|State") int32 BeatN = 0;
	UPROPERTY(Transient, BlueprintReadWrite, Category = "Kernel Panic|State") int32 KillStreak = 0;
	UPROPERTY(Transient, BlueprintReadWrite, Category = "Kernel Panic|State") float HurtAccum = 0.f;
	UPROPERTY(Transient, BlueprintReadWrite, Category = "Kernel Panic|State") double LastHurtSfx = 0.0;
	UPROPERTY(Transient, BlueprintReadWrite, Category = "Kernel Panic|State") double LastCoreSfx = 0.0;
	UPROPERTY(Transient, BlueprintReadWrite, Category = "Kernel Panic|State") double LastDeniedSfx = 0.0;
	UPROPERTY(Transient, BlueprintReadWrite, Category = "Kernel Panic|State") double CoreFlashUntil = 0.0;
	UPROPERTY(Transient, BlueprintReadWrite, Category = "Kernel Panic|State") TArray<TObjectPtr<AKPFx>> FxPool;
	UPROPERTY(Transient, BlueprintReadWrite, Category = "Kernel Panic|State") int32 FxNext = 0;
	UPROPERTY(Transient, BlueprintReadWrite, Category = "Kernel Panic|State") TArray<FBox> TraceBoxes; // hazards: world bounds, XY already widened
	UPROPERTY(Transient, BlueprintReadWrite, Category = "Kernel Panic|State") TArray<TObjectPtr<UMaterialInstanceDynamic>> TraceMats; // parallel to TraceBoxes
	UPROPERTY(Transient, BlueprintReadWrite, Category = "Kernel Panic|State") TArray<FVector4> HeatZones; // x,y = center, z = top, w = radius (world)
	UPROPERTY(Transient, BlueprintReadWrite, Category = "Kernel Panic|State") TArray<FVector4> FanZones; // fan pads cool the player
	UPROPERTY(Transient, BlueprintReadWrite, Category = "Kernel Panic|State") TArray<TObjectPtr<UMaterialInstanceDynamic>> HeatMats; // parallel to HeatZones
	UPROPERTY(Transient, BlueprintReadWrite, Category = "Kernel Panic|State") int32 HazardKind = 0; // 0 none, 1 surge, 2 heat, 3 clock edge (CPU)
	UPROPERTY(Transient, BlueprintReadWrite, Category = "Kernel Panic|State") bool bHazardOnset = false;
	UPROPERTY(Transient, BlueprintReadWrite, Category = "Kernel Panic|State") TArray<TObjectPtr<UMaterialInstanceDynamic>> ClockMats; // ClockRail5 materials
	UPROPERTY(Transient, BlueprintReadWrite, Category = "Kernel Panic|State") TArray<TObjectPtr<AStaticMeshActor>> ClockFronts; // 4, spawned on the first event, hidden outside the live phase
	UPROPERTY(Transient, BlueprintReadWrite, Category = "Kernel Panic|State") TArray<TObjectPtr<AActor>> ClockHit0; // actors already hit by pass 0
	UPROPERTY(Transient, BlueprintReadWrite, Category = "Kernel Panic|State") TArray<TObjectPtr<AActor>> ClockHit1;
	UPROPERTY(Transient, BlueprintReadWrite, Category = "Kernel Panic|State") float ClockDir = 1.f; // sweep east (1) or west (-1)
	UPROPERTY(Transient, BlueprintReadWrite, Category = "Kernel Panic|State") float ClockPrevT = 0.f; // live time at the previous tick
	UPROPERTY(Transient, BlueprintReadWrite, Category = "Kernel Panic|State") double HazardNextAt = -1.0; // world time: next start; telegraph until LiveAt, live until EndAt
	UPROPERTY(Transient, BlueprintReadWrite, Category = "Kernel Panic|State") double HazardLiveAt = 0.0;
	UPROPERTY(Transient, BlueprintReadWrite, Category = "Kernel Panic|State") double HazardEndAt = 0.0;
	UPROPERTY(Transient, BlueprintReadWrite, Category = "Kernel Panic|State") double OverheatUntil = 0.0; // world time: debuff end
	UPROPERTY(Transient, BlueprintReadWrite, Category = "Kernel Panic|State") bool bHeatSlowed = false; // walk speed currently x0.75 (undone exactly when it ends)
	UPROPERTY(Transient, BlueprintReadWrite, Category = "Kernel Panic|State") TObjectPtr<UStaticMeshComponent> HeroBody;
	UPROPERTY(Transient, BlueprintReadWrite, Category = "Kernel Panic|State") TObjectPtr<AActor> Core;
	UPROPERTY(Transient, BlueprintReadWrite, Category = "Kernel Panic|State") TObjectPtr<UMaterialInstanceDynamic> CoreMat;
	TWeakObjectPtr<AKPEnemy> Boss; // the boss bar follows this one (Blueprint: SetBoss / GetBoss)
	FKPRunStats Stats;
};

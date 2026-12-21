#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "Components/CapsuleComponent.h"
#include "KPTypes.h"
#include "KPEnemy.generated.h"

class AKPFx;
class AKPGameMode;
class UMaterialInstanceDynamic;
class UStaticMesh;
class UStaticMeshComponent;

// Attacks of the Rootkit. It does one at a time.
enum class ERootkitAttack : uint8
{
	None,
	Blink, // disappears, comes back somewhere else and hits a cross on the floor
	Ring,  // a ring runs over the floor, jump over it
	Lanes, // three lines toward the player
	Hook,  // drains the core until the player breaks the anchor
	Fork   // calls three rushers
};

/**
 * One enemy. The type decides how it moves and attacks; the numbers are in the EnemyStats table of BP_KPGameMode.
 * KPEnemy.cpp has all types, KPEnemyRootkit.cpp has the attacks of the last boss.
 */
UCLASS()
class KERNEL_PANIC_API AKPEnemy : public ACharacter
{
	GENERATED_BODY()

public:
	AKPEnemy();
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void Tick(float DeltaTime) override;
	virtual void FellOutOfWorld(const UDamageType& DamageType) override { Die(false); } // the wave must not wait for it
	virtual float TakeDamage(float Damage, const FDamageEvent& DamageEvent, AController* EventInstigator, AActor* DamageCauser) override;

	/** Call this right after spawning. */
	UFUNCTION(BlueprintCallable, Category = "Kernel Panic|Enemy") void Init(EKPEnemyType NewType, int32 Wave);

	/** Changes the health and the maximum health, for example 0.3 for a weak copy. */
	UFUNCTION(BlueprintCallable, Category = "Kernel Panic|Enemy") void ScaleHealth(float Factor);

	/** Gives back a part of the maximum health, 0..1. */
	UFUNCTION(BlueprintCallable, Category = "Kernel Panic|Enemy") void HealFraction(float Fraction);

	/** Throws the enemy away. Bosses and tanks nearly do not move. */
	UFUNCTION(BlueprintCallable, Category = "Kernel Panic|Enemy") void Knockback(const FVector& Direction, float Strength);

	UFUNCTION(BlueprintPure, Category = "Kernel Panic|Enemy") bool IsDead() const { return Health <= 0.f; }
	UFUNCTION(BlueprintPure, Category = "Kernel Panic|Enemy") float GetHealth() const { return Health; }
	UFUNCTION(BlueprintPure, Category = "Kernel Panic|Enemy") float GetMaxHealth() const { return MaxHealth; }
	UFUNCTION(BlueprintPure, Category = "Kernel Panic|Enemy") bool IsBossType() const { return Type >= EKPEnemyType::Boss; }
	UFUNCTION(BlueprintPure, Category = "Kernel Panic|Enemy") FLinearColor GetColor() const { return BaseColor; }

	/** Middle of the visible model. Shots and aim assist aim here. */
	UFUNCTION(BlueprintPure, Category = "Kernel Panic|Enemy") FVector GetAimPoint() const;
	UFUNCTION(BlueprintPure, Category = "Kernel Panic|Enemy") float GetBodyRadius() const;

	int32 GetPhase() const { return Phase; } // Rootkit: 1, 2 or 3

	// Geometry of the Rootkit attacks, in cm. No state, so the tests can check them alone.
	static FVector BlinkSpot(int32 Index); // 0..3 = +X, +Y, -X, -Y, 10 m from the core
	static int32 PhaseForHealth(float HealthFraction) { return HealthFraction < 0.33f ? 3 : HealthFraction < 0.66f ? 2 : 1; }
	static int32 PickBlinkSpot(const FVector& PlayerAt, const FVector& Here, uint8 FreeSpots, int32 Roll); // FreeSpots: one bit per spot. -1 = no spot is good
	static bool DidRingCross(float RadiusBefore, float RadiusNow, float Distance, float PlayerRadius);
	static bool IsInStrip(const FVector& Point, const FVector& Start, const FVector& Direction, float Length, float HalfWidth, float PlayerRadius);
	static float ClipLaneAtCover(const FVector& Start, const FVector& Direction, float Length); // the big boxes of the CPU map stop a lane

	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Body;
	UPROPERTY(BlueprintReadOnly, Category = "Kernel Panic|Enemy") EKPEnemyType Type = EKPEnemyType::Rusher;

private:
	friend class FKPRootkit; // the test of the last boss

	// All types (KPEnemy.cpp)
	void TickRusher(float DeltaTime);
	void TickRanged(float DeltaTime);
	void TickTank(float DeltaTime);
	void TickCorruptedFile(float DeltaTime);
	void TickRansomware(float DeltaTime);
	void ChasePlayerOrCore(float DeltaTime);
	void HurtPlayerOnTouch(float DeltaTime, float Factor = 1.f);
	bool AttackCore(float DeltaTime, float Reach);
	void Slam();
	void SpawnShockwave();
	void FireBolt(const FVector& From, const FRotator& Direction);
	void MoveToward(const FVector& Target);
	void MoveAwayFrom(const FVector& Target);
	void JumpIfStuck();
	void Die(bool bCountAsKill);
	void SetGlow(const FLinearColor& Color);
	FLinearColor GetSteadyGlow() const;

	UPROPERTY() TObjectPtr<UStaticMesh> TypeMeshes[6]; // one per EKPEnemyType
	UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> Materials;
	UPROPERTY() TObjectPtr<AKPGameMode> Game;
	UPROPERTY() TObjectPtr<APawn> Player;

	float Health = 3.f, MaxHealth = 3.f;
	float ContactDps = 20.f;
	float BodySize = 1.f;
	FLinearColor BaseColor = FLinearColor::Red;
	FLinearColor RestGlow = FLinearColor::Black; // glow when nothing happens
	float FlashTime = 0.f;                       // > 0: white flash after a hit
	bool bRemoved = false;

	// Values of this frame
	FVector ToPlayer = FVector::ZeroVector;
	float PlayerDistance = 0.f;
	bool bTouchingPlayer = false;

	// Timers, in seconds
	float FireTimer = 2.f;    // ranged: next bolt
	float SlamTimer = 6.f;    // Corrupted File: next slam
	float SlamWindup = 0.f;   // > 0: stands still and glows before a slam
	bool bSecondSlam = false; // this slam is the second one of a pair
	float DashTimer = 3.f;    // Corrupted File: next dash
	float DashWindup = 0.f;   // > 0: stands still and glows before a dash
	FVector DashDirection = FVector::ForwardVector; // fixed at the start of the warning, so a step to the side helps
	float DashLeft = 0.f;     // > 0: dashing, touching hurts double
	float LockTimer = 4.f;    // Ransomware: next ability lock
	float FanTimer = 2.5f;    // Ransomware: next fan of bolts

	// Way over the navigation mesh
	TArray<FVector> PathPoints;
	int32 PathIndex = 0;
	float RepathTimer = 0.f;
	FVector PathGoal = FVector::ZeroVector;
	FVector StuckCheckAt = FVector::ZeroVector;
	float StuckTimer = 0.f;

	// ------------------------------------------------------------------ Rootkit (KPEnemyRootkit.cpp)
	void LoadRootkitParts();
	void BuildRootkitBody();
	void TickRootkit(float DeltaTime);
	void TickRootkitWaiting(float DeltaTime);
	void UpdatePhase();
	ERootkitAttack PickAttack(bool bCanHook) const;
	void StartAttack(ERootkitAttack NewAttack);
	void StartBlink();
	void StartRing();
	void StartLanes();
	void StartHook();
	void StartFork();
	void TickBlink(float TimeBefore);
	void TickRing(float TimeBefore, float DeltaTime);
	void TickLanes(float TimeBefore);
	void TickHook(float TimeBefore, float DeltaTime);
	void TickFork();
	void EndAttack(float RestSeconds);
	bool IsAttackCommitted() const; // past the warning: a clock event or a new phase does not stop it any more
	void HitPlayerOnce(float Damage);
	void PoseRootkit(float DeltaTime);
	void BeginRootkitDeath();
	void TickRootkitDeath(float DeltaTime);
	void BecomeHookAnchor();

	float GetFloorZ() const { return GetActorLocation().Z - GetCapsuleComponent()->GetScaledCapsuleHalfHeight(); }
	float GetRestSeconds() const { return Phase >= 3 ? 1.f : 1.4f; }
	bool IsSpotFree(const FVector& Center, float Radius, float HalfHeight) const;
	uint8 FindFreeBlinkSpots() const;
	FVector GetLaneStart(int32 Lane) const;
	bool IsPlayerOnFloor() const;
	void DrawOutline(const FVector& Center, const FVector& Direction, float HalfLength, float HalfWidth, float Life) const; // warning
	void DrawSlab(const FVector& Center, const FVector& Direction, float HalfLength, float HalfWidth) const;                // hit
	void DrawDisc(const FVector& Center, float Radius, const FLinearColor& Color, float Life) const;

	static constexpr int32 NumParts = 11; // 4 crown parts, body, 4 roots, pins, kernel
	UPROPERTY() TObjectPtr<UStaticMesh> PartMeshes[NumParts];
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Parts[NumParts];
	UPROPERTY() TObjectPtr<AKPEnemy> HookAnchor;
	TArray<TWeakObjectPtr<AKPEnemy>> MyRushers; // from Fork
	TWeakObjectPtr<AKPFx> RingFx;

	ERootkitAttack Attack = ERootkitAttack::None, LastAttack = ERootkitAttack::None;
	float AttackTime = 0.f;
	bool bAttackHit = false;   // one attack hits the player once
	float RestLeft = 2.f;      // after an attack it stands still
	float ChaseLeft = 2.f;     // then it follows the player for a moment
	int32 Phase = 1;
	bool bForkPending = false; // every new phase starts with a Fork
	FVector AttackStart = FVector::ZeroVector, AttackTarget = FVector::ZeroVector, LaneDirection = FVector::ForwardVector;
	int32 BlinkIndex = -1;
	int32 TestFreeSpots = -1;  // >= 0: tests say which blink spots are free
	float LaneLength[3] = {};
	float RingRadius = 0.f;
	float HookDamageDone = 0.f;
	TArray<FVector> ForkSpots;

	bool bHasParts = false;
	float ShownPhase = 0.f, PhaseLookSpeed = 1.f; // 0..2, the body opens slowly
	float Folded = 0.f;                           // 0..1 while it blinks
	bool bDying = false;
	float DyingTime = 0.f;
	bool bIsHookAnchor = false; // this is not an enemy but the anchor of a Hook: two shots or one melee hit break it
};

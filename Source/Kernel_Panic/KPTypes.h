#pragma once

#include "CoreMinimal.h"
#include "KPTypes.generated.h"

class USoundBase;
class UTexture2D;

// Shared data types. The values live in the class defaults of /Game/KernelPanic/Blueprints/BP_KPGameMode.

// Hostile process archetypes from the design doc.
UENUM(BlueprintType)
enum class EKPEnemyType : uint8
{
	Rusher, // closes distance on the player fast
	Ranged, // keeps distance and fires slow bolts
	Tank,   // slow and tough, goes for the core
	Boss,      // "Corrupted File": splits into rushers on death
	Ransomware, // boss: locks one player ability at a time
	Rootkit     // boss (CPU): five scheduled attacks, three phases. Keep LAST: EKPDmgSrc and KillsByType mirror this order.
};

// Same order as the Sounds list of BP_KPGameMode.
UENUM(BlueprintType)
enum class EKPSfx : uint8 { Shoot, Melee, Hit, Kill, BoltFire, PlayerHurt, CoreHit, Firewall, Lock, WaveStart, Boss, Upgrade, RunLost, Shockwave, Scatter, Lance, Count UMETA(Hidden) };

// Card families: weapon cards (Ranged/Melee) replace the weapon in their slot.
UENUM(BlueprintType)
enum class EKPCardKind : uint8 { Ranged, Melee, Offense, Defense, Utility };

// Who dealt damage (analytics). First six match EKPEnemyType order on purpose.
UENUM(BlueprintType)
enum class EKPDmgSrc : uint8 { Rusher, Ranged, Tank, Boss, Ransomware, Rootkit, Bolt, Firewall, Surge, Heat, Other, Clock, Count UMETA(Hidden) }; // Clock appended after Other so existing analytics names keep their order
inline EKPDmgSrc DmgSrcOf(EKPEnemyType T) { return (EKPDmgSrc)(uint8)T; }

// Who the player's damage hit enemies with (analytics). Chain = Chain Exploit bursts, Hazard = Surge/Overheat zones.
UENUM(BlueprintType)
enum class EKPDealt : uint8 { Ranged, Melee, Chain, Firewall, Hazard, Other, Count UMETA(Hidden) };

// Plain counters of the run analytics (AKPGameMode::RecordStat).
UENUM(BlueprintType)
enum class EKPStat : uint8 { ShotsFired, ShotHits, AssistedShots, MeleeSwings, MeleeHits, MeleeSwingsHit, FirewallUses, SurgeUses, HeatEvents, ClockEvents, AbilityLocks, Count UMETA(Hidden) };

// One impact sphere.
USTRUCT(BlueprintType)
struct FKPImp
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FX") float StartRadius = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FX") float EndRadius = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FX") FLinearColor Color = FLinearColor::White;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FX") float Opacity = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FX") float Life = 0.1f;
};

// Impact cues plus camera shake and hit-stop by outcome: X = miss, Y = hit, Z = kill.
USTRUCT(BlueprintType)
struct FKPAtk
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FX") FKPImp Hit;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FX") FKPImp Kill;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FX") int32 MaxSpheres = 1;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FX") FVector Trauma = FVector::ZeroVector;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FX") FVector HitStop = FVector::ZeroVector;
};

// Where an attack touched something. Key = distance, for sorting.
USTRUCT(BlueprintType)
struct FKPContact
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FX") FVector At = FVector::ZeroVector;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FX") double Key = 0.0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FX") bool bKill = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FX") bool bWall = false;
};

// What a card changes. Amount in FKPCard says by how much.
UENUM(BlueprintType)
enum class EKPCardEffect : uint8
{
	EquipWeapon,      // puts the card's Weapon in the ranged or melee slot
	ShotDamage,       // + Amount
	FireRate,         // x Amount
	MoveSpeed,        // x Amount
	Pierce,           // + Amount enemies
	Shield,           // + Amount, and fills it
	MaxHealth,        // + Amount, and heals fully
	RepairCore,       // + Amount core health, firewall ready
	MeleePower,       // + Amount damage, + 40 cm reach
	AimAssist,        // + Amount, and thicker shots
	ChainDamage,      // + Amount
	HealPerKill,      // + Amount
	FirewallCooldown, // x Amount
	CritChance,       // + Amount
	HealPerHit,       // + Amount
	MeleeSpeed,       // x Amount
	Regeneration      // + Amount per second
};

// Upgrade card. Keep the order of the list: saved runs and kp.Pick use the index.
USTRUCT(BlueprintType)
struct FKPCard
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Card") FString Name;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Card") FString Desc;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Card") EKPCardKind Kind = EKPCardKind::Utility;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Card") TObjectPtr<UTexture2D> Icon;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Card") EKPCardEffect Effect = EKPCardEffect::EquipWeapon;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Card") float Amount = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Card") int32 Weapon = 0;   // row in the weapon table, only for EquipWeapon
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Card") int32 Affinity = 0; // 1 = ranged-build card, 2 = melee-build card, 0 = neutral (it comes more often)
};

// How the beam of a ranged weapon is drawn.
UENUM(BlueprintType)
enum class EKPBeamStyle : uint8 { Straight, Heavy, Lightning };

USTRUCT(BlueprintType)
struct FKPRanged
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon") FString Name;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon") TObjectPtr<UTexture2D> Icon;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon") float Interval = 1.f;       // x FireInterval
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon") float Damage = 1.f;         // x ShotDamage
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon") int32 Pellets = 1;          // rays per shot
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon") float Spread = 0.f;         // degrees away from the aim line
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon") float Range = 10000.f;      // cm
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon") float Thickness = 1.f;      // x ShotRadius
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon") int32 MaxHits = 0;          // enemies per ray, 0 = 1 + Pierce cards
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon") int32 BurstShots = 1;       // shots per trigger pull
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon") int32 LightningJumps = 0;   // extra enemies near the first hit
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon") float PushBack = 0.f;       // how hard the shot pushes the player
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon") float CameraKick = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon") EKPSfx Sound = EKPSfx::Shoot;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon") float SoundVolume = 0.45f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FX") EKPBeamStyle BeamStyle = EKPBeamStyle::Straight;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FX") FLinearColor BeamColor = FLinearColor::White;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FX") float BeamWidth = 3.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FX") float BeamOpacity = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FX") float BeamLife = 0.1f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FX") FKPImp Muzzle;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FX") FKPAtk Attack;
};

// How a melee weapon moves.
UENUM(BlueprintType)
enum class EKPMeleeStyle : uint8
{
	Swing, // one wide cut
	Slam,  // hits all around the player
	Dash,  // flies forward and hits everything on the line
	Combo  // left, right, then a double-damage finisher
};

// Damage/Range/Interval multiply the base values (so Kernel Blade helps all). Arc in degrees. Lunge = speed (Dash: length in cm).
USTRUCT(BlueprintType)
struct FKPMelee
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon") EKPMeleeStyle Style = EKPMeleeStyle::Swing;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon") FString Name;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon") TObjectPtr<UTexture2D> Icon;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon") float Damage = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon") float Range = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon") float Arc = 120.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon") float Interval = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon") float Lunge = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon") float Knockback = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FX") FLinearColor ArcColor = FLinearColor::White;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FX") FKPAtk Attack;
};

USTRUCT(BlueprintType)
struct FKPKit
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kit") FString Name;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kit") FString Desc;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kit") TObjectPtr<UTexture2D> Icon;
};

// Enemy numbers, one row per EKPEnemyType. Speed and contact damage = base + per-wave x wave; speed is capped at MaxSpeed.
USTRUCT(BlueprintType)
struct FKPEnemyStats
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy") float Health = 3.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy") float Speed = 330.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy") float SpeedPerWave = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy") float MaxSpeed = 560.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy") float Size = 0.6f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy") float ContactDps = 10.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy") float ContactDpsPerWave = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy") FLinearColor Color = FLinearColor::Red;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy") float KillHitStop = 0.04f; // seconds
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy") float KillTrauma = 0.14f;  // camera shake
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy") int32 SplitInto = 0;       // rushers that come out when it dies
};

// One level of the run.
USTRUCT(BlueprintType)
struct FKPLevel
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Level") FString Name;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Level") FName Map;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Level") EKPEnemyType Boss = EKPEnemyType::Boss;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Level") FString BossIntro;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Level") int32 BossHelpers = 4; // rushers that come with the boss
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Level") TObjectPtr<USoundBase> Music;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Level") TObjectPtr<USoundBase> BossMusic;
};

// Danger zones of the maps.
UENUM(BlueprintType)
enum class EKPHazard : uint8
{
	None,
	Surge, // motherboard: the glowing circuit lines
	Heat,  // GPU: the glowing plates
	Clock  // CPU: a low wall that sweeps the floor, jump over it
};

// One row per EKPHazard. Damage is per second in a zone (Surge, Heat) or per hit (Clock).
USTRUCT(BlueprintType)
struct FKPHazardStats
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hazard") FString Warning;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hazard") float WarnSeconds = 2.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hazard") float LiveSeconds = 5.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hazard") float PlayerDamage = 10.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hazard") float EnemyDamage = 2.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hazard") EKPDmgSrc Source = EKPDmgSrc::Surge;
};

// Extra rule of a virus strain. The plain numbers are in FKPStrain.
UENUM(BlueprintType)
enum class EKPStrainRule : uint8
{
	None,
	TanksSplit,   // a dead tank leaves three weak rushers
	DeadExplode,  // a dead virus leaves a bomb
	CoreHitHeals, // a hit on the core heals all viruses
	HurtIsHazard  // a hit on the player starts the hazard of the map
};

// The virus strain of a run. Every run gets one, so no two runs feel the same.
USTRUCT(BlueprintType)
struct FKPStrain
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Strain") FString Name;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Strain") FString Desc;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Strain") FLinearColor Color = FLinearColor::Black; // glow of the viruses
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Strain") EKPStrainRule Rule = EKPStrainRule::None;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Strain") float CountFactor = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Strain") float HealthFactor = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Strain") float SpeedFactor = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Strain") float RangedChance = 0.25f; // 0..1
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Strain") float TankChance = 0.1f;    // 0..1
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Strain") float HazardPauseFactor = 1.f;
};

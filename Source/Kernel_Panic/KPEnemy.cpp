#include "KPEnemy.h"
#include "KPGameMode.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/EngineTypes.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "NavigationPath.h"
#include "NavigationSystem.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	constexpr float HuntCoreDistance = 1800.f; // cm: if the player runs this far away, a boss goes for the core
	constexpr float BossSight = 2200.f;        // cm: bosses use their big attacks only inside this distance
}

AKPEnemy::AKPEnemy()
{
	PrimaryActorTick.bCanEverTick = true;
	GetCapsuleComponent()->InitCapsuleSize(45.f, 45.f);

	// The models fit into a cube of 1 m, so the Size of the table works for all of them.
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Rusher(TEXT("/Game/KernelPanic/Meshes/Characters/SM_KP_Rusher.SM_KP_Rusher"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Ranged(TEXT("/Game/KernelPanic/Meshes/Characters/SM_KP_Ranged.SM_KP_Ranged"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Tank(TEXT("/Game/KernelPanic/Meshes/Characters/SM_KP_Tank.SM_KP_Tank"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CorruptedFile(TEXT("/Game/KernelPanic/Meshes/Characters/SM_KP_Boss.SM_KP_Boss"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Ransomware(TEXT("/Game/KernelPanic/Meshes/Characters/SM_KP_Ransomware.SM_KP_Ransomware"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Rootkit(TEXT("/Game/KernelPanic/Meshes/Characters/SM_KP_Rootkit.SM_KP_Rootkit"));
	TypeMeshes[0] = Rusher.Object;
	TypeMeshes[1] = Ranged.Object;
	TypeMeshes[2] = Tank.Object;
	TypeMeshes[3] = CorruptedFile.Object;
	TypeMeshes[4] = Ransomware.Object;
	TypeMeshes[5] = Rootkit.Object;
	LoadRootkitParts();

	// The body only catches shots; the capsule does the walking.
	Body = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Body"));
	Body->SetupAttachment(GetCapsuleComponent());
	Body->SetStaticMesh(TypeMeshes[0]);
	Body->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Body->SetCollisionObjectType(ECC_WorldDynamic); // tests for walls and floors must not find enemies
	Body->SetCollisionResponseToAllChannels(ECR_Ignore);
	Body->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	Body->SetCastShadow(false); // faster with many enemies

	UCharacterMovementComponent* Movement = GetCharacterMovement();
	Movement->bRunPhysicsWithNoController = true;
	Movement->bOrientRotationToMovement = true;
	Movement->RotationRate = FRotator(0.f, 540.f, 0.f);
	bUseControllerRotationYaw = false;
}

void AKPEnemy::Init(EKPEnemyType NewType, int32 Wave)
{
	Type = NewType;
	Game = GetWorld()->GetAuthGameMode<AKPGameMode>();
	Player = UGameplayStatics::GetPlayerPawn(this, 0);

	const bool bHasRow = Game && Game->EnemyStats.IsValidIndex((int32)Type);
	const FKPEnemyStats Row = bHasRow ? Game->EnemyStats[(int32)Type] : FKPEnemyStats();
	const FKPStrain Strain = Game ? Game->GetStrain() : FKPStrain();
	const float HealthPerWave = Game ? Game->EnemyHealthPerWave : 0.f;

	MaxHealth = Row.Health * (1.f + HealthPerWave * (Wave - 1)) * Strain.HealthFactor;
	Health = MaxHealth;
	ContactDps = Row.ContactDps + Wave * Row.ContactDpsPerWave;
	BaseColor = Row.Color;
	RestGlow = Strain.Color * 0.25f;
	BodySize = Row.Size;
	FireTimer = FMath::FRandRange(1.f, 2.5f);
	RepathTimer = FMath::FRandRange(0.f, 0.3f); // a big wave must not search all paths in one frame

	Body->SetStaticMesh(TypeMeshes[(int32)Type]);
	Body->SetRelativeScale3D(FVector(BodySize));
	Materials = { Body->CreateDynamicMaterialInstance(0) };
	GetCapsuleComponent()->SetCapsuleSize(BodySize * 60.f, BodySize * 50.f);
	GetCharacterMovement()->MaxWalkSpeed = FMath::Min(Row.Speed + Wave * Row.SpeedPerWave, Row.MaxSpeed) * Strain.SpeedFactor;
	if (Type == EKPEnemyType::Rootkit) BuildRootkitBody();
	SetGlow(RestGlow);
}

void AKPEnemy::EndPlay(const EEndPlayReason::Type Reason)
{
	if (IsValid(HookAnchor)) HookAnchor->Destroy();
	Super::EndPlay(Reason);
}

void AKPEnemy::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (FlashTime > 0.f)
	{
		FlashTime -= DeltaTime;
		if (FlashTime <= 0.f) SetGlow(GetSteadyGlow());
	}
	if (bIsHookAnchor) return; // it only stands there
	if (bDying)
	{
		TickRootkitDeath(DeltaTime);
		return;
	}
	if (!Game || !IsValid(Player)) return;

	ToPlayer = Player->GetActorLocation() - GetActorLocation();
	if (ToPlayer.Z > 2000.f) // fell out of the map
	{
		Die(false);
		return;
	}
	PlayerDistance = ToPlayer.Size2D();
	bTouchingPlayer = PlayerDistance < GetCapsuleComponent()->GetScaledCapsuleRadius() + 60.f && FMath::Abs(ToPlayer.Z) < GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 100.f;

	switch (Type)
	{
	case EKPEnemyType::Rusher: TickRusher(DeltaTime); break;
	case EKPEnemyType::Ranged: TickRanged(DeltaTime); break;
	case EKPEnemyType::Tank: TickTank(DeltaTime); break;
	case EKPEnemyType::Boss: TickCorruptedFile(DeltaTime); break;
	case EKPEnemyType::Ransomware: TickRansomware(DeltaTime); break;
	case EKPEnemyType::Rootkit: TickRootkit(DeltaTime); break;
	}
}

// ---------------------------------------------------------------- normal enemies

// Runs to the player and hurts by touching.
void AKPEnemy::TickRusher(float DeltaTime)
{
	if (bTouchingPlayer) HurtPlayerOnTouch(DeltaTime);
	else MoveToward(Player->GetActorLocation());
}

// Slow and tough. Goes for the core.
void AKPEnemy::TickTank(float DeltaTime)
{
	if (Game->GetCore())
	{
		if (!AttackCore(DeltaTime, 140.f)) MoveToward(Game->GetCore()->GetActorLocation());
	}
	else TickRusher(DeltaTime);
}

// Keeps its distance and shoots slow bolts.
void AKPEnemy::TickRanged(float DeltaTime)
{
	if (PlayerDistance > 1100.f) MoveToward(Player->GetActorLocation());
	else if (PlayerDistance < 650.f) MoveAwayFrom(Player->GetActorLocation());
	else AddMovementInput(FVector::CrossProduct(ToPlayer.GetSafeNormal2D(), FVector::UpVector)); // walks around the player

	FireTimer -= DeltaTime;
	if (FireTimer < 0.4f && FlashTime <= 0.f) SetGlow(BaseColor * 3.f); // warning before the shot
	if (FireTimer > 0.f) return;

	FireTimer = 2.2f;
	SetGlow(RestGlow);
	if (PlayerDistance > 1600.f) return;
	const FVector From = GetActorLocation() + FVector(0.f, 0.f, 20.f);
	FireBolt(From, (Player->GetActorLocation() + FVector(0.f, 0.f, 30.f) - From).Rotation());
	Game->PlaySfx(EKPSfx::BoltFire, 0.4f);
}

// ---------------------------------------------------------------- boss 1: Corrupted File

// Two attacks with a warning: a slam that sends a ring over the floor, and a fast dash.
void AKPEnemy::TickCorruptedFile(float DeltaTime)
{
	SlamTimer -= DeltaTime;
	DashTimer -= DeltaTime;
	DashLeft = FMath::Max(0.f, DashLeft - DeltaTime);

	if (SlamWindup > 0.f)
	{
		SlamWindup -= DeltaTime;
		if (SlamWindup <= 0.f) Slam();
		HurtPlayerOnTouch(DeltaTime);
		return;
	}
	if (DashWindup > 0.f)
	{
		DashWindup -= DeltaTime;
		if (DashWindup <= 0.f)
		{
			LaunchCharacter(DashDirection * 1800.f + FVector(0.f, 0.f, 120.f), true, true);
			DashLeft = 0.7f;
			SetGlow(RestGlow);
		}
		HurtPlayerOnTouch(DeltaTime);
		return;
	}

	const bool bHuntsCore = Game->GetCore() && PlayerDistance > HuntCoreDistance;
	if (!bHuntsCore && SlamTimer <= 0.f && DashLeft <= 0.f && PlayerDistance < BossSight)
	{
		SlamTimer = 7.f;
		DashTimer = FMath::Max(DashTimer, 2.f); // no dash right after a slam
		SlamWindup = 0.8f;
		bSecondSlam = false;
		FlashTime = 0.f;
		if (!Game->bSlamHintShown) Game->ShowBanner(TEXT("IT WILL SLAM - JUMP over the ring!  [SPACE]"), 1.5);
		SetGlow(GetSteadyGlow());
		return;
	}
	if (!bHuntsCore && DashTimer <= 0.f && PlayerDistance > 350.f && PlayerDistance < 1700.f)
	{
		DashTimer = 5.f;
		DashWindup = 0.7f;
		DashDirection = ToPlayer.GetSafeNormal2D();
		const FVector Feet = GetActorLocation() - FVector(0.f, 0.f, GetCapsuleComponent()->GetScaledCapsuleHalfHeight() - 8.f);
		Game->SpawnBeam(Feet, Feet + DashDirection * 1200.f, 16.f, 16.f, FLinearColor(5.f, 1.2f, 0.1f), 1.f, 1.f);
		FlashTime = 0.f;
		SetGlow(GetSteadyGlow());
		return;
	}
	ChasePlayerOrCore(DeltaTime);
}

void AKPEnemy::Slam()
{
	SpawnShockwave();
	if (Health < MaxHealth * 0.5f && !bSecondSlam) // angry: two rings, each with its own warning
	{
		bSecondSlam = true;
		SlamWindup = 0.7f;
	}
	SetGlow(GetSteadyGlow());
}

void AKPEnemy::SpawnShockwave()
{
	FVector Floor = GetActorLocation() - FVector(0.f, 0.f, GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
	FHitResult Hit;
	if (GetWorld()->LineTraceSingleByObjectType(Hit, GetActorLocation(), GetActorLocation() - FVector(0.f, 0.f, 1000.f), FCollisionObjectQueryParams(ECC_WorldStatic))) Floor = Hit.ImpactPoint;
	GetWorld()->SpawnActor<AActor>(Game->ShockwaveClass, Floor, FRotator::ZeroRotator);
	Game->OnBossSlam();
}

// ---------------------------------------------------------------- boss 2: Ransomware

// Locks one ability of the player every few seconds, and shoots fans of bolts.
void AKPEnemy::TickRansomware(float DeltaTime)
{
	LockTimer -= DeltaTime;
	FanTimer -= DeltaTime;
	const bool bNear = PlayerDistance < BossSight;
	if (bNear && FlashTime <= 0.f) // purple = bolts, gold = lock
	{
		if (FanTimer < 0.5f) SetGlow(FLinearColor(4.f, 0.5f, 5.f));
		else if (LockTimer < 0.7f) SetGlow(BaseColor * 4.f);
		else SetGlow(RestGlow);
	}
	if (LockTimer <= 0.f && bNear)
	{
		LockTimer = 6.f;
		Game->LockAbility(FMath::RandRange(0, 2), 4.f);
		FlashTime = 0.3f;
		SetGlow(BaseColor * 4.f);
	}

	if (FanTimer <= 0.f && bNear)
	{
		FanTimer = 3.5f;
		const FVector From = GetActorLocation() + FVector(0.f, 0.f, 40.f);
		const FRotator Aim = (Player->GetActorLocation() + FVector(0.f, 0.f, 30.f) - From).Rotation();
		for (int32 i = -2; i <= 2; ++i) FireBolt(From, Aim + FRotator(0.f, i * 11.f, 0.f));
		Game->PlaySfx(EKPSfx::BoltFire, 0.6f);
	}
	ChasePlayerOrCore(DeltaTime);
}

// ---------------------------------------------------------------- shared parts

// Running away from a boss does not help: then it attacks the core.
void AKPEnemy::ChasePlayerOrCore(float DeltaTime)
{
	const AActor* Core = Game->GetCore();
	if (Core && PlayerDistance > HuntCoreDistance)
	{
		if (!AttackCore(DeltaTime, 160.f)) MoveToward(Core->GetActorLocation());
	}
	else if (bTouchingPlayer) HurtPlayerOnTouch(DeltaTime, DashLeft > 0.f ? 2.f : 1.f);
	else MoveToward(Player->GetActorLocation());
}

void AKPEnemy::HurtPlayerOnTouch(float DeltaTime, float Factor)
{
	if (bTouchingPlayer) Game->HurtPlayer(ContactDps * Factor * DeltaTime, DmgSrcOf(Type), GetActorLocation());
}

// Returns false if the core is too far away.
bool AKPEnemy::AttackCore(float DeltaTime, float Reach)
{
	const float Distance = FVector::Dist2D(Game->GetCore()->GetActorLocation(), GetActorLocation());
	if (Distance >= GetCapsuleComponent()->GetScaledCapsuleRadius() + Reach) return false;
	Game->HurtCore(ContactDps * DeltaTime, DmgSrcOf(Type));
	return true;
}

void AKPEnemy::FireBolt(const FVector& From, const FRotator& Direction)
{
	FActorSpawnParameters Parameters;
	Parameters.Owner = this;
	GetWorld()->SpawnActor<AActor>(Game->BoltClass, From, Direction, Parameters);
}

// ---------------------------------------------------------------- walking

void AKPEnemy::MoveAwayFrom(const FVector& Target)
{
	AddMovementInput((GetActorLocation() - Target).GetSafeNormal2D());
}

// Follows the corners of the navigation path. Without a path it walks straight.
void AKPEnemy::MoveToward(const FVector& Target)
{
	const FVector Here = GetActorLocation();
	RepathTimer -= GetWorld()->GetDeltaSeconds();
	const bool bGoalMoved = FVector::Dist2D(Target, PathGoal) > 300.f;
	if (RepathTimer <= 0.f || (bGoalMoved && RepathTimer <= 0.25f))
	{
		RepathTimer = FMath::FRandRange(0.5f, 0.7f); // random, so not all enemies search in the same frame
		PathGoal = Target;
		PathPoints.Reset();
		PathIndex = 1;
		const UNavigationPath* Path = UNavigationSystemV1::FindPathToLocationSynchronously(GetWorld(), Here, Target, this);
		if (Path && Path->IsValid()) PathPoints = Path->PathPoints;
	}

	while (PathPoints.IsValidIndex(PathIndex) && FVector::Dist2D(Here, PathPoints[PathIndex]) < 80.f) ++PathIndex;
	const FVector Next = PathPoints.IsValidIndex(PathIndex) ? PathPoints[PathIndex] : Target;
	AddMovementInput((Next - Here).GetSafeNormal2D());
	JumpIfStuck();
}

void AKPEnemy::JumpIfStuck()
{
	StuckTimer += GetWorld()->GetDeltaSeconds();
	if (StuckTimer < 1.f) return;
	if (FVector::Dist2D(GetActorLocation(), StuckCheckAt) < 40.f)
	{
		Jump();
		RepathTimer = 0.f;
	}
	StuckCheckAt = GetActorLocation();
	StuckTimer = 0.f;
}

void AKPEnemy::Knockback(const FVector& Direction, float Strength)
{
	if (bIsHookAnchor || DashLeft > 0.f) return; // a bullet does not stop a dash
	if (IsBossType() || Type == EKPEnemyType::Tank) Strength *= 0.2f;
	LaunchCharacter(Direction.GetSafeNormal2D() * Strength + FVector(0.f, 0.f, FMath::Min(Strength * 0.4f, 300.f)), true, !GetCharacterMovement()->IsFalling()); // no juggling into the sky
}

// ---------------------------------------------------------------- health

float AKPEnemy::TakeDamage(float Damage, const FDamageEvent& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
	if (IsDead()) return 0.f;
	if (bIsHookAnchor) Damage = Damage >= 2.f ? 2.f : 1.f; // one melee hit or two shots break it
	Health -= Damage;

	FlashTime = 0.08f;
	SetGlow(FLinearColor(4.f, 4.f, 4.f));
	if (DamageCauser) Knockback(GetActorLocation() - DamageCauser->GetActorLocation(), 350.f);

	if (!IsDead()) return Damage;
	if (Type == EKPEnemyType::Rootkit) BeginRootkitDeath();
	else Die(true);
	return Damage;
}

void AKPEnemy::ScaleHealth(float Factor)
{
	MaxHealth *= Factor;
	Health *= Factor;
}

void AKPEnemy::HealFraction(float Fraction)
{
	if (!IsDead() && !bIsHookAnchor) Health = FMath::Min(MaxHealth, Health + MaxHealth * Fraction);
}

void AKPEnemy::Die(bool bCountAsKill)
{
	if (bRemoved) return; // only once
	bRemoved = true;
	Health = 0.f;
	if (Game && !bIsHookAnchor) // a Hook anchor is not part of the wave
	{
		// The Corrupted File breaks into rushers. They come first, so the wave is not over yet.
		const int32 Pieces = bCountAsKill ? Game->EnemyStats[(int32)Type].SplitInto : 0;
		for (int32 i = 0; i < Pieces; ++i)
		{
			AKPEnemy* Piece = Game->SpawnEnemy(EKPEnemyType::Rusher, GetActorLocation() + FRotator(0.f, i * 360.f / Pieces, 0.f).Vector() * 350.f);
			if (Piece) Piece->ScaleHealth(0.5f);
		}
		Game->OnEnemyRemoved(this, bCountAsKill);
	}
	Destroy();
}

// ---------------------------------------------------------------- look

FVector AKPEnemy::GetAimPoint() const { return Body->Bounds.Origin; }
float AKPEnemy::GetBodyRadius() const { return Body->Bounds.SphereRadius * 0.6f; } // the bounding sphere is bigger than the model

// The light while nothing flashes. A hit flash must not hide the warning before an attack.
FLinearColor AKPEnemy::GetSteadyGlow() const
{
	if (SlamWindup > 0.f) return FLinearColor(0.6f, 5.f, 0.8f);
	if (DashWindup > 0.f) return FLinearColor(5.f, 1.2f, 0.1f); // orange, like the line on the floor
	return RestGlow;
}

// Adds light on top of the model's own glow. Black = nothing.
void AKPEnemy::SetGlow(const FLinearColor& Color)
{
	for (UMaterialInstanceDynamic* Material : Materials)
	{
		if (Material) Material->SetVectorParameterValue(TEXT("Flash"), Color);
	}
}

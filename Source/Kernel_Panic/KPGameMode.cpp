// State of one run, and the helpers for the run, the waves and the cards. The rules are in BP_KPGameMode.

#include "KPGameMode.h"
#include "Components/BoxComponent.h"
#include "KPSettings.h"
#include "Camera/CameraComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "NavigationSystem.h"

namespace
{
	// What a run takes to the next map. It is filled just before the map opens and read only if the map URL has ?KPCarry=1,
	// so a new run never finds old values here.
	struct FCarriedRun
	{
		bool bValid = false;
		int32 Wave = 0, Kills = 0, Kit = 0;
		int32 Strain = 0, StartRangedWeapon = 0, StartMeleeWeapon = 0;
		float RunTime = 0.f, Health = 0.f, CoreHealth = 0.f;
		TArray<int32> PickedCards;
		FKPRunStats Stats;
	};
	FCarriedRun CarriedRun;

	constexpr float CoreScale = 2.4f;
	constexpr float CoreMeshHalfHeight = 47.5f; // cm, before scaling

	// Enemies appear this far from the player (cm), so nobody spawns in your back.
	constexpr float SpawnZoneMinDistance = 1500.f;
	constexpr float SpawnMinDistance = 900.f;
	constexpr float SpawnMinCoreDistance = 700.f;
}

AKPGameMode::AKPGameMode()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostPhysics; // the camera shake comes after the player has moved
}

void AKPGameMode::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage)
{
	Super::InitGame(MapName, Options, ErrorMessage);
	bCarryPending = CarriedRun.bValid && UGameplayStatics::HasOption(Options, TEXT("KPCarry"));
	if (!bCarryPending) ClearSavedRun();
	Stats.bSynthetic = bGodMode; // kp.God stays on after a restart
}

void AKPGameMode::SetPlayerDefaults(APawn* PlayerPawn)
{
	Super::SetPlayerDefaults(PlayerPawn);
	if (ACharacter* Hero = Cast<ACharacter>(PlayerPawn)) SetupHero(Hero);
}

void AKPGameMode::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	const bool bClosedDuringRun = bStarted && !bRunLost && !bRunWon && !bTraveling;
	if (bClosedDuringRun) WriteRunLine(TEXT("quit"));
	Super::EndPlay(EndPlayReason);
}

void AKPGameMode::Tick(float DeltaTime)
{
	ACharacter* Hero = GetHero();
	if (bCarryPending && Hero) RestoreRun();

	if (Hero && bStarted && !IsRunPaused())
	{
		UpdateHitStop(RealNow());
		TickFeedback(Hero);
		if (bRunLost && RealNow() >= RestartAt) RestartRun();
	}
	if (IsFighting())
	{
		TickPlayerTimers(DeltaTime);
		TickDash();
		TickBurst(GetPlayer());
	}

	UpdateMusicVolume();
	Super::Tick(DeltaTime); // Event Tick of BP_KPGameMode: the rules
}

void AKPGameMode::TickPlayerTimers(float DeltaTime)
{
	FireCooldown -= DeltaTime;
	MeleeCooldown -= DeltaTime;
	FirewallCooldown -= DeltaTime;
}

// ---------------------------------------------------------------- short ways to things we need often

double AKPGameMode::RealNow() { return FPlatformTime::Seconds(); }
double AKPGameMode::GameNow() const { return GetWorld()->GetTimeSeconds(); }
APlayerController* AKPGameMode::GetPlayer() const { return GetWorld()->GetFirstPlayerController(); }
ACharacter* AKPGameMode::GetHero() const { return GetPlayer() ? GetPlayer()->GetCharacter() : nullptr; }

// ---------------------------------------------------------------- run

// Shooter style: the body looks where the camera looks, and the camera is over the right shoulder.
void AKPGameMode::SetupHero(ACharacter* Hero)
{
	UCharacterMovementComponent* Movement = Hero->GetCharacterMovement();
	Movement->bOrientRotationToMovement = false;
	Movement->bUseControllerDesiredRotation = true;
	Movement->RotationRate = FRotator(0.f, 1080.f, 0.f);

	if (USpringArmComponent* Arm = Hero->FindComponentByClass<USpringArmComponent>()) Arm->SocketOffset = BaseSocketOffset;
	if (UCameraComponent* Camera = Hero->FindComponentByClass<UCameraComponent>()) Camera->SetFieldOfView(FieldOfView);

	if (!HeroMesh) return;
	Hero->GetMesh()->SetHiddenInGame(true); // the drone takes the place of the body
	HeroBody = NewObject<UStaticMeshComponent>(Hero, TEXT("HeroBody"));
	HeroBody->SetStaticMesh(HeroMesh);
	HeroBody->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	HeroBody->SetupAttachment(Hero->GetRootComponent());
	HeroBody->RegisterComponent();
}

bool AKPGameMode::IsFighting() const
{
	return bStarted && !bRunLost && !bRunWon && !UGameplayStatics::IsGamePaused(this) && GetHero();
}

// The card screen also pauses the game, but it is not the pause menu.
bool AKPGameMode::IsRunPaused() const
{
	return UGameplayStatics::IsGamePaused(this) && !bChoosingUpgrade;
}

void AKPGameMode::TogglePause()
{
	APlayerController* Player = GetPlayer();
	if (!Player || !bStarted || bRunLost || bRunWon || bChoosingUpgrade) return;

	const bool bPause = !IsRunPaused();
	if (!UGameplayStatics::SetGamePaused(this, bPause)) return;

	if (bPause) PauseStartedAt = RealNow();
	else if (PauseStartedAt >= 0.0) ShiftRealTimers(RealNow() - PauseStartedAt);
	bWaitForTriggerRelease = true; // the click on Resume must not shoot
	Player->SetIgnoreMoveInput(bPause);
	Player->SetIgnoreLookInput(bPause);
}

// Real time runs on during a pause, so all real-time timers move by the length of the pause.
void AKPGameMode::ShiftRealTimers(double Seconds)
{
	PausedSeconds += Seconds;
	PauseStartedAt = -1.0;
	for (double* Timer : { &BannerStartedAt, &BannerUntil, &HitMarkerUntil, &HurtFlashUntil, &CoreFlashUntil, &LastHurtTime, &LastHurtSoundAt, &LastCoreSoundAt }) *Timer += Seconds;
	if (HitStopUntil > 0.0) HitStopUntil += Seconds;
	if (Stats.WaveStartedAt > 0.0) Stats.WaveStartedAt += Seconds;
}

void AKPGameMode::FreezeForCards(bool bFreeze)
{
	if (!UGameplayStatics::SetGamePaused(this, bFreeze)) return;
	if (bFreeze) PauseStartedAt = RealNow();
	else if (PauseStartedAt >= 0.0) ShiftRealTimers(RealNow() - PauseStartedAt);
}

bool AKPGameMode::WantsPlainRun()
{
	return GIsAutomationTesting || UKPSettings::Get()->RunsStarted == 0;
}

void AKPGameMode::UnlockPlayerControls()
{
	GetPlayer()->SetIgnoreMoveInput(false);
	GetPlayer()->SetIgnoreLookInput(false);
}

void AKPGameMode::LockPlayerControls()
{
	GetPlayer()->SetIgnoreMoveInput(true);
	GetPlayer()->SetIgnoreLookInput(true);
}

void AKPGameMode::MultiplyWalkSpeed(float Factor)
{
	if (ACharacter* Hero = GetHero()) Hero->GetCharacterMovement()->MaxWalkSpeed *= Factor;
}

void AKPGameMode::HealPlayer(float Amount)
{
	PlayerHealth = FMath::Min(PlayerMaxHealth, PlayerHealth + Amount);
}

void AKPGameMode::SaveRunForNextLevel()
{
	CarriedRun = { true, Wave, Kills, Kit, Strain, StartRangedWeapon, StartMeleeWeapon, GetRunTime(), PlayerHealth, CoreHealth, PickedCards, Stats };
	bTraveling = true;
}

void AKPGameMode::LoadSavedRun(int32& CarriedKit, float& CarriedHealth, float& CarriedCoreHealth, float& CarriedRunTime)
{
	Wave = CarriedRun.Wave;
	Kills = CarriedRun.Kills;
	Strain = CarriedRun.Strain;
	StartRangedWeapon = CarriedRun.StartRangedWeapon;
	StartMeleeWeapon = CarriedRun.StartMeleeWeapon;
	PickedCards = CarriedRun.PickedCards;
	Stats = CarriedRun.Stats;
	CarriedKit = CarriedRun.Kit;
	CarriedHealth = CarriedRun.Health;
	CarriedCoreHealth = CarriedRun.CoreHealth;
	CarriedRunTime = CarriedRun.RunTime;
	bCarryPending = false;
	ClearSavedRun();
}

void AKPGameMode::ClearSavedRun()
{
	CarriedRun = FCarriedRun();
}

// ---------------------------------------------------------------- waves

void AKPGameMode::BeginWave()
{
	if (Wave == 0 && DebugStartWave > 1)
	{
		Wave = DebugStartWave - 1;
		Stats.bSynthetic = true;
	}
	else if (Wave == 0) // Play was pressed on a later map: start with the waves of that map
	{
		const FString MapName = GetWorld()->GetMapName(); // has a prefix in the editor
		const int32 Level = Levels.IndexOfByPredicate([&MapName](const FKPLevel& Row) { return MapName.EndsWith(FPackageName::GetShortName(Row.Map)); });
		Wave = FMath::Max(0, Level) * WavesPerLevel;
		if (Wave > 0) Stats.bSynthetic = true; // a short run on a later map is not a record
	}
	++Wave;
	WaveDelay = 2.f;
	Stats.WaveStartedAt = RealNow();
}

FKPLevel AKPGameMode::GetLevelInfo(int32 WaveNumber) const
{
	const int32 Index = LevelOf(WaveNumber);
	return Levels.IsValidIndex(Index) ? Levels[Index] : FKPLevel();
}

void AKPGameMode::SpawnCore(APawn* Player)
{
	TArray<AActor*> Markers;
	UGameplayStatics::GetAllActorsWithTag(this, TEXT("KP_Core"), Markers);
	FVector At = Markers.Num() > 0 ? Markers[0]->GetActorLocation() : Player->GetActorLocation() + Player->GetActorForwardVector() * 500.f;

	FHitResult Floor;
	if (GetWorld()->LineTraceSingleByObjectType(Floor, At + FVector(0.f, 0.f, 500.f), At - FVector(0.f, 0.f, 2000.f), FCollisionObjectQueryParams(ECC_WorldStatic))) At = Floor.ImpactPoint;

	AStaticMeshActor* NewCore = GetWorld()->SpawnActor<AStaticMeshActor>(At + FVector(0.f, 0.f, CoreMeshHalfHeight * CoreScale), FRotator::ZeroRotator);
	if (!NewCore) return;
	UStaticMeshComponent* Mesh = NewCore->GetStaticMeshComponent();
	Mesh->SetMobility(EComponentMobility::Movable);
	Mesh->SetStaticMesh(CoreMesh);
	Mesh->SetCanEverAffectNavigation(false);
	NewCore->SetActorScale3D(FVector(CoreScale));

	FVector BoundsMin = FVector::ZeroVector, BoundsMax = FVector::ZeroVector;
	Mesh->GetLocalBounds(BoundsMin, BoundsMax);
	const float SafeScale = FMath::Max(CoreScale, KINDA_SMALL_NUMBER);
	float AgentRadius = 35.f;
	if (const UNavigationSystemV1* NavSys = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld()))
	{
		const float DefaultRadius = NavSys->GetDefaultSupportedAgent().AgentRadius;
		if (DefaultRadius > 0.f) AgentRadius = DefaultRadius;
	}
	// DynamicModifiersOnly stamps modifiers onto already-eroded tile layers (no AgentRadius re-erosion),
	// so pad XY by AgentRadius and Z slightly so the box reliably intersects the floor navmesh.
	const FVector LocalExtent = (BoundsMax - BoundsMin) * 0.5f + FVector(AgentRadius, AgentRadius, 20.f) / SafeScale;

	UBoxComponent* NavBox = NewObject<UBoxComponent>(NewCore, TEXT("CoreNavObstacle"));
	NavBox->SetupAttachment(Mesh);
	NavBox->SetRelativeLocation((BoundsMin + BoundsMax) * 0.5f);
	NavBox->InitBoxExtent(LocalExtent);
	NavBox->SetMobility(EComponentMobility::Movable);
	NavBox->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	NavBox->SetGenerateOverlapEvents(false);
	NavBox->SetCanEverAffectNavigation(true);
	NavBox->bDynamicObstacle = true; // bUseSystemDefaultObstacleAreaClass defaults to true (UNavArea_Obstacle)
	NewCore->AddInstanceComponent(NavBox);
	NavBox->RegisterComponent();

	CoreMaterial = Mesh->CreateDynamicMaterialInstance(0);
	Core = NewCore;
}

AKPEnemy* AKPGameMode::SpawnEnemy(EKPEnemyType Type, const FVector& Location)
{
	const bool bBoss = Type >= EKPEnemyType::Boss;
	const float AboveFloor = bBoss ? 200.f : Type == EKPEnemyType::Tank ? 100.f : 50.f;

	// Two enemies of one wave can get the same place. They are pushed apart, and none is left out.
	FActorSpawnParameters Rules;
	Rules.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
	// A place next to a dead enemy can be inside a wall: move it to the nearest walkable floor.
	FNavLocation OnFloor;
	UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	const FVector Place = Navigation && Navigation->ProjectPointToNavigation(Location, OnFloor, FVector(300.f, 300.f, 500.f)) ? OnFloor.Location : FindSpawnPoint();
	AKPEnemy* Enemy = GetWorld()->SpawnActor<AKPEnemy>(Place + FVector(0.f, 0.f, AboveFloor), FRotator::ZeroRotator, Rules);
	if (!Enemy) return nullptr;

	Enemy->Init(Type, Wave);
	if (bBoss) Boss = Enemy;
	++EnemiesAlive;
	return Enemy;
}

FVector AKPGameMode::FindSpawnPoint() const
{
	UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	const FVector HeroAt = GetHero() ? GetHero()->GetActorLocation() : FVector::ZeroVector;
	const FVector Center = Core ? Core->GetActorLocation() : HeroAt;
	FNavLocation Point;

	// Best: near a spawn marker of the map that is far from the player.
	TArray<AActor*> Markers;
	UGameplayStatics::GetAllActorsWithTag(this, TEXT("KP_Spawn"), Markers);
	Markers.RemoveAll([&HeroAt](const AActor* Marker) { return FVector::Dist2D(Marker->GetActorLocation(), HeroAt) <= SpawnZoneMinDistance; });
	for (int32 Try = 0; Try < 10 && Navigation && Markers.Num() > 0; ++Try)
	{
		const FVector Zone = Markers[FMath::RandHelper(Markers.Num())]->GetActorLocation();
		if (Navigation->GetRandomReachablePointInRadius(Zone, 300.f, Point)) return Point.Location;
	}

	// Second best: anywhere on the floor, not too close to the player or the core.
	for (int32 Try = 0; Try < 15 && Navigation; ++Try)
	{
		const bool bFound = Navigation->GetRandomReachablePointInRadius(Center, 2500.f, Point);
		if (bFound && FVector::Dist2D(Point.Location, HeroAt) > SpawnMinDistance && FVector::Dist2D(Point.Location, Center) > SpawnMinCoreDistance) return Point.Location;
	}

	// Fallback: a map without navigation gets a ring around the core, which can be outside the walls; add a NavMeshBoundsVolume.
	return Center + FRotator(0.f, FMath::FRandRange(0.f, 360.f), 0.f).Vector() * 1200.f;
}

void AKPGameMode::RemoveEnemy(AKPEnemy* Enemy)
{
	EnemiesAlive = FMath::Max(0, EnemiesAlive - 1);
	if (Boss.Get() != Enemy) return;
	Boss.Reset();
	for (TActorIterator<AKPEnemy> It(GetWorld()); It; ++It)
	{
		if (*It != Enemy && !It->IsDead() && It->IsBossType()) Boss = *It;
	}
}

// ---------------------------------------------------------------- cards

void AKPGameMode::DrawCards()
{
	struct FCandidate { int32 Card; float Weight; };
	TArray<FCandidate> Candidates;
	int32 HelpCard = INDEX_NONE; // after wave 2 an empty weapon slot always gets an offer

	for (int32 i = 0; i < Cards.Num(); ++i)
	{
		const FKPCard& Card = Cards[i];
		const bool bUseless = Card.Effect == EKPCardEffect::Pierce && HasRangedWeapon() && GetRangedStats().MaxHits > 0; // these weapons have a fixed number of hits
		if (bUseless) continue;
		float Weight = 1.f;
		if (Card.Affinity == 1 && Kit == 0) Weight = 2.f;
		if (Card.Affinity == 2 && Kit == 1) Weight = 2.5f;

		if (IsWeaponCard(i))
		{
			const int32 Held = Card.Kind == EKPCardKind::Ranged ? RangedWeapon : MeleeWeapon;
			const bool bEmptySlot = Held < 0;
			const int32 StartedWith = Card.Kind == EKPCardKind::Ranged ? StartRangedWeapon : StartMeleeWeapon;
			const bool bStartWeapon = Card.Weapon == 0;
			if (!bEmptySlot && (Card.Weapon == Held || bStartWeapon)) continue;

			if (bEmptySlot) Weight *= 3.f;
			else if (Held != StartedWith) Weight *= 0.3f; // the player already chose another weapon
			if (bEmptySlot && bStartWeapon && Wave == 2 && HelpCard == INDEX_NONE) HelpCard = i;
		}
		Candidates.Add({ i, Weight });
	}

	UpgradeOffer.Reset();
	while (UpgradeOffer.Num() < 3 && Candidates.Num() > 0)
	{
		float Roll = 0.f;
		for (const FCandidate& Candidate : Candidates) Roll += Candidate.Weight;
		Roll *= FMath::FRand();

		int32 Picked = Candidates.Last().Card;
		for (const FCandidate& Candidate : Candidates)
		{
			Roll -= Candidate.Weight;
			if (Roll >= 0.f) continue;
			Picked = Candidate.Card;
			break;
		}
		if (UpgradeOffer.Num() == 0 && HelpCard != INDEX_NONE) Picked = HelpCard;

		UpgradeOffer.Add(Picked);
		const bool bWasWeapon = IsWeaponCard(Picked);
		Candidates.RemoveAll([&](const FCandidate& Candidate) { return Candidate.Card == Picked || (bWasWeapon && IsWeaponCard(Candidate.Card)); }); // at most one weapon per offer
	}
	if (HelpCard != INDEX_NONE) UpgradeOffer.Swap(0, FMath::RandHelper(UpgradeOffer.Num()));

	TArray<FString> Names;
	for (const int32 Card : UpgradeOffer) Names.Add(UpgradeName(Card));
	Stats.Offers.Add(FString::Printf(TEXT("%d:%s"), Wave, *FString::Join(Names, TEXT("|"))));
}

void AKPGameMode::EquipWeapon(const FKPCard& Card)
{
	int32& Slot = Card.Kind == EKPCardKind::Ranged ? RangedWeapon : MeleeWeapon;
	if (Slot < 0 && Stats.SlotFilledWave == 0) Stats.SlotFilledWave = Wave;
	Slot = Card.Weapon;
}

FString AKPGameMode::BestCard() const
{
	if (PickedCards.Num() == 0) return TEXT("none");
	const int32* WeaponCard = PickedCards.FindByPredicate([this](int32 Card) { return IsWeaponCard(Card); });
	return UpgradeName(WeaponCard ? *WeaponCard : PickedCards[0]);
}

// ---------------------------------------------------------------- questions about the run

bool AKPGameMode::CanPlayerBeHurt() const { return IsFighting() && !bGodMode && !bFinalBossDying && GameNow() >= DashGraceUntil; }
bool AKPGameMode::CanCoreBeHurt() const { return IsFighting() && !bGodMode && !bFinalBossDying && !IsFirewallUp(); }

bool AKPGameMode::CanBoltHurt()
{
	if (GameNow() - LastBoltHitAt < 0.15) return false;
	LastBoltHitAt = GameNow();
	return true;
}

bool AKPGameMode::IsFirewallUp() const { return GameNow() < FirewallUntil; }
bool AKPGameMode::IsLocked(int32 Ability) const { return LockTimeLeft(Ability) > 0.f; }
float AKPGameMode::LockTimeLeft(int32 Ability) const { return LockedUntil.IsValidIndex(Ability) ? FMath::Max(0.f, (float)(LockedUntil[Ability] - GameNow())) : 0.f; }
float AKPGameMode::OverheatLeft() const { return FMath::Max(0.f, (float)(OverheatUntil - GameNow())); }
float AKPGameMode::GetRestartTimeLeft() const { return bRunLost ? FMath::Max(0.f, (float)(RestartAt - RealNow())) : 0.f; }
float AKPGameMode::GetShotInterval() const { return FireInterval * GetRangedStats().Interval * (IsOverheated() ? 2.f : 1.f); }
float AKPGameMode::GetMeleeInterval() const { return MeleeInterval * GetMeleeStats().Interval; }

float AKPGameMode::GetRunTime() const
{
	if (!bStarted) return 0.f;
	if (FinalRunTime > 0.f) return FinalRunTime; // the run is over
	const double End = PauseStartedAt >= 0.0 ? PauseStartedAt : RealNow();
	return FMath::Max(0.f, (float)(End - RunStartedAt - PausedSeconds));
}

float AKPGameMode::GetAbilityCooldown(int32 Ability) const
{
	const float Cooldowns[] = { FireCooldown, MeleeCooldown, FirewallCooldown };
	return FMath::Max(0.f, Cooldowns[Ability]);
}

float AKPGameMode::GetAbilityReadyFraction(int32 Ability) const
{
	const float Intervals[] = { GetShotInterval(), GetMeleeInterval(), FirewallCooldownTime };
	return 1.f - FMath::Clamp(GetAbilityCooldown(Ability) / FMath::Max(0.01f, Intervals[Ability]), 0.f, 1.f);
}

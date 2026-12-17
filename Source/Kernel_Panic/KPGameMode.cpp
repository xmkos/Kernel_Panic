#include "KPGameMode.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "CoreGlobals.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformTime.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/App.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

// C++ shell of the game mode: queries, analytics files, console commands. The game logic is in BP_KPGameMode (see KPGameMode.h).

namespace
{
	// Run state that must survive the level load. Filled just before OpenLevel and only read when the URL has ?KPCarry=1,
	// so a fresh start, PIE restart or death restart never sees stale state.
	struct FKPCarry
	{
		bool bValid = false;
		int32 Wave = 0, Kills = 0, Kit = 0;
		float RunTime = 0.f, Health = 0.f;
		TArray<int32> Picks;
		FKPRunStats Stats;
	};
	FKPCarry GCarry;
	bool GKPGod = false; // dev only: "kp.God" toggles no damage to player and core, for testing the run flow
}

AKPGameMode::AKPGameMode()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostPhysics; // camera shake after the player moved
}

double AKPGameMode::RealNow() { return FPlatformTime::Seconds(); }
float AKPGameMode::RealDelta() { return FMath::Min((float)FApp::GetDeltaTime(), 0.1f); }
bool AKPGameMode::IsGod() { return GKPGod; }

void AKPGameMode::SetPlayerDefaults(APawn* PlayerPawn)
{
	Super::SetPlayerDefaults(PlayerPawn);
	if (ACharacter* Char = Cast<ACharacter>(PlayerPawn)) SetupHero(Char);
}

void AKPGameMode::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage)
{
	Super::InitGame(MapName, Options, ErrorMessage);
	bCarryPending = GCarry.bValid && UGameplayStatics::HasOption(Options, TEXT("KPCarry"));
	if (!bCarryPending) GCarry = FKPCarry();
}

void AKPGameMode::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (bStarted && !bRunLost && !bRunWon && !bTraveling) WriteRunStats(TEXT("quit")); // closed the game / stopped Play mid-run
	Super::EndPlay(EndPlayReason);
}

void AKPGameMode::StoreCarry()
{
	GCarry.bValid = true;
	GCarry.Wave = Wave; GCarry.Kills = Kills; GCarry.RunTime = GetRunTime(); GCarry.Health = PlayerHealth;
	GCarry.Picks = PickIdx; GCarry.Stats = Stats; GCarry.Kit = Kit;
	bTraveling = true;
}

void AKPGameMode::TakeCarry(int32& OutKit, float& OutHealth, float& OutRunTime)
{
	bCarryPending = false;
	Wave = GCarry.Wave; Kills = GCarry.Kills; Stats = GCarry.Stats; PickIdx = GCarry.Picks;
	OutKit = GCarry.Kit; OutHealth = GCarry.Health; OutRunTime = GCarry.RunTime;
	GCarry.bValid = false;
}

void AKPGameMode::ClearCarry() { GCarry = FKPCarry(); }

FString AKPGameMode::BestCard() const
{
	for (int32 U : PickIdx) if (UpgradeKind(U) <= EKPCardKind::Melee) return UpgradeName(U);
	return PickIdx.Num() ? UpgradeName(PickIdx[0]) : FString(TEXT("none"));
}

void AKPGameMode::InsertRecord(TArray<FKPRecord>& List, const FKPRecord& Run)
{
	List.Add(Run);
	List.StableSort([](const FKPRecord& A, const FKPRecord& B)
	{
		if (A.Wave != B.Wave) return A.Wave > B.Wave;
		if (A.bWon != B.bWon) return A.bWon;
		return A.bWon ? A.Seconds < B.Seconds : A.Seconds > B.Seconds;
	});
	if (List.Num() > NumRecords) List.SetNum(NumRecords);
}

float AKPGameMode::WeaponInterval() const { return FireInterval * (RangedWeapons.IsValidIndex(Weapon) ? RangedWeapons[Weapon].Interval : 1.f) * (IsOverheated() ? 2.f : 1.f); }
float AKPGameMode::MeleeIntervalNow() const { return MeleeInterval * (MeleeWeapons.IsValidIndex(MeleeWeapon) ? MeleeWeapons[MeleeWeapon].Interval : 1.f); }

bool AKPGameMode::ClockPassSwept(float Lo, float Hi, float Dir, float T0, float T1, int32 Pass, float X, float R)
{
	const float S = ClockPassStart(Pass), D = ClockPassSeconds(Lo, Hi);
	if (T1 < S || T0 > S + D) return false; // this pass was not moving during the tick
	const float C0 = ClockFrontX(Lo, Hi, Dir, FMath::Clamp(T0 - S, 0.f, D)), C1 = ClockFrontX(Lo, Hi, Dir, FMath::Clamp(T1 - S, 0.f, D));
	return X >= FMath::Min(C0, C1) - 30.f - R && X <= FMath::Max(C0, C1) + 30.f + R; // front is 60 cm thick; the actor is a disc of radius R
}

bool AKPGameMode::IsRunPaused() const
{
	// The upgrade freeze also pauses the game, but it is not the pause menu.
	return UGameplayStatics::IsGamePaused(this) && !bChoosingUpgrade;
}

float AKPGameMode::GetAbilityCooldown(int32 Ability) const
{
	return FMath::Max(0.f, Ability == 0 ? FireCooldown : Ability == 1 ? MeleeCooldown : Ability == 2 ? FirewallCooldown : 0.f);
}

float AKPGameMode::GetAbilityReadyFraction(int32 Ability) const
{
	const float Interval = Ability == 0 ? WeaponInterval() : Ability == 1 ? MeleeIntervalNow() : Ability == 2 ? FirewallCooldownTime : 0.f;
	return Interval > 0.f ? 1.f - FMath::Clamp(GetAbilityCooldown(Ability) / Interval, 0.f, 1.f) : 0.f;
}

float AKPGameMode::GetRunTime() const
{
	if (!bStarted) return 0.f;
	if (bRunLost || bRunWon) return FinalRunTime;
	const double End = PauseStartedAt >= 0.0 ? PauseStartedAt : FPlatformTime::Seconds();
	return FMath::Max(0.f, (float)(End - RunStartedAt - PausedSeconds));
}

float AKPGameMode::GetRestartTimeLeft() const
{
	return bRunLost ? FMath::Max(0.f, (float)(RestartAt - FPlatformTime::Seconds())) : 0.f;
}

float AKPGameMode::OverheatLeft() const
{
	return GetWorld() ? FMath::Max(0.f, (float)(OverheatUntil - GetWorld()->GetTimeSeconds())) : 0.f;
}

bool AKPGameMode::IsLocked(int32 Ability) const
{
	return LockedUntil.IsValidIndex(Ability) && GetWorld() && GetWorld()->GetTimeSeconds() < LockedUntil[Ability];
}

float AKPGameMode::LockTimeLeft(int32 Ability) const
{
	return IsLocked(Ability) ? (float)(LockedUntil[Ability] - GetWorld()->GetTimeSeconds()) : 0.f;
}

bool AKPGameMode::IsFirewallUp() const
{
	return GetWorld() && GetWorld()->GetTimeSeconds() < FirewallUntil;
}

// Dev console commands. Open the console in Play with the ~ key (or use the editor's Cmd box during Play).
// The editor Cmd box passes the editor world, so fall back to the running game / PIE world.
static AKPGameMode* FindRunningGameMode(UWorld* World)
{
	if (AKPGameMode* GM = World ? World->GetAuthGameMode<AKPGameMode>() : nullptr) return GM;
	for (const FWorldContext& Ctx : GEngine->GetWorldContexts())
		if ((Ctx.WorldType == EWorldType::PIE || Ctx.WorldType == EWorldType::Game) && Ctx.World())
			if (AKPGameMode* GM = Ctx.World()->GetAuthGameMode<AKPGameMode>()) return GM;
	return nullptr;
}
static FAutoConsoleCommandWithWorldAndArgs GKPWaveCmd(
	TEXT("kp.Wave"), TEXT("Jump to a wave now, e.g. kp.Wave 8 (4 = Corrupted File, 8 = Ransomware, 12 = Rootkit + final). Stays on this map."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		AKPGameMode* GM = FindRunningGameMode(World);
		if (GM && Args.Num() > 0) GM->DebugJumpToWave(FCString::Atoi(*Args[0]));
	}));
static FAutoConsoleCommandWithWorldAndArgs GKPHazardCmd(
	TEXT("kp.Hazard"), TEXT("Start a random hazard event now (Power Surge, Overheat or Clock Edge, whichever the map supports)."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
	{
		if (AKPGameMode* GM = FindRunningGameMode(World)) GM->DebugHazard();
	}));
static FAutoConsoleCommandWithWorldAndArgs GKPKillAllCmd(
	TEXT("kp.KillAll"), TEXT("Kill every enemy (counts as kills, so the upgrade cards appear)."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
	{
		if (AKPGameMode* GM = FindRunningGameMode(World)) GM->DebugKillAll();
	}));

static FAutoConsoleCommand GKPGodCmd(TEXT("kp.God"), TEXT("Toggle: player and core take no damage."),
	FConsoleCommandDelegate::CreateLambda([]() { GKPGod = !GKPGod; if (AKPGameMode* GM = FindRunningGameMode(nullptr)) GM->MarkSynthetic(); }));
static FAutoConsoleCommandWithWorldAndArgs GKPPickCmd(
	TEXT("kp.Pick"), TEXT("Pick the first upgrade card (same as key 1). kp.Pick N forces card index N (0..24; 9 Scatter, 15 Arc Thrower, 16 Sledge Interrupt)."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		AKPGameMode* GM = FindRunningGameMode(World);
		if (!GM) return;
		const int32 N = Args.Num() > 0 ? FCString::Atoi(*Args[0]) : -1;
		if (N >= 0 && N < GM->NumUpgrades() && GM->UpgradeOffer.Num() > 0) GM->UpgradeOffer[0] = N;
		GM->MarkSynthetic();
		GM->ChooseUpgrade(0);
	}));

void AKPGameMode::DebugJumpToWave(int32 NewWave)
{
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (bRunLost || bRunWon || NewWave < 1 || !PC || !PC->GetPawn()) return;
	if (!bStarted) StartRun();
	Stats.bSynthetic = true;
	if (bChoosingUpgrade) { bChoosingUpgrade = false; UGameplayStatics::SetGamePaused(this, false); }
	// Remove current enemies without kill credit or upgrade cards.
	for (TActorIterator<AKPEnemy> It(GetWorld()); It; ++It) It->Destroy();
	Alive = 0;
	Boss.Reset();
	for (double& T : LockedUntil) T = 0.0;
	Wave = NewWave - 1;
	StartNextWave(PC->GetPawn());
}

void AKPGameMode::DebugHazard()
{
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (bStarted && !bRunLost && !bRunWon && PC && PC->GetPawn()) { Stats.bSynthetic = true; StartHazard(PC); }
}

void AKPGameMode::DebugKillAll()
{
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	Stats.bSynthetic = true;
	TArray<AKPEnemy*> Targets;
	for (TActorIterator<AKPEnemy> It(GetWorld()); It; ++It)
		if (!It->IsDead() && It->Type != EKPEnemyType::Boss) Targets.Add(*It); // boss last: it splits into rushers
	for (TActorIterator<AKPEnemy> It(GetWorld()); It; ++It)
		if (!It->IsDead() && It->Type == EKPEnemyType::Boss) Targets.Add(*It);
	for (AKPEnemy* E : Targets)
		if (IsValid(E) && !E->IsDead()) DealEnemyDamage(E, 100000.f, PC, PC ? PC->GetPawn() : nullptr);
	// The Corrupted File's split rushers (and the Rootkit's children) spawn separately: clear them too.
	for (TActorIterator<AKPEnemy> It(GetWorld()); It; ++It)
		if (!It->IsDead()) DealEnemyDamage(*It, 100000.f, PC, PC ? PC->GetPawn() : nullptr);
}

void AKPGameMode::StatAdd(EKPStat Which, int32 N)
{
	int32* Counters[] = { &Stats.ShotsFired, &Stats.ShotHits, &Stats.AssistedShots, &Stats.MeleeSwings, &Stats.MeleeHits, &Stats.MeleeSwingsHit,
		&Stats.FirewallUses, &Stats.SurgeUses, &Stats.HeatEvents, &Stats.ClockEvents, &Stats.AbilityLocks }; // EKPStat order
	static_assert(UE_ARRAY_COUNT(Counters) == (int32)EKPStat::AbilityLocks + 1, "Counters must match EKPStat");
	*Counters[(int32)Which] += N;
}

void AKPGameMode::StatWaveStart() { Stats.WaveStartedAt = FPlatformTime::Seconds(); }
void AKPGameMode::StatWaveEnd() { Stats.WaveSeconds.Add((float)(FPlatformTime::Seconds() - Stats.WaveStartedAt)); }

void AKPGameMode::StatOffer()
{
	auto Name = [this](int32 i) { return UpgradeOffer.IsValidIndex(i) ? UpgradeName(UpgradeOffer[i]) : FString(); };
	Stats.Offers.Add(FString::Printf(TEXT("%d:%s|%s|%s"), Wave, *Name(0), *Name(1), *Name(2)));
}

void AKPGameMode::StatPick(int32 Card) { Stats.Picks.Add(FString::Printf(TEXT("%d:%s"), Wave, *UpgradeName(Card))); }

void AKPGameMode::WriteRunStats(const FString& Result)
{
	// One JSON object per line in Saved/Analytics/runs.jsonl. Summarize with Tools/Analytics/summarize.py.
	if (Stats.bWritten || GIsAutomationTesting) return; // automation tests must not pollute the player's data
	Stats.bWritten = true;
	static const TCHAR* DealtNames[] = { TEXT("ranged"), TEXT("melee"), TEXT("chain"), TEXT("firewall"), TEXT("hazard"), TEXT("other") };
	static_assert(UE_ARRAY_COUNT(DealtNames) == (int32)EKPDealt::Count, "DealtNames must match EKPDealt");
	static const TCHAR* SrcNames[] = { TEXT("rusher"), TEXT("ranged"), TEXT("tank"), TEXT("boss"), TEXT("ransomware"), TEXT("rootkit"), TEXT("bolt"), TEXT("firewall"), TEXT("surge"), TEXT("heat"), TEXT("other"), TEXT("clock") };
	static_assert(UE_ARRAY_COUNT(SrcNames) == (int32)EKPDmgSrc::Count, "SrcNames must match EKPDmgSrc");
	auto Num = [](float V) { return FString::SanitizeFloat(FMath::RoundToFloat(V * 10.f) / 10.f); };
	auto Map = [&](const float* Values)
	{
		TArray<FString> Parts;
		for (int32 i = 0; i < (int32)EKPDmgSrc::Count; ++i) Parts.Add(FString::Printf(TEXT("\"%s\":%s"), SrcNames[i], *Num(Values[i])));
		return TEXT("{") + FString::Join(Parts, TEXT(",")) + TEXT("}");
	};
	auto StrList = [](const TArray<FString>& L)
	{
		TArray<FString> Q;
		for (const FString& X : L) Q.Add(TEXT("\"") + X.Replace(TEXT("\""), TEXT("'")) + TEXT("\""));
		return TEXT("[") + FString::Join(Q, TEXT(",")) + TEXT("]");
	};
	TArray<FString> Dealt;
	for (int32 i = 0; i < (int32)EKPDealt::Count; ++i) Dealt.Add(FString::Printf(TEXT("\"%s\":%s"), DealtNames[i], *Num(Stats.DamageDealt[i])));
	TArray<FString> Waves;
	for (float Sec : Stats.WaveSeconds) Waves.Add(Num(Sec));
	TArray<FString> KillParts;
	for (int32 i = 0; i < 6; ++i) KillParts.Add(FString::Printf(TEXT("\"%s\":%d"), SrcNames[i], Stats.KillsByType[i]));

	const FString Line = FString::Printf(
		TEXT("{\"time\":\"%s\",\"result\":\"%s\",\"wave\":%d,\"run_seconds\":%s,\"kills\":%d,\"kills_by_type\":{%s},")
		TEXT("\"damage_taken\":%s,\"core_damage\":%s,\"hp_left\":%s,\"core_left\":%s,")
		TEXT("\"shots\":%d,\"shot_hits\":%d,\"assisted_hits\":%d,\"aim_assist\":%s,\"melee_swings\":%d,\"melee_hits\":%d,")
		TEXT("\"firewall_uses\":%d,\"surge_uses\":%d,\"heat_events\":%d,\"clock_events\":%d,\"ability_locks\":%d,\"wave_seconds\":[%s],\"offers\":%s,\"picks\":%s,\"kit\":\"%s\",\"ranged\":\"%s\",\"melee\":\"%s\",")
		TEXT("\"melee_swings_hit\":%d,\"damage_dealt\":{%s},\"death_wave_time\":%s,\"enemies_alive\":%d,\"slot_filled_wave\":%d%s}\n"),
		*FDateTime::Now().ToIso8601(), *Result, Wave, *Num(FinalRunTime > 0.f ? FinalRunTime : GetRunTime()), Kills, *FString::Join(KillParts, TEXT(",")),
		*Map(Stats.DamageTaken), *Map(Stats.CoreDamage), *Num(FMath::Max(0.f, PlayerHealth)), *Num(FMath::Max(0.f, CoreHealth)),
		Stats.ShotsFired, Stats.ShotHits, Stats.AssistedShots, *Num(AimAssist), Stats.MeleeSwings, Stats.MeleeHits,
		Stats.FirewallUses, Stats.SurgeUses, Stats.HeatEvents, Stats.ClockEvents, Stats.AbilityLocks, *FString::Join(Waves, TEXT(",")), *StrList(Stats.Offers), *StrList(Stats.Picks),
		Kit == 1 ? TEXT("close") : TEXT("ranged"), *WeaponName(), *MeleeWeaponName(),
		Stats.MeleeSwingsHit, *FString::Join(Dealt, TEXT(",")), *Num((float)(FPlatformTime::Seconds() - Stats.WaveStartedAt)), Alive, Stats.SlotFilledWave, Stats.bSynthetic ? TEXT(",\"synthetic\":true") : TEXT(""));
	const FString Path = FPaths::ProjectSavedDir() / TEXT("Analytics/runs.jsonl");
	FFileHelper::SaveStringToFile(Line, *Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM, &IFileManager::Get(), FILEWRITE_Append);
}

// Best runs live in Saved/Analytics/records.json: {"runs":[ {"wave":..,"kills":..,"seconds":..,"won":..}, ... ]}, one run per line, best first. Plain text so it can be read and hand-edited.
namespace
{
	FString RecordsPath() { return FPaths::ProjectSavedDir() / TEXT("Analytics/records.json"); }
	TArray<FKPRecord> LoadRecords()
	{
		TArray<FKPRecord> List;
		FString Text;
		TArray<FString> Runs;
		if (FFileHelper::LoadFileToString(Text, *RecordsPath())) Text.ParseIntoArray(Runs, TEXT("}"));
		for (const FString& Run : Runs)
		{
			if (!Run.Contains(TEXT("\"wave\":"))) continue; // the closing "]" piece
			auto Field = [&Run](const TCHAR* Key) { const int32 At = Run.Find(Key); return At == INDEX_NONE ? 0.0 : FCString::Atod(*Run.Mid(At + FCString::Strlen(Key))); };
			FKPRecord R;
			R.Wave = (int32)Field(TEXT("\"wave\":"));
			R.Kills = (int32)Field(TEXT("\"kills\":"));
			R.Seconds = (float)Field(TEXT("\"seconds\":"));
			R.bWon = Run.Contains(TEXT("\"won\":true"));
			List.Add(R);
		}
		return List;
	}
}

void AKPGameMode::SaveRecord(bool bWon)
{
	if (Stats.bSynthetic || GIsAutomationTesting) return; // debug-touched runs and automation tests never enter the records
	TArray<FKPRecord> List = LoadRecords();
	int32 BestWave = 0, BestKills = 0;
	float BestWin = 0.f; // 0 = no win stored yet
	for (const FKPRecord& R : List)
	{
		BestWave = FMath::Max(BestWave, R.Wave);
		BestKills = FMath::Max(BestKills, R.Kills);
		if (R.bWon && (BestWin <= 0.f || R.Seconds < BestWin)) BestWin = R.Seconds;
	}
	bNewRecWave = Wave > BestWave;
	bNewRecKills = Kills > BestKills;
	bNewRecTime = bWon && (BestWin <= 0.f || FinalRunTime < BestWin);
	FKPRecord Run;
	Run.Wave = Wave; Run.Kills = Kills; Run.Seconds = FinalRunTime; Run.bWon = bWon;
	InsertRecord(List, Run);
	TArray<FString> Lines;
	for (const FKPRecord& R : List)
		Lines.Add(FString::Printf(TEXT("{\"wave\":%d,\"kills\":%d,\"seconds\":%.1f,\"won\":%s}"), R.Wave, R.Kills, R.Seconds, R.bWon ? TEXT("true") : TEXT("false")));
	FFileHelper::SaveStringToFile(TEXT("{\"runs\":[\n") + FString::Join(Lines, TEXT(",\n")) + TEXT("\n]}\n"), *RecordsPath(), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
}

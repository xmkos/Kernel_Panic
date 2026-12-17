// Console commands for testing. Open the console during play with the ~ key.
// A run that used one of them is marked "synthetic" in the statistics.

#include "KPGameMode.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"

bool AKPGameMode::bGodMode = false;

namespace
{
	// The command box of the editor gives us the editor world, so look for the running game too.
	AKPGameMode* FindGameMode(UWorld* World)
	{
		if (AKPGameMode* GameMode = World ? World->GetAuthGameMode<AKPGameMode>() : nullptr) return GameMode;
		for (const FWorldContext& Context : GEngine->GetWorldContexts())
		{
			const bool bRunningGame = Context.WorldType == EWorldType::PIE || Context.WorldType == EWorldType::Game;
			AKPGameMode* GameMode = bRunningGame && Context.World() ? Context.World()->GetAuthGameMode<AKPGameMode>() : nullptr;
			if (GameMode) return GameMode;
		}
		return nullptr;
	}

	FAutoConsoleCommandWithWorldAndArgs WaveCommand(TEXT("kp.Wave"), TEXT("Jump to a wave, for example: kp.Wave 8. Bosses are 4, 8 and 12. The map does not change."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			AKPGameMode* GameMode = FindGameMode(World);
			if (GameMode && Args.Num() > 0) GameMode->DebugJumpToWave(FCString::Atoi(*Args[0]));
		}));

	FAutoConsoleCommandWithWorldAndArgs HazardCommand(TEXT("kp.Hazard"), TEXT("Start the hazard of this map now."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (AKPGameMode* GameMode = FindGameMode(World)) GameMode->DebugHazard();
		}));

	FAutoConsoleCommandWithWorldAndArgs KillAllCommand(TEXT("kp.KillAll"), TEXT("Kill every enemy. The upgrade cards appear as usual."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (AKPGameMode* GameMode = FindGameMode(World)) GameMode->DebugKillAll();
		}));

	FAutoConsoleCommandWithWorldAndArgs StrainCommand(TEXT("kp.Strain"), TEXT("Change the virus strain of this run, for example: kp.Strain 1. The numbers are the rows of the Strains table, 0 = none."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			AKPGameMode* GameMode = FindGameMode(World);
			const int32 Row = Args.Num() > 0 ? FCString::Atoi(*Args[0]) : 0;
			if (!GameMode || !GameMode->Strains.IsValidIndex(Row)) return;
			GameMode->Strain = Row;
			GameMode->Stats.bSynthetic = true;
		}));

	FAutoConsoleCommandWithWorldAndArgs GodCommand(TEXT("kp.God"), TEXT("On / off: the player and the core take no damage."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			AKPGameMode::bGodMode = !AKPGameMode::bGodMode;
			if (AKPGameMode* GameMode = FindGameMode(World)) GameMode->Stats.bSynthetic = true;
		}));

	FAutoConsoleCommandWithWorldAndArgs PickCommand(TEXT("kp.Pick"), TEXT("Take the first card. kp.Pick 9 takes card number 9 of the Cards table instead."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			AKPGameMode* GameMode = FindGameMode(World);
			if (!GameMode || GameMode->UpgradeOffer.Num() == 0) return;
			const int32 Card = Args.Num() > 0 ? FCString::Atoi(*Args[0]) : GameMode->UpgradeOffer[0];
			if (Card >= 0 && Card < GameMode->NumUpgrades()) GameMode->UpgradeOffer[0] = Card;
			GameMode->Stats.bSynthetic = true;
			GameMode->ChooseUpgrade(0);
		}));
}

void AKPGameMode::DebugJumpToWave(int32 NewWave)
{
	if (bRunLost || bRunWon || NewWave < 1 || !GetHero()) return;
	if (!bStarted) StartRun();
	Stats.bSynthetic = true;
	if (bChoosingUpgrade)
	{
		bChoosingUpgrade = false;
		UGameplayStatics::SetGamePaused(this, false);
	}

	// The enemies of the old wave just vanish: no kills, no cards.
	for (TActorIterator<AKPEnemy> It(GetWorld()); It; ++It) It->Destroy();
	EnemiesAlive = 0;
	Boss.Reset();
	UnlockAllAbilities();
	Wave = NewWave - 1;
	StartNextWave();
}

void AKPGameMode::DebugHazard()
{
	if (!IsFighting()) return;
	Stats.bSynthetic = true;
	StartHazard();
}

void AKPGameMode::DebugKillAll()
{
	Stats.bSynthetic = true;
	APlayerController* Player = GetPlayer();
	for (int32 Round = 0; Round < 2; ++Round) // the second round takes the rushers that a dying boss leaves behind
	{
		TArray<AKPEnemy*> Targets;
		for (TActorIterator<AKPEnemy> It(GetWorld()); It; ++It) Targets.Add(*It);
		Targets.Sort([](const AKPEnemy& A, const AKPEnemy& B) { return !A.IsBossType() && B.IsBossType(); }); // bosses last
		for (AKPEnemy* Enemy : Targets)
		{
			if (IsEnemyAlive(Enemy)) DealEnemyDamage(Enemy, 100000.f, Player, GetHero());
		}
	}
}

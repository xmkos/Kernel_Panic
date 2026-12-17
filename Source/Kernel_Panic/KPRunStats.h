#pragma once

#include "CoreMinimal.h"
#include "KPTypes.h"

// What happened in one run. Written as one JSON line to Saved/Analytics/runs.jsonl, to check the balance.
struct FKPRunStats
{
	float DamageDealt[(int32)EKPDealt::Count] = {}; // health really removed, without overkill
	float DamageTaken[(int32)EKPDmgSrc::Count] = {};
	float CoreDamage[(int32)EKPDmgSrc::Count] = {};
	int32 KillsByType[(int32)EKPEnemyType::Rootkit + 1] = {};
	int32 Counters[(int32)EKPStat::Count] = {};

	TArray<FString> Offers;    // "wave:card|card|card"
	TArray<FString> Picks;     // "wave:card"
	TArray<float> WaveSeconds; // time to clear each wave
	double WaveStartedAt = 0.0;
	int32 SlotFilledWave = 0;  // wave in which the empty weapon slot got its first weapon, 0 = never

	bool bSynthetic = false;   // a test command touched this run
	bool bWritten = false;

	int32 Get(EKPStat Which) const { return Counters[(int32)Which]; }
};

// One line of the best-runs list, Saved/Analytics/records.json.
struct FKPRecord
{
	int32 Wave = 0;
	int32 Kills = 0;
	float Seconds = 0.f;
	bool bWon = false;
};

inline constexpr int32 KPMaxRecords = 5;

// Statistics of the game mode: one JSON line per run, and the list of the best runs.
// Both are plain text files in Saved/Analytics.

#include "KPGameMode.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

namespace
{
	const TCHAR* const DealtNames[] = { TEXT("ranged"), TEXT("melee"), TEXT("chain"), TEXT("firewall"), TEXT("hazard"), TEXT("other") };
	static_assert(UE_ARRAY_COUNT(DealtNames) == (int32)EKPDealt::Count, "DealtNames must match EKPDealt");

	const TCHAR* const SourceNames[] = { TEXT("rusher"), TEXT("ranged"), TEXT("tank"), TEXT("boss"), TEXT("ransomware"), TEXT("rootkit"), TEXT("bolt"), TEXT("firewall"), TEXT("surge"), TEXT("heat"), TEXT("other"), TEXT("clock") };
	static_assert(UE_ARRAY_COUNT(SourceNames) == (int32)EKPDmgSrc::Count, "SourceNames must match EKPDmgSrc");

	const TCHAR* const CounterNames[] = { TEXT("shots"), TEXT("shot_hits"), TEXT("assisted_hits"), TEXT("melee_swings"), TEXT("melee_hits"), TEXT("melee_swings_hit"), TEXT("firewall_uses"), TEXT("surge_uses"), TEXT("heat_events"), TEXT("clock_events"), TEXT("ability_locks") };
	static_assert(UE_ARRAY_COUNT(CounterNames) == (int32)EKPStat::Count, "CounterNames must match EKPStat");

	FString RunsFile() { return FPaths::ProjectSavedDir() / TEXT("Analytics/runs.jsonl"); }
	FString RecordsFile() { return FPaths::ProjectSavedDir() / TEXT("Analytics/records.json"); }

	// Small JSON writers. One decimal is enough for all numbers.
	FString Number(double Value) { return FString::Printf(TEXT("%.1f"), Value); }
	FString Quoted(const FString& Text) { return TEXT("\"") + Text.Replace(TEXT("\""), TEXT("'")) + TEXT("\""); }
	FString Field(const TCHAR* Name, const FString& Value) { return Quoted(Name) + TEXT(":") + Value; }

	template <typename T>
	FString NumberMap(const TCHAR* const* Names, const T* Values, int32 Count)
	{
		TArray<FString> Parts;
		for (int32 i = 0; i < Count; ++i) Parts.Add(Field(Names[i], Number(Values[i])));
		return TEXT("{") + FString::Join(Parts, TEXT(",")) + TEXT("}");
	}

	FString TextList(const TArray<FString>& Values)
	{
		TArray<FString> Parts;
		for (const FString& Value : Values) Parts.Add(Quoted(Value));
		return TEXT("[") + FString::Join(Parts, TEXT(",")) + TEXT("]");
	}

	double ReadNumber(const FString& Line, const TCHAR* Name)
	{
		const FString Key = Quoted(Name) + TEXT(":");
		const int32 At = Line.Find(Key);
		return At == INDEX_NONE ? 0.0 : FCString::Atod(*Line.Mid(At + Key.Len()));
	}

	// One record per line, best run first.
	TArray<FKPRecord> LoadRecords()
	{
		TArray<FString> Lines;
		FFileHelper::LoadFileToStringArray(Lines, *RecordsFile());
		TArray<FKPRecord> Records;
		for (const FString& Line : Lines)
		{
			if (!Line.Contains(TEXT("\"wave\":"))) continue;
			FKPRecord Record;
			Record.Wave = (int32)ReadNumber(Line, TEXT("wave"));
			Record.Kills = (int32)ReadNumber(Line, TEXT("kills"));
			Record.Seconds = (float)ReadNumber(Line, TEXT("seconds"));
			Record.bWon = Line.Contains(TEXT("\"won\":true"));
			Records.Add(Record);
		}
		return Records;
	}
}

// ---------------------------------------------------------------- counting

void AKPGameMode::RecordStat(EKPStat Which, int32 Amount)
{
	Stats.Counters[(int32)Which] += Amount;
}

void AKPGameMode::RecordWaveEnd()
{
	Stats.WaveSeconds.Add((float)(RealNow() - Stats.WaveStartedAt));
	Stats.WaveStartedAt = 0.0; // between two waves
}

void AKPGameMode::RecordCard(int32 CardIndex)
{
	Stats.Picks.Add(FString::Printf(TEXT("%d:%s"), Wave, *UpgradeName(CardIndex)));
}

// ---------------------------------------------------------------- saving

void AKPGameMode::SaveRunResult(const FString& Result, bool bWon)
{
	FinalRunTime = GetRunTime();
	WriteRunLine(Result);
	SaveRecord(bWon);
}

void AKPGameMode::WriteRunLine(const FString& Result)
{
	if (Stats.bWritten || GIsAutomationTesting) return; // tests must not mix with real runs
	Stats.bWritten = true;

	TArray<FString> Waves;
	for (const float Seconds : Stats.WaveSeconds) Waves.Add(Number(Seconds));

	TArray<FString> Fields;
	Fields.Add(Field(TEXT("time"), Quoted(FDateTime::Now().ToIso8601())));
	Fields.Add(Field(TEXT("result"), Quoted(Result)));
	Fields.Add(Field(TEXT("wave"), FString::FromInt(Wave)));
	Fields.Add(Field(TEXT("run_seconds"), Number(FinalRunTime > 0.f ? FinalRunTime : GetRunTime())));
	Fields.Add(Field(TEXT("kills"), FString::FromInt(Kills)));
	Fields.Add(Field(TEXT("kills_by_type"), NumberMap(SourceNames, Stats.KillsByType, UE_ARRAY_COUNT(Stats.KillsByType))));
	Fields.Add(Field(TEXT("damage_taken"), NumberMap(SourceNames, Stats.DamageTaken, UE_ARRAY_COUNT(Stats.DamageTaken))));
	Fields.Add(Field(TEXT("core_damage"), NumberMap(SourceNames, Stats.CoreDamage, UE_ARRAY_COUNT(Stats.CoreDamage))));
	Fields.Add(Field(TEXT("damage_dealt"), NumberMap(DealtNames, Stats.DamageDealt, UE_ARRAY_COUNT(Stats.DamageDealt))));
	Fields.Add(Field(TEXT("hp_left"), Number(FMath::Max(0.f, PlayerHealth))));
	Fields.Add(Field(TEXT("core_left"), Number(FMath::Max(0.f, CoreHealth))));
	for (int32 i = 0; i < (int32)EKPStat::Count; ++i) Fields.Add(Field(CounterNames[i], FString::FromInt(Stats.Counters[i])));
	Fields.Add(Field(TEXT("aim_assist"), Number(AimAssist)));
	Fields.Add(Field(TEXT("wave_seconds"), TEXT("[") + FString::Join(Waves, TEXT(",")) + TEXT("]")));
	Fields.Add(Field(TEXT("death_wave_time"), Number(Stats.WaveStartedAt > 0.0 ? (PauseStartedAt >= 0.0 ? PauseStartedAt : RealNow()) - Stats.WaveStartedAt : 0.0)));
	Fields.Add(Field(TEXT("enemies_alive"), FString::FromInt(EnemiesAlive)));
	Fields.Add(Field(TEXT("offers"), TextList(Stats.Offers)));
	Fields.Add(Field(TEXT("picks"), TextList(Stats.Picks)));
	Fields.Add(Field(TEXT("kit"), Quoted(Kit == 1 ? TEXT("close") : TEXT("ranged"))));
	Fields.Add(Field(TEXT("strain"), Quoted(GetStrain().Name)));
	Fields.Add(Field(TEXT("ranged"), Quoted(GetWeaponName())));
	Fields.Add(Field(TEXT("melee"), Quoted(GetMeleeWeaponName())));
	Fields.Add(Field(TEXT("slot_filled_wave"), FString::FromInt(Stats.SlotFilledWave)));
	if (Stats.bSynthetic) Fields.Add(Field(TEXT("synthetic"), TEXT("true")));

	const FString Line = TEXT("{") + FString::Join(Fields, TEXT(",")) + TEXT("}\n");
	FFileHelper::SaveStringToFile(Line, *RunsFile(), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM, &IFileManager::Get(), FILEWRITE_Append);
}

void AKPGameMode::SaveRecord(bool bWon)
{
	if (Stats.bSynthetic || GIsAutomationTesting) return; // runs with test commands are not records

	TArray<FKPRecord> Records = LoadRecords();
	int32 BestWave = 0, BestKills = 0;
	float FastestWin = TNumericLimits<float>::Max();
	for (const FKPRecord& Record : Records)
	{
		BestWave = FMath::Max(BestWave, Record.Wave);
		BestKills = FMath::Max(BestKills, Record.Kills);
		if (Record.bWon) FastestWin = FMath::Min(FastestWin, Record.Seconds);
	}
	bNewRecordWave = Wave > BestWave;
	bNewRecordKills = Kills > BestKills;
	bNewRecordTime = bWon && FinalRunTime < FastestWin;

	InsertRecord(Records, { Wave, Kills, FinalRunTime, bWon });
	TArray<FString> Lines;
	for (const FKPRecord& Record : Records)
	{
		Lines.Add(FString::Printf(TEXT("{\"wave\":%d,\"kills\":%d,\"seconds\":%.1f,\"won\":%s}"), Record.Wave, Record.Kills, Record.Seconds, Record.bWon ? TEXT("true") : TEXT("false")));
	}
	const FString Text = TEXT("{\"runs\":[\n") + FString::Join(Lines, TEXT(",\n")) + TEXT("\n]}\n");
	FFileHelper::SaveStringToFile(Text, *RecordsFile(), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
}

// More waves first. With the same waves, a win beats a loss. Then the faster win, or the longer fight.
void AKPGameMode::InsertRecord(TArray<FKPRecord>& Records, const FKPRecord& Run)
{
	Records.Add(Run);
	Records.StableSort([](const FKPRecord& A, const FKPRecord& B)
	{
		if (A.Wave != B.Wave) return A.Wave > B.Wave;
		if (A.bWon != B.bWon) return A.bWon;
		return A.bWon ? A.Seconds < B.Seconds : A.Seconds > B.Seconds;
	});
	if (Records.Num() > KPMaxRecords) Records.SetNum(KPMaxRecords);
}

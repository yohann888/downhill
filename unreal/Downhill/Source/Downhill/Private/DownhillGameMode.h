#pragma once

#include "CoreMinimal.h"
#include "DownhillSim.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/SaveGame.h"
#include "DownhillGameMode.generated.h"

class ADownhillTrack;

UCLASS()
class UDownhillRaceSave : public USaveGame
{
    GENERATED_BODY()
public:
    UPROPERTY(SaveGame)
    double BestTime = 0;
    UPROPERTY(SaveGame)
    TArray<double> BestSplits;
};

enum class EDownhillRace { Ready, Riding, Crashed, Paused, Finished };

UCLASS()
class ADownhillGameMode : public AGameModeBase
{
    GENERATED_BODY()

public:
    ADownhillGameMode();
    virtual void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) override;
    virtual void StartPlay() override;

    ADownhillTrack* GetTrack() const { return Track.Get(); }
    EDownhillRace GetRaceState() const { return State; }
    double GetTime() const { return Time + Penalty; }
    double GetSplitDelta() const { return SplitDelta; }
    bool ShowSplitDelta() const { return SplitExpires > Time; }
    int32 GetCheckpoint() const { return Checkpoint; }

    void StartRace(DownhillSim::Bike& Bike);
    void Respawn(DownhillSim::Bike& Bike, bool Manual);
    void TogglePause();
    bool AdvanceRace(DownhillSim::Bike& Bike);

private:
    void RetryBestSave();

    UPROPERTY()
    TObjectPtr<ADownhillTrack> Track;
    UPROPERTY()
    TObjectPtr<UDownhillRaceSave> Best;
    EDownhillRace State = EDownhillRace::Ready;
    TArray<double> Splits;
    double Time = 0, Penalty = 0, CrashTimer = 0, SplitDelta = 0, SplitExpires = 0;
    int32 Checkpoint = 0;
    bool BestSavePending = false;
};

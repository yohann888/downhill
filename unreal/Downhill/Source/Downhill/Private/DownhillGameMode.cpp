#include "DownhillGameMode.h"

#include "DownhillHUD.h"
#include "DownhillPawn.h"
#include "DownhillTrack.h"
#include "Engine/DirectionalLight.h"
#include "Engine/World.h"
#include "GameFramework/PlayerStart.h"
#include "Kismet/GameplayStatics.h"

namespace
{
constexpr double CrashPenalty=3, RespawnDelay=1.6;
constexpr TCHAR SaveSlot[]=TEXT("DownhillNativeCourseV1");
}

ADownhillGameMode::ADownhillGameMode()
{
    DefaultPawnClass=ADownhillPawn::StaticClass();
    HUDClass=ADownhillHUD::StaticClass();
}

void ADownhillGameMode::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage)
{
    Super::InitGame(MapName,Options,ErrorMessage);
    auto* World=GetWorld();
    World->SpawnActor<APlayerStart>(FVector(0,0,200),FRotator::ZeroRotator);
    Track=World->SpawnActor<ADownhillTrack>();
    World->SpawnActor<ADirectionalLight>(FVector::ZeroVector,FRotator(-42,-25,0));
    World->SpawnActor<ADirectionalLight>(FVector::ZeroVector,FRotator(-33,150,0));
}

void ADownhillGameMode::StartPlay()
{
    Super::StartPlay();
    Best=Cast<UDownhillRaceSave>(UGameplayStatics::LoadGameFromSlot(SaveSlot,0));
    if (Best)
    {
        std::vector<double> Times;
        for (const double Split : Best->BestSplits) Times.push_back(Split);
        if (!Track || !FMath::IsFinite(Best->BestTime) || Best->BestTime<=0 ||
            !DownhillSim::validSplits(Times,Track->GetTerrain().checkpoints().size())) Best=nullptr;
    }
}

void ADownhillGameMode::StartRace(DownhillSim::Bike& Bike)
{
    RetryBestSave();
    Time=Penalty=CrashTimer=SplitExpires=0;
    Checkpoint=0;
    Splits.Reset();
    Bike=DownhillSim::Bike{};
    Track->ResetCourse();
    Respawn(Bike,false);
}

void ADownhillGameMode::RetryBestSave()
{
    if (BestSavePending)
        BestSavePending=!UGameplayStatics::SaveGameToSlot(Best,SaveSlot,0);
}

void ADownhillGameMode::Respawn(DownhillSim::Bike& Bike, bool Manual)
{
    const auto& Terrain=Track->GetTerrain();
    const auto Pose=Checkpoint ? Terrain.checkpoints()[Checkpoint-1] :
        DownhillSim::Checkpoint{Terrain.centerX(DownhillSim::StartZ),DownhillSim::StartZ,Terrain.headingAt(DownhillSim::StartZ)};
    const double Energy=Bike.doubleJumpTime;
    Bike=DownhillSim::createBike(Terrain,Pose.x,Pose.z,Pose.heading);
    Bike.doubleJumpTime=Energy;
    Bike.v=Checkpoint ? 5 : 0;
    if (Manual) Penalty+=CrashPenalty;
    State=EDownhillRace::Riding;
}

void ADownhillGameMode::TogglePause()
{
    if (State==EDownhillRace::Riding) State=EDownhillRace::Paused;
    else if (State==EDownhillRace::Paused) State=EDownhillRace::Riding;
}

bool ADownhillGameMode::AdvanceRace(DownhillSim::Bike& Bike)
{
    if (State==EDownhillRace::Crashed)
    {
        CrashTimer-=DownhillSim::DT;
        if (CrashTimer>0) return false;
        Respawn(Bike,false);
        return true;
    }
    if (State!=EDownhillRace::Riding) return false;
    Time+=DownhillSim::DT;
    const auto& Checkpoints=Track->GetTerrain().checkpoints();
    if (Checkpoint<static_cast<int32>(Checkpoints.size()) && Bike.z<=Checkpoints[Checkpoint].z)
    {
        if (Best)
        {
            SplitDelta=DownhillSim::splitDelta(GetTime(),Best->BestSplits[Checkpoint]).value_or(0);
            SplitExpires=Time+1.5;
        }
        ++Checkpoint;
        Splits.Add(GetTime());
    }
    if (Bike.crashed!=DownhillSim::Crash::None)
    {
        State=EDownhillRace::Crashed;
        Penalty+=CrashPenalty;
        CrashTimer=RespawnDelay;
    }
    else if (Bike.z<=DownhillSim::FinishZ)
    {
        State=EDownhillRace::Finished;
        if (!Best || GetTime()<Best->BestTime)
        {
            Best=NewObject<UDownhillRaceSave>(this);
            Best->BestTime=GetTime();
            Best->BestSplits=Splits;
            BestSavePending=true;
        }
        RetryBestSave();
    }
    return false;
}

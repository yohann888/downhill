#pragma once

#include "CoreMinimal.h"
#include "DownhillSim.h"
#include "GameFramework/Actor.h"
#include "DownhillTrack.generated.h"

class UProceduralMeshComponent;
class UStaticMeshComponent;

UCLASS()
class ADownhillTrack : public AActor
{
    GENERATED_BODY()

public:
    ADownhillTrack();
    virtual void BeginPlay() override;
    void ResetCourse();
    void UpdateObstacles(double Time);
    void CollectPickups(DownhillSim::Bike& Bike);

    const DownhillSim::Terrain& GetTerrain() const { return Terrain; }
    const std::vector<DownhillSim::Obstacle>& GetObstacles() const { return Obstacles; }

private:
    UPROPERTY()
    TObjectPtr<UProceduralMeshComponent> TerrainMesh;
    UPROPERTY()
    TArray<TObjectPtr<UStaticMeshComponent>> ObstacleMeshes;
    UPROPERTY()
    TArray<TObjectPtr<UStaticMeshComponent>> PickupMeshes;

    DownhillSim::Terrain Terrain;
    std::vector<DownhillSim::Obstacle> Obstacles;
    std::vector<DownhillSim::Pickup> Pickups;
};

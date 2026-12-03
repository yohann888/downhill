#include "DownhillTrack.h"

#include "Components/StaticMeshComponent.h"
#include "DownhillCoordinates.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"

namespace
{
UMaterialInstanceDynamic* ColoredMaterial(UObject* Owner, const FLinearColor& Color)
{
    auto* Material = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
    if (!Material) return nullptr;
    auto* Instance = UMaterialInstanceDynamic::Create(Material, Owner);
    Instance->SetVectorParameterValue(TEXT("Color"), Color);
    return Instance;
}

UStaticMeshComponent* AddShape(AActor* Owner, UStaticMesh* Mesh, UMaterialInterface* Material)
{
    auto* Shape = NewObject<UStaticMeshComponent>(Owner);
    Owner->AddInstanceComponent(Shape);
    Shape->SetupAttachment(Owner->GetRootComponent());
    Shape->SetMobility(EComponentMobility::Movable);
    Shape->SetStaticMesh(Mesh);
    Shape->SetMaterial(0, Material);
    Shape->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Shape->RegisterComponent();
    return Shape;
}
}

ADownhillTrack::ADownhillTrack()
{
    TerrainMesh = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("Terrain"));
    SetRootComponent(TerrainMesh);
    TerrainMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

void ADownhillTrack::BeginPlay()
{
    Super::BeginPlay();
    constexpr int Rows = 931, Columns = 57, RoadEdge = 4;
    TArray<FVector> Vertices, Normals;
    TArray<int32> Road, Ground;
    TArray<FVector2D> UV;
    TArray<FLinearColor> Colors;
    TArray<FProcMeshTangent> Tangents;
    Vertices.Reserve(Rows * Columns);
    for (int i=0; i<Rows; ++i)
    {
        const double z = 12 - i;
        const double Center = Terrain.centerX(z), Width = Terrain.halfWidth(z);
        for (int j=0; j<Columns; ++j)
        {
            const int Column = j - Columns / 2;
            const double Offset = FMath::Abs(Column) <= RoadEdge ? Width * Column / RoadEdge
                : FMath::Sign(Column) * (Width + FMath::Abs(Column) - RoadEdge);
            const double x = Center + Offset;
            Vertices.Add(ToUnreal(x, Terrain.heightAt(x,z), z));
            const FVector Along = ToUnreal(0, Terrain.heightAt(x,z-0.2)-Terrain.heightAt(x,z+0.2), -0.4);
            const FVector Across = ToUnreal(0.4, Terrain.heightAt(x+0.2,z)-Terrain.heightAt(x-0.2,z), 0);
            Normals.Add(FVector::CrossProduct(Along, Across).GetSafeNormal());
            UV.Add(FVector2D(x,z));
            if (i==Rows-1 || j==Columns-1) continue;
            const int32 a=i*Columns+j, b=a+Columns, c=b+1, d=a+1;
            const bool IsRoad=Column>=-RoadEdge && Column<RoadEdge;
            TArray<int32>& Indices=IsRoad ? Road : Ground;
            Indices.Append({a,d,b,b,d,c});
        }
    }
    TerrainMesh->CreateMeshSection_LinearColor(0, Vertices, Ground, Normals, UV, Colors, Tangents, false);
    TerrainMesh->CreateMeshSection_LinearColor(1, Vertices, Road, Normals, UV, Colors, Tangents, false);
    TerrainMesh->SetMaterial(0, ColoredMaterial(this, FLinearColor(0.15f,0.38f,0.17f)));
    TerrainMesh->SetMaterial(1, ColoredMaterial(this, FLinearColor(0.48f,0.24f,0.11f)));

    Obstacles = DownhillSim::createObstacles(Terrain);
    Pickups = DownhillSim::createPickups(Terrain, Obstacles);
    auto* Cube=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube"));
    auto* Sphere=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    auto* Cylinder=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
    auto* Brown=ColoredMaterial(this,FLinearColor(0.28f,0.13f,0.045f));
    auto* Gray=ColoredMaterial(this,FLinearColor(0.32f,0.31f,0.38f));
    for (const auto& o : Obstacles)
    {
        using DownhillSim::ObstacleType;
        auto* Shape=AddShape(this,o.type==ObstacleType::Rock ? Sphere : o.type==ObstacleType::Log ? Cube : Cylinder,
            o.type==ObstacleType::Rock ? Gray : Brown);
        Shape->SetWorldScale3D(FVector(o.hz>0 ? 2*o.hz : 2*o.r,
            o.hx>0 ? 2*o.hx : o.type==ObstacleType::Log ? FMath::Abs(o.x2-o.x1)+2*o.r : 2*o.r,
            o.type==ObstacleType::Tree ? 4 : o.h));
        ObstacleMeshes.Add(Shape);
    }
    for (const auto& Pickup : Pickups)
    {
        auto* Shape=AddShape(this,Sphere,ColoredMaterial(this,Pickup.type==DownhillSim::PickupType::Coffee
            ? FLinearColor(1,0.45f,0.05f) : FLinearColor(0.05f,0.65f,1)));
        Shape->SetWorldLocation(ToUnreal(Pickup.x,Terrain.heightAt(Pickup.x,Pickup.z)+0.6,Pickup.z));
        Shape->SetWorldScale3D(FVector(0.55));
        PickupMeshes.Add(Shape);
    }
    auto* Marker=ColoredMaterial(this,FLinearColor(0.95f,0.8f,0.15f));
    for (const auto& CP : Terrain.checkpoints())
    {
        auto* Shape=AddShape(this,Cube,Marker);
        Shape->SetWorldLocation(ToUnreal(CP.x,Terrain.heightAt(CP.x,CP.z)+3,CP.z));
        Shape->SetWorldScale3D(FVector(0.25,2*Terrain.halfWidth(CP.z),0.22));
    }
    ResetCourse();
}

void ADownhillTrack::ResetCourse()
{
    for (std::size_t i=0; i<Pickups.size(); ++i)
    {
        Pickups[i].taken=false;
        PickupMeshes[static_cast<int32>(i)]->SetVisibility(true);
    }
    UpdateObstacles(0);
}

void ADownhillTrack::UpdateObstacles(double Time)
{
    DownhillSim::updateMovingObstacles(Obstacles,Time);
    for (std::size_t i=0; i<Obstacles.size(); ++i)
    {
        const auto& o=Obstacles[i];
        if (Time!=0 && !o.walk) continue;
        const double CenterHeight=o.type==DownhillSim::ObstacleType::Tree ? 2 : o.h/2;
        ObstacleMeshes[static_cast<int32>(i)]->SetWorldLocation(ToUnreal(o.x,Terrain.heightAt(o.x,o.z)+CenterHeight,o.z));
    }
}

void ADownhillTrack::CollectPickups(DownhillSim::Bike& Bike)
{
    for (std::size_t i=0; i<Pickups.size(); ++i)
    {
        auto& p=Pickups[i];
        if (p.taken || FMath::Square(Bike.x-p.x)+FMath::Square(Bike.z-p.z)>=FMath::Square(DownhillSim::PickupRadius)
            || Bike.y-Terrain.heightAt(p.x,p.z)>=DownhillSim::PickupReach) continue;
        DownhillSim::applyPickup(Bike,p.type);
        p.taken=true;
        PickupMeshes[static_cast<int32>(i)]->SetVisibility(false);
    }
}

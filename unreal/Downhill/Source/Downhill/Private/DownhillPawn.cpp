#include "DownhillPawn.h"

#include "Camera/CameraComponent.h"
#include "Components/StaticMeshComponent.h"
#include "DownhillCoordinates.h"
#include "DownhillGameMode.h"
#include "DownhillTrack.h"
#include "Engine/LocalPlayer.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "GameFramework/PlayerController.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "UObject/ConstructorHelpers.h"
#include <initializer_list>

ADownhillPawn::ADownhillPawn()
{
    PrimaryActorTick.bCanEverTick=true;
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
    BikeRoot=CreateDefaultSubobject<USceneComponent>(TEXT("BikeRoot"));
    BikeRoot->SetupAttachment(GetRootComponent());
    Camera=CreateDefaultSubobject<UCameraComponent>(TEXT("ChaseCamera"));
    Camera->SetupAttachment(GetRootComponent());
    Camera->SetAbsolute(true,true,false);
    Camera->SetFieldOfView(77);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
    auto* Frame=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Frame"));
    Frame->SetupAttachment(BikeRoot);
    Frame->SetStaticMesh(Cube.Object);
    Frame->SetRelativeLocation(FVector(0,0,55));
    Frame->SetRelativeScale3D(FVector(1.1,0.22,0.25));
    Frame->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    for (const bool Front : {false,true})
    {
        auto* Wheel=CreateDefaultSubobject<UStaticMeshComponent>(Front ? TEXT("FrontWheel") : TEXT("RearWheel"));
        Wheel->SetupAttachment(BikeRoot);
        Wheel->SetStaticMesh(Cylinder.Object);
        Wheel->SetRelativeLocation(FVector(Front ? 57.5 : -57.5,0,34));
        Wheel->SetRelativeRotation(FRotator(0,0,90));
        Wheel->SetRelativeScale3D(FVector(0.68,0.68,0.12));
        Wheel->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    }
}

void ADownhillPawn::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
    Super::SetupPlayerInputComponent(PlayerInputComponent);
    auto* Enhanced=Cast<UEnhancedInputComponent>(PlayerInputComponent);
    auto* PC=Cast<APlayerController>(GetController());
    auto* LP=PC ? PC->GetLocalPlayer() : nullptr;
    auto* Subsystem=LP ? LP->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>() : nullptr;
    if (!Enhanced || !Subsystem) return;
    if (Mapping) Subsystem->RemoveMappingContext(Mapping);
    InputSubsystem=Subsystem;
    Mapping=NewObject<UInputMappingContext>(this);
    const auto Action=[&](EInputActionValueType Type,std::initializer_list<FKey> Keys) {
        auto* Value=NewObject<UInputAction>(Mapping);
        Value->ValueType=Type;
        for (const auto& Key : Keys) Mapping->MapKey(Value,Key);
        return Value;
    };
    const auto Axis=[&](std::initializer_list<FKey> Keys,auto Handler) {
        auto* Value=Action(EInputActionValueType::Axis1D,Keys);
        Enhanced->BindAction(Value,ETriggerEvent::Triggered,this,Handler);
        Enhanced->BindAction(Value,ETriggerEvent::Completed,this,Handler);
        Enhanced->BindAction(Value,ETriggerEvent::Canceled,this,Handler);
    };
    Axis({EKeys::W,EKeys::Up,EKeys::Gamepad_RightTriggerAxis},&ADownhillPawn::OnThrottle);
    Axis({EKeys::S,EKeys::Down,EKeys::Gamepad_LeftTriggerAxis},&ADownhillPawn::OnBrake);
    Axis({EKeys::Gamepad_LeftX},&ADownhillPawn::OnStick);
    Axis({EKeys::A,EKeys::Left,EKeys::Gamepad_DPad_Left},&ADownhillPawn::OnLeft);
    Axis({EKeys::D,EKeys::Right,EKeys::Gamepad_DPad_Right},&ADownhillPawn::OnRight);
    const auto Button=[&](std::initializer_list<FKey> Keys,auto Handler) {
        auto* Value=Action(EInputActionValueType::Boolean,Keys);
        Enhanced->BindAction(Value,ETriggerEvent::Started,this,Handler);
        return Value;
    };
    for (auto* ActionValue : {Button({EKeys::SpaceBar,EKeys::J},&ADownhillPawn::OnJumpStarted),
                             Button({EKeys::Gamepad_FaceButton_Bottom},&ADownhillPawn::OnPrimary)})
    {
        Enhanced->BindAction(ActionValue,ETriggerEvent::Completed,this,&ADownhillPawn::OnJumpReleased);
        Enhanced->BindAction(ActionValue,ETriggerEvent::Canceled,this,&ADownhillPawn::OnJumpReleased);
    }
    Button({EKeys::Enter},&ADownhillPawn::OnStart);
    Button({EKeys::R,EKeys::Gamepad_FaceButton_Left},&ADownhillPawn::OnRespawn);
    Button({EKeys::Escape,EKeys::P,EKeys::Gamepad_Special_Right},&ADownhillPawn::OnPause);
    Subsystem->AddMappingContext(Mapping,0);
}

void ADownhillPawn::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    if (auto* Subsystem=InputSubsystem.Get()) if (Mapping) Subsystem->RemoveMappingContext(Mapping);
    Super::EndPlay(EndPlayReason);
}

void ADownhillPawn::OnThrottle(const FInputActionValue& Value) { Input.throttle=Value.Get<float>(); }
void ADownhillPawn::OnBrake(const FInputActionValue& Value) { Input.brake=Value.Get<float>(); }
void ADownhillPawn::OnStick(const FInputActionValue& Value)
{
    const double Raw=Value.Get<float>();
    Stick=FMath::Sign(Raw)*FMath::Clamp((FMath::Abs(Raw)-0.15)/0.85,0.0,1.0);
}
void ADownhillPawn::OnLeft(const FInputActionValue& Value) { Left=Value.Get<float>()!=0; }
void ADownhillPawn::OnRight(const FInputActionValue& Value) { Right=Value.Get<float>()!=0; }
void ADownhillPawn::OnJumpStarted() { Input.jump=JumpQueued=true; }
void ADownhillPawn::OnJumpReleased() { Input.jump=false; }
void ADownhillPawn::OnPrimary()
{
    if (Race && Race->GetRaceState()!=EDownhillRace::Riding) OnStart();
    else OnJumpStarted();
}
void ADownhillPawn::OnStart()
{
    if (!Race) return;
    if (Race->GetRaceState()==EDownhillRace::Paused) { Race->TogglePause(); return; }
    if (Race->GetRaceState()!=EDownhillRace::Ready && Race->GetRaceState()!=EDownhillRace::Finished) return;
    Race->StartRace(Bike);
    Previous=Bike;
    Ghost.reset();
    SimTime=Accumulator=0;
    JumpQueued=false;
    SnapCamera=true;
}
void ADownhillPawn::OnRespawn()
{
    if (!Race || Race->GetRaceState()!=EDownhillRace::Riding) return;
    Race->Respawn(Bike,true);
    Previous=Bike;
    SnapCamera=true;
}
void ADownhillPawn::OnPause()
{
    if (Race) Race->TogglePause();
    JumpQueued=false;
}

void ADownhillPawn::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    using namespace DownhillSim;
    if (!Race) Race=GetWorld()->GetAuthGameMode<ADownhillGameMode>();
    auto* Track=Race ? Race->GetTrack() : nullptr;
    if (!Track) return;
    if (!HasPose)
    {
        const auto& Terrain=Track->GetTerrain();
        Bike=Previous=createBike(Terrain,Terrain.centerX(StartZ),StartZ,Terrain.headingAt(StartZ));
        HasPose=true;
    }
    if (Race->GetRaceState()==EDownhillRace::Riding || Race->GetRaceState()==EDownhillRace::Crashed)
        Accumulator+=FMath::Clamp(static_cast<double>(DeltaSeconds),0.0,0.1);
    else Accumulator=0;
    for (int Steps=0; Accumulator>=DT && Steps<12; ++Steps)
    {
        const auto State=Race->GetRaceState();
        if (State!=EDownhillRace::Riding && State!=EDownhillRace::Crashed) break;
        Previous=Bike;
        if (State==EDownhillRace::Riding)
        {
            Track->UpdateObstacles(SimTime);
            auto TickInput=Input;
            TickInput.steer=Left || Right ? static_cast<int>(Right)-static_cast<int>(Left) : Stick;
            TickInput.jump=Input.jump || JumpQueued;
            stepBike(Bike,TickInput,Track->GetTerrain(),Track->GetObstacles());
            if (Bike.crashed==Crash::None) Track->CollectPickups(Bike);
            SimTime+=DT;
            Ghost.sample(SimTime,Bike);
        }
        JumpQueued=false;
        if (Race->AdvanceRace(Bike))
        {
            Previous=Bike;
            SnapCamera=true;
        }
        Accumulator-=DT;
    }
    const auto State=Race->GetRaceState();
    const double Alpha=State==EDownhillRace::Riding || State==EDownhillRace::Crashed
        ? FMath::Clamp(Accumulator/DT,0.0,1.0) : 1;
    Present(*Track,Alpha,DeltaSeconds);
}

void ADownhillPawn::Present(const ADownhillTrack& Track,double Alpha,double DeltaSeconds)
{
    const FVector Location=ToUnreal(FMath::Lerp(Previous.x,Bike.x,Alpha),FMath::Lerp(Previous.y,Bike.y,Alpha),
        FMath::Lerp(Previous.z,Bike.z,Alpha));
    const double Heading=FMath::Lerp(Previous.heading,Bike.heading,Alpha);
    const FVector Direction=ToUnrealDirection(Heading);
    SetActorLocationAndRotation(Location,Direction.Rotation());
    BikeRoot->SetRelativeRotation(FRotator(0,0,FMath::RadiansToDegrees(FMath::Lerp(Previous.lean,Bike.lean,Alpha))));
    const double ChaseDistance=620*(1-0.1*FMath::Clamp(Bike.v/25,0.0,1.0));
    FVector Target=Location-Direction*ChaseDistance+FVector(0,0,250);
    const auto CameraFloor=[&](const FVector& Point) {
        return Track.GetTerrain().heightAt(Point.Y/100,-Point.X/100)*100+120;
    };
    Target.Z=FMath::Max(Target.Z,CameraFloor(Target));
    const FVector LookTarget=Location+Direction*500+FVector(0,0,90);
    FVector CameraPosition=SnapCamera ? Target :
        FMath::Lerp(Camera->GetComponentLocation(),Target,1-FMath::Exp(-6*DeltaSeconds));
    CameraPosition.Z=FMath::Max(CameraPosition.Z,CameraFloor(CameraPosition));
    CameraLook=SnapCamera ? LookTarget : FMath::Lerp(CameraLook,LookTarget,1-FMath::Exp(-10*DeltaSeconds));
    Camera->SetWorldLocationAndRotation(CameraPosition,(CameraLook-CameraPosition).Rotation());
    const double VerticalFov=62+FMath::Min(28.0,Bike.v*0.9);
    const double HorizontalFov=FMath::RadiansToDegrees(2*FMath::Atan(16.0/9*FMath::Tan(FMath::DegreesToRadians(VerticalFov/2))));
    Camera->SetFieldOfView(static_cast<float>(FMath::Lerp(static_cast<double>(Camera->FieldOfView),HorizontalFov,1-FMath::Exp(-3*DeltaSeconds))));
    SnapCamera=false;
}

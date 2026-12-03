#pragma once

#include "CoreMinimal.h"
#include "DownhillSim.h"
#include "GameFramework/Pawn.h"
#include "DownhillPawn.generated.h"

class ADownhillGameMode;
class ADownhillTrack;
class UCameraComponent;
class UEnhancedInputLocalPlayerSubsystem;
class UInputMappingContext;
struct FInputActionValue;

UCLASS()
class ADownhillPawn : public APawn
{
    GENERATED_BODY()

public:
    ADownhillPawn();
    virtual void Tick(float DeltaSeconds) override;
    virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
    double GetSpeed() const { return Bike.v * 3.6; }

private:
    void OnThrottle(const FInputActionValue& Value);
    void OnBrake(const FInputActionValue& Value);
    void OnStick(const FInputActionValue& Value);
    void OnLeft(const FInputActionValue& Value);
    void OnRight(const FInputActionValue& Value);
    void OnJumpStarted();
    void OnPrimary();
    void OnJumpReleased();
    void OnStart();
    void OnRespawn();
    void OnPause();
    void Present(const ADownhillTrack& Track, double Alpha, double DeltaSeconds);

    UPROPERTY()
    TObjectPtr<USceneComponent> BikeRoot;
    UPROPERTY()
    TObjectPtr<UCameraComponent> Camera;
    UPROPERTY()
    TObjectPtr<UInputMappingContext> Mapping;
    UPROPERTY()
    TObjectPtr<ADownhillGameMode> Race;
    TWeakObjectPtr<UEnhancedInputLocalPlayerSubsystem> InputSubsystem;

    DownhillSim::Bike Bike, Previous;
    DownhillSim::Input Input;
    DownhillSim::GhostRecorder Ghost;
    double Accumulator=0, SimTime=0, Stick=0;
    bool Left=false, Right=false, JumpQueued=false, HasPose=false, SnapCamera=true;
    FVector CameraLook=FVector::ZeroVector;
};

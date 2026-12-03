#pragma once

#include "GameFramework/HUD.h"
#include "DownhillHUD.generated.h"

UCLASS()
class ADownhillHUD : public AHUD
{
    GENERATED_BODY()

public:
    virtual void DrawHUD() override;
};

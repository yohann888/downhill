#pragma once

#include "CoreMinimal.h"

inline FVector ToUnreal(double x, double y, double z)
{
    return FVector(-z * 100.0, x * 100.0, y * 100.0);
}

inline FVector ToUnrealDirection(double Heading)
{
    return FVector(FMath::Cos(Heading), FMath::Sin(Heading), 0);
}

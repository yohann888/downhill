#include "DownhillHUD.h"

#include "DownhillGameMode.h"
#include "DownhillPawn.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"

void ADownhillHUD::DrawHUD()
{
    Super::DrawHUD();
    auto* PC=GetOwningPlayerController();
    const auto* Pawn=PC ? Cast<ADownhillPawn>(PC->GetPawn()) : nullptr;
    const auto* Race=GetWorld()->GetAuthGameMode<ADownhillGameMode>();
    if (!Pawn || !Race || !Canvas) return;

    const FLinearColor White=FLinearColor::White;
    UFont* Font=GEngine->GetLargeFont();
    const float Scale=FMath::Clamp(Canvas->SizeY/720.0f,0.7f,2.0f);
    const float Margin=36*Scale;
    DrawText(FString::Printf(TEXT("%.2f s     %.0f km/h     Checkpoint %d / 6"),
        Race->GetTime(),Pawn->GetSpeed(),Race->GetCheckpoint()),White,Margin,Margin,Font,Scale);
    if (Race->ShowSplitDelta())
        DrawText(FString::Printf(TEXT("%+.2f s vs best"),Race->GetSplitDelta()),
            White,Margin,Margin+30*Scale,Font,Scale);

    const TCHAR* Prompt=nullptr;
    switch (Race->GetRaceState())
    {
    case EDownhillRace::Ready: Prompt=TEXT("DOWNHILL - Press A / Enter to ride"); break;
    case EDownhillRace::Paused: Prompt=TEXT("Paused - Press Menu / Esc to resume"); break;
    case EDownhillRace::Crashed: Prompt=TEXT("Crashed - respawning (+3 s)"); break;
    case EDownhillRace::Finished: Prompt=TEXT("Finished - Press A / Enter to ride again"); break;
    default: break;
    }
    if (Prompt) DrawText(Prompt,White,Margin,Canvas->SizeY*0.42f,Font,1.2f*Scale);
    DrawText(TEXT("RT / W: Pedal    LT / S: Brake    Stick / A,D: Steer    A / Space: Hop    X / R: Respawn"),
        White,Margin,Canvas->SizeY-Margin-28*Scale,Font,0.85f*Scale);
}

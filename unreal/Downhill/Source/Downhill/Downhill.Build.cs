using System.IO;
using UnrealBuildTool;

public class Downhill : ModuleRules
{
    public Downhill(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PrivateDependencyModuleNames.AddRange(new[] {
            "Core", "CoreUObject", "Engine", "InputCore", "EnhancedInput", "ProceduralMeshComponent"
        });
        PrivateIncludePaths.Add(Path.Combine(ModuleDirectory, "..", "DownhillSim", "Public"));
    }
}

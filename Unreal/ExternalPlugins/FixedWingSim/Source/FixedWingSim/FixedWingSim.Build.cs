using UnrealBuildTool;

public class FixedWingSim : ModuleRules
{
    public FixedWingSim(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PrivatePCHHeaderFile = "FixedWingSimPCH.h";
        bEnableExceptions = true;
        PrivateDefinitions.Add("_LIBCPP_ENABLE_CXX20_REMOVED_TYPE_TRAITS=1");

        PublicDependencyModuleNames.AddRange(
            new string[]
            {
                "Core",
                "CoreUObject",
                "Engine",
                "DeveloperSettings",
                "AirSim"
            });

        PrivateDependencyModuleNames.AddRange(
            new string[]
            {
                "RenderCore",
                "RHI",
                "Slate",
                "SlateCore"
            });
    }
}

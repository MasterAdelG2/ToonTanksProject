// Toon Tanks - last tank standing, over LAN or online.

using UnrealBuildTool;

public class ToonTanks : ModuleRules
{
	public ToonTanks(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		// Headers are included relative to this folder, e.g. "Tank/ToonTank.h".
		PublicIncludePaths.Add(ModuleDirectory);

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"DeveloperSettings",
			"Engine",
			"EnhancedInput",
			"InputCore",
			"AIModule",
			"UMG",
			"Slate",
			"SlateCore"
		});

		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"ApplicationCore",
			"MoviePlayer",
			"NetCore",
			"ProceduralMeshComponent",

			// LAN discovery
			"Networking",
			"Sockets",

			// Online play through Epic Online Services
			"CoreOnline",
			"EOSSDK",
			"EOSShared",
			"OnlineServicesInterface",
			"OnlineSubsystemUtils"
		});
	}
}

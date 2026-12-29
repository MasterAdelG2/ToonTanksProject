// Tankyard - last tank standing, over LAN or online.

using UnrealBuildTool;

public class Tankyard : ModuleRules
{
	public Tankyard(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		// Files are compiled one by one. Merged into one, their private names would get in each other's way.
		bUseUnity = false;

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

		if (Target.Platform == UnrealTargetPlatform.Android)
		{
			// Keeps a match alive while the player is in another app
			PrivateDependencyModuleNames.Add("Launch");
			AdditionalPropertiesForReceipt.Add("AndroidPlugin", System.IO.Path.Combine(ModuleDirectory, "Android", "Tankyard_UPL.xml"));
		}
	}
}

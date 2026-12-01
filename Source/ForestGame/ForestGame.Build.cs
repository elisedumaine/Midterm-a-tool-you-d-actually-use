using UnrealBuildTool;

// Gameplay for the generated forest: mushrooms to pick up, deer to feed.
public class ForestGame : ModuleRules
{
	public ForestGame(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		// Every file has its own little helpers (Cream, Shade, Log...) in an anonymous namespace:
		// glued together in unity files they would clash.
		bUseUnity = false;
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "InputCore", "UMG", "Slate", "SlateCore", "AssetRegistry", "ProceduralMeshComponent" });
	}
}

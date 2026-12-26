using System.IO;
using UnrealBuildTool;

public class KeMuSanTraining : ModuleRules
{
	public KeMuSanTraining(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicIncludePaths.AddRange(new string[]
		{
			ModuleDirectory,
			Path.Combine(ModuleDirectory, "Core"),
			Path.Combine(ModuleDirectory, "Vehicle"),
			Path.Combine(ModuleDirectory, "Exam"),
			Path.Combine(ModuleDirectory, "World"),
			Path.Combine(ModuleDirectory, "UI"),
			Path.Combine(ModuleDirectory, "Audio"),
			Path.Combine(ModuleDirectory, "Testing")
		});

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"InputCore",
			"AudioExtensions",
			"Slate",
			"SlateCore",
			"UMG",
			"Json",
			"JsonUtilities",
			"PhysicsCore",
			"ProceduralMeshComponent",
			"Niagara"
		});
	}
}

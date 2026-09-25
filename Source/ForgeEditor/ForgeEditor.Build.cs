using UnrealBuildTool;

public class ForgeEditor : ModuleRules
{
	public ForgeEditor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		// 게임 모듈을 모른다 — 무기 탭이 무엇을 표로 보여 줄지(기반 클래스 · 구조체 · 칸)는 설정(UForgeSettings)이 정한다.
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "DeveloperSettings" });
		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"UnrealEd",
			"AssetTools",
			"AssetRegistry",
			"Kismet",
			"KismetCompiler",
			"BlueprintGraph",
			"GraphEditor",
			"Slate",
			"SlateCore",
			"InputCore",
			"ToolMenus",
			"WorkspaceMenuStructure",
			"PropertyEditor",
			"EditorFramework",
			"LevelEditor",
			"Projects",
			// 레벨 탭이 검사 그림(PNG)을 파일에서 바로 읽는다.
			"ImageWrapper",
			"ApplicationCore",
			"ForgeData",
			"LevelBuilder",
			"WidgetBuilderEditor"
		});
	}
}

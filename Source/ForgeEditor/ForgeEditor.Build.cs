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
			// 머티리얼 그래프 잇기(`ForgeMaterialLibrary` — 파이썬에 없는 출력 핀).
			"MaterialEditor",
			// 메쉬 LOD(`ForgeMeshLibrary` — 헤드리스 파이썬에는 LOD 서브시스템이 없다).
			"SkeletalMeshUtilitiesCommon",
			"TargetPlatform",
			"RenderCore",
			"AssetTools",
			"AssetRegistry",
			// 랜드스케이프를 높이 표로(`ForgeLandscapeLibrary` — 파이썬에 없는 굽기)
			"Landscape",
			"PhysicsCore",
			// 미리 깬 상자 굽기(`ForgeFractureLibrary`)
			"GeometryCollectionEngine", "FractureEngine", "DataflowCore", "Chaos",
			// LandscapeEdit.h가 InstancedFoliageActor.h를 끌어온다
			"Foliage",
			"Kismet",
			"KismetCompiler",
			"BlueprintGraph",
			// 이벤트 그래프 스펙(`ForgeBlueprintLibrary::BuildEventGraph`).
			"Json",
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

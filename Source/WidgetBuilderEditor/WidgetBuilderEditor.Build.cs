using UnrealBuildTool;

public class WidgetBuilderEditor : ModuleRules
{
	public WidgetBuilderEditor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		bUseUnity = false;

		// 게임 모듈을 모른다. 부모 클래스 · 설정은 전부 리플렉션으로 찾는다 — 폴더째 다른 프로젝트에 옮겨도 된다.
		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"UnrealEd",
			// 창 글자 언어 표(FForgeLang)
			"ForgeData",
			// 명세 한 줄 규칙(`ForgeLayoutRules.h`) — 떠 있는 미리보기(UI Live)와 같은 함수로 굽는다
			"ForgeUILive",
			"UMG",
			"UMGEditor",
			"Slate",
			// 위젯을 그림으로 떨구려면 렌더 명령을 비워야 한다(FlushRenderingCommands).
			"RenderCore",
			"SlateCore",
			"AssetRegistry",
			"Kismet",
			"BlueprintGraph",
			"DeveloperSettings",
			"InputCore",
			"ToolMenus",
			"Projects",
			"WorkspaceMenuStructure",
			// 창이 위젯 속성을 그대로 보여 주려면 언리얼의 디테일 패널이 필요하다.
			"PropertyEditor"
		});
	}
}

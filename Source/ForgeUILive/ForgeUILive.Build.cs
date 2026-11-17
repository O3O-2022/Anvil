using UnrealBuildTool;

public class ForgeUILive : ModuleRules
{
	public ForgeUILive(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		// 개발용 — uplugin에서 `DeveloperTool`이라 Test · Shipping 빌드에는 아예 안 들어간다(UBT `bBuildDeveloperTools`).
		// 게임 모듈이 이 모듈에 기대려면 Build.cs에서 `if (Target.bBuildDeveloperTools)`로만 붙인다(README "UI Live").
		// 에디터 모듈(WidgetBuilderEditor)도 명세 한 줄 규칙(`ForgeLayoutRules.h`)을 여기서 가져다 쓴다 — 굽는 쪽과 미리보기가 한 코드다.
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "UMG", "Slate", "SlateCore" });
		PrivateDependencyModuleNames.AddRange(new string[] { "AssetRegistry" });
	}
}

using UnrealBuildTool;

public class ForgeData : ModuleRules
{
	public ForgeData(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		// 게임에도 들어가는 모듈이다(수치표를 읽는다) — 에디터 모듈은 절대 붙이지 않는다.
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Projects" });
	}
}

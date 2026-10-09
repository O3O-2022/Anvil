using UnrealBuildTool;

public class LevelBuilder : ModuleRules
{
	public LevelBuilder(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		// 게임 모듈을 모른다. 본진 · 거점 같은 게임 액터는 설정(Kinds)의 클래스 경로와 속성 이름으로만 만진다 —
		// 폴더째 다른 프로젝트에 옮겨도 돈다(위젯 빌더와 같은 원칙).
		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"DeveloperSettings"
		});

		PrivateDependencyModuleNames.AddRange(new string[]
		{
			// 검사 결과를 위에서 본 그림(PNG)으로 남긴다.
			"ImageWrapper",
			// 스펙으로 세운 맵에 내비메시를 판 중에 굽는다(에디터에서 구운 것이 없다).
			"NavigationSystem",
			"PhysicsCore",
			// 지형(`Terrain` 줄) — 판 중에 높이 격자를 메쉬 · 충돌로 세운다(랜드스케이프는 판 중에 못 만든다).
			"ProceduralMeshComponent",
			// 손으로 다듬는 땅(`GroundLandscape`) — 높이를 랜드스케이프에서 읽는다
			"Landscape"
		});
	}
}

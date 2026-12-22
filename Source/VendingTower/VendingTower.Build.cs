using UnrealBuildTool;

public class VendingTower : ModuleRules
{
	public VendingTower(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[] {
			"Core",
			"CoreUObject",
			"PhysicsCore",
			"Engine",
			"InputCore",
			"EnhancedInput",
			"AIModule",             // AI 대전
			"UMG",
			"Slate",
			"SlateCore"
		});

		PrivateDependencyModuleNames.AddRange(new string[] {
			"MoviePlayer",          // 맵 로드 중 네이티브 로딩 화면 유지
			"OnlineSubsystem",      // Steam 세션 생성·검색·참가
			"OnlineSubsystemUtils"
		});
	}
}

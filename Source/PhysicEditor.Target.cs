using UnrealBuildTool;
using System.Collections.Generic;

public class PhysicEditorTarget : TargetRules
{
	public PhysicEditorTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Editor;
		DefaultBuildSettings = BuildSettingsVersion.V7;
		IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_8;
		ExtraModuleNames.AddRange(new string[] { "Physic" });
	}
}


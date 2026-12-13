using UnrealBuildTool;
using System.Collections.Generic;

public class PhysicEditorTarget : TargetRules
{
	public PhysicEditorTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Editor;
		DefaultBuildSettings = BuildSettingsVersion.V8;
		IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_9;
		ExtraModuleNames.AddRange(new string[] { "Physic" });
	}
}


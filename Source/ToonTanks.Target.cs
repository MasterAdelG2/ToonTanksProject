// Fill out your copyright notice in the Description page of Project Settings.

using UnrealBuildTool;
using System.Collections.Generic;

public class ToonTanksTarget : TargetRules
{
	public ToonTanksTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Game;
		DefaultBuildSettings = BuildSettingsVersion.V8;
		IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_9;

		// Unreal switches on hundreds of plugins by default (water, hair, cloth...). The game only takes those listed in
		// ToonTanks.uproject, which keeps the phone app small. The editor keeps all of its tools.
		bAllowEnginePluginsEnabledByDefault = false;

		ExtraModuleNames.AddRange( new string[] { "ToonTanks" } );
	}
}

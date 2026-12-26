#include "Core/ToonData.h"

#include "Arena/ToonArenaPicture.h"
#include "Core/ToonSettings.h"
#include "Engine/DataTable.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Sound/SoundBase.h"
#include "TextureCompiler.h"
#include "ToonTanks.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(ToonData)

#define LOCTEXT_NAMESPACE "Toon"

UToonData& UToonData::Get()
{
	check(GEngine);
	return *GEngine->GetEngineSubsystem<UToonData>();
}

void UToonData::Deinitialize()
{
	Brushes.Reset();
	Cache.Reset();
	Super::Deinitialize();
}

UObject* UToonData::LoadCached(UClass* Class, const FString& Path)
{
	if (const TObjectPtr<UObject>* Found = Cache.Find(Path))
	{
		return *Found;
	}

	UObject* Loaded = StaticLoadObject(Class, nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
	UE_CLOG(!Loaded, LogToon, Error, TEXT("Missing asset: %s"), *Path);

	// Remember failures too, so a missing sound is reported once and not on every shot.
	Cache.Add(Path, Loaded);
	return Loaded;
}

void UToonData::ReloadTables()
{
	Tanks.Reset();
	Arenas.Reset();
	for (auto It = Cache.CreateIterator(); It; ++It)
	{
		if (It.Key().StartsWith(TEXT("ArenaPicture")))
		{
			It.RemoveCurrent(); // painted again from the new layouts
		}
	}

	const UToonSettings& Settings = UToonSettings::Get();

	const auto ReadTable = [this](const TSoftObjectPtr<UDataTable>& Source, auto& OutRows)
	{
		using FRow = typename TRemoveReference<decltype(OutRows)>::Type::ElementType;

		const UDataTable* Table = Cast<UDataTable>(LoadCached(UDataTable::StaticClass(), Source.ToString()));
		if (Table && Table->GetRowStruct() == FRow::StaticStruct())
		{
			Table->ForeachRow<FRow>(TEXT("ToonData"), [&OutRows](const FName&, const FRow& Row) { OutRows.Add(Row); });
#if WITH_EDITOR
			// Pick up edits made to the table while the editor is open.
			const_cast<UDataTable*>(Table)->OnDataTableChanged().RemoveAll(this);
			const_cast<UDataTable*>(Table)->OnDataTableChanged().AddUObject(this, &UToonData::ReloadTables);
#endif
		}
		if (OutRows.IsEmpty())
		{
			UE_LOG(LogToon, Error, TEXT("No rows in '%s'. Check Project Settings > Toon Tanks."), *Source.ToString());
			OutRows.AddDefaulted();
		}
	};

	ReadTable(Settings.TankTable, Tanks);
	if (const UDataTable* Table = Settings.TankTable.Get())
	{
		TankNames = Table->GetRowNames();
	}
	ReadTable(Settings.ArenaTable, Arenas);
}

const FSlateBrush* UToonData::TankPicture(int32 Index)
{
	GetTanks();
	return IconBrush(TankNames.IsValidIndex(Index) ? FString::Printf(TEXT("Tank_%s"), *TankNames[Index].ToString()) : TEXT("Tank"));
}

const TArray<FToonTankRow>& UToonData::GetTanks()
{
	if (Tanks.IsEmpty())
	{
		ReloadTables();
	}
	return Tanks;
}

const TArray<FToonArenaRow>& UToonData::GetArenas()
{
	if (Arenas.IsEmpty())
	{
		ReloadTables();
	}
	return Arenas;
}

const FToonTankRow& UToonData::GetTank(int32 Index)
{
	const TArray<FToonTankRow>& All = GetTanks();
	return All[FMath::Clamp(Index, 0, All.Num() - 1)];
}

const FToonArenaRow& UToonData::GetArena(int32 Index)
{
	const TArray<FToonArenaRow>& All = GetArenas();
	return All[FMath::Clamp(Index, 0, All.Num() - 1)];
}

UStaticMesh* UToonData::Mesh(const FString& Name)
{
	return Cast<UStaticMesh>(LoadCached(UStaticMesh::StaticClass(), FString::Printf(TEXT("/Game/ToonTanks/Meshes/%s.%s"), *Name, *Name)));
}

UMaterialInterface* UToonData::Material(const FString& Name)
{
	return Cast<UMaterialInterface>(LoadCached(UMaterialInterface::StaticClass(), FString::Printf(TEXT("/Game/ToonTanks/Materials/%s.%s"), *Name, *Name)));
}

USoundBase* UToonData::Sound(const FString& Name)
{
	return Cast<USoundBase>(LoadCached(USoundBase::StaticClass(), FString::Printf(TEXT("/Game/ToonTanks/Audio/S_%s.S_%s"), *Name, *Name)));
}

UTexture2D* UToonData::Icon(const FString& Name)
{
	return Cast<UTexture2D>(LoadCached(UTexture2D::StaticClass(), FString::Printf(TEXT("/Game/ToonTanks/UI/Icons/T_%s.T_%s"), *Name, *Name)));
}

const FSlateBrush* UToonData::IconBrush(const FString& Name)
{
	return PictureBrush(Name, [](UToonData& Data, const FString& IconName) { return Data.Icon(IconName); }, Name);
}

const FSlateBrush* UToonData::BrandPicture(const FString& Name)
{
	return PictureBrush(TEXT("Brand") + Name, [](UToonData& Data, const FString& PictureName)
	{
		UTexture2D* Texture = Cast<UTexture2D>(Data.LoadCached(UTexture2D::StaticClass(), FString::Printf(TEXT("/Game/ToonTanks/UI/Brand/T_%s.T_%s"), *PictureName, *PictureName)));
#if WITH_EDITOR
		if (Texture)
		{
			// The editor prepares textures in the background, but the loading screen cannot wait for that
			FTextureCompilingManager::Get().FinishCompilation({ Texture });
		}
#endif
		return Texture;
	}, Name);
}

const FSlateBrush* UToonData::PictureBrush(const FString& Key, UTexture2D* (*Find)(UToonData&, const FString&), const FString& Name)
{
	TSharedPtr<FSlateBrush>& Brush = Brushes.FindOrAdd(Key);
	if (!Brush)
	{
		Brush = MakeShared<FSlateBrush>();
		if (UTexture2D* Texture = Find(*this, Name))
		{
			Brush->SetResourceObject(Texture); // kept alive by Cache
			Brush->ImageSize = FVector2f(Texture->GetImportedSize()); // GetSizeX can still be that of a placeholder in the editor
			Brush->DrawAs = ESlateBrushDrawType::Image;
		}
		else
		{
			Brush->DrawAs = ESlateBrushDrawType::NoDrawType;
		}
	}
	return Brush.Get();
}

const FSlateBrush* UToonData::ArenaPicture(int32 Index)
{
	const FString Key = FString::Printf(TEXT("ArenaPicture%d"), Index);
	TObjectPtr<UObject>& Texture = Cache.FindOrAdd(Key);
	TSharedPtr<FSlateBrush>& Brush = Brushes.FindOrAdd(Key);
	if (!Texture || !Brush)
	{
		UTexture2D* Picture = ToonArenaPicture::Paint(GetArena(Index));
		Texture = Picture;
		Brush = MakeShared<FSlateBrush>();
		Brush->SetResourceObject(Picture);
		Brush->ImageSize = Picture ? FVector2f(Picture->GetSizeX(), Picture->GetSizeY()) : FVector2f(1.f, 1.f);
		Brush->DrawAs = Picture ? ESlateBrushDrawType::Image : ESlateBrushDrawType::NoDrawType;
	}
	return Brush.Get();
}

UTexture2D* UToonData::SkinTexture(int32 Index)
{
	static const TCHAR* Names[SkinCount] = { TEXT("Plain"), TEXT("Woodland"), TEXT("Digital"), TEXT("Tiger"), TEXT("Splinter"), TEXT("Spots"), TEXT("Waves"), TEXT("Dazzle") };
	const TCHAR* Name = Names[FMath::Clamp(Index, 0, SkinCount - 1)];
	return Cast<UTexture2D>(LoadCached(UTexture2D::StaticClass(), FString::Printf(TEXT("/Game/ToonTanks/Skins/T_Skin_%s.T_Skin_%s"), Name, Name)));
}

const FSlateBrush* UToonData::SkinPicture(int32 Index)
{
	TSharedPtr<FSlateBrush>& Brush = Brushes.FindOrAdd(FString::Printf(TEXT("Skin%d"), Index));
	if (!Brush)
	{
		Brush = MakeShared<FSlateBrush>();
		Brush->SetResourceObject(SkinTexture(Index));
		Brush->ImageSize = FVector2f(64.f, 64.f);
		Brush->DrawAs = ESlateBrushDrawType::RoundedBox;
		Brush->OutlineSettings = FSlateBrushOutlineSettings(FVector4(19., 19., 19., 19.), FSlateColor(FLinearColor::Transparent), 0.f);
		Brush->SetUVRegion(FBox2f(FVector2f(0.f, 0.f), FVector2f(0.7f, 0.6f)));
	}
	return Brush.Get();
}

UMaterialInstanceDynamic* UToonData::MakePaint(UObject* Owner, int32 ColorIndex, int32 SkinIndex)
{
	UMaterialInstanceDynamic* Paint = UMaterialInstanceDynamic::Create(Material(TEXT("M_Tank")), Owner);
	if (Paint)
	{
		Paint->SetVectorParameterValue(TEXT("TeamColor"), PlayerColor(ColorIndex));
		Paint->SetTextureParameterValue(TEXT("Skin"), SkinTexture(SkinIndex));
	}
	return Paint;
}

UMaterialInstanceDynamic* UToonData::MakeFlat(UObject* Owner, const FLinearColor& Color)
{
	UMaterialInstanceDynamic* Flat = UMaterialInstanceDynamic::Create(Material(TEXT("M_Flat")), Owner);
	if (Flat)
	{
		Flat->SetVectorParameterValue(TEXT("Color"), Color);
	}
	return Flat;
}

UMaterialInstanceDynamic* UToonData::MakeBubble(UObject* Owner, const FLinearColor& Color, float Strength)
{
	UMaterialInstanceDynamic* Bubble = UMaterialInstanceDynamic::Create(Material(TEXT("M_Shield")), Owner);
	if (Bubble)
	{
		Bubble->SetVectorParameterValue(TEXT("Color"), Color);
		Bubble->SetScalarParameterValue(TEXT("Strength"), Strength);
	}
	return Bubble;
}

FToonAbilityInfo UToonData::Describe(EToonPassive Passive)
{
	switch (Passive)
	{
	case EToonPassive::Scout:      return { LOCTEXT("Scout", "Scout"), LOCTEXT("ScoutHint", "Sees and clears mines, spots disguises nearby."), TEXT("Scout") };
	case EToonPassive::Amphibious: return { LOCTEXT("Amphibious", "Amphibious"), LOCTEXT("AmphibiousHint", "Drives on water."), TEXT("Wave") };
	case EToonPassive::Crusher:    return { LOCTEXT("Crusher", "Crusher"), LOCTEXT("CrusherHint", "Flattens light tanks and trees by driving over them."), TEXT("Crush") };
	case EToonPassive::Piercing:   return { LOCTEXT("Piercing", "Piercing shells"), LOCTEXT("PiercingHint", "One shell goes through several tanks."), TEXT("Pierce") };
	case EToonPassive::Minigun:    return { LOCTEXT("Minigun", "Mini-gun"), LOCTEXT("MinigunHint", "Never reloads, but overheats when it fires too long."), TEXT("Minigun") };
	case EToonPassive::Salvage:    return { LOCTEXT("Salvage", "Salvage"), LOCTEXT("SalvageHint", "Every tank it destroys gives it health, fuel and ammo."), TEXT("Salvage") };
	case EToonPassive::Explosive:  return { LOCTEXT("Explosive", "Exploding shells"), LOCTEXT("ExplosiveHint", "Hurt everything around the place they hit."), TEXT("Blast") };
	case EToonPassive::SelfRepair: return { LOCTEXT("SelfRepair", "Self-repair"), LOCTEXT("SelfRepairHint", "Slowly repairs itself while nobody hits it."), TEXT("SelfRepair") };
	case EToonPassive::Bouncing:   return { LOCTEXT("Bouncing", "Bouncing shells"), LOCTEXT("BouncingHint", "Jump off walls and hit around corners."), TEXT("Bounce") };
	default:                       return {};
	}
}

FToonAbilityInfo UToonData::Describe(EToonActive Active)
{
	switch (Active)
	{
	case EToonActive::Emp:          return { LOCTEXT("Emp", "EMP"), LOCTEXT("EmpHint", "Stuns all enemies around you."), TEXT("Emp") };
	case EToonActive::Smoke:        return { LOCTEXT("Smoke", "Smoke"), LOCTEXT("SmokeHint", "Hides you while you drive away."), TEXT("Smoke") };
	case EToonActive::Trench:       return { LOCTEXT("Trench", "Trench"), LOCTEXT("TrenchHint", "Dig in: no driving, but hardly any damage."), TEXT("Trench") };
	case EToonActive::Disguise:     return { LOCTEXT("Disguise", "Disguise"), LOCTEXT("DisguiseHint", "Look like a tree or crate while still and not firing."), TEXT("Disguise") };
	case EToonActive::Overdrive:    return { LOCTEXT("Overdrive", "Overdrive"), LOCTEXT("OverdriveHint", "Insane fire rate without overheating."), TEXT("Overdrive") };
	case EToonActive::Flamethrower: return { LOCTEXT("Flamethrower", "Flames"), LOCTEXT("FlamethrowerHint", "Sets tanks on fire. They keep burning for a while."), TEXT("Flame") };
	case EToonActive::Artillery:    return { LOCTEXT("Artillery", "Artillery"), LOCTEXT("ArtilleryHint", "Tap anywhere on the map and shells rain down there."), TEXT("Artillery") };
	case EToonActive::Mines:        return { LOCTEXT("Mines", "Mines"), LOCTEXT("MinesHint", "Leaves a mine that enemies cannot see."), TEXT("Mine") };
	case EToonActive::Reflector:    return { LOCTEXT("Reflector", "Reflector"), LOCTEXT("ReflectorHint", "Throws shells back for a few seconds."), TEXT("Reflector") };
	case EToonActive::Charge:       return { LOCTEXT("Charge", "Charge"), LOCTEXT("ChargeHint", "A short sprint. Rammed tanks are stunned, blocks break."), TEXT("Charge") };
	default:                        return {};
	}
}

FLinearColor UToonData::TeamColor(EToonTeam Team)
{
	return Team == EToonTeam::Blue ? FLinearColor(FColor(64, 150, 255)) : Team == EToonTeam::Red ? FLinearColor(FColor(255, 84, 72)) : FLinearColor::White;
}

FText UToonData::TeamName(EToonTeam Team)
{
	return Team == EToonTeam::Blue ? LOCTEXT("TeamBlue", "Blue team") : Team == EToonTeam::Red ? LOCTEXT("TeamRed", "Red team") : FText::GetEmpty();
}

FLinearColor UToonData::PlayerColor(int32 Index)
{
	// Far apart in hue and in brightness, so they stay readable for colour-blind players too. The clearest ten come first.
	static const FColor Colors[ColorCount] =
	{
		FColor(38, 166, 242),  // blue, the original Toon Tank
		FColor(240, 72, 72),   // red
		FColor(255, 200, 40),  // yellow
		FColor(70, 200, 105),  // green
		FColor(170, 95, 235),  // purple
		FColor(255, 135, 35),  // orange
		FColor(245, 245, 245), // white
		FColor(255, 120, 190), // pink
		FColor(45, 212, 196),  // turquoise
		FColor(150, 100, 62),  // brown
		FColor(186, 230, 60),  // lime
		FColor(54, 78, 184),   // navy
		FColor(150, 38, 70),   // maroon
		FColor(30, 120, 82),   // forest
		FColor(80, 86, 106),   // graphite
		FColor(230, 200, 150), // sand
	};
	return FLinearColor(Colors[FMath::Abs(Index) % ColorCount]);
}

FText UToonData::PickupName(EToonPickupType Type)
{
	switch (Type)
	{
	case EToonPickupType::Fuel:        return LOCTEXT("Fuel", "Fuel");
	case EToonPickupType::Health:      return LOCTEXT("Health", "Health");
	case EToonPickupType::Ammo:        return LOCTEXT("Ammo", "Ammo");
	case EToonPickupType::Speed:       return LOCTEXT("Speed", "Speed Up");
	case EToonPickupType::Shield:      return LOCTEXT("Shield", "Shield");
	case EToonPickupType::Radar:       return LOCTEXT("Radar", "Radar");
	case EToonPickupType::Damage:      return LOCTEXT("Damage", "Damage Up");
	default:                       return FText::GetEmpty();
	}
}

FLinearColor UToonData::PickupColor(EToonPickupType Type)
{
	switch (Type)
	{
	case EToonPickupType::Fuel:        return FLinearColor(FColor(255, 170, 30));
	case EToonPickupType::Health:      return FLinearColor(FColor(80, 210, 110));
	case EToonPickupType::Ammo:        return FLinearColor(FColor(214, 190, 90));
	case EToonPickupType::Speed:       return FLinearColor(FColor(255, 225, 60));
	case EToonPickupType::Shield:      return FLinearColor(FColor(80, 190, 255));
	case EToonPickupType::Radar:       return FLinearColor(FColor(120, 255, 190));
	case EToonPickupType::Damage:      return FLinearColor(FColor(235, 70, 90));
	default:                       return FLinearColor::White;
	}
}

const TCHAR* UToonData::PickupKey(EToonPickupType Type)
{
	switch (Type)
	{
	case EToonPickupType::Fuel:        return TEXT("Fuel");
	case EToonPickupType::Health:      return TEXT("Health");
	case EToonPickupType::Ammo:        return TEXT("Ammo");
	case EToonPickupType::Speed:       return TEXT("Speed");
	case EToonPickupType::Shield:      return TEXT("Shield");
	case EToonPickupType::Radar:       return TEXT("Radar");
	case EToonPickupType::Damage:      return TEXT("Damage");
	default:                       return TEXT("Fuel");
	}
}

#undef LOCTEXT_NAMESPACE

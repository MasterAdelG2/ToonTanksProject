// One place to get tanks, arenas and art. Keeps what it loads in memory for the whole session.

#pragma once

#include "CoreMinimal.h"
#include "Core/ToonTypes.h"
#include "Styling/SlateBrush.h"
#include "Subsystems/EngineSubsystem.h"
#include "ToonData.generated.h"

class UMaterialInstanceDynamic;
class UMaterialInterface;
class USoundBase;
class UStaticMesh;
class UTexture2D;

/** How an ability is shown in the lobby and on its button. */
struct FToonAbilityInfo
{
	FText Name;
	FText Hint;

	/** Name of its icon. */
	const TCHAR* Icon = TEXT("Fire");
};

UCLASS()
class TOONTANKS_API UToonData : public UEngineSubsystem
{
	GENERATED_BODY()

public:
	static UToonData& Get();

	virtual void Deinitialize() override;

	/** Never empty: a missing table is reported and replaced by one default row. */
	const TArray<FToonTankRow>& GetTanks();
	const TArray<FToonArenaRow>& GetArenas();

	const FToonTankRow& GetTank(int32 Index);
	const FToonArenaRow& GetArena(int32 Index);

	// Art lives under /Game/ToonTanks and is looked up by short name, e.g. Mesh("SM_FuelCan"), Icon("Fuel").
	UStaticMesh* Mesh(const FString& Name);
	UMaterialInterface* Material(const FString& Name);
	USoundBase* Sound(const FString& Name);
	UTexture2D* Icon(const FString& Name);

	/** An icon ready for the interface. Never null, and valid for the whole session. */
	const FSlateBrush* IconBrush(const FString& Name);

	/** Logo, title image and the like, from UI/Brand. Tools/build_brand.ps1 makes them. */
	const FSlateBrush* BrandPicture(const FString& Name);

	/** The tank's picture for the lobby: icon T_Tank_<row name>. */
	const FSlateBrush* TankPicture(int32 Index);

	/** A small map of an arena, painted from its layout the first time it is needed. */
	const FSlateBrush* ArenaPicture(int32 Index);

	/** A piece of a camouflage pattern in shades of grey. Tint it with a player colour. */
	const FSlateBrush* SkinPicture(int32 Index);

	/** Player colours. Everyone in a match has a different one, so there are more than players. */
	static constexpr int32 ColorCount = 16;
	static FLinearColor PlayerColor(int32 Index);

	/** Camouflage patterns, counting plain paint as number 0. */
	static constexpr int32 SkinCount = 8;

	/** What a tank is painted with: its player's colour, darkened by the camouflage. */
	UMaterialInstanceDynamic* MakePaint(UObject* Owner, int32 ColorIndex, int32 SkinIndex);

	/** One bright colour without any shading. */
	UMaterialInstanceDynamic* MakeFlat(UObject* Owner, const FLinearColor& Color);

	/** A see-through bubble that is bright at the rim. */
	UMaterialInstanceDynamic* MakeBubble(UObject* Owner, const FLinearColor& Color, float Strength);

	static FToonAbilityInfo Describe(EToonPassive Passive);
	static FToonAbilityInfo Describe(EToonActive Active);

	static FLinearColor TeamColor(EToonTeam Team);
	static FText TeamName(EToonTeam Team);

	static FText PickupName(EToonPickupType Type);
	static FLinearColor PickupColor(EToonPickupType Type);
	static const TCHAR* PickupKey(EToonPickupType Type);

private:
	UObject* LoadCached(UClass* Class, const FString& Path);

	/** One brush per key, made from a texture the first time. */
	const FSlateBrush* PictureBrush(const FString& Key, UTexture2D* (*Find)(UToonData&, const FString&), const FString& Name);
	void ReloadTables();
	UTexture2D* SkinTexture(int32 Index);

	UPROPERTY(Transient)
	TMap<FString, TObjectPtr<UObject>> Cache;

	TMap<FString, TSharedPtr<FSlateBrush>> Brushes;

	TArray<FToonTankRow> Tanks;
	TArray<FName> TankNames; // row names, same order
	TArray<FToonArenaRow> Arenas;
};

#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "WeaponComponent.generated.h"

class ABulletProjectile;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnWeaponFired, ABulletProjectile*, Projectile);

/**
 * Firing rules and aiming for any pawn that has a controller.
 * The component's own transform is the muzzle.
 */
UCLASS(ClassGroup = (Weapon), meta = (BlueprintSpawnableComponent))
class LASTROUND_API UWeaponComponent : public USceneComponent
{
	GENERATED_BODY()

public:
	/** Fires toward the owner's view center. Returns false if no bullet was spawned. */
	UFUNCTION(BlueprintCallable, Category = "Weapon")
	bool TryFire();

	UFUNCTION(BlueprintPure, Category = "Weapon")
	bool CanFire() const;

	UPROPERTY(BlueprintAssignable, Category = "Weapon")
	FOnWeaponFired OnFired;

private:
	UPROPERTY(EditDefaultsOnly, Category = "Weapon")
	TSubclassOf<ABulletProjectile> ProjectileClass;

	UPROPERTY(EditDefaultsOnly, Category = "Weapon", meta = (ClampMin = "0.0", Units = "s"))
	float FireInterval = 0.3f;

	/** How far to look for the point under the crosshair. */
	UPROPERTY(EditDefaultsOnly, Category = "Weapon|Aim", meta = (ClampMin = "1.0", Units = "cm"))
	float AimTraceDistance = 10000.0f;

	/** Targets closer to the muzzle than this are shot from the view point instead. */
	UPROPERTY(EditDefaultsOnly, Category = "Weapon|Aim", meta = (ClampMin = "0.0", Units = "cm"))
	float MinMuzzleAimDistance = 100.0f;

	double NextFireTime = 0.0;
};

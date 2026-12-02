#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "WeaponComponent.generated.h"

class ABulletProjectile;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnWeaponFired, ABulletProjectile*, Projectile);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnWeaponEvent);

/**
 * Firing and recall rules for a pawn with a controller. The weapon owns one bullet for its whole
 * life and can only fire while that bullet is inside it. The component's own transform is the
 * muzzle, and also where a recalled bullet is caught.
 */
UCLASS(ClassGroup = (Weapon), meta = (BlueprintSpawnableComponent))
class LASTROUND_API UWeaponComponent : public USceneComponent
{
	GENERATED_BODY()

public:
	/** Fires toward the owner's view center. Returns false if the bullet is not in the weapon. */
	UFUNCTION(BlueprintCallable, Category = "Weapon")
	bool TryFire();

	/** Calls the bullet back. Returns false if it is already in the weapon or already returning. */
	UFUNCTION(BlueprintCallable, Category = "Weapon")
	bool TryRecall();

	UFUNCTION(BlueprintPure, Category = "Weapon")
	bool CanFire() const;

	UFUNCTION(BlueprintPure, Category = "Weapon")
	ABulletProjectile* GetBullet() const { return Bullet; }

	UPROPERTY(BlueprintAssignable, Category = "Weapon")
	FOnWeaponFired OnFired;

	/** The player tried to fire while the bullet was away. */
	UPROPERTY(BlueprintAssignable, Category = "Weapon")
	FOnWeaponEvent OnFireDenied;

	UPROPERTY(BlueprintAssignable, Category = "Weapon")
	FOnWeaponEvent OnRecalled;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	void SpawnBullet();

	/** Recovery: if the bullet is lost for any reason, a new one replaces it so recall never gets stuck. */
	UFUNCTION()
	void HandleBulletDestroyed(AActor* DestroyedActor);

	UPROPERTY(EditDefaultsOnly, Category = "Weapon")
	TSubclassOf<ABulletProjectile> ProjectileClass;

	/** How far to look for the point under the crosshair. */
	UPROPERTY(EditDefaultsOnly, Category = "Weapon|Aim", meta = (ClampMin = "1.0", Units = "cm"))
	float AimTraceDistance = 10000.0f;

	/** Targets closer to the muzzle than this are shot from the view point instead. */
	UPROPERTY(EditDefaultsOnly, Category = "Weapon|Aim", meta = (ClampMin = "0.0", Units = "cm"))
	float MinMuzzleAimDistance = 100.0f;

	UPROPERTY(Transient)
	TObjectPtr<ABulletProjectile> Bullet;
};

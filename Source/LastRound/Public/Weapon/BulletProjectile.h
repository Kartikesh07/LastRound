#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "BulletProjectile.generated.h"

class UProjectileMovementComponent;
class USceneComponent;
class USphereComponent;
class UStaticMeshComponent;

UENUM(BlueprintType)
enum class EBulletState : uint8
{
	/** Inside the weapon, hidden and inert. */
	Ready,
	/** Travelling toward its initial target. */
	InFlight,
	/** Resting where it landed, possibly attached to what it hit. */
	Embedded,
	/** Homing back to the weapon and damaging whatever it passes through. */
	Returning,
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnBulletImpact, const FHitResult&, Hit);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnBulletStateChanged, EBulletState, NewState);

/**
 * The player's single reusable bullet. It is spawned once and never destroyed by gameplay:
 * it is fired, comes to rest, is recalled and is caught again by its weapon.
 */
UCLASS(Abstract)
class LASTROUND_API ABulletProjectile : public AActor
{
	GENERATED_BODY()

public:
	ABulletProjectile();

	virtual void Tick(float DeltaSeconds) override;

	USphereComponent* GetCollisionComponent() const { return Collision; }

	UFUNCTION(BlueprintPure, Category = "Projectile")
	EBulletState GetState() const { return State; }

	/** Ready -> InFlight. Returns false if the bullet is not in the weapon. */
	bool Launch(const FVector& Location, const FVector& Direction);

	/** InFlight or Embedded -> Returning. The bullet homes on CatchPoint's live location. */
	bool Recall(USceneComponent* CatchPoint);

	/** Puts the bullet back into the weapon from any state. */
	void ReturnToWeapon();

	/** Broadcast once, on the blocking hit that ends the flight. */
	UPROPERTY(BlueprintAssignable, Category = "Projectile")
	FOnBulletImpact OnImpact;

	UPROPERTY(BlueprintAssignable, Category = "Projectile")
	FOnBulletStateChanged OnStateChanged;

protected:
	virtual void PostInitializeComponents() override;

private:
	UFUNCTION()
	void HandleStop(const FHitResult& Hit);

	void SetState(EBulletState NewState);
	/** Stops moving and rests where it is, with collision off so nothing bumps into it. */
	void Rest();
	void EndFlight();
	void DamageAlong(const FVector& From, const FVector& To);

	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<USphereComponent> Collision;

	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UStaticMeshComponent> Mesh;

	/** Speed is configured on this component (Initial Speed and Max Speed); the return flight uses it too. */
	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UProjectileMovementComponent> Movement;

	/** A missed shot comes to rest in the air after this distance and waits to be recalled. */
	UPROPERTY(EditDefaultsOnly, Category = "Projectile", meta = (ClampMin = "1.0", Units = "cm"))
	float MaxTravelDistance = 10000.0f;

	UPROPERTY(EditDefaultsOnly, Category = "Projectile", meta = (ClampMin = "0.0"))
	float Damage = 1.0f;

	/** The bullet enters the weapon once it is this close to the catch point. */
	UPROPERTY(EditDefaultsOnly, Category = "Projectile|Recall", meta = (ClampMin = "1.0", Units = "cm"))
	float CatchRadius = 50.0f;

	/** Safety net: a return that takes longer than this is completed instantly. */
	UPROPERTY(EditDefaultsOnly, Category = "Projectile|Recall", meta = (ClampMin = "0.1", Units = "s"))
	float MaxReturnTime = 8.0f;

	EBulletState State = EBulletState::Ready;
	FTimerHandle TravelTimer;
	TWeakObjectPtr<USceneComponent> ReturnTarget;
	TSet<TWeakObjectPtr<AActor>> DamagedThisRecall;
	float ReturnElapsed = 0.0f;
};

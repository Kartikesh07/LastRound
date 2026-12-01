#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "BulletProjectile.generated.h"

class UProjectileMovementComponent;
class USphereComponent;
class UStaticMeshComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnBulletImpact, const FHitResult&, Hit);

/** Flies in a straight line, damages the first thing it hits and removes itself. */
UCLASS(Abstract)
class LASTROUND_API ABulletProjectile : public AActor
{
	GENERATED_BODY()

public:
	ABulletProjectile();

	USphereComponent* GetCollisionComponent() const { return Collision; }

	/** Broadcast once, on the blocking hit that ends the flight. */
	UPROPERTY(BlueprintAssignable, Category = "Projectile")
	FOnBulletImpact OnImpact;

protected:
	virtual void PostInitializeComponents() override;
	virtual void BeginPlay() override;

private:
	UFUNCTION()
	void HandleStop(const FHitResult& Hit);

	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<USphereComponent> Collision;

	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UStaticMeshComponent> Mesh;

	/** Speed is configured on this component (Initial Speed and Max Speed). */
	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UProjectileMovementComponent> Movement;

	UPROPERTY(EditDefaultsOnly, Category = "Projectile", meta = (ClampMin = "1.0", Units = "cm"))
	float MaxTravelDistance = 10000.0f;

	UPROPERTY(EditDefaultsOnly, Category = "Projectile", meta = (ClampMin = "0.0"))
	float Damage = 1.0f;
};

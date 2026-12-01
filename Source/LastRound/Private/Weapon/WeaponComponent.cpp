#include "Weapon/WeaponComponent.h"

#include "Components/SphereComponent.h"
#include "Engine/World.h"
#include "GameFramework/Controller.h"
#include "GameFramework/Pawn.h"
#include "Weapon/BulletProjectile.h"

bool UWeaponComponent::CanFire() const
{
	const UWorld* World = GetWorld();
	return World && ProjectileClass && World->GetTimeSeconds() >= NextFireTime;
}

bool UWeaponComponent::TryFire()
{
	APawn* Shooter = Cast<APawn>(GetOwner());
	const AController* Controller = Shooter ? Shooter->GetController() : nullptr;
	if (!Controller || !CanFire())
	{
		return false;
	}

	UWorld* World = GetWorld();
	FVector ViewLocation;
	FRotator ViewRotation;
	Controller->GetPlayerViewPoint(ViewLocation, ViewRotation);
	const FVector ViewDirection = ViewRotation.Vector();
	const FVector TraceEnd = ViewLocation + ViewDirection * AimTraceDistance;

	// Query with the bullet's own collision so the aim point is something the bullet can actually hit.
	const USphereComponent* BulletCollision = ProjectileClass.GetDefaultObject()->GetCollisionComponent();
	const FName BulletProfile = BulletCollision->GetCollisionProfileName();
	const FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(WeaponAim), false, Shooter);

	FHitResult AimHit;
	const bool bAimHit = World->LineTraceSingleByProfile(AimHit, ViewLocation, TraceEnd, BulletProfile, QueryParams);
	const FVector AimPoint = bAimHit ? AimHit.ImpactPoint : TraceEnd;

	FVector SpawnLocation = GetComponentLocation();
	FHitResult MuzzleHit;
	const bool bMuzzleObstructed = World->SweepSingleByProfile(MuzzleHit, ViewLocation, SpawnLocation, FQuat::Identity,
		BulletProfile, FCollisionShape::MakeSphere(BulletCollision->GetScaledSphereRadius()), QueryParams);
	const bool bTargetTooClose = FVector::DotProduct(AimPoint - SpawnLocation, ViewDirection) < MinMuzzleAimDistance;
	if (bMuzzleObstructed || bTargetTooClose)
	{
		// Firing from the muzzle here would pass through geometry or send the bullet off at a steep angle.
		SpawnLocation = ViewLocation;
	}

	FActorSpawnParameters SpawnParams;
	SpawnParams.Owner = Shooter;
	SpawnParams.Instigator = Shooter;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	ABulletProjectile* Projectile = World->SpawnActor<ABulletProjectile>(
		ProjectileClass, SpawnLocation, (AimPoint - SpawnLocation).Rotation(), SpawnParams);
	if (!Projectile)
	{
		return false;
	}

	NextFireTime = World->GetTimeSeconds() + FireInterval;
	OnFired.Broadcast(Projectile);
	return true;
}

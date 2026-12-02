#include "Weapon/WeaponComponent.h"

#include "Components/SphereComponent.h"
#include "Engine/World.h"
#include "GameFramework/Controller.h"
#include "GameFramework/Pawn.h"
#include "Weapon/BulletProjectile.h"

void UWeaponComponent::BeginPlay()
{
	Super::BeginPlay();
	SpawnBullet();
}

void UWeaponComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (Bullet)
	{
		Bullet->OnDestroyed.RemoveDynamic(this, &UWeaponComponent::HandleBulletDestroyed);
		Bullet->Destroy();
		Bullet = nullptr;
	}

	Super::EndPlay(EndPlayReason);
}

void UWeaponComponent::SpawnBullet()
{
	UWorld* World = GetWorld();
	APawn* Shooter = Cast<APawn>(GetOwner());
	if (!World || !Shooter || !ProjectileClass)
	{
		return;
	}

	FActorSpawnParameters SpawnParams;
	SpawnParams.Owner = Shooter;
	SpawnParams.Instigator = Shooter;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	// Location only: the muzzle's scale must not leak into the bullet's size.
	Bullet = World->SpawnActor<ABulletProjectile>(ProjectileClass, GetComponentLocation(), GetComponentRotation(), SpawnParams);
	if (Bullet)
	{
		Bullet->OnDestroyed.AddDynamic(this, &UWeaponComponent::HandleBulletDestroyed);
	}
}

void UWeaponComponent::HandleBulletDestroyed(AActor* DestroyedActor)
{
	Bullet = nullptr;

	const UWorld* World = GetWorld();
	if (World && !World->bIsTearingDown && IsValid(GetOwner()))
	{
		SpawnBullet();
	}
}

bool UWeaponComponent::CanFire() const
{
	return Bullet && Bullet->GetState() == EBulletState::Ready;
}

bool UWeaponComponent::TryRecall()
{
	if (!Bullet || !Bullet->Recall(this))
	{
		return false;
	}

	OnRecalled.Broadcast();
	return true;
}

bool UWeaponComponent::TryFire()
{
	APawn* Shooter = Cast<APawn>(GetOwner());
	const AController* Controller = Shooter ? Shooter->GetController() : nullptr;
	if (!Controller)
	{
		return false;
	}

	if (!CanFire())
	{
		OnFireDenied.Broadcast();
		return false;
	}

	UWorld* World = GetWorld();
	FVector ViewLocation;
	FRotator ViewRotation;
	Controller->GetPlayerViewPoint(ViewLocation, ViewRotation);
	const FVector ViewDirection = ViewRotation.Vector();
	const FVector TraceEnd = ViewLocation + ViewDirection * AimTraceDistance;

	// Query with the bullet's own collision so the aim point is something the bullet can actually hit.
	// The class default is used because the live bullet has its collision switched off while it is ready.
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

	if (!Bullet->Launch(SpawnLocation, AimPoint - SpawnLocation))
	{
		return false;
	}

	OnFired.Broadcast(Bullet);
	return true;
}

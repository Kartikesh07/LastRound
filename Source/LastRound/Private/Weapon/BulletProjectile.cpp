#include "Weapon/BulletProjectile.h"

#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "Kismet/GameplayStatics.h"

ABulletProjectile::ABulletProjectile()
{
	PrimaryActorTick.bCanEverTick = false;

	Collision = CreateDefaultSubobject<USphereComponent>(TEXT("Collision"));
	Collision->InitSphereRadius(3.0f);
	Collision->SetCollisionProfileName(TEXT("Projectile"));
	Collision->CanCharacterStepUpOn = ECB_No;
	SetRootComponent(Collision);

	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	Mesh->SetupAttachment(Collision);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetCastShadow(false);

	Movement = CreateDefaultSubobject<UProjectileMovementComponent>(TEXT("Movement"));
	Movement->InitialSpeed = 18000.0f;
	Movement->MaxSpeed = 18000.0f;
	Movement->ProjectileGravityScale = 0.0f;
	Movement->bRotationFollowsVelocity = true;
}

void ABulletProjectile::PostInitializeComponents()
{
	Super::PostInitializeComponents();

	if (APawn* Shooter = GetInstigator())
	{
		Collision->IgnoreActorWhenMoving(Shooter, true);
	}
	Movement->OnProjectileStop.AddDynamic(this, &ABulletProjectile::HandleStop);
}

void ABulletProjectile::BeginPlay()
{
	Super::BeginPlay();

	// Speed is constant and gravity is off, so travel distance maps directly to lifetime.
	if (Movement->InitialSpeed > 0.0f)
	{
		SetLifeSpan(MaxTravelDistance / Movement->InitialSpeed);
	}
}

void ABulletProjectile::HandleStop(const FHitResult& Hit)
{
	if (AActor* HitActor = Hit.GetActor())
	{
		// Velocity is already zero here, so take the direction from the sweep.
		const FVector ShotDirection = (Hit.TraceEnd - Hit.TraceStart).GetSafeNormal();
		UGameplayStatics::ApplyPointDamage(HitActor, Damage, ShotDirection, Hit, GetInstigatorController(), this, nullptr);
	}

	OnImpact.Broadcast(Hit);
	Destroy();
}

#include "Weapon/BulletProjectile.h"

#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"

ABulletProjectile::ABulletProjectile()
{
	// Ticks only while returning, to home on the moving weapon.
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;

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
	Movement->bAutoActivate = false;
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

	ReturnToWeapon();
}

bool ABulletProjectile::Launch(const FVector& Location, const FVector& Direction)
{
	if (State != EBulletState::Ready || Direction.IsNearlyZero())
	{
		return false;
	}

	SetActorLocationAndRotation(Location, Direction.Rotation(), false, nullptr, ETeleportType::TeleportPhysics);
	SetActorHiddenInGame(false);
	Collision->SetCollisionEnabled(ECollisionEnabled::QueryOnly);

	// A stopped projectile component has released its updated component.
	Movement->SetUpdatedComponent(Collision);
	Movement->Velocity = Direction.GetSafeNormal() * Movement->InitialSpeed;
	Movement->UpdateComponentVelocity();
	Movement->Activate(true);

	// Speed is constant and gravity is off, so travel distance maps directly to time.
	GetWorldTimerManager().SetTimer(TravelTimer, this, &ABulletProjectile::EndFlight, MaxTravelDistance / Movement->InitialSpeed);

	SetState(EBulletState::InFlight);
	return true;
}

bool ABulletProjectile::Recall(USceneComponent* CatchPoint)
{
	if (!CatchPoint || (State != EBulletState::InFlight && State != EBulletState::Embedded))
	{
		return false;
	}

	Rest();
	// Leave whatever it was stuck in; this is a no-op when it is not attached.
	DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);

	ReturnTarget = CatchPoint;
	DamagedThisRecall.Reset();
	ReturnElapsed = 0.0f;
	SetActorTickEnabled(true);
	SetState(EBulletState::Returning);
	return true;
}

void ABulletProjectile::ReturnToWeapon()
{
	Rest();
	DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	SetActorTickEnabled(false);
	ReturnTarget.Reset();
	SetActorHiddenInGame(true);
	SetState(EBulletState::Ready);
}

void ABulletProjectile::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	const USceneComponent* CatchPoint = ReturnTarget.Get();
	if (State != EBulletState::Returning || !CatchPoint)
	{
		ReturnToWeapon();
		return;
	}

	ReturnElapsed += DeltaSeconds;

	const FVector Start = GetActorLocation();
	const FVector Goal = CatchPoint->GetComponentLocation();
	const FVector ToGoal = Goal - Start;
	const double Step = Movement->InitialSpeed * DeltaSeconds;
	const FVector End = ToGoal.SizeSquared() <= FMath::Square(Step) ? Goal : Start + ToGoal.GetSafeNormal() * Step;

	// Recall passes through level geometry, so only pawns are queried along the way.
	DamageAlong(Start, End);
	SetActorLocationAndRotation(End, ToGoal.Rotation(), false, nullptr, ETeleportType::TeleportPhysics);

	if (FVector::DistSquared(End, Goal) <= FMath::Square(CatchRadius) || ReturnElapsed >= MaxReturnTime)
	{
		ReturnToWeapon();
	}
}

void ABulletProjectile::HandleStop(const FHitResult& Hit)
{
	if (State != EBulletState::InFlight)
	{
		return;
	}

	Rest();

	AActor* HitActor = Hit.GetActor();
	if (HitActor)
	{
		// Velocity is already zero here, so take the direction from the sweep.
		const FVector ShotDirection = (Hit.TraceEnd - Hit.TraceStart).GetSafeNormal();
		UGameplayStatics::ApplyPointDamage(HitActor, Damage, ShotDirection, Hit, GetInstigatorController(), this, nullptr);
	}

	// Ride along with things that move. The engine detaches us if the host is destroyed,
	// which leaves the bullet at its last position.
	UPrimitiveComponent* HitComponent = Hit.GetComponent();
	if (IsValid(HitActor) && HitComponent && HitComponent->Mobility == EComponentMobility::Movable)
	{
		AttachToComponent(HitComponent, FAttachmentTransformRules::KeepWorldTransform);
	}

	OnImpact.Broadcast(Hit);
	SetState(EBulletState::Embedded);
}

void ABulletProjectile::EndFlight()
{
	// Missed everything within range: hang in the air until recalled.
	if (State == EBulletState::InFlight)
	{
		Rest();
		SetState(EBulletState::Embedded);
	}
}

void ABulletProjectile::Rest()
{
	GetWorldTimerManager().ClearTimer(TravelTimer);
	Movement->StopMovementImmediately();
	Movement->Deactivate();
	Collision->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

void ABulletProjectile::DamageAlong(const FVector& From, const FVector& To)
{
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(BulletReturn), false, this);
	QueryParams.AddIgnoredActor(GetInstigator());

	TArray<FHitResult> Hits;
	GetWorld()->SweepMultiByObjectType(Hits, From, To, FQuat::Identity, FCollisionObjectQueryParams(ECC_Pawn),
		FCollisionShape::MakeSphere(Collision->GetScaledSphereRadius()), QueryParams);

	const FVector Direction = (To - From).GetSafeNormal();
	for (const FHitResult& Hit : Hits)
	{
		AActor* HitActor = Hit.GetActor();
		if (HitActor && !DamagedThisRecall.Contains(HitActor))
		{
			DamagedThisRecall.Add(HitActor);
			UGameplayStatics::ApplyPointDamage(HitActor, Damage, Direction, Hit, GetInstigatorController(), this, nullptr);
		}
	}
}

void ABulletProjectile::SetState(EBulletState NewState)
{
	if (State != NewState)
	{
		State = NewState;
		OnStateChanged.Broadcast(State);
	}
}

#include "Player/LastRoundMovementComponent.h"

#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"

namespace
{
	const FName WallRunTag(TEXT("WallRunnable"));
	constexpr double MaxWallNormalZ = 0.2;
	constexpr double MinContinuousWallDot = 0.85;
	constexpr double ProbeRadius = 8.0;
	constexpr double WallClearance = 3.0;
	constexpr double MaxWallCorrectionSpeed = 150.0;
	constexpr double MaxWallRiseSpeed = 120.0;
	constexpr double MaxWallFallSpeed = 180.0;
	constexpr double WallJumpMomentum = 0.75;
	constexpr float WallReattachDelay = 0.25f;
}

void ULastRoundMovementComponent::SetWallRunInput(bool bForwardHeld)
{
	bWallRunForwardHeld = bForwardHeld;
}

bool ULastRoundMovementComponent::IsWallRunning() const
{
	return MovementMode == MOVE_Custom && CustomMovementMode == WallRunMode;
}

FVector ULastRoundMovementComponent::GetWallRunNormal() const
{
	return IsWallRunning() ? WallNormal : FVector::ZeroVector;
}

bool ULastRoundMovementComponent::TryWallJump()
{
	if (!IsWallRunning())
	{
		return false;
	}

	const FVector ExitVelocity = FVector(Velocity.X, Velocity.Y, 0.0) * WallJumpMomentum
		+ WallNormal * WallJumpOutSpeed + FVector::UpVector * WallJumpUpSpeed;
	SetMovementMode(MOVE_Falling);
	Velocity = ExitVelocity;
	return true;
}

bool ULastRoundMovementComponent::FindWall(const FVector& Direction, FHitResult& Hit) const
{
	const FVector Start = UpdatedComponent->GetComponentLocation();
	const double Reach = CharacterOwner->GetCapsuleComponent()->GetScaledCapsuleRadius() + WallRunReach;
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(WallRun), false, CharacterOwner);
	FCollisionResponseParams ResponseParams;
	InitCollisionParams(QueryParams, ResponseParams);
	if (!GetWorld()->SweepSingleByChannel(Hit, Start, Start + Direction * Reach, FQuat::Identity,
		UpdatedComponent->GetCollisionObjectType(), FCollisionShape::MakeSphere(ProbeRadius), QueryParams, ResponseParams)
		|| !Hit.IsValidBlockingHit() || FMath::Abs(Hit.ImpactNormal.Z) > MaxWallNormalZ)
	{
		return false;
	}

	const UPrimitiveComponent* Wall = Hit.GetComponent();
	const AActor* WallActor = Hit.GetActor();
	return Wall && (Wall->ComponentHasTag(WallRunTag) || (WallActor && WallActor->ActorHasTag(WallRunTag)));
}

bool ULastRoundMovementComponent::TryStartWallRun()
{
	const double HorizontalSpeed = Velocity.Size2D();
	if (!bWallRunForwardHeld || CharacterOwner->bIsCrouched || HorizontalSpeed < MinWallRunSpeed
		|| HasAnimRootMotion() || CurrentRootMotion.HasOverrideVelocity())
	{
		return false;
	}

	const FVector Side = FVector::CrossProduct(FVector::UpVector, Velocity.GetSafeNormal2D());
	FHitResult BestHit;
	FVector BestVelocity = FVector::ZeroVector;
	for (const FVector& Direction : {Side, -Side})
	{
		FHitResult Hit;
		if (FindWall(Direction, Hit) && Hit.GetComponent() != LastRunWall.Get())
		{
			const FVector Normal = Hit.ImpactNormal.GetSafeNormal2D();
			const FVector AlongWall = FVector::VectorPlaneProject(FVector(Velocity.X, Velocity.Y, 0.0), Normal);
			const double AlongSpeed = AlongWall.Size();
			if (AlongSpeed >= MinWallRunSpeed && AlongSpeed >= HorizontalSpeed * 0.65
				&& (!BestHit.bBlockingHit || Hit.Distance < BestHit.Distance))
			{
				BestHit = Hit;
				BestVelocity = AlongWall;
			}
		}
	}

	if (!BestHit.bBlockingHit)
	{
		return false;
	}

	RunWall = BestHit.GetComponent();
	WallNormal = BestHit.ImpactNormal.GetSafeNormal2D();
	WallRunTimeRemaining = MaxWallRunDuration;
	BestVelocity.Z = FMath::Clamp(Velocity.Z, -MaxWallFallSpeed, MaxWallRiseSpeed);
	Velocity = BestVelocity;
	SetMovementMode(MOVE_Custom, WallRunMode);
	return IsWallRunning();
}

void ULastRoundMovementComponent::PhysFalling(float DeltaTime, int32 Iterations)
{
	if (DeltaTime >= MIN_TICK_TIME && Iterations < MaxSimulationIterations)
	{
		if (LastRunWall.IsValid())
		{
			ReattachTimeRemaining -= DeltaTime;
			FHitResult Hit;
			if (ReattachTimeRemaining <= 0.0f
				&& (!FindWall(-LastWallNormal, Hit) || Hit.GetComponent() != LastRunWall.Get()))
			{
				LastRunWall.Reset();
			}
		}

		if (TryStartWallRun())
		{
			StartNewPhysics(DeltaTime, Iterations);
			return;
		}
	}

	Super::PhysFalling(DeltaTime, Iterations);
}

void ULastRoundMovementComponent::PhysCustom(float DeltaTime, int32 Iterations)
{
	if (IsWallRunning())
	{
		PhysWallRun(DeltaTime, Iterations);
		return;
	}

	Super::PhysCustom(DeltaTime, Iterations);
}

void ULastRoundMovementComponent::PhysWallRun(float DeltaTime, int32 Iterations)
{
	float RemainingTime = DeltaTime;
	while (RemainingTime >= MIN_TICK_TIME && Iterations < MaxSimulationIterations && HasValidData())
	{
		FHitResult WallHit;
		if (!bWallRunForwardHeld || WallRunTimeRemaining < MIN_TICK_TIME || HasAnimRootMotion()
			|| CurrentRootMotion.HasOverrideVelocity() || !FindWall(-WallNormal, WallHit)
			|| FVector::DotProduct(WallHit.ImpactNormal, WallNormal) < MinContinuousWallDot)
		{
			FallFromWall(RemainingTime, Iterations);
			return;
		}

		const FVector NewNormal = WallHit.ImpactNormal.GetSafeNormal2D();
		const FVector AlongWall = FVector::VectorPlaneProject(FVector(Velocity.X, Velocity.Y, 0.0), NewNormal);
		if (AlongWall.SizeSquared() < FMath::Square(MinWallRunSpeed - 1.0f))
		{
			FallFromWall(RemainingTime, Iterations);
			return;
		}

		WallNormal = NewNormal;
		RunWall = WallHit.GetComponent();
		++Iterations;
		const float Step = FMath::Min(WallRunTimeRemaining, GetSimulationTimeStep(RemainingTime, Iterations));
		RemainingTime -= Step;
		WallRunTimeRemaining -= Step;
		const double OldVerticalSpeed = Velocity.Z;
		Velocity = AlongWall;
		Velocity.Z = FMath::Max(OldVerticalSpeed + GetGravityZ() * WallRunGravityScale * Step, -MaxWallFallSpeed);

		const FVector Center = UpdatedComponent->GetComponentLocation();
		const double WallDistance = FVector::DotProduct(Center - WallHit.ImpactPoint, WallNormal);
		const double TargetDistance = CharacterOwner->GetCapsuleComponent()->GetScaledCapsuleRadius() + WallClearance;
		const double MaxCorrection = MaxWallCorrectionSpeed * Step;
		const double Correction = FMath::Clamp(TargetDistance - WallDistance, -MaxCorrection, MaxCorrection);
		const FVector Delta = Velocity * Step + WallNormal * Correction;

		FHitResult MoveHit;
		SafeMoveUpdatedComponent(Delta, UpdatedComponent->GetComponentQuat(), true, MoveHit);
		if (!HasValidData() || !IsWallRunning())
		{
			return;
		}
		if (!MoveHit.IsValidBlockingHit())
		{
			continue;
		}

		float UnusedFraction = 1.0f - MoveHit.Time;
		const bool bHitRunSurface = MoveHit.GetComponent() == RunWall.Get()
			&& FVector::DotProduct(MoveHit.ImpactNormal, WallNormal) >= MinContinuousWallDot;
		if (bHitRunSurface)
		{
			const float AppliedFraction = SlideAlongSurface(Delta, UnusedFraction, MoveHit.Normal, MoveHit, false);
			UnusedFraction *= 1.0f - AppliedFraction;
			if (!HasValidData() || !IsWallRunning())
			{
				return;
			}
			if (!MoveHit.IsValidBlockingHit())
			{
				continue;
			}
		}

		RemainingTime += Step * UnusedFraction;
		if (IsValidLandingSpot(UpdatedComponent->GetComponentLocation(), MoveHit))
		{
			SetMovementMode(MOVE_Falling);
			ProcessLanded(MoveHit, RemainingTime, Iterations);
			return;
		}

		HandleImpact(MoveHit, Step, Delta);
		if (HasValidData() && IsWallRunning())
		{
			FallFromWall(RemainingTime, Iterations);
		}
		return;
	}

	if (WallRunTimeRemaining < MIN_TICK_TIME && IsWallRunning())
	{
		FallFromWall(RemainingTime, Iterations);
	}
}

void ULastRoundMovementComponent::FallFromWall(float RemainingTime, int32 Iterations)
{
	SetMovementMode(MOVE_Falling);
	StartNewPhysics(RemainingTime, Iterations);
}

void ULastRoundMovementComponent::OnMovementModeChanged(EMovementMode PreviousMovementMode, uint8 PreviousCustomMode)
{
	if (PreviousMovementMode == MOVE_Custom && PreviousCustomMode == WallRunMode && !IsWallRunning())
	{
		LastRunWall = RunWall;
		LastWallNormal = WallNormal;
		ReattachTimeRemaining = WallReattachDelay;
		RunWall.Reset();
		WallNormal = FVector::ZeroVector;
		WallRunTimeRemaining = 0.0f;
	}
	if (IsMovingOnGround())
	{
		LastRunWall.Reset();
	}

	Super::OnMovementModeChanged(PreviousMovementMode, PreviousCustomMode);
}

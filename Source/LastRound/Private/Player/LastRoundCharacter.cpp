#include "Player/LastRoundCharacter.h"

#include "Camera/CameraComponent.h"
#include "Camera/CameraTypes.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/StaticMeshComponent.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "InputAction.h"
#include "InputActionValue.h"
#include "InputMappingContext.h"
#include "Player/LastRoundMovementComponent.h"
#include "TimerManager.h"
#include "Weapon/WeaponComponent.h"

ALastRoundCharacter::ALastRoundCharacter(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer.SetDefaultSubobjectClass<ULastRoundMovementComponent>(ACharacter::CharacterMovementComponentName))
{
	bUseControllerRotationYaw = true;
	UCharacterMovementComponent* Movement = GetCharacterMovement();
	Movement->bOrientRotationToMovement = false;
	Movement->MaxWalkSpeed = 500.0f;
	Movement->MaxAcceleration = 1600.0f;
	Movement->GroundFriction = 5.5f;
	Movement->BrakingFrictionFactor = 0.3f;
	Movement->BrakingDecelerationWalking = 1650.0f;
	Movement->AirControl = 0.45f;
	Movement->GetNavAgentPropertiesRef().bCanCrouch = true;

	FirstPersonCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("FirstPersonCamera"));
	FirstPersonCamera->SetupAttachment(GetRootComponent());
	FirstPersonCamera->SetRelativeLocation(FVector(0.0, 0.0, BaseEyeHeight));
	FirstPersonCamera->bUsePawnControlRotation = true;
	// Pulls first-person primitives toward the camera so they do not clip into walls.
	FirstPersonCamera->SetEnableFirstPersonScale(true);
	FirstPersonCamera->SetFirstPersonScale(0.6f);

	ViewModelRoot = CreateDefaultSubobject<USceneComponent>(TEXT("ViewModelRoot"));
	ViewModelRoot->SetupAttachment(FirstPersonCamera);

	GunMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("GunMesh"));
	GunMesh->SetupAttachment(ViewModelRoot);
	GunMesh->SetRelativeLocation(FVector(38.0, 14.0, -14.0));
	GunMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	GunMesh->SetCastShadow(false);
	GunMesh->SetFirstPersonPrimitiveType(EFirstPersonPrimitiveType::FirstPerson);

	Weapon = CreateDefaultSubobject<UWeaponComponent>(TEXT("Weapon"));
	Weapon->SetupAttachment(GunMesh, TEXT("Muzzle"));
}

void ALastRoundCharacter::PostInitializeComponents()
{
	Super::PostInitializeComponents();
	WalkSpeed = GetCharacterMovement()->MaxWalkSpeed;
}

void ALastRoundCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (SprintSpeedBlend.IsSet())
	{
		FSprintSpeedBlend& Blend = SprintSpeedBlend.GetValue();
		Blend.Elapsed += DeltaSeconds;
		const float Alpha = FMath::SmoothStep(0.0f, 1.0f, Blend.Elapsed / Blend.Duration);
		GetCharacterMovement()->MaxWalkSpeed = FMath::Lerp(Blend.StartSpeed, Blend.TargetSpeed, Alpha);
		if (Blend.Elapsed >= Blend.Duration)
		{
			SprintSpeedBlend.Reset();
		}
	}

	const float HorizontalSpeed = static_cast<float>(GetVelocity().Size2D());
	const float SpeedAlpha = SprintSpeed > WalkSpeed ? FMath::SmoothStep(WalkSpeed, SprintSpeed, HorizontalSpeed) : 0.0f;
	constexpr float FOVSmoothingTime = 0.12f;
	const float FOVBlendAlpha = 1.0f - FMath::Exp(-DeltaSeconds / FOVSmoothingTime);
	SprintFOVOffset = FMath::Lerp(SprintFOVOffset, SpeedAlpha * SprintFOVIncrease, FOVBlendAlpha);

	const FVector WallNormal = GetLastRoundMovement().GetWallRunNormal();
	const FVector ViewRight = FRotator(0.0, GetControlRotation().Yaw, 0.0).Quaternion().GetRightVector();
	const double TargetRoll = FVector::DotProduct(ViewRight, WallNormal) * WallRunCameraLean;
	constexpr double RollSmoothingTime = 0.1;
	const double RollBlendAlpha = 1.0 - FMath::Exp(-DeltaSeconds / RollSmoothingTime);
	WallRunCameraRoll = FMath::Lerp(static_cast<double>(WallRunCameraRoll), TargetRoll, RollBlendAlpha);
}

void ALastRoundCharacter::CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult)
{
	Super::CalcCamera(DeltaTime, OutResult);
	OutResult.FOV += SprintFOVOffset;
	OutResult.Rotation.Roll += WallRunCameraRoll;

	const FVector BaseViewLocation = OutResult.Location;
	const double HeightOffset = GetSlideCameraHeightOffset();
	if (FMath::IsNearlyZero(HeightOffset))
	{
		SlideCameraBlend.Reset();
	}
	else
	{
		const FVector BlendedLocation = BaseViewLocation + GetActorUpVector() * HeightOffset;
		const FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(SlideCamera), false, this);
		constexpr float CameraProbeRadius = 5.0f;
		FHitResult Hit;
		const bool bBlocked = GetWorld()->SweepSingleByChannel(Hit, BaseViewLocation, BlendedLocation,
			FQuat::Identity, ECC_Camera, FCollisionShape::MakeSphere(CameraProbeRadius), QueryParams);
		OutResult.Location = bBlocked ? Hit.Location : BlendedLocation;
	}

	const FTransform& CameraTransform = FirstPersonCamera->GetComponentTransform();
	ViewModelRoot->SetRelativeLocationAndRotation(
		CameraTransform.InverseTransformVector(OutResult.Location - BaseViewLocation),
		CameraTransform.InverseTransformRotation(OutResult.Rotation.Quaternion()));
}

void ALastRoundCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);

	UEnhancedInputComponent* EnhancedInput = Cast<UEnhancedInputComponent>(PlayerInputComponent);
	if (!ensureMsgf(EnhancedInput && DefaultMappingContext && MoveAction && LookAction && JumpAction,
		TEXT("%s requires an Enhanced Input component, a mapping context, and move, look, and jump actions."),
		*GetName()))
	{
		return;
	}

	EnhancedInput->BindAction(MoveAction, ETriggerEvent::Triggered, this, &ALastRoundCharacter::Move);
	EnhancedInput->BindAction(MoveAction, ETriggerEvent::Completed, this, &ALastRoundCharacter::StopMoving);
	EnhancedInput->BindAction(MoveAction, ETriggerEvent::Canceled, this, &ALastRoundCharacter::StopMoving);
	EnhancedInput->BindAction(LookAction, ETriggerEvent::Triggered, this, &ALastRoundCharacter::Look);
	EnhancedInput->BindAction(JumpAction, ETriggerEvent::Started, this, &ALastRoundCharacter::StartJumping);
	EnhancedInput->BindAction(JumpAction, ETriggerEvent::Completed, this, &ALastRoundCharacter::StopJumping);
	EnhancedInput->BindAction(JumpAction, ETriggerEvent::Canceled, this, &ALastRoundCharacter::StopJumping);

	if (SprintAction)
	{
		EnhancedInput->BindAction(SprintAction, ETriggerEvent::Started, this, &ALastRoundCharacter::StartSprinting);
		EnhancedInput->BindAction(SprintAction, ETriggerEvent::Completed, this, &ALastRoundCharacter::StopSprinting);
		EnhancedInput->BindAction(SprintAction, ETriggerEvent::Canceled, this, &ALastRoundCharacter::StopSprinting);
	}

	if (SlideAction)
	{
		EnhancedInput->BindAction(SlideAction, ETriggerEvent::Started, this, &ALastRoundCharacter::StartSliding);
	}

	if (FireAction)
	{
		EnhancedInput->BindAction(FireAction, ETriggerEvent::Started, this, &ALastRoundCharacter::Fire);
	}

	if (RecallAction)
	{
		EnhancedInput->BindAction(RecallAction, ETriggerEvent::Started, this, &ALastRoundCharacter::RecallBullet);
	}

	if (const APlayerController* PlayerController = GetController<APlayerController>())
	{
		if (UEnhancedInputLocalPlayerSubsystem* Subsystem =
			ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PlayerController->GetLocalPlayer()))
		{
			Subsystem->AddMappingContext(DefaultMappingContext, 0);
			InputSubsystem = Subsystem;
		}
	}
}

void ALastRoundCharacter::DestroyPlayerInputComponent()
{
	StopMoving();
	StopSliding();
	StopSprinting();
	if (SprintSpeedBlend.IsSet())
	{
		GetCharacterMovement()->MaxWalkSpeed = WalkSpeed;
		SprintSpeedBlend.Reset();
	}

	if (UEnhancedInputLocalPlayerSubsystem* Subsystem = InputSubsystem.Get())
	{
		Subsystem->RemoveMappingContext(DefaultMappingContext);
	}
	InputSubsystem.Reset();

	Super::DestroyPlayerInputComponent();
}

void ALastRoundCharacter::Move(const FInputActionValue& Value)
{
	const FVector2D Movement = Value.Get<FVector2D>();
	GetLastRoundMovement().SetWallRunInput(Movement.Y > KINDA_SMALL_NUMBER);
	if (MovementSettingsBeforeSlide.IsSet())
	{
		return;
	}

	const FRotator YawRotation(0.0, GetControlRotation().Yaw, 0.0);
	const FRotationMatrix Rotation(YawRotation);
	AddMovementInput(Rotation.GetUnitAxis(EAxis::X), Movement.Y);
	AddMovementInput(Rotation.GetUnitAxis(EAxis::Y), Movement.X);
}

void ALastRoundCharacter::StopMoving()
{
	GetLastRoundMovement().SetWallRunInput(false);
}

ULastRoundMovementComponent& ALastRoundCharacter::GetLastRoundMovement() const
{
	return *CastChecked<ULastRoundMovementComponent>(GetCharacterMovement());
}

void ALastRoundCharacter::Look(const FInputActionValue& Value)
{
	const FVector2D LookDelta = Value.Get<FVector2D>();
	AddControllerYawInput(LookDelta.X);
	AddControllerPitchInput(LookDelta.Y);
}

void ALastRoundCharacter::StartJumping()
{
	if (GetLastRoundMovement().TryWallJump())
	{
		return;
	}

	if (MovementSettingsBeforeSlide.IsSet())
	{
		StopSliding();
		if (IsCrouched())
		{
			// Character movement checks jump input before processing the queued uncrouch.
			GetCharacterMovement()->UnCrouch(false);
		}
	}

	Jump();
}

void ALastRoundCharacter::Fire()
{
	Weapon->TryFire();
}

void ALastRoundCharacter::RecallBullet()
{
	Weapon->TryRecall();
}

void ALastRoundCharacter::StartSprinting()
{
	if (!bSprintInputHeld)
	{
		bSprintInputHeld = true;
		BlendSprintSpeed(SprintSpeed, SprintEnterTime);
	}
}

void ALastRoundCharacter::StopSprinting()
{
	if (bSprintInputHeld)
	{
		bSprintInputHeld = false;
		BlendSprintSpeed(WalkSpeed, SprintExitTime);
	}
}

void ALastRoundCharacter::BlendSprintSpeed(float TargetSpeed, float Duration)
{
	const float CurrentSpeed = GetCharacterMovement()->MaxWalkSpeed;
	if (FMath::IsNearlyEqual(CurrentSpeed, TargetSpeed))
	{
		SprintSpeedBlend.Reset();
		return;
	}

	const float FullSpeedRange = FMath::Max(FMath::Abs(SprintSpeed - WalkSpeed), 1.0f);
	const float RemainingFraction = FMath::Clamp(FMath::Abs(TargetSpeed - CurrentSpeed) / FullSpeedRange, 0.25f, 1.0f);
	SprintSpeedBlend = FSprintSpeedBlend{CurrentSpeed, TargetSpeed, Duration * RemainingFraction};
}

void ALastRoundCharacter::StartSliding()
{
	UCharacterMovementComponent* Movement = GetCharacterMovement();
	const FVector HorizontalVelocity(Movement->Velocity.X, Movement->Velocity.Y, 0.0);
	if (MovementSettingsBeforeSlide.IsSet() || !bSprintInputHeld || bPressedJump
		|| !Movement->IsMovingOnGround() || !CanCrouch()
		|| HorizontalVelocity.SizeSquared() < FMath::Square(MinSlideEntrySpeed))
	{
		return;
	}

	MovementSettingsBeforeSlide = FSlideMovementSettings{
		Movement->GroundFriction,
		Movement->BrakingFrictionFactor,
		Movement->BrakingDecelerationWalking,
		Movement->MaxWalkSpeedCrouched
	};

	const double EntrySpeed = FMath::Max(InitialSlideSpeed, HorizontalVelocity.Size());
	Movement->GroundFriction = 0.0f;
	Movement->BrakingFrictionFactor = 0.0f;
	Movement->BrakingDecelerationWalking = SlideBrakingDeceleration;
	Movement->MaxWalkSpeedCrouched = static_cast<float>(EntrySpeed);
	Movement->Velocity = HorizontalVelocity.GetSafeNormal() * EntrySpeed;

	if (const APlayerController* PlayerController = GetController<APlayerController>())
	{
		if (APlayerCameraManager* CameraManager = PlayerController->PlayerCameraManager)
		{
			YawLimitsBeforeSlide = FSlideYawLimits{CameraManager, CameraManager->ViewYawMin, CameraManager->ViewYawMax};
			const float EntryYaw = static_cast<float>(PlayerController->GetControlRotation().Yaw);
			CameraManager->ViewYawMin = EntryYaw - SlideLookYawLimit;
			CameraManager->ViewYawMax = EntryYaw + SlideLookYawLimit;
		}
	}

	ConsumeMovementInputVector();
	Crouch();
	OnCharacterMovementUpdated.AddDynamic(this, &ALastRoundCharacter::CheckSlideSpeed);
	GetWorldTimerManager().SetTimer(SlideTimer, this, &ALastRoundCharacter::StopSliding, SlideDuration, false);
}

void ALastRoundCharacter::StopSliding()
{
	if (!MovementSettingsBeforeSlide.IsSet())
	{
		return;
	}

	GetWorldTimerManager().ClearTimer(SlideTimer);
	OnCharacterMovementUpdated.RemoveDynamic(this, &ALastRoundCharacter::CheckSlideSpeed);
	const FSlideMovementSettings& PreviousSettings = MovementSettingsBeforeSlide.GetValue();
	UCharacterMovementComponent* Movement = GetCharacterMovement();
	Movement->GroundFriction = PreviousSettings.GroundFriction;
	Movement->BrakingFrictionFactor = PreviousSettings.BrakingFrictionFactor;
	Movement->BrakingDecelerationWalking = PreviousSettings.BrakingDecelerationWalking;
	Movement->MaxWalkSpeedCrouched = PreviousSettings.MaxWalkSpeedCrouched;
	MovementSettingsBeforeSlide.Reset();

	if (YawLimitsBeforeSlide.IsSet())
	{
		const FSlideYawLimits& PreviousLimits = YawLimitsBeforeSlide.GetValue();
		if (APlayerCameraManager* CameraManager = PreviousLimits.CameraManager.Get())
		{
			CameraManager->ViewYawMin = PreviousLimits.MinYaw;
			CameraManager->ViewYawMax = PreviousLimits.MaxYaw;
		}
		YawLimitsBeforeSlide.Reset();
	}

	UnCrouch();
}

void ALastRoundCharacter::CheckSlideSpeed(float /*DeltaSeconds*/, FVector /*OldLocation*/, FVector /*OldVelocity*/)
{
	if (GetVelocity().SizeSquared2D() <= FMath::Square(SlideExitSpeed))
	{
		StopSliding();
	}
}

void ALastRoundCharacter::OnMovementModeChanged(EMovementMode PreviousMovementMode, uint8 PreviousCustomMode)
{
	if (!GetCharacterMovement()->IsMovingOnGround())
	{
		StopSliding();
	}

	Super::OnMovementModeChanged(PreviousMovementMode, PreviousCustomMode);
}

void ALastRoundCharacter::OnStartCrouch(float HalfHeightAdjust, float ScaledHalfHeightAdjust)
{
	const float PreviousEyeHeight = BaseEyeHeight;
	Super::OnStartCrouch(HalfHeightAdjust, ScaledHalfHeightAdjust);
	BlendCrouchCameraHeight(BaseEyeHeight - PreviousEyeHeight, -ScaledHalfHeightAdjust, SlideCameraEnterTime);
}

void ALastRoundCharacter::OnEndCrouch(float HalfHeightAdjust, float ScaledHalfHeightAdjust)
{
	const float PreviousEyeHeight = BaseEyeHeight;
	Super::OnEndCrouch(HalfHeightAdjust, ScaledHalfHeightAdjust);
	BlendCrouchCameraHeight(BaseEyeHeight - PreviousEyeHeight, ScaledHalfHeightAdjust, SlideCameraExitTime);
}

void ALastRoundCharacter::BlendCrouchCameraHeight(float EyeHeightDelta, float CapsuleCenterHeightDelta, float Duration)
{
	const double CurrentHeightOffset = GetSlideCameraHeightOffset();
	FirstPersonCamera->AddRelativeLocation(FVector(0.0, 0.0, EyeHeightDelta));

	// Cancel the collision-driven eye height change on this frame, then ease the view to its new height.
	const double CapsuleShift = GetCharacterMovement()->bCrouchMaintainsBaseLocation ? CapsuleCenterHeightDelta : 0.0;
	const double EyeShift = EyeHeightDelta * GetRootComponent()->GetComponentScale().Z;
	SlideCameraBlend = FSlideCameraBlend{CurrentHeightOffset - CapsuleShift - EyeShift, GetWorld()->GetTimeSeconds(), Duration};
}

double ALastRoundCharacter::GetSlideCameraHeightOffset() const
{
	if (!SlideCameraBlend.IsSet())
	{
		return 0.0;
	}

	const FSlideCameraBlend& Blend = SlideCameraBlend.GetValue();
	const double TimeAlpha = (GetWorld()->GetTimeSeconds() - Blend.StartTime) / Blend.Duration;
	return Blend.InitialHeightOffset * (1.0 - FMath::SmoothStep(0.0, 1.0, TimeAlpha));
}

#pragma once

#include "CoreMinimal.h"
#include "Engine/TimerHandle.h"
#include "GameFramework/Character.h"
#include "Misc/Optional.h"
#include "LastRoundCharacter.generated.h"

class APlayerCameraManager;
class UCameraComponent;
class UEnhancedInputLocalPlayerSubsystem;
class UInputAction;
class UInputMappingContext;
class ULastRoundMovementComponent;
class UStaticMeshComponent;
class UWeaponComponent;
struct FInputActionValue;
struct FMinimalViewInfo;

UCLASS(Abstract)
class LASTROUND_API ALastRoundCharacter : public ACharacter
{
	GENERATED_BODY()

public:
	ALastRoundCharacter(const FObjectInitializer& ObjectInitializer);
	virtual void CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult) override;
	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void PostInitializeComponents() override;
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;
	virtual void DestroyPlayerInputComponent() override;
	virtual void OnMovementModeChanged(EMovementMode PreviousMovementMode, uint8 PreviousCustomMode) override;
	virtual void OnStartCrouch(float HalfHeightAdjust, float ScaledHalfHeightAdjust) override;
	virtual void OnEndCrouch(float HalfHeightAdjust, float ScaledHalfHeightAdjust) override;

private:
	struct FSprintSpeedBlend
	{
		float StartSpeed;
		float TargetSpeed;
		float Duration;
		float Elapsed = 0.0f;
	};

	struct FSlideMovementSettings
	{
		float GroundFriction;
		float BrakingFrictionFactor;
		float BrakingDecelerationWalking;
		float MaxWalkSpeedCrouched;
	};

	struct FSlideCameraBlend
	{
		double InitialHeightOffset;
		double StartTime;
		float Duration;
	};

	struct FSlideYawLimits
	{
		TWeakObjectPtr<APlayerCameraManager> CameraManager;
		float MinYaw;
		float MaxYaw;
	};

	void Move(const FInputActionValue& Value);
	void StopMoving();
	ULastRoundMovementComponent& GetLastRoundMovement() const;
	void Look(const FInputActionValue& Value);
	void StartJumping();
	void Fire();
	void RecallBullet();
	void StartSprinting();
	void StopSprinting();
	void BlendSprintSpeed(float TargetSpeed, float Duration);
	void StartSliding();
	void StopSliding();
	void BlendCrouchCameraHeight(float EyeHeightDelta, float CapsuleCenterHeightDelta, float Duration);
	double GetSlideCameraHeightOffset() const;

	UFUNCTION()
	void CheckSlideSpeed(float DeltaSeconds, FVector OldLocation, FVector OldVelocity);

	UPROPERTY(VisibleAnywhere, Category = "Camera")
	TObjectPtr<UCameraComponent> FirstPersonCamera;

	/** Follows view-only camera offsets so held items stay fixed on screen. */
	UPROPERTY(VisibleAnywhere, Category = "Weapon")
	TObjectPtr<USceneComponent> ViewModelRoot;

	UPROPERTY(VisibleAnywhere, Category = "Weapon")
	TObjectPtr<UStaticMeshComponent> GunMesh;

	UPROPERTY(VisibleAnywhere, Category = "Weapon")
	TObjectPtr<UWeaponComponent> Weapon;

	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputMappingContext> DefaultMappingContext;

	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> MoveAction;

	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> LookAction;

	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> JumpAction;

	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> SprintAction;

	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> SlideAction;

	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> FireAction;

	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> RecallAction;

	UPROPERTY(EditDefaultsOnly, Category = "Movement|Sprint", meta = (ClampMin = "0.0", Units = "cm/s"))
	float SprintSpeed = 850.0f;

	UPROPERTY(EditDefaultsOnly, Category = "Movement|Sprint", meta = (ClampMin = "0.05", Units = "s"))
	float SprintEnterTime = 0.42f;

	UPROPERTY(EditDefaultsOnly, Category = "Movement|Sprint", meta = (ClampMin = "0.05", Units = "s"))
	float SprintExitTime = 0.45f;

	UPROPERTY(EditDefaultsOnly, Category = "Camera|Sprint", meta = (ClampMin = "0.0", ClampMax = "12.0", Units = "deg"))
	float SprintFOVIncrease = 3.5f;

	UPROPERTY(EditDefaultsOnly, Category = "Movement|Slide", meta = (ClampMin = "1.0", Units = "cm/s"))
	float MinSlideEntrySpeed = 650.0f;

	UPROPERTY(EditDefaultsOnly, Category = "Movement|Slide", meta = (ClampMin = "1.0", Units = "cm/s"))
	float InitialSlideSpeed = 1100.0f;

	UPROPERTY(EditDefaultsOnly, Category = "Movement|Slide", meta = (ClampMin = "0.0", Units = "cm/s^2"))
	float SlideBrakingDeceleration = 550.0f;

	UPROPERTY(EditDefaultsOnly, Category = "Movement|Slide", meta = (ClampMin = "0.05", Units = "s"))
	float SlideDuration = 1.15f;

	UPROPERTY(EditDefaultsOnly, Category = "Movement|Slide", meta = (ClampMin = "1.0", Units = "cm/s"))
	float SlideExitSpeed = 450.0f;

	UPROPERTY(EditDefaultsOnly, Category = "Camera|Slide", meta = (ClampMin = "0.01", Units = "s"))
	float SlideCameraEnterTime = 0.18f;

	UPROPERTY(EditDefaultsOnly, Category = "Camera|Slide", meta = (ClampMin = "0.01", Units = "s"))
	float SlideCameraExitTime = 0.28f;

	UPROPERTY(EditDefaultsOnly, Category = "Camera|Slide", meta = (ClampMin = "0.0", ClampMax = "179.0", Units = "deg"))
	float SlideLookYawLimit = 60.0f;

	UPROPERTY(EditDefaultsOnly, Category = "Camera|Wall Run", meta = (ClampMin = "0.0", ClampMax = "15.0", Units = "deg"))
	float WallRunCameraLean = 8.0f;

	float WalkSpeed = 0.0f;
	bool bSprintInputHeld = false;
	float SprintFOVOffset = 0.0f;
	float WallRunCameraRoll = 0.0f;
	TOptional<FSprintSpeedBlend> SprintSpeedBlend;
	TOptional<FSlideMovementSettings> MovementSettingsBeforeSlide;
	TOptional<FSlideCameraBlend> SlideCameraBlend;
	TOptional<FSlideYawLimits> YawLimitsBeforeSlide;
	FTimerHandle SlideTimer;
	TWeakObjectPtr<UEnhancedInputLocalPlayerSubsystem> InputSubsystem;
};

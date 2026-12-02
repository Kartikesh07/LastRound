#pragma once

#include "GameFramework/CharacterMovementComponent.h"
#include "LastRoundMovementComponent.generated.h"

UCLASS()
class LASTROUND_API ULastRoundMovementComponent : public UCharacterMovementComponent
{
	GENERATED_BODY()

public:
	void SetWallRunInput(bool bForwardHeld);
	bool TryWallJump();
	FVector GetWallRunNormal() const;

protected:
	virtual void PhysFalling(float DeltaTime, int32 Iterations) override;
	virtual void PhysCustom(float DeltaTime, int32 Iterations) override;
	virtual void OnMovementModeChanged(EMovementMode PreviousMovementMode, uint8 PreviousCustomMode) override;

private:
	static constexpr uint8 WallRunMode = 1;

	bool IsWallRunning() const;
	bool FindWall(const FVector& Direction, FHitResult& Hit) const;
	bool TryStartWallRun();
	void PhysWallRun(float DeltaTime, int32 Iterations);
	void FallFromWall(float RemainingTime, int32 Iterations);

	UPROPERTY(EditDefaultsOnly, Category = "Movement|Wall Run", meta = (ClampMin = "1.0", Units = "cm/s"))
	float MinWallRunSpeed = 650.0f;

	UPROPERTY(EditDefaultsOnly, Category = "Movement|Wall Run", meta = (ClampMin = "0.05", Units = "s"))
	float MaxWallRunDuration = 1.0f;

	UPROPERTY(EditDefaultsOnly, Category = "Movement|Wall Run", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float WallRunGravityScale = 0.2f;

	UPROPERTY(EditDefaultsOnly, Category = "Movement|Wall Run", meta = (ClampMin = "1.0", Units = "cm"))
	float WallRunReach = 25.0f;

	UPROPERTY(EditDefaultsOnly, Category = "Movement|Wall Run", meta = (ClampMin = "1.0", Units = "cm/s"))
	float WallJumpOutSpeed = 450.0f;

	UPROPERTY(EditDefaultsOnly, Category = "Movement|Wall Run", meta = (ClampMin = "1.0", Units = "cm/s"))
	float WallJumpUpSpeed = 420.0f;

	bool bWallRunForwardHeld = false;
	float WallRunTimeRemaining = 0.0f;
	FVector WallNormal = FVector::ZeroVector;
	TWeakObjectPtr<UPrimitiveComponent> RunWall;
	TWeakObjectPtr<UPrimitiveComponent> LastRunWall;
	FVector LastWallNormal = FVector::ZeroVector;
	float ReattachTimeRemaining = 0.0f;
};

#if WITH_DEV_AUTOMATION_TESTS

#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Engine/CollisionProfile.h"
#include "Player/LastRoundCharacter.h"
#include "Player/LastRoundMovementComponent.h"
#include "Tests/AutomationCommon.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLastRoundWallRunTest, "LastRound.Movement.WallRun",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FLastRoundWallRunTest::RunTest(const FString& Parameters)
{
	FTestWorldWrapper TestWorld;
	if (!TestTrue(TEXT("Create the movement test world"), TestWorld.CreateTestWorld(EWorldType::Game)))
	{
		TestWorld.ForwardErrorMessages(this);
		return false;
	}
	UWorld* World = TestWorld.GetTestWorld();
	UClass* PlayerClass = LoadClass<ALastRoundCharacter>(nullptr,
		TEXT("/Game/Player/Characters/BP_LastRoundCharacter.BP_LastRoundCharacter_C"));
	if (!TestNotNull(TEXT("Load the playable character Blueprint"), PlayerClass))
	{
		return false;
	}

	const auto AddBlock = [World](const FVector& Center, const FVector& Extent, bool bRunnable)
	{
		AActor* Actor = World->SpawnActor<AActor>();
		UBoxComponent* Box = NewObject<UBoxComponent>(Actor);
		Actor->SetRootComponent(Box);
		Box->InitBoxExtent(Extent);
		Box->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
		Box->SetWorldLocation(Center);
		Box->RegisterComponent();
		if (bRunnable)
		{
			Actor->Tags.Add(TEXT("WallRunnable"));
		}
	};
	AddBlock(FVector(0, 0, -10), FVector(2500, 1000, 10), false);
	AddBlock(FVector(700, -150, 250), FVector(800, 10, 250), true);
	AddBlock(FVector(700, 150, 250), FVector(800, 10, 250), true);
	AddBlock(FVector(700, 600, 250), FVector(800, 10, 250), false);

	constexpr float FrameTime = 1.0f / 60.0f;
	ALastRoundCharacter* Character = nullptr;
	const auto Launch = [&](const FVector& Location, const FVector& Velocity) -> ULastRoundMovementComponent*
	{
		if (Character)
		{
			Character->Destroy();
		}
		Character = World->SpawnActor<ALastRoundCharacter>(PlayerClass, Location, FRotator::ZeroRotator);
		if (!TestNotNull(TEXT("Spawn the playable character"), Character))
		{
			return nullptr;
		}
		ULastRoundMovementComponent* Movement = Cast<ULastRoundMovementComponent>(Character->GetCharacterMovement());
		if (TestNotNull(TEXT("Blueprint uses the native movement component"), Movement))
		{
			Movement->bRunPhysicsWithNoController = true;
			Movement->SetWallRunInput(true);
			Movement->SetMovementMode(MOVE_Falling);
			Movement->Velocity = Velocity;
			Movement->TickComponent(FrameTime, LEVELTICK_All, nullptr);
		}
		return Movement;
	};

	const FVector AlongWall(850, 0, 0);
	if (ULastRoundMovementComponent* Movement = Launch(FVector(0, -95, 250), AlongWall))
	{
		TestTrue(TEXT("Left wall starts a run"), Movement->GetWallRunNormal().Y > 0.9);
		TestTrue(TEXT("Along-wall momentum is preserved"), FMath::IsNearlyEqual(Movement->Velocity.X, AlongWall.X));
		TestTrue(TEXT("Jump kicks off the wall"), Movement->TryWallJump());
		TestTrue(TEXT("Wall kick carries forward, out and up"),
			Movement->Velocity.X > 0 && Movement->Velocity.Y > 0 && Movement->Velocity.Z > 0);
		Movement->TickComponent(FrameTime, LEVELTICK_All, nullptr);
		TestTrue(TEXT("Wall kick stays in falling mode"), Movement->IsFalling());
	}
	if (ULastRoundMovementComponent* Movement = Launch(FVector(0, 95, 250), AlongWall))
	{
		TestTrue(TEXT("Right wall starts a run"), Movement->GetWallRunNormal().Y < -0.9);
		Movement->SetWallRunInput(false);
		Movement->TickComponent(FrameTime, LEVELTICK_All, nullptr);
		TestTrue(TEXT("Releasing forward ends the run"), Movement->IsFalling());
	}
	if (ULastRoundMovementComponent* Movement = Launch(FVector(0, 95, 250), FVector(0, 850, 0)))
	{
		TestTrue(TEXT("A head-on approach stays in falling mode"), Movement->IsFalling());
	}
	if (ULastRoundMovementComponent* Movement = Launch(FVector(0, 545, 250), AlongWall))
	{
		TestTrue(TEXT("An untagged wall stays in falling mode"), Movement->IsFalling());
	}
	if (ULastRoundMovementComponent* Movement = Launch(FVector(1490, 95, 250), AlongWall))
	{
		TestTrue(TEXT("Start a run near the wall edge"), Movement->MovementMode == MOVE_Custom);
		for (int32 Frame = 0; Frame < 4; ++Frame)
		{
			Movement->TickComponent(FrameTime, LEVELTICK_All, nullptr);
		}
		TestTrue(TEXT("Running off the wall edge ends the run"), Movement->IsFalling());
	}
	if (ULastRoundMovementComponent* Movement = Launch(FVector(0, 95, 350), AlongWall))
	{
		for (int32 Frame = 0; Frame < 80; ++Frame)
		{
			Movement->TickComponent(FrameTime, LEVELTICK_All, nullptr);
		}
		TestTrue(TEXT("The time limit ends the run even with forward held"), Movement->IsFalling());
	}

	const ALastRoundCharacter* Defaults = PlayerClass->GetDefaultObject<ALastRoundCharacter>();
	const double LandingHeight = Defaults->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 6.0;
	if (ULastRoundMovementComponent* Movement = Launch(FVector(0, 95, LandingHeight), FVector(850, 0, -160)))
	{
		TestTrue(TEXT("Start a run just above the floor"), Movement->MovementMode == MOVE_Custom);
		for (int32 Frame = 0; Frame < 6; ++Frame)
		{
			Movement->TickComponent(FrameTime, LEVELTICK_All, nullptr);
		}
		TestTrue(TEXT("Wall run can transition back to walking on landing"), Movement->IsMovingOnGround());
	}
	return !HasAnyErrors();
}

#endif

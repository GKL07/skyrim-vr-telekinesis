#pragma once

namespace DTVR
{
	struct Settings
	{
		// [General]
		bool  autoAddSpell{ true };
		float magickaCostPerSecond{ 1.0f };
		bool  enableHaptics{ true };
		bool  enableCrosshair{ true };
		float crosshairScale{ 1.0f };
		bool  enableHandLight{ false };
		bool  debugLogging{ false };

		// [Grab]
		float maxGrabDistance{ 1800.0f };
		float minHoldDistance{ 60.0f };
		float maxHoldDistance{ 2400.0f };
		float aimConeRadius{ 28.0f };
		bool  ragdollLivingActors{ true };
		bool  ragdollLargeCreatures{ true };
		bool  makeTargetHostile{ true };

		// [Physics]
		float weightDelaySeconds{ 0.08f };
		float springStiffness{ 34.0f };
		float springDamping{ 0.92f };
		float maxPullSpeed{ 3600.0f };
		float ragdollGravityCancel{ 0.96f };
		float heldBodyAssistFactor{ 0.45f };
		float throwMultiplier{ 1.55f };
		float maxThrowSpeed{ 3800.0f };
		float angularDamping{ 0.65f };
		float secondaryBoneFollowFactor{ 0.95f };
		float maxLinearVelocityClamp{ 4500.0f };

		// [WristControl]
		bool  enableWristPushPull{ true };
		float wristDeadzoneDegrees{ 20.0f };
		float wristMaxTwistDegrees{ 85.0f };
		float wristPullPushSpeed{ 900.0f };
		float wristResponseCurve{ 2.0f };
		bool  invertWristDirection{ false };

		// [ForceCrush]
		bool  enableForceCrush{ true };
		bool  crushGripTouch{ false };
		bool  bridgeISPVR{ true };
		bool  crushDismember{ true };
		bool  crushObjects{ true };
		float crushDamage{ 150.0f };
		float crushFoldSpeed{ 230.0f };

		// [Damage]
		bool  enableImpactDamage{ true };
		float grabDamageGraceSeconds{ 0.65f };
		float minImpactSpeed{ 550.0f };
		float minHeldImpactSpeed{ 680.0f };
		float damagePerSpeed{ 0.045f };
		float maxImpactDamage{ 250.0f };
		float impactCooldownSeconds{ 0.40f };
		float collateralRadius{ 95.0f };
		float thrownTrackDuration{ 2.5f };

		static Settings& Get();
		void             Load();
	};
}

#pragma once

#include "PhysicsUtils.h"
#include "Crush.h"

namespace DTVR
{
	class TelekinesisController
	{
	public:
		static TelekinesisController& Get();

		void Update(RE::PlayerCharacter* a_player, float a_delta);
		void ResetAll();

	private:
		struct VelocitySample
		{
			float        time{ 0.0f };
			RE::NiPoint3 pos{};
			RE::NiPoint3 vel{};
		};

		struct HandSlot
		{
			bool                isLeft{ false };
			bool                active{ false };
			Crush::Charge       crush{};
			Crush::HoldInput    input{};
			bool                finishedCorpse{ false };
			float               missing3DTime{};
			bool                bridged{ false };
			bool                waitForTrigger{ false };
			RE::NiPoint3        foldForward{};
			std::size_t         foldingBodies{};
			bool                waitForOpen{ false };
			bool                wasCasting{ false };
			float               probeCooldown{ 0.0f };
			RE::ObjectRefHandle targetHandle{};
			RE::FormID          targetFormID{ 0 };
			bool                isActor{ false };
			RE::BSFixedString                       boneName{};
			RE::hkRefPtr<RE::hkpRigidBody>          lastKnownBody{};
			RE::NiAVObject*                         cached3DRoot{ nullptr };
			std::vector<RE::hkRefPtr<RE::hkpRigidBody>> cachedActorBodies;
			float                                   cachedTotalMass{ 0.0f };
			bool                                    wasActorDead{ false };
			float                                   bodyRefreshTimer{ 0.0f };
			RE::NiPoint3                            localHitOffsetHavok{};

			float        holdDistance{ 200.0f };
			RE::NiPoint3 laggedTargetPos{};
			RE::NiPoint3 laggedTargetVel{};
			RE::NiPoint3 currentReelVel{};

			// Palm-tilt distance control limit tracking
			bool atDistanceLimit{ false };

			// Ragdoll & actual-velocity impact tracking
			float        holdElapsed{ 0.0f };
			float        ragdollGraceTimer{ 0.0f };
			float        reKnockCooldown{ 0.0f };
			RE::NiPoint3 prevActualVel{};
			bool         hasPrevActualVel{ false };
			RE::NiPoint3 lastCmdVel{};
			bool         hasLastCmdVel{ false };

			std::deque<VelocitySample> velocityHistory;

			void InvalidateRagdoll();
			void Clear();
		};

		struct ThrownTarget
		{
			RE::ObjectRefHandle            targetHandle{};
			RE::FormID                     targetFormID{ 0 };
			bool                           isActor{ false };
			RE::BSFixedString              boneName{};
			RE::NiAVObject*                cached3DRoot{ nullptr };
			RE::hkRefPtr<RE::hkpRigidBody> lastKnownBody{};
			RE::NiPoint3                   lastVel{};
			bool                           hasLastVel{ false };
			float                          remainingTime{ 0.0f };
		};

		struct PendingCrush
		{
			RE::ObjectRefHandle target;
			float elapsed{};
		};
		std::vector<PendingCrush> _finishes;

		struct PendingImpact
		{
			RE::ObjectRefHandle sourceHandle{};
			RE::FormID          sourceFormID{ 0 };
			RE::NiPoint3        impactPos{};
			RE::NiPoint3        impactDir{};
			float               impactSpeed{ 0.0f };
			float               mass{ 10.0f };
			bool                sourceIsActor{ false };
			int                 hapticHand{ -1 };  // -1 none, 0 left, 1 right
		};

		struct PreparedHand
		{
			bool                           ready{ false };
			bool                           isCasting{ false };
			RE::Actor*                     actor{ nullptr };
			RE::hkRefPtr<RE::hkpRigidBody> body{};
			RE::hkRefPtr<RE::hkpRigidBody> otherHeldBody{};
		};

		PreparedHand PrepareHand(
			HandSlot&            a_slot,
			RE::PlayerCharacter* a_player,
			RE::bhkWorld*        a_world,
			float                a_dt);

		void DriveHandPhysicsLocked(
			HandSlot&           a_slot,
			const PreparedHand& a_prep,
			RE::bhkWorld*       a_world,
			float               a_dt);

		void TryBeginGrab(
			HandSlot&            a_slot,
			RE::PlayerCharacter* a_player,
			RE::bhkWorld*        a_world,
			const HandPose&      a_pose);

		void ReleaseHand(
			HandSlot&            a_slot,
			RE::PlayerCharacter* a_player,
			RE::bhkWorld*        a_world,
			bool                 a_applyThrow);

		void ProcessCrush(HandSlot& slot, RE::PlayerCharacter* player, RE::bhkWorld* world);

		void UpdateWristDistance(HandSlot& a_slot, const HandPose& a_pose, float a_dt);

		void PrepareThrownTargets(float a_dt);
		void PollThrownTargetsLocked(RE::bhkWorld* a_world, float a_dt);

		void ProcessPendingImpacts(
			RE::PlayerCharacter*              a_player,
			const std::vector<PendingImpact>& a_impacts);

		void IncrementActorGravityHold(RE::FormID a_actorFormID);
		void DecrementActorGravityHold(RE::Actor* a_actor, RE::bhkWorld* a_world);
		void RestoreActorGravity(RE::Actor* a_actor, RE::bhkWorld* a_world);

		bool CanApplyImpactTo(RE::FormID a_formID) const;
		void RecordImpactTime(RE::FormID a_formID);

		std::array<HandSlot, 2>                _hands{ HandSlot{ true }, HandSlot{ false } };
		std::vector<ThrownTarget>              _thrownTargets;
		std::vector<PendingImpact>             _pendingImpacts;
		std::unordered_map<RE::FormID, int>    _actorGravityHoldCount;
		std::unordered_map<RE::FormID, float>  _impactCooldowns;
		float                                  _elapsedTime{ 0.0f };
		bool                                   _checkedAutoSpell{ false };

		// Lightweight frame-time profiler (microseconds)
		float         _lastSpikeLogTime{ -10.0f };
		float         _lastPerfLogTime{ 0.0f };
		std::uint64_t _perfSamples{ 0 };
		std::uint64_t _perfTotalUs{ 0 };
		std::uint64_t _perfLockUs{ 0 };
		std::uint64_t _perfMaxUs{ 0 };
	};
}

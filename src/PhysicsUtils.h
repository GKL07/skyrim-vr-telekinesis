#pragma once

namespace DTVR
{
	struct HandPose
	{
		RE::NiPoint3 origin{};
		RE::NiPoint3 forward{ 0.0f, 1.0f, 0.0f };
		RE::NiPoint3 right{ 1.0f, 0.0f, 0.0f };
		RE::NiPoint3 up{ 0.0f, 0.0f, 1.0f };
		RE::NiPoint3 palmNormal{ 0.0f, 0.0f, 0.0f };
		bool         hasPalmNormal{ false };
		bool         valid{ false };
	};

	struct GrabCandidate
	{
		RE::TESObjectREFR* ref{ nullptr };
		RE::Actor*         actor{ nullptr };
		RE::hkpRigidBody*  body{ nullptr };
		RE::NiAVObject*    node{ nullptr };
		RE::BSFixedString  boneName{};
		RE::NiPoint3       hitPosWorld{};
		RE::NiPoint3       localHitOffsetHavok{};
		float              distance{ 0.0f };
		bool               isActor{ false };
		bool               valid{ false };
	};

	struct CrosshairHit
	{
		RE::NiPoint3 hitPosWorld{};
		float        distance{ 0.0f };
		bool         hitAnything{ false };
		bool         hitGrabbable{ false };
	};

	namespace PhysicsUtils
	{
		// Scale conversion between Skyrim world units and Havok meters
		[[nodiscard]] float         GetWorldScale();
		[[nodiscard]] float         GetWorldScaleInverse();
		[[nodiscard]] RE::hkVector4 ToHavok(const RE::NiPoint3& a_skyrimVec);
		[[nodiscard]] RE::NiPoint3  FromHavok(const RE::hkVector4& a_havokVec);
		[[nodiscard]] RE::NiPoint3  HkToNiRaw(const RE::hkVector4& a_vec);
		[[nodiscard]] RE::hkVector4 NiToHkRaw(const RE::NiPoint3& a_vec);

		// Vector math helpers
		[[nodiscard]] float        Length(const RE::NiPoint3& a_v);
		[[nodiscard]] float        Dot(const RE::NiPoint3& a_a, const RE::NiPoint3& a_b);
		[[nodiscard]] RE::NiPoint3 Cross(const RE::NiPoint3& a_a, const RE::NiPoint3& a_b);
		[[nodiscard]] RE::NiPoint3 Normalize(const RE::NiPoint3& a_v, const RE::NiPoint3& a_fallback = { 0.0f, 1.0f, 0.0f });
		[[nodiscard]] RE::NiPoint3 ClampLength(const RE::NiPoint3& a_v, float a_maxLen);

		// Transform points between hkpRigidBody local space (Havok units) and world space (Skyrim units)
		[[nodiscard]] RE::NiPoint3 LocalHavokToWorldSkyrim(const RE::hkpRigidBody* a_body, const RE::NiPoint3& a_localHavok);
		[[nodiscard]] RE::NiPoint3 WorldSkyrimToLocalHavok(const RE::hkpRigidBody* a_body, const RE::NiPoint3& a_worldSkyrim);

		// VR hand aim ray, palm orientation, & controller helpers
		[[nodiscard]] bool     IsLeftHandedVRMode();
		[[nodiscard]] HandPose GetHandAimPose(RE::PlayerCharacter* a_player, bool a_isLeftHand);
		void                   TriggerHaptic(bool a_isLeftHand, float a_durationNormalized);

		// Rigid body extraction & validation
		[[nodiscard]] RE::hkpRigidBody* GetRigidBodyFromNode(RE::NiAVObject* a_node);
		[[nodiscard]] RE::hkpRigidBody* GetRigidBodyFromCollidable(const RE::hkpCollidable* a_collidable);
		[[nodiscard]] bool              IsDynamicBody(const RE::hkpRigidBody* a_body);
		void                            CollectRigidBodies(RE::NiAVObject* a_root, std::vector<RE::hkpRigidBody*>& a_outBodies);
		[[nodiscard]] bool              IsBodyOwnedByRef(RE::TESObjectREFR* a_ref, const RE::hkpRigidBody* a_body);

		// Find exact bone (or closest bone to ray/point) on an Actor's 3D skeleton
		[[nodiscard]] RE::NiAVObject* FindClosestBoneNodeWithBody(
			RE::Actor*          a_actor,
			const RE::NiPoint3& a_worldPoint,
			const RE::NiPoint3& a_rayOrigin,
			const RE::NiPoint3& a_rayDir,
			RE::hkpRigidBody**  a_outBody = nullptr);

		[[nodiscard]] RE::hkpRigidBody* ResolveTargetBody(
			RE::TESObjectREFR*       a_ref,
			const RE::BSFixedString& a_boneName,
			const RE::hkpRigidBody*  a_lastKnownBody);

		// Raycast for grabbable NPCs (exact bone) or dynamic items/clutter
		// Caller must NOT hold worldLock (this function acquires read lock internally).
		[[nodiscard]] GrabCandidate CastGrabRay(
			RE::bhkWorld*        a_world,
			RE::PlayerCharacter* a_player,
			const HandPose&      a_pose,
			float                a_maxDist,
			float                a_coneRadius);

		// Fast raycast for positioning the 3D VR aiming crosshair
		// Caller must NOT hold worldLock.
		[[nodiscard]] CrosshairHit CastCrosshairRay(
			RE::bhkWorld*        a_world,
			RE::PlayerCharacter* a_player,
			const HandPose&      a_pose,
			float                a_maxDist);

		// Trigger instant ragdoll on any living actor (including giants/large creatures when enabled)
		// Caller must NOT hold worldLock.
		bool TriggerInstantRagdoll(RE::Actor* a_actor, RE::PlayerCharacter* a_player, bool a_allowLargeCreatures, bool a_makeHostile);
	}
}

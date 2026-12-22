#include "PhysicsUtils.h"

#include "Config.h"

namespace DTVR::PhysicsUtils
{
	namespace
	{
		bool IsGrabbableLayer(RE::COL_LAYER a_layer)
		{
			switch (a_layer) {
			case RE::COL_LAYER::kClutter:
			case RE::COL_LAYER::kWeapon:
			case RE::COL_LAYER::kProps:
			case RE::COL_LAYER::kBiped:
			case RE::COL_LAYER::kBipedNoCC:
			case RE::COL_LAYER::kDeadBip:
			case RE::COL_LAYER::kCharController:
			case RE::COL_LAYER::kDebrisSmall:
			case RE::COL_LAYER::kDebrisLarge:
			case RE::COL_LAYER::kTrap:
				return true;
			default:
				return false;
			}
		}

		float PointToRayDistanceSq(const RE::NiPoint3& a_point, const RE::NiPoint3& a_rayOrigin, const RE::NiPoint3& a_rayDir)
		{
			const RE::NiPoint3 diff = a_point - a_rayOrigin;
			const float        proj = std::max(0.0f, Dot(diff, a_rayDir));
			const RE::NiPoint3 closest = a_rayOrigin + a_rayDir * proj;
			const RE::NiPoint3 delta = a_point - closest;
			return Dot(delta, delta);
		}

		bool RunSinglePick(
			RE::bhkWorld*        a_world,
			RE::PlayerCharacter* a_player,
			const RE::NiPoint3&  a_start,
			const RE::NiPoint3&  a_end,
			RE::COL_LAYER        a_layer,
			std::uint32_t        a_playerGroup,
			RE::bhkPickData&     a_outPick)
		{
			a_outPick = RE::bhkPickData{};
			a_outPick.rayInput.from = ToHavok(a_start);
			a_outPick.rayInput.to = ToHavok(a_end);
			a_outPick.ray = a_outPick.rayInput.to - a_outPick.rayInput.from;
			a_outPick.rayInput.enableShapeCollectionFilter = false;
			a_outPick.rayInput.filterInfo.SetCollisionLayer(a_layer);
			if (a_playerGroup != 0) {
				a_outPick.rayInput.filterInfo.SetSystemGroup(a_playerGroup);
			}
			a_outPick.rayOutput.Reset();

			if (!a_world->PickObject(a_outPick) || !a_outPick.rayOutput.HasHit() || !a_outPick.rayOutput.rootCollidable) {
				return false;
			}

			// Ignore self-hits on player
			auto* ref = RE::TESHavokUtilities::FindCollidableRef(*a_outPick.rayOutput.rootCollidable);
			if (ref == a_player) {
				return false;
			}
			return true;
		}
	}

	float GetWorldScale()
	{
		const float s = RE::bhkWorld::GetWorldScale();
		return (s > 1e-5f && s < 1.0f) ? s : 0.0142875f;
	}

	float GetWorldScaleInverse()
	{
		const float inv = RE::bhkWorld::GetWorldScaleInverse();
		return (inv > 1.0f && inv < 1000.0f) ? inv : 69.99125f;
	}

	RE::NiPoint3 HkToNiRaw(const RE::hkVector4& a_vec)
	{
		alignas(16) float v[4]{};
		_mm_store_ps(v, a_vec.quad);
		return RE::NiPoint3{ v[0], v[1], v[2] };
	}

	RE::hkVector4 NiToHkRaw(const RE::NiPoint3& a_vec)
	{
		return RE::hkVector4{ a_vec.x, a_vec.y, a_vec.z, 0.0f };
	}

	RE::hkVector4 ToHavok(const RE::NiPoint3& a_skyrimVec)
	{
		const float scale = GetWorldScale();
		return RE::hkVector4{ a_skyrimVec.x * scale, a_skyrimVec.y * scale, a_skyrimVec.z * scale, 0.0f };
	}

	RE::NiPoint3 FromHavok(const RE::hkVector4& a_havokVec)
	{
		const float inv = GetWorldScaleInverse();
		const auto  raw = HkToNiRaw(a_havokVec);
		return RE::NiPoint3{ raw.x * inv, raw.y * inv, raw.z * inv };
	}

	float Length(const RE::NiPoint3& a_v)
	{
		return std::sqrt(a_v.x * a_v.x + a_v.y * a_v.y + a_v.z * a_v.z);
	}

	float Dot(const RE::NiPoint3& a_a, const RE::NiPoint3& a_b)
	{
		return a_a.x * a_b.x + a_a.y * a_b.y + a_a.z * a_b.z;
	}

	RE::NiPoint3 Cross(const RE::NiPoint3& a_a, const RE::NiPoint3& a_b)
	{
		return RE::NiPoint3{
			a_a.y * a_b.z - a_a.z * a_b.y,
			a_a.z * a_b.x - a_a.x * a_b.z,
			a_a.x * a_b.y - a_a.y * a_b.x
		};
	}

	RE::NiPoint3 Normalize(const RE::NiPoint3& a_v, const RE::NiPoint3& a_fallback)
	{
		const float len = Length(a_v);
		if (len < 1e-5f) {
			return a_fallback;
		}
		return a_v * (1.0f / len);
	}

	RE::NiPoint3 ClampLength(const RE::NiPoint3& a_v, float a_maxLen)
	{
		const float len = Length(a_v);
		if (len > a_maxLen && len > 1e-5f) {
			return a_v * (a_maxLen / len);
		}
		return a_v;
	}

	RE::NiPoint3 ParallelTransport(
		const RE::NiPoint3& a_vec,
		const RE::NiPoint3& a_fromDir,
		const RE::NiPoint3& a_toDir)
	{
		const float d = std::clamp(Dot(a_fromDir, a_toDir), -1.0f, 1.0f);
		if (d > 0.99995f) {
			// Re-orthogonalize against toDir
			return Normalize(a_vec - a_toDir * Dot(a_vec, a_toDir), a_vec);
		}
		if (d < -0.9995f) {
			// Near 180-degree flip: reflect safely
			return Normalize(a_vec - a_toDir * Dot(a_vec, a_toDir), a_vec);
		}

		// Rodrigues rotation around axis = normalize(fromDir x toDir) by angle = acos(d)
		const RE::NiPoint3 axis = Normalize(Cross(a_fromDir, a_toDir));
		const float        angle = std::acos(d);
		const float        cosA = std::cos(angle);
		const float        sinA = std::sin(angle);

		const RE::NiPoint3 rotated =
			a_vec * cosA +
			Cross(axis, a_vec) * sinA +
			axis * (Dot(axis, a_vec) * (1.0f - cosA));

		// Keep strictly perpendicular to toDir
		return Normalize(rotated - a_toDir * Dot(rotated, a_toDir), rotated);
	}

	RE::NiPoint3 LocalHavokToWorldSkyrim(const RE::hkpRigidBody* a_body, const RE::NiPoint3& a_localHavok)
	{
		const auto&        t = a_body->motion.motionState.transform;
		const RE::NiPoint3 c0 = HkToNiRaw(t.rotation.col0);
		const RE::NiPoint3 c1 = HkToNiRaw(t.rotation.col1);
		const RE::NiPoint3 c2 = HkToNiRaw(t.rotation.col2);
		const RE::NiPoint3 tr = HkToNiRaw(t.translation);

		const RE::NiPoint3 worldHavok =
			c0 * a_localHavok.x +
			c1 * a_localHavok.y +
			c2 * a_localHavok.z +
			tr;

		const float inv = GetWorldScaleInverse();
		return worldHavok * inv;
	}

	RE::NiPoint3 WorldSkyrimToLocalHavok(const RE::hkpRigidBody* a_body, const RE::NiPoint3& a_worldSkyrim)
	{
		const auto&        t = a_body->motion.motionState.transform;
		const RE::NiPoint3 c0 = HkToNiRaw(t.rotation.col0);
		const RE::NiPoint3 c1 = HkToNiRaw(t.rotation.col1);
		const RE::NiPoint3 c2 = HkToNiRaw(t.rotation.col2);
		const RE::NiPoint3 tr = HkToNiRaw(t.translation);

		const float        scale = GetWorldScale();
		const RE::NiPoint3 worldHavok = a_worldSkyrim * scale;
		const RE::NiPoint3 d = worldHavok - tr;

		return RE::NiPoint3{
			Dot(d, c0),
			Dot(d, c1),
			Dot(d, c2)
		};
	}

	bool IsLeftHandedVRMode()
	{
		if (auto* ini = RE::INISettingCollection::GetSingleton()) {
			if (auto* setting = ini->GetSetting("bLeftHandedMode:VRInput")) {
				return setting->GetBool();
			}
		}
		return false;
	}

	HandPose GetHandAimPose(RE::PlayerCharacter* a_player, bool a_isLeftHand)
	{
		HandPose pose{};
		if (!a_player) {
			return pose;
		}

		auto* vrNodes = a_player->GetVRNodeData();
		if (!vrNodes) {
			return pose;
		}

		const bool leftHandedMode = IsLeftHandedVRMode();
		// In standard right-handed mode: Primary = Right, Secondary = Left.
		// In left-handed mode: Primary = Left, Secondary = Right.
		const bool isPrimary = (a_isLeftHand == leftHandedMode);

		RE::NiNode* aimNode = isPrimary ? vrNodes->PrimaryMagicAimNode.get() : vrNodes->SecondaryMagicAimNode.get();
		RE::NiNode* wandNode = a_isLeftHand ? vrNodes->LeftWandNode.get() : vrNodes->RightWandNode.get();
		RE::NiNode* chosen = aimNode ? aimNode : wandNode;
		if (!chosen) {
			return pose;
		}

		const auto& wt = chosen->world;
		pose.origin = wt.translate;

		// In Skyrim VR NiMatrix3, column 1 (Y) is forward along the magic aim ray,
		// column 0 (X) is right, column 2 (Z) is up.
		pose.right = Normalize(wt.rotate.GetVectorX(), { 1.0f, 0.0f, 0.0f });
		pose.forward = Normalize(wt.rotate.GetVectorY(), { 0.0f, 1.0f, 0.0f });
		pose.up = Normalize(wt.rotate.GetVectorZ(), { 0.0f, 0.0f, 1.0f });
		pose.valid = true;
		return pose;
	}

	void TriggerHaptic(bool a_isLeftHand, float a_durationNormalized)
	{
		if (!Settings::Get().enableHaptics) {
			return;
		}
		if (auto* openVR = RE::BSOpenVR::GetSingleton()) {
			const bool doRight = !a_isLeftHand;
			openVR->TriggerHapticPulse(doRight, std::clamp(a_durationNormalized, 0.01f, 1.0f));
		}
	}

	RE::hkpRigidBody* GetRigidBodyFromNode(RE::NiAVObject* a_node)
	{
		if (!a_node) {
			return nullptr;
		}
		auto* colObj = a_node->GetCollisionObject();
		if (!colObj || !colObj->body) {
			return nullptr;
		}
		auto* bhkRb = colObj->body->AsBhkRigidBody();
		if (!bhkRb) {
			return nullptr;
		}
		return bhkRb->GetRigidBody();
	}

	RE::hkpRigidBody* GetRigidBodyFromCollidable(const RE::hkpCollidable* a_collidable)
	{
		if (!a_collidable) {
			return nullptr;
		}
		// hkpWorldObject::BroadPhaseType::kEntity == 1
		if (a_collidable->broadPhaseHandle.type != 1) {
			return nullptr;
		}
		auto* owner = a_collidable->GetOwner<RE::hkpWorldObject>();
		if (!owner) {
			return nullptr;
		}
		return skyrim_cast<RE::hkpRigidBody*>(owner);
	}

	bool IsDynamicBody(const RE::hkpRigidBody* a_body)
	{
		if (!a_body) {
			return false;
		}
		const auto mtype = a_body->motion.type.get();
		if (mtype == RE::hkpMotion::MotionType::kFixed ||
			mtype == RE::hkpMotion::MotionType::kKeyframed ||
			mtype == RE::hkpMotion::MotionType::kInvalid ||
			mtype == RE::hkpMotion::MotionType::kCharacter) {
			return false;
		}
		return a_body->motion.GetMass() > 0.0001f;
	}

	void CollectRigidBodies(RE::NiAVObject* a_root, std::vector<RE::hkpRigidBody*>& a_outBodies)
	{
		if (!a_root) {
			return;
		}
		if (auto* rb = GetRigidBodyFromNode(a_root)) {
			if (std::find(a_outBodies.begin(), a_outBodies.end(), rb) == a_outBodies.end()) {
				a_outBodies.push_back(rb);
			}
		}
		if (auto* node = a_root->AsNode()) {
			for (auto& child : node->GetChildren()) {
				if (child) {
					CollectRigidBodies(child.get(), a_outBodies);
				}
			}
		}
	}

	bool IsBodyOwnedByRef(RE::TESObjectREFR* a_ref, const RE::hkpRigidBody* a_body)
	{
		if (!a_ref || !a_body) {
			return false;
		}
		auto* root = a_ref->Get3D();
		if (!root) {
			return false;
		}
		std::vector<RE::hkpRigidBody*> bodies;
		bodies.reserve(32);
		CollectRigidBodies(root, bodies);
		return std::find(bodies.begin(), bodies.end(), a_body) != bodies.end();
	}

	RE::NiAVObject* FindClosestBoneNodeWithBody(
		RE::Actor*          a_actor,
		const RE::NiPoint3& a_worldPoint,
		const RE::NiPoint3& a_rayOrigin,
		const RE::NiPoint3& a_rayDir,
		RE::hkpRigidBody**  a_outBody)
	{
		if (a_outBody) {
			*a_outBody = nullptr;
		}
		if (!a_actor) {
			return nullptr;
		}
		auto* root = a_actor->Get3D();
		if (!root) {
			return nullptr;
		}

		RE::NiAVObject*   bestNode = nullptr;
		RE::hkpRigidBody* bestBody = nullptr;
		float             bestScore = std::numeric_limits<float>::max();

		std::vector<RE::NiAVObject*> stack;
		stack.reserve(128);
		stack.push_back(root);

		while (!stack.empty()) {
			auto* cur = stack.back();
			stack.pop_back();
			if (!cur) {
				continue;
			}

			if (auto* rb = GetRigidBodyFromNode(cur)) {
				const RE::NiPoint3 bonePos = cur->world.translate;
				const RE::NiPoint3 dp = bonePos - a_worldPoint;
				const float        distPointSq = Dot(dp, dp);
				const float        distRaySq = PointToRayDistanceSq(bonePos, a_rayOrigin, a_rayDir);
				// Blend distance to exact hit point and distance to aim ray
				const float score = distPointSq * 0.65f + distRaySq * 0.35f;
				if (score < bestScore) {
					bestScore = score;
					bestNode = cur;
					bestBody = rb;
				}
			}

			if (auto* node = cur->AsNode()) {
				for (auto& child : node->GetChildren()) {
					if (child) {
						stack.push_back(child.get());
					}
				}
			}
		}

		if (a_outBody) {
			*a_outBody = bestBody;
		}
		return bestNode;
	}

	RE::hkpRigidBody* ResolveTargetBody(
		RE::TESObjectREFR*       a_ref,
		const RE::BSFixedString& a_boneName,
		const RE::hkpRigidBody*  a_lastKnownBody)
	{
		if (!a_ref) {
			return nullptr;
		}
		auto* root = a_ref->Get3D();
		if (!root) {
			return nullptr;
		}

		// 1. Prefer exact bone name lookup (works seamlessly across ragdoll transitions!)
		if (!a_boneName.empty()) {
			if (auto* boneObj = root->GetObjectByName(a_boneName)) {
				if (auto* rb = GetRigidBodyFromNode(boneObj)) {
					return rb;
				}
			}
		}

		// 2. Otherwise verify lastKnownBody is still part of this ref's 3D hierarchy
		std::vector<RE::hkpRigidBody*> bodies;
		bodies.reserve(24);
		CollectRigidBodies(root, bodies);
		if (a_lastKnownBody) {
			for (auto* b : bodies) {
				if (b == a_lastKnownBody) {
					return b;
				}
			}
		}

		// 3. Fallback to first dynamic body on the ref
		for (auto* b : bodies) {
			if (IsDynamicBody(b)) {
				return b;
			}
		}
		return bodies.empty() ? nullptr : bodies.front();
	}

	GrabCandidate CastGrabRay(
		RE::bhkWorld*        a_world,
		RE::PlayerCharacter* a_player,
		const HandPose&      a_pose,
		float                a_maxDist,
		float                a_coneRadius)
	{
		GrabCandidate result{};
		if (!a_world || !a_player || !a_pose.valid) {
			return result;
		}

		RE::CFilter playerFilter{};
		a_player->GetCollisionFilterInfo(playerFilter);
		const std::uint32_t playerGroup = playerFilter.GetSystemGroup();

		// Offset ray start slightly past hand mesh to avoid self-collision
		const RE::NiPoint3 baseStart = a_pose.origin + a_pose.forward * 14.0f;
		const float        rayLen = std::max(50.0f, a_maxDist - 14.0f);

		// Build center ray + 4 subtle cone-assist rays
		struct RayDef
		{
			RE::NiPoint3 start;
			RE::NiPoint3 end;
		};
		std::vector<RayDef> rays;
		rays.reserve(5);
		rays.push_back({ baseStart, baseStart + a_pose.forward * rayLen });

		if (a_coneRadius > 1.0f) {
			const float halfSpread = a_coneRadius;
			const std::array<RE::NiPoint3, 4> offsets = {
				a_pose.right * halfSpread,
				a_pose.right * -halfSpread,
				a_pose.up * halfSpread,
				a_pose.up * -halfSpread
			};
			for (const auto& off : offsets) {
				const RE::NiPoint3 endPt = baseStart + a_pose.forward * rayLen + off;
				rays.push_back({ baseStart, endPt });
			}
		}

		// Acquire Havok read lock for raycasts & collidable inspection
		RE::BSReadLockGuard lock(a_world->worldLock);

		const std::array<RE::COL_LAYER, 2> layers = {
			RE::COL_LAYER::kProjectile,
			RE::COL_LAYER::kItemPick
		};

		float bestFraction = 2.0f;

		for (std::size_t rIdx = 0; rIdx < rays.size(); ++rIdx) {
			const auto& ray = rays[rIdx];
			for (const auto layer : layers) {
				RE::bhkPickData pick{};
				if (!RunSinglePick(a_world, a_player, ray.start, ray.end, layer, playerGroup, pick)) {
					continue;
				}

				const auto* collidable = pick.rayOutput.rootCollidable;
				const auto  hitLayer = collidable->GetCollisionLayer();

				// If center ray directly hits a solid wall/terrain closer than any assist ray, respect occlusion
				const float frac = pick.rayOutput.hitFraction;
				if (!IsGrabbableLayer(hitLayer)) {
					if (rIdx == 0 && frac < bestFraction) {
						// Static geometry blocks anything behind it on center ray
						bestFraction = frac;
					}
					continue;
				}

				auto* ref = RE::TESHavokUtilities::FindCollidableRef(*collidable);
				if (!ref || ref == a_player || ref->IsDisabled() || ref->IsDeleted()) {
					continue;
				}

				auto* actor = ref->As<RE::Actor>();
				auto* hitNode = RE::TESHavokUtilities::FindCollidableObject(*collidable);
				auto* hitBody = GetRigidBodyFromCollidable(collidable);

				// Non-actors must have a movable dynamic rigid body (no grabbing static walls/furniture)
				if (!actor) {
					if (!hitBody || !IsDynamicBody(hitBody)) {
						continue;
					}
				} else {
					if (actor->IsGhost()) {
						continue;
					}
				}

				// Ignore hits occluded behind closer geometry on center ray
				if (frac > bestFraction) {
					continue;
				}

				const RE::NiPoint3 hitPos = ray.start + (ray.end - ray.start) * frac;
				const float        distFromHand = Length(hitPos - a_pose.origin);

				GrabCandidate cand{};
				cand.ref = ref;
				cand.actor = actor;
				cand.hitPosWorld = hitPos;
				cand.distance = distFromHand;
				cand.isActor = (actor != nullptr);

				if (actor) {
					// If we directly hit a bone node with a rigid body (e.g. PLANCK active ragdoll or already ragdolled/dead),
					// use that EXACT bone! Otherwise find the closest bone on the skeleton to the exact ray hit point.
					if (hitNode && hitBody && GetRigidBodyFromNode(hitNode) == hitBody) {
						cand.node = hitNode;
						cand.body = hitBody;
					} else {
						RE::hkpRigidBody* boneRb = nullptr;
						cand.node = FindClosestBoneNodeWithBody(actor, hitPos, a_pose.origin, a_pose.forward, &boneRb);
						cand.body = boneRb;
					}

					if (!cand.node || !cand.body) {
						continue;
					}
					cand.boneName = cand.node->name;
					cand.localHitOffsetHavok = WorldSkyrimToLocalHavok(cand.body, hitPos);
				} else {
					cand.node = hitNode;
					cand.body = hitBody;
					if (hitNode) {
						cand.boneName = hitNode->name;
					}
					cand.localHitOffsetHavok = WorldSkyrimToLocalHavok(cand.body, hitPos);
				}

				cand.valid = true;
				result = cand;
				bestFraction = frac;

				// Center ray hit a valid grabbable target — return immediately!
				if (rIdx == 0) {
					return result;
				}
			}
		}

		return result;
	}

	bool TriggerInstantRagdoll(RE::Actor* a_actor, RE::PlayerCharacter* a_player, bool a_allowLargeCreatures, bool a_makeHostile)
	{
		if (!a_actor || !a_player || a_actor == a_player) {
			return false;
		}
		if (a_actor->IsDead() || a_actor->IsInRagdollState()) {
			return true;
		}

		auto* process = a_actor->GetActorRuntimeData().currentProcess;
		if (!process) {
			return false;
		}

		// Temporarily bypass kNoKnockdowns / kNotPushable on large creatures (Giants, Mammoths, Trolls, etc.)
		RE::TESRace* race = a_actor->GetRace();
		bool         clearedNoKnockdown = false;
		bool         clearedNotPushable = false;

		if (a_allowLargeCreatures && race) {
			if (race->data.flags.any(RE::RACE_DATA::Flag::kNoKnockdowns)) {
				race->data.flags.reset(RE::RACE_DATA::Flag::kNoKnockdowns);
				clearedNoKnockdown = true;
			}
			if (race->data.flags.any(RE::RACE_DATA::Flag::kNotPushable)) {
				race->data.flags.reset(RE::RACE_DATA::Flag::kNotPushable);
				clearedNotPushable = true;
			}
		}

		// Zero-magnitude KnockExplosion triggers Skyrim's native ragdoll transition cleanly
		// (and signals PLANCK active ragdoll to hand off cleanly to full ragdoll).
		process->KnockExplosion(a_actor, a_player->GetPosition(), 0.0f);

		if (race) {
			if (clearedNoKnockdown) {
				race->data.flags.set(RE::RACE_DATA::Flag::kNoKnockdowns);
			}
			if (clearedNotPushable) {
				race->data.flags.set(RE::RACE_DATA::Flag::kNotPushable);
			}
		}

		if (a_makeHostile && !a_actor->IsPlayerTeammate() && !a_actor->IsInCombat()) {
			a_actor->StartCombat(a_player);
		}

		return true;
	}
}

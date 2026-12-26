#include "TelekinesisController.h"

#include "Config.h"
#include "ForceCrush.h"
#include "CrushPose.h"
#include "SpellManager.h"

namespace DTVR
{
	namespace
	{
		constexpr float kRadToDeg = 57.2957795f;
		constexpr float kMaxVelocityHistorySeconds = 0.11f;

		bool IsHandCastingOurSpell(RE::PlayerCharacter* a_player, bool a_isLeft, RE::MagicCaster** a_outCaster = nullptr)
		{
			if (a_outCaster) {
				*a_outCaster = nullptr;
			}
			if (!a_player) {
				return false;
			}

			const bool offHand = a_isLeft != PhysicsUtils::IsLeftHandedVRMode();
			const auto source = offHand ? RE::MagicSystem::CastingSource::kLeftHand : RE::MagicSystem::CastingSource::kRightHand;
			auto*      caster = a_player->GetMagicCaster(source);
			if (a_outCaster) {
				*a_outCaster = caster;
			}
			if (!caster || !SpellManager::Get().IsOurSpell(caster->currentSpell)) {
				return false;
			}

			const auto st = caster->state.get();
			return st == RE::MagicCaster::State::kCasting || st == RE::MagicCaster::State::kCharging;
		}
	}

	// A dying actor may replace its entire ragdoll. Keep the handle, distance,
	// input and gravity hold count, but never drive a severed or replaced bone.
	void TelekinesisController::HandSlot::InvalidateRagdoll()
	{
		boneName = RE::BSFixedString{};
		lastKnownBody.reset();
		cached3DRoot = nullptr;
		cachedActorBodies.clear();
		cachedTotalMass = 0.0f;
		bodyRefreshTimer = 0.0f;
		localHitOffsetHavok = RE::NiPoint3{};
		hasPrevActualVel = false;
		hasLastCmdVel = false;
		velocityHistory.clear();
	}

	void TelekinesisController::HandSlot::Clear()
	{
		active = false;
		Crush::CaptureGrip(isLeft, false);
		Crush::SetFist(isLeft, false);
		finishedCorpse = false;
		missing3DTime = 0.0f;
		crush = {};
		input = {};
		bridged = false;
		waitForTrigger = false;
		foldingBodies = 0;
		waitForOpen = false;
		probeCooldown = 0.0f;
		targetHandle.reset();
		targetFormID = 0;
		isActor = false;
		InvalidateRagdoll();
		wasActorDead = false;
		holdDistance = 200.0f;
		laggedTargetPos = RE::NiPoint3{};
		laggedTargetVel = RE::NiPoint3{};
		currentReelVel = RE::NiPoint3{};
		atDistanceLimit = false;
		holdElapsed = 0.0f;
		ragdollGraceTimer = 0.0f;
		reKnockCooldown = 0.0f;
		prevActualVel = RE::NiPoint3{};
		lastCmdVel = RE::NiPoint3{};
	}

	TelekinesisController& TelekinesisController::Get()
	{
		static TelekinesisController instance{};
		return instance;
	}

	void TelekinesisController::ResetAll()
	{
		if (auto* player = RE::PlayerCharacter::GetSingleton()) {
			RE::bhkWorld* world = nullptr;
			if (auto* cell = player->GetParentCell()) {
				world = cell->GetbhkWorld();
			}
			for (auto& slot : _hands) {
				if (slot.active) {
					ReleaseHand(slot, player, world, false);
				}
			}
		}
		for (auto& slot : _hands) {
			slot.Clear();
			slot.wasCasting = false;
		}
		_finishes.clear();
		_thrownTargets.clear();
		_pendingImpacts.clear();
		_actorGravityHoldCount.clear();
		_impactCooldowns.clear();
		_checkedAutoSpell = false;
		_lastSpikeLogTime = -10.0f;
		_lastPerfLogTime = 0.0f;
		_perfSamples = 0;
		_perfTotalUs = 0;
		_perfLockUs = 0;
		_perfMaxUs = 0;
	}

	void TelekinesisController::Update(RE::PlayerCharacter* a_player, float a_delta)
	{
		if (!a_player || !SpellManager::Get().GetSpell()) {
			return;
		}

		// Pause cleanly while menus are open or game is paused
		if (auto* ui = RE::UI::GetSingleton(); ui && ui->GameIsPaused()) {
			for (const auto& hand : _hands) {
				Crush::SetFist(hand.isLeft, false);
				Crush::CaptureGrip(hand.isLeft, false);
			}
			return;
		}

		if (!_checkedAutoSpell) {
			_checkedAutoSpell = true;
			SpellManager::Get().EnsurePlayerHasSpell();
		}

		// Allow the death transition to rebuild the ragdoll before asking DF
		// to detach limbs. Never retain a raw pointer or cut a living actor.
		std::erase_if(_finishes, [&](PendingCrush& finish) {
			finish.elapsed += std::clamp(a_delta, 0.0f, 0.05f);
			if (finish.elapsed < 0.12f) {
				return false;
			}
			auto ref = finish.target.get();
			auto* actor = ref ? ref->As<RE::Actor>() : nullptr;
			if (!actor || actor->IsDisabled() || actor->IsDeleted() || finish.elapsed > 1.5f) {
				return true;
			}
			if (!actor->IsDead() || !actor->Get3D()) {
				return false;
			}
			// Restore normal gravity on parts about to detach. The next physics
			// drive resumes suspension on the surviving bodies in this same frame.
			bool held = false;
			for (auto& hand : _hands) {
				if (hand.active && hand.targetFormID == actor->GetFormID()) {
					hand.InvalidateRagdoll();
					held = true;
				}
			}
			Crush::DeathBurst(actor);
			if (Settings::Get().crushDismember) {
				if (auto* cell = actor->GetParentCell(); held && cell) {
					RestoreActorGravity(actor, cell->GetbhkWorld());
				}
				Crush::Dismember(actor, a_player);
			}
			return true;
		});

		// Ultra-fast idle path: zero cell/world lookups, zero heap allocations, zero locks when not using our spell
		const bool leftCasting = IsHandCastingOurSpell(a_player, true);
		const bool rightCasting = IsHandCastingOurSpell(a_player, false);
		if (!leftCasting && !rightCasting && !_hands[0].active && !_hands[1].active && _thrownTargets.empty()) {
			for (auto& hand : _hands) {
				hand.waitForTrigger = false;
				if (hand.waitForOpen) {
					hand.Clear();
				}
			}
			_hands[0].probeCooldown = 0.0f;
			_hands[0].wasCasting = false;
			_hands[1].probeCooldown = 0.0f;
			_hands[1].wasCasting = false;
			return;
		}

		// In God Mode (tgm), prevent our spell (or combat overhauls like Blade & Blunt) from draining Stamina or Magicka while casting
		if ((leftCasting || rightCasting) && RE::PlayerCharacter::IsGodMode()) {
			if (auto* avOwner = a_player->AsActorValueOwner()) {
				const float maxStam = avOwner->GetPermanentActorValue(RE::ActorValue::kStamina);
				const float curStam = avOwner->GetActorValue(RE::ActorValue::kStamina);
				if (curStam < maxStam) {
					avOwner->ModActorValue(RE::ACTOR_VALUE_MODIFIER::kDamage, RE::ActorValue::kStamina, maxStam - curStam);
				}
				const float maxMag = avOwner->GetPermanentActorValue(RE::ActorValue::kMagicka);
				const float curMag = avOwner->GetActorValue(RE::ActorValue::kMagicka);
				if (curMag < maxMag) {
					avOwner->ModActorValue(RE::ACTOR_VALUE_MODIFIER::kDamage, RE::ActorValue::kMagicka, maxMag - curMag);
				}
			}
		}

		const auto  tStart = std::chrono::steady_clock::now();
		const float dt = std::clamp(a_delta, 0.001f, 0.05f);
		_elapsedTime += dt;

		// Prune expired impact cooldown entries periodically
		if (_impactCooldowns.size() > 64) {
			for (auto it = _impactCooldowns.begin(); it != _impactCooldowns.end();) {
				if (_elapsedTime - it->second > 5.0f) {
					it = _impactCooldowns.erase(it);
				} else {
					++it;
				}
			}
		}

		auto* cell = a_player->GetParentCell();
		auto* world = cell ? cell->GetbhkWorld() : nullptr;
		if (!world) {
			for (auto& slot : _hands) {
				if (slot.active) {
					slot.Clear();
				}
			}
			_thrownTargets.clear();
			return;
		}

		_pendingImpacts.clear();

		// Phase 1 (OUTSIDE worldLock): casting checks, Magicka drain, grab probes, ragdoll keep-down, ref-counted body caching
		const PreparedHand prepL = PrepareHand(_hands[0], a_player, world, dt);
		const PreparedHand prepR = PrepareHand(_hands[1], a_player, world, dt);
		PrepareThrownTargets(dt);

		// Phase 2 (SINGLE consolidated worldLock per frame to minimize contention with MultithreadedPhysicsNG / PLANCK / HIGGS)
		std::uint64_t lockUs = 0;
		if (prepL.ready || prepR.ready) {
			const auto           tLock = std::chrono::steady_clock::now();
			RE::BSWriteLockGuard lock(world->worldLock);
			if (prepL.ready) {
				DriveHandPhysicsLocked(_hands[0], prepL, world, dt);
			}
			if (prepR.ready) {
				DriveHandPhysicsLocked(_hands[1], prepR, world, dt);
			}
			if (!_thrownTargets.empty()) {
				PollThrownTargetsLocked(world, dt);
			}
			lockUs = static_cast<std::uint64_t>(
				std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - tLock).count());
		} else if (!_thrownTargets.empty()) {
			const auto          tLock = std::chrono::steady_clock::now();
			RE::BSReadLockGuard lock(world->worldLock);
			PollThrownTargetsLocked(world, dt);
			lockUs = static_cast<std::uint64_t>(
				std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - tLock).count());
		}

		// Phase 3 (OUTSIDE worldLock): apply impact damage and collateral knockdowns
		if (!_pendingImpacts.empty()) {
			ProcessPendingImpacts(a_player, _pendingImpacts);
		}

		// Damage, destruction and DF can rebuild 3D. Finish both physics drives first.
		for (auto& slot : _hands) {
			if (slot.active && slot.crush.due) {
				ProcessCrush(slot, a_player, world);
			}
		}

		// Lightweight frame-time telemetry: alerts immediately on >3ms spikes and logs 5s summaries in debug mode
		const auto totalUs = static_cast<std::uint64_t>(
			std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - tStart).count());
		_perfSamples += 1;
		_perfTotalUs += totalUs;
		_perfLockUs += lockUs;
		if (totalUs > _perfMaxUs) {
			_perfMaxUs = totalUs;
		}

		if (totalUs >= 3000 && (_elapsedTime - _lastSpikeLogTime) >= 3.0f) {
			_lastSpikeLogTime = _elapsedTime;
			SKSE::log::warn(
				"[Perf] Slow Update frame: total={}us, worldLock={}us (activeL={}, activeR={}, thrown={})",
				totalUs,
				lockUs,
				_hands[0].active,
				_hands[1].active,
				_thrownTargets.size());
		}

		if (Settings::Get().debugLogging && (_elapsedTime - _lastPerfLogTime) >= 5.0f && _perfSamples > 0) {
			_lastPerfLogTime = _elapsedTime;
			SKSE::log::info(
				"[Perf] Active 5s avg={}us, lockAvg={}us, max={}us (samples={})",
				_perfTotalUs / _perfSamples,
				_perfLockUs / _perfSamples,
				_perfMaxUs,
				_perfSamples);
			_perfSamples = 0;
			_perfTotalUs = 0;
			_perfLockUs = 0;
			_perfMaxUs = 0;
		}
	}

	TelekinesisController::PreparedHand TelekinesisController::PrepareHand(
		HandSlot&            a_slot,
		RE::PlayerCharacter* a_player,
		RE::bhkWorld*        a_world,
		float                a_dt)
	{
		PreparedHand     prep{};
		RE::MagicCaster* caster = nullptr;
		const auto& cfg = Settings::Get();
		const bool nativeCast = IsHandCastingOurSpell(a_player, a_slot.isLeft, &caster);
		const bool monitor = cfg.enableForceCrush && (a_slot.active || a_slot.waitForOpen || a_slot.waitForTrigger);
		const auto buttons = monitor ? a_slot.input.Update(Crush::GetButtons(a_slot.isLeft), a_dt) : Crush::Buttons{};
		const bool grip = buttons.grip;

		if (a_slot.waitForTrigger) {
			a_slot.waitForTrigger = nativeCast && !buttons.trigger;
			if (a_slot.waitForTrigger) {
				return prep;
			}
		}
		if (a_slot.waitForOpen) {
			a_slot.waitForOpen = grip && nativeCast;
			if (a_slot.waitForOpen) {
				Crush::CaptureGrip(a_slot.isLeft, true);
				return prep;
			}
			Crush::CaptureGrip(a_slot.isLeft, false);
		}
		if (a_slot.active && cfg.bridgeISPVR && a_slot.input.Released()) {
			if (cfg.debugLogging) {
				SKSE::log::info("Crush {} trigger released, charge={:.3f}", a_slot.isLeft ? "L" : "R", a_slot.crush.elapsed);
			}
			ReleaseHand(a_slot, a_player, a_world, true);
			a_slot.waitForTrigger = nativeCast;
			return prep;
		}

		// Trigger is independent of ISPVR's synthetic cast/release events.
		// Never acquire a new target through the fallback or carry it across spells.
		const bool bridge = !nativeCast && a_slot.active && cfg.bridgeISPVR &&
			a_slot.input.Continue(Crush::UsesGripCasting()) &&
			!a_player->IsDead() && a_player->AsActorState()->IsWeaponDrawn() &&
			a_player->GetEquippedObject(a_slot.isLeft != PhysicsUtils::IsLeftHandedVRMode()) == SpellManager::Get().GetSpell();
		if (cfg.debugLogging && a_slot.active && (grip != a_slot.crush.closed || bridge != a_slot.bridged || (!nativeCast && !bridge))) {
			SKSE::log::info("Crush {} target={:08X} valid={} trigger={} grip={} cast={} bridge={} charge={:.3f}",
				a_slot.isLeft ? "L" : "R", a_slot.targetFormID, buttons.valid, buttons.trigger, grip, nativeCast, bridge, a_slot.crush.elapsed);
		}
		a_slot.bridged = bridge;
		const bool isCasting = nativeCast || bridge;
		prep.isCasting = isCasting;

		// Drain any fractional Magicka cost remainder (respecting God Mode / tgm)
		if (isCasting && !RE::PlayerCharacter::IsGodMode()) {
			const float extraCost = bridge ? cfg.magickaCostPerSecond : SpellManager::Get().GetExtraFractionalCostPerSecond();
			if (extraCost > 0.0001f) {
				auto* avOwner = a_player->AsActorValueOwner();
				if (avOwner) {
					const float currentMagicka = avOwner->GetActorValue(RE::ActorValue::kMagicka);
					const float drain = extraCost * a_dt;
					if (currentMagicka <= drain) {
						avOwner->ModActorValue(RE::ACTOR_VALUE_MODIFIER::kDamage, RE::ActorValue::kMagicka, -currentMagicka);
						if (caster && nativeCast) {
							caster->InterruptCast(false);
						}
						if (a_slot.active) {
							ReleaseHand(a_slot, a_player, a_world, true);
						}
						a_slot.probeCooldown = 0.0f;
						a_slot.wasCasting = false;
						return prep;
					}
					avOwner->ModActorValue(RE::ACTOR_VALUE_MODIFIER::kDamage, RE::ActorValue::kMagicka, -drain);
				}
			}
		}

		if (!isCasting) {
			if (a_slot.active) {
				ReleaseHand(a_slot, a_player, a_world, true);
			}
			a_slot.probeCooldown = 0.0f;
			a_slot.wasCasting = false;
			return prep;
		}

		const HandPose pose = PhysicsUtils::GetHandAimPose(a_player, a_slot.isLeft);
		if (!pose.valid) {
			if (a_slot.active) {
				ReleaseHand(a_slot, a_player, a_world, false);
			}
			a_slot.wasCasting = isCasting;
			return prep;
		}

		// If not holding a target yet, probe immediately on first press then throttle to ~28 Hz while scanning empty air
		if (!a_slot.active) {
			a_slot.probeCooldown -= a_dt;
			if (!a_slot.wasCasting || a_slot.probeCooldown <= 0.0f) {
				a_slot.probeCooldown = 0.035f;
				TryBeginGrab(a_slot, a_player, a_world, pose);
			}
			a_slot.wasCasting = isCasting;
			return prep;
		}

		// Validate held reference
		auto refPtr = a_slot.targetHandle.get();
		// The actor's 3D may disappear for a few frames during death or a cut.
		// Continue to honor trigger release and unequip above while waiting.
		if (refPtr && a_slot.isActor && !refPtr->IsDeleted() && !refPtr->IsDisabled() && !refPtr->Get3D()) {
			a_slot.missing3DTime += a_dt;
			if (a_slot.missing3DTime < 1.5f) {
				a_slot.InvalidateRagdoll();
				a_slot.crush.due = false;
				Crush::CaptureGrip(a_slot.isLeft, true);
				Crush::SetFist(a_slot.isLeft, grip);
				return prep;
			}
		}
		a_slot.missing3DTime = 0.0f;
		if (!refPtr || refPtr->IsDeleted() || refPtr->IsDisabled() || !refPtr->Get3D()) {
			ReleaseHand(a_slot, a_player, a_world, false);
			a_slot.wasCasting = isCasting;
			return prep;
		}

		auto*       ref = refPtr.get();
		auto*       actor = a_slot.isActor ? ref->As<RE::Actor>() : nullptr;
		Crush::CaptureGrip(a_slot.isLeft, true);
		if (actor && grip && !a_slot.crush.closed) {
			a_slot.foldForward = PhysicsUtils::Normalize(ref->Get3D()->world.rotate.GetVectorY(), pose.forward);
			PhysicsUtils::TriggerHaptic(a_slot.isLeft, 0.18f);
		}
		Crush::SetFist(a_slot.isLeft, grip);
		a_slot.crush.Advance(grip, a_dt);
		a_slot.holdElapsed += a_dt;

		// Keep living actors in ragdoll while held (must run OUTSIDE worldLock)
		if (actor && !actor->IsDead() && cfg.ragdollLivingActors) {
			if (a_slot.ragdollGraceTimer > 0.0f) {
				a_slot.ragdollGraceTimer -= a_dt;
			}
			if (a_slot.reKnockCooldown > 0.0f) {
				a_slot.reKnockCooldown -= a_dt;
			}

			const auto knockState = actor->AsActorState()->GetKnockState();
			const bool tryingToStand =
				!actor->IsInRagdollState() ||
				knockState == RE::KNOCK_STATE_ENUM::kGetUp;

			if (a_slot.ragdollGraceTimer <= 0.0f && a_slot.reKnockCooldown <= 0.0f && tryingToStand) {
				PhysicsUtils::TriggerInstantRagdoll(actor, a_player, cfg.ragdollLargeCreatures, cfg.makeTargetHostile);
				a_slot.reKnockCooldown = 0.25f;
				a_slot.cached3DRoot = nullptr;  // Refresh cached bodies after re-knockdown
			}
		}

		// Update pull/push hold distance from palm orientation (sideways = hold, up = pull, down = push)
		UpdateWristDistance(a_slot, pose, a_dt);

		// Compute snappy weight-lagged target position
		const RE::NiPoint3 rawTargetPos = pose.origin + pose.forward * a_slot.holdDistance;
		const float        tau = std::max(0.01f, cfg.weightDelaySeconds);
		const float        alpha = 1.0f - std::exp(-a_dt / tau);
		const RE::NiPoint3 prevLagged = a_slot.laggedTargetPos;
		a_slot.laggedTargetPos = prevLagged + (rawTargetPos - prevLagged) * alpha;
		a_slot.laggedTargetVel = (a_slot.laggedTargetPos - prevLagged) * (1.0f / a_dt);

		// Cache ref-counted rigid bodies per 3D root, refreshing on root/death/world change or every 0.25s
		// so DismemberingFramework, PLANCK, or equipment drops never leave detached bodies in the cache
		a_slot.bodyRefreshTimer -= a_dt;
		auto*      curRoot = ref->Get3D();
		auto*      hkWorld = a_world ? a_world->GetWorld1() : nullptr;
		const bool actorDeadNow = actor ? actor->IsDead() : false;
		if (actorDeadNow && !a_slot.wasActorDead) {
			a_slot.InvalidateRagdoll();
		} else if (!actorDeadNow && a_slot.wasActorDead) {
			a_slot.finishedCorpse = false;
		}
		const bool bodyDetached = !a_slot.lastKnownBody || (hkWorld && a_slot.lastKnownBody->world != hkWorld);
		const bool needsBodyRefresh =
			(curRoot != a_slot.cached3DRoot) ||
			bodyDetached ||
			(actor && (a_slot.cachedActorBodies.empty() || actorDeadNow != a_slot.wasActorDead || a_slot.bodyRefreshTimer <= 0.0f));

		if (needsBodyRefresh) {
			a_slot.cached3DRoot = curRoot;
			a_slot.wasActorDead = actorDeadNow;
			a_slot.bodyRefreshTimer = 0.25f;
			a_slot.cachedActorBodies.clear();
			a_slot.cachedTotalMass = 0.0f;
			if (actor && curRoot) {
				a_slot.cachedActorBodies.reserve(32);
				PhysicsUtils::CollectRigidBodiesRef(curRoot, a_slot.cachedActorBodies);
			}
			if (actorDeadNow && a_slot.boneName.empty()) {
				// Prefer the torso over an arbitrary finger after dismemberment.
				// A second hand uses a different body when one is available.
				const auto& other = _hands[a_slot.isLeft ? 1 : 0];
				auto* occupied = other.active && other.targetFormID == a_slot.targetFormID ?
					other.lastKnownBody.get() : nullptr;
				RE::hkpRigidBody* anchor = nullptr;
				{
					RE::BSReadLockGuard lock(a_world->worldLock);
					anchor = Crush::FindAnchor(a_slot.cachedActorBodies, occupied, [&](auto* part) {
						return PhysicsUtils::IsBodyValidInWorld(part, a_world);
					});
					if (anchor && anchor != a_slot.lastKnownBody.get()) {
						// Preserve the floating grab point so a limb-to-torso
						// transfer doesn't snap the torso to the old limb position.
						a_slot.localHitOffsetHavok = PhysicsUtils::WorldSkyrimToLocalHavok(anchor, a_slot.laggedTargetPos);
					}
				}
				a_slot.lastKnownBody.reset(anchor);
			} else {
				a_slot.lastKnownBody.reset(PhysicsUtils::ResolveTargetBody(ref, a_slot.boneName, a_slot.lastKnownBody.get()));
			}
		}

		if (!a_slot.lastKnownBody) {
			a_slot.wasCasting = isCasting;
			return prep;
		}

		// Avoid overwriting the other hand's directly held bone if both hands grab the same actor
		const HandSlot& otherSlot = _hands[a_slot.isLeft ? 1 : 0];
		if (otherSlot.active && otherSlot.targetFormID == a_slot.targetFormID) {
			prep.otherHeldBody = otherSlot.lastKnownBody;
		}

		prep.ready = true;
		prep.actor = actor;
		prep.body = a_slot.lastKnownBody;
		return prep;
	}

	void TelekinesisController::DriveHandPhysicsLocked(
		HandSlot&           a_slot,
		const PreparedHand& a_prep,
		RE::bhkWorld*       a_world,
		float               a_dt)
	{
		const auto&       cfg = Settings::Get();
		auto*             actor = a_prep.actor;
		RE::hkpRigidBody* body = a_prep.body.get();
		RE::hkpRigidBody* otherHeldBody = a_prep.otherHeldBody.get();
		bool              sawDetachedBody = false;

		// Cancel most gravity across all valid live bones of a held actor's ragdoll
		if (actor && !a_slot.cachedActorBodies.empty()) {
			const float heldGrav = std::clamp(1.0f - cfg.ragdollGravityCancel, 0.0f, 1.0f);
			const bool  calcMass = (a_slot.cachedTotalMass <= 0.0f);
			float       massSum = 0.0f;
			for (const auto& bPtr : a_slot.cachedActorBodies) {
				auto* b = bPtr.get();
				if (PhysicsUtils::IsBodyValidInWorld(b, a_world)) {
					b->motion.gravityFactor = heldGrav;
					if (calcMass) {
						massSum += b->motion.GetMass();
					}
				} else if (b && b->world != a_world->GetWorld1()) {
					sawDetachedBody = true;
				}
			}
			if (calcMass && massSum > 0.0f) {
				a_slot.cachedTotalMass = massSum;
			}
		}

		if (!PhysicsUtils::IsBodyValidInWorld(body, a_world)) {
			// Waiting for ragdoll transition or body was detached/swapped; refresh cache next frame outside worldLock
			a_slot.cached3DRoot = nullptr;
			a_slot.bodyRefreshTimer = 0.0f;
			a_slot.wasCasting = a_prep.isCasting;
			return;
		}

		const RE::NiPoint3 curGrabWorld = PhysicsUtils::LocalHavokToWorldSkyrim(body, a_slot.localHitOffsetHavok);
		const RE::NiPoint3 curVel = PhysicsUtils::FromHavok(body->motion.linearVelocity);

		// Detect real high-speed wall/floor/NPC slams while holding:
		// Compare ACTUAL Havok velocity frame-to-frame (never our commanded spring velocity),
		// skip the grab/lift startup grace window, and require our hand to still be pushing
		// in the same direction so braking/reversing in open air never causes false damage.
		if (cfg.enableImpactDamage &&
			a_slot.holdElapsed >= cfg.grabDamageGraceSeconds &&
			a_slot.hasPrevActualVel &&
			a_slot.hasLastCmdVel) {
			const float prevSpeed = PhysicsUtils::Length(a_slot.prevActualVel);
			const float cmdSpeed = PhysicsUtils::Length(a_slot.lastCmdVel);
			if (prevSpeed >= cfg.minHeldImpactSpeed && cmdSpeed >= cfg.minHeldImpactSpeed * 0.75f) {
				const RE::NiPoint3 prevDir = a_slot.prevActualVel * (1.0f / prevSpeed);
				const RE::NiPoint3 cmdDir = a_slot.lastCmdVel * (1.0f / cmdSpeed);
				if (PhysicsUtils::Dot(cmdDir, prevDir) > 0.35f) {
					const float velAlongPrev = PhysicsUtils::Dot(curVel, prevDir);
					const float decel = prevSpeed - velAlongPrev;
					if (decel >= cfg.minHeldImpactSpeed) {
						PendingImpact imp{};
						imp.sourceHandle = a_slot.targetHandle;
						imp.sourceFormID = a_slot.targetFormID;
						imp.impactPos = curGrabWorld;
						imp.impactDir = prevDir;
						imp.impactSpeed = decel;
						imp.mass = std::max(1.0f, body->motion.GetMass());
						imp.sourceIsActor = a_slot.isActor;
						imp.hapticHand = a_slot.isLeft ? 0 : 1;
						_pendingImpacts.push_back(imp);
					}
				}
			}
		}

		// Strong spring-damper + velocity feedforward control toward lagged target position
		const RE::NiPoint3 error = a_slot.laggedTargetPos - curGrabWorld;
		const RE::NiPoint3 desiredVel = PhysicsUtils::ClampLength(
			error * cfg.springStiffness + a_slot.laggedTargetVel * 0.95f,
			cfg.maxPullSpeed);

		const RE::NiPoint3 cmdVel = PhysicsUtils::ClampLength(
			curVel + (desiredVel - curVel) * cfg.springDamping,
			cfg.maxLinearVelocityClamp);

		body->SetLinearVelocity(PhysicsUtils::ToHavok(cmdVel));

		// A straight pull along a limb just pushes into the joint constraints.
		// Curl distant parts forward while drawing the core back. Use a stable
		// direction from the start of the squeeze, even if the body spins.
		a_slot.foldingBodies = 0;
		const bool fold = actor && a_slot.crush.closed && cfg.crushFoldSpeed > 0.0f;
		RE::NiPoint3 center{};
		float radius = 0.0f;
		if (fold) {
			float count = 0.0f;
			for (const auto& part : a_slot.cachedActorBodies) {
				if (PhysicsUtils::IsBodyValidInWorld(part.get(), a_world)) {
					center = center + PhysicsUtils::LocalHavokToWorldSkyrim(part.get(), {});
					count += 1.0f;
				}
			}
			center = count ? center * (1.0f / count) : curGrabWorld;
			for (const auto& part : a_slot.cachedActorBodies) {
				if (PhysicsUtils::IsBodyValidInWorld(part.get(), a_world)) {
					const auto offset = PhysicsUtils::LocalHavokToWorldSkyrim(part.get(), {}) - center;
					radius = std::max(radius, PhysicsUtils::Length(offset));
				}
			}
		}

		// Mass-aware whole-body follow assist: prevents light/small bones (hands, feet, legs)
		// from stretching or struggling to drag the rest of the ragdoll through Havok joints
		if (actor && (fold || cfg.heldBodyAssistFactor > 0.001f) && !a_slot.cachedActorBodies.empty()) {
			const float grabbedMass = std::max(0.5f, body->motion.GetMass());
			const float totalMass = std::max(grabbedMass, a_slot.cachedTotalMass);
			const float massRatio = std::clamp(grabbedMass / totalMass, 0.02f, 1.0f);
			const float assistScale = std::clamp(cfg.heldBodyAssistFactor * (1.35f - massRatio), 0.12f, 0.80f);
			const float dualShare = otherHeldBody ? 0.5f : 1.0f;
			const float blend = fold ? 1.0f - std::exp(-95.0f * a_dt) :
				std::clamp(assistScale * dualShare * std::min(1.0f, a_dt * 26.0f), 0.04f, 0.70f);

			for (const auto& bPtr : a_slot.cachedActorBodies) {
				auto* b = bPtr.get();
				if (b == body || b == otherHeldBody || !PhysicsUtils::IsBodyValidInWorld(b, a_world)) {
					continue;
				}
				const RE::NiPoint3 bVel = PhysicsUtils::FromHavok(b->motion.linearVelocity);
				auto goal = cmdVel;
				if (fold) {
					const auto inward = center - PhysicsUtils::LocalHavokToWorldSkyrim(b, {});
					const float bend = Crush::BendOffset(PhysicsUtils::Length(inward), radius);
					const auto curl = inward + a_slot.foldForward * bend;
					goal = goal + PhysicsUtils::ClampLength(curl * 15.0f, cfg.crushFoldSpeed);
					++a_slot.foldingBodies;
				}
				const RE::NiPoint3 newBVel = PhysicsUtils::ClampLength(
					bVel + (goal - bVel) * blend,
					cfg.maxLinearVelocityClamp);
				b->SetLinearVelocity(PhysicsUtils::ToHavok(newBVel));
			}
		}

		if (sawDetachedBody) {
			a_slot.bodyRefreshTimer = 0.0f;
		}

		// Gentle angular damping to prevent wild spinning
		if (cfg.angularDamping > 0.001f) {
			const float        angKeep = std::clamp(1.0f - cfg.angularDamping * std::min(1.0f, a_dt * 12.0f), 0.05f, 1.0f);
			const RE::NiPoint3 angVel = PhysicsUtils::HkToNiRaw(body->motion.angularVelocity) * angKeep;
			body->SetAngularVelocity(PhysicsUtils::NiToHkRaw(angVel));
		}

		a_slot.prevActualVel = curVel;
		a_slot.hasPrevActualVel = true;
		a_slot.lastCmdVel = cmdVel;
		a_slot.hasLastCmdVel = true;

		// Record rolling velocity history for throwing on release
		a_slot.velocityHistory.push_back(VelocitySample{ _elapsedTime, curGrabWorld, cmdVel });
		while (!a_slot.velocityHistory.empty() &&
			   (_elapsedTime - a_slot.velocityHistory.front().time) > kMaxVelocityHistorySeconds) {
			a_slot.velocityHistory.pop_front();
		}

		a_slot.wasCasting = a_prep.isCasting;
	}

	void TelekinesisController::ProcessCrush(HandSlot& slot, RE::PlayerCharacter* player, RE::bhkWorld* world)
	{
		auto ref = slot.targetHandle.get();
		if (!ref || ref.get() == player || ref->IsDeleted() || ref->IsDisabled() || !ref->Get3D()) {
			return;
		}
		const auto& cfg = Settings::Get();
		auto* actor = ref->As<RE::Actor>();
		if (actor && (slot.finishedCorpse || actor->IsGhost() || actor->IsChild())) {
			return;
		}
		if (!actor && (!cfg.crushObjects || ref->HasQuestObject())) {
			return;
		}
		if (cfg.debugLogging) {
			SKSE::log::info("Crush {} pulse target={:08X} folding bodies={} cached={}",
				slot.isLeft ? "L" : "R", slot.targetFormID, slot.foldingBodies, slot.cachedActorBodies.size());
		}
		Crush::Feedback(ref.get(), slot.isLeft);
		auto* values = player->AsActorValueOwner();
		const float damage = Crush::Damage(cfg.crushDamage,
			values->GetActorValue(RE::ActorValue::kAlteration),
			values->GetPermanentActorValue(RE::ActorValue::kMagicka));
		if (actor && !actor->IsDead()) {
			actor->DoDamage(damage, player, false);
			if (!actor->IsDead() && actor->AsActorState()->GetLifeState() != RE::ACTOR_LIFE_STATE::kDying) {
				return;
			}
		}

		const auto id = slot.targetFormID;
		if (actor) {
			// Finish once for the entire hold, including simultaneous squeezes.
			// Never release an actor solely because a pulse killed it.
			if (Crush::MarkFinished(_hands, id)) {
				_finishes.push_back({ ref->CreateRefHandle() });
			}
			return;
		}

		// An object's destruction stage can remove its reference entirely.
		for (auto& hand : _hands) {
			if (hand.active && hand.targetFormID == id) {
				ReleaseHand(hand, player, world, false);
				hand.waitForOpen = true;
				Crush::CaptureGrip(hand.isLeft, true);
			}
		}
		auto* base = ref->GetBaseObject();
		auto* form = base ? base->GetDestructibleForm() : nullptr;
		const float health = form && form->data ? static_cast<float>(form->data->health) : 0.0f;
		ref->DamageObject(std::max(damage, health + 1.0f), false);
		if (auto* events = RE::ScriptEventSourceHolder::GetSingleton(); events && !ref->IsDeleted()) {
			const RE::TESHitEvent hit(ref.get(), player, SpellManager::Get().GetSpell()->GetFormID(),
				0, RE::TESHitEvent::Flag::kNone);
			events->SendEvent(&hit);
		}
	}

	void TelekinesisController::TryBeginGrab(
		HandSlot&            a_slot,
		RE::PlayerCharacter* a_player,
		RE::bhkWorld*        a_world,
		const HandPose&      a_pose)
	{
		const auto& cfg = Settings::Get();
		const auto  cand = PhysicsUtils::CastGrabRay(a_world, a_player, a_pose, cfg.maxGrabDistance, cfg.aimConeRadius);
		if (!cand.valid || !cand.ref || !cand.body) {
			return;
		}

		for (const auto& finish : _finishes) {
			if (finish.target.get().get() == cand.ref) {
				return;
			}
		}

		a_slot.Clear();
		a_slot.active = true;
		Crush::CaptureGrip(a_slot.isLeft, true);
		if (cfg.enableForceCrush) {
			a_slot.input.Update(Crush::GetButtons(a_slot.isLeft), 0.0f);
		}
		a_slot.targetHandle = cand.ref->CreateRefHandle();
		a_slot.targetFormID = cand.ref->GetFormID();
		const auto& other = _hands[a_slot.isLeft ? 1 : 0];
		a_slot.finishedCorpse = other.active && other.targetFormID == a_slot.targetFormID && other.finishedCorpse;
		a_slot.isActor = cand.isActor;
		a_slot.boneName = cand.boneName;
		a_slot.lastKnownBody = RE::hkRefPtr<RE::hkpRigidBody>(cand.body);
		a_slot.wasActorDead = cand.actor ? cand.actor->IsDead() : false;
		a_slot.localHitOffsetHavok = cand.localHitOffsetHavok;

		// Lock target at the exact distance where it was grabbed relative to the hand
		a_slot.holdDistance = std::clamp(cand.distance, cfg.minHoldDistance, cfg.maxHoldDistance);
		a_slot.laggedTargetPos = cand.hitPosWorld;
		a_slot.laggedTargetVel = RE::NiPoint3{};
		a_slot.ragdollGraceTimer = 0.25f;

		if (cand.isActor && cand.actor) {
			IncrementActorGravityHold(cand.actor->GetFormID());
			if (!cand.actor->IsDead() && cfg.ragdollLivingActors) {
				PhysicsUtils::TriggerInstantRagdoll(cand.actor, a_player, cfg.ragdollLargeCreatures, cfg.makeTargetHostile);
			}
		}

		PhysicsUtils::TriggerHaptic(a_slot.isLeft, 0.20f);

		if (cfg.debugLogging) {
			SKSE::log::info(
				"[{} Hand] Grabbed '{}' (FormID {:08X}, actor={}, bone='{}') at dist {:.1f}",
				a_slot.isLeft ? "Left" : "Right",
				cand.ref->GetName(),
				cand.ref->GetFormID(),
				cand.isActor,
				cand.boneName.c_str(),
				a_slot.holdDistance);
		}
	}

	void TelekinesisController::UpdateWristDistance(HandSlot& a_slot, const HandPose& a_pose, float a_dt)
	{
		a_slot.currentReelVel = RE::NiPoint3{};

		const auto& cfg = Settings::Get();
		if (!cfg.enableWristPushPull || !a_pose.hasPalmNormal) {
			return;
		}

		// Project world-up perpendicular to the aim ray so aiming up or down still gives full pull/push range.
		// Palm facing sideways => palmUpDot ~ 0 (hold distance locked).
		// Palm facing UP       => palmUpDot > 0 (pull closer).
		// Palm facing DOWN     => palmUpDot < 0 (push farther away).
		constexpr RE::NiPoint3 kWorldUp{ 0.0f, 0.0f, 1.0f };
		const RE::NiPoint3     projUp = kWorldUp - a_pose.forward * PhysicsUtils::Dot(kWorldUp, a_pose.forward);
		const float            projLen = PhysicsUtils::Length(projUp);
		const RE::NiPoint3     refUp = (projLen > 0.15f) ? (projUp * (1.0f / projLen)) : kWorldUp;

		const float palmUpDot = std::clamp(PhysicsUtils::Dot(a_pose.palmNormal, refUp), -1.0f, 1.0f);
		float       tiltDeg = std::asin(palmUpDot) * kRadToDeg;
		if (cfg.invertWristDirection) {
			tiltDeg = -tiltDeg;
		}

		const float absTilt = std::abs(tiltDeg);
		if (absTilt <= cfg.wristDeadzoneDegrees) {
			a_slot.atDistanceLimit = false;
			return;
		}

		const float span = std::max(1.0f, cfg.wristMaxTwistDegrees - cfg.wristDeadzoneDegrees);
		const float t = std::clamp((absTilt - cfg.wristDeadzoneDegrees) / span, 0.0f, 1.0f);
		// Gradual progressive curve: barely tilted = slow precision nudge, fully palm-up/down = full speed
		const float factor = std::pow(t, cfg.wristResponseCurve);

		// Positive tiltDeg = palm UP -> pull closer (-distance)
		// Negative tiltDeg = palm DOWN -> push farther (+distance)
		const float dir = (tiltDeg > 0.0f) ? -1.0f : 1.0f;
		const float prevDist = a_slot.holdDistance;
		const float newDist = std::clamp(
			prevDist + dir * cfg.wristPullPushSpeed * factor * a_dt,
			cfg.minHoldDistance,
			cfg.maxHoldDistance);

		const float actualDeltaDist = newDist - prevDist;
		if (std::abs(actualDeltaDist) > 1e-4f) {
			a_slot.currentReelVel = a_pose.forward * (actualDeltaDist / std::max(0.001f, a_dt));
		}

		const bool hitLimit = (newDist <= cfg.minHoldDistance + 0.5f && dir < 0.0f) ||
							  (newDist >= cfg.maxHoldDistance - 0.5f && dir > 0.0f);
		if (hitLimit && !a_slot.atDistanceLimit) {
			PhysicsUtils::TriggerHaptic(a_slot.isLeft, 0.08f);
		}
		a_slot.atDistanceLimit = hitLimit;
		a_slot.holdDistance = newDist;
	}

	void TelekinesisController::ReleaseHand(
		HandSlot&            a_slot,
		RE::PlayerCharacter* a_player,
		RE::bhkWorld*        a_world,
		bool                 a_applyThrow)
	{
		if (!a_slot.active) {
			return;
		}

		const auto& cfg = Settings::Get();
		auto        refPtr = a_slot.targetHandle.get();
		auto*       ref = refPtr.get();
		auto*       actor = (ref && a_slot.isActor) ? ref->As<RE::Actor>() : nullptr;

		// Compute throw velocity from rolling history buffer + active wrist push/pull momentum
		RE::NiPoint3 throwVel{};
		if (a_applyThrow) {
			RE::NiPoint3 avgVel{};
			if (!a_slot.velocityHistory.empty()) {
				const auto& newest = a_slot.velocityHistory.back();
				const auto& oldest = a_slot.velocityHistory.front();
				const float span = newest.time - oldest.time;

				avgVel = newest.vel;
				if (span > 0.015f) {
					const RE::NiPoint3 dispVel = (newest.pos - oldest.pos) * (1.0f / span);
					avgVel = dispVel * 0.65f + newest.vel * 0.35f;
				}
				// Blend lagged target velocity so snappy wrist flicks and pushes launch cleanly
				avgVel = avgVel * 0.70f + a_slot.laggedTargetVel * 0.30f;
			}

			// Preserve active push/pull radial momentum when releasing mid-push or mid-pull without double-counting
			const float reelSpeed = PhysicsUtils::Length(a_slot.currentReelVel);
			if (reelSpeed > 10.0f) {
				const RE::NiPoint3 reelDir = a_slot.currentReelVel * (1.0f / reelSpeed);
				const float        alongReel = PhysicsUtils::Dot(avgVel, reelDir);
				if (alongReel < reelSpeed) {
					avgVel = avgVel + reelDir * (reelSpeed - alongReel);
				}
			}

			throwVel = PhysicsUtils::ClampLength(avgVel * cfg.throwMultiplier, cfg.maxThrowSpeed);
		}

		// Decrement gravity hold reference count & restore gravity if no hand still holds this actor
		if (actor && a_world) {
			DecrementActorGravityHold(actor, a_world);
		} else if (a_slot.isActor && a_slot.targetFormID != 0) {
			if (auto it = _actorGravityHoldCount.find(a_slot.targetFormID); it != _actorGravityHoldCount.end()) {
				if (--it->second <= 0) {
					_actorGravityHoldCount.erase(it);
				}
			}
		}

		// Apply throw impulse/velocity under write lock
		if (a_applyThrow && ref && a_world) {
			auto*                         curRoot = ref->Get3D();
			RE::hkRefPtr<RE::hkpRigidBody> primaryBody;
			if (curRoot && curRoot == a_slot.cached3DRoot && a_slot.lastKnownBody &&
				a_slot.lastKnownBody->world == a_world->GetWorld1()) {
				primaryBody = a_slot.lastKnownBody;
			} else {
				primaryBody = RE::hkRefPtr<RE::hkpRigidBody>(
					PhysicsUtils::ResolveTargetBody(ref, a_slot.boneName, a_slot.lastKnownBody.get()));
			}

			if (primaryBody) {
				std::vector<RE::hkRefPtr<RE::hkpRigidBody>> fallbackBodies;
				const std::vector<RE::hkRefPtr<RE::hkpRigidBody>>* actorBodiesPtr = nullptr;
				if (actor && curRoot) {
					if (curRoot == a_slot.cached3DRoot && !a_slot.cachedActorBodies.empty()) {
						actorBodiesPtr = &a_slot.cachedActorBodies;
					} else {
						fallbackBodies.reserve(32);
						PhysicsUtils::CollectRigidBodiesRef(curRoot, fallbackBodies);
						actorBodiesPtr = &fallbackBodies;
					}
				}

				const float throwSpeed = PhysicsUtils::Length(throwVel);
				if (throwSpeed > 40.0f) {
					RE::BSWriteLockGuard lock(a_world->worldLock);
					auto*                primRaw = primaryBody.get();
					if (PhysicsUtils::IsBodyValidInWorld(primRaw, a_world)) {
						primRaw->SetLinearVelocity(PhysicsUtils::ToHavok(throwVel));
					}
					if (actor && actorBodiesPtr && cfg.secondaryBoneFollowFactor > 0.01f) {
						const RE::hkVector4 sharedVel = PhysicsUtils::ToHavok(throwVel * cfg.secondaryBoneFollowFactor);
						for (const auto& bPtr : *actorBodiesPtr) {
							auto* b = bPtr.get();
							if (b != primRaw && PhysicsUtils::IsBodyValidInWorld(b, a_world)) {
								b->SetLinearVelocity(sharedVel);
							}
						}
					}
				}

				// Track thrown body/actor so landing/wall/enemy slams deal impact damage
				if (cfg.enableImpactDamage && throwSpeed >= cfg.minImpactSpeed * 0.55f) {
					ThrownTarget tt{};
					tt.targetHandle = a_slot.targetHandle;
					tt.targetFormID = a_slot.targetFormID;
					tt.isActor = a_slot.isActor;
					tt.boneName = a_slot.boneName;
					tt.cached3DRoot = curRoot;
					tt.lastKnownBody = primaryBody;
					tt.lastVel = throwVel;
					tt.hasLastVel = true;
					tt.remainingTime = cfg.thrownTrackDuration;
					_thrownTargets.push_back(std::move(tt));

					if (throwSpeed > cfg.minImpactSpeed) {
						PhysicsUtils::TriggerHaptic(a_slot.isLeft, 0.25f);
					}
				}
			}
		}

		if (cfg.debugLogging && ref) {
			SKSE::log::info(
				"[{} Hand] Released '{}' (throwSpeed={:.1f})",
				a_slot.isLeft ? "Left" : "Right",
				ref->GetName(),
				PhysicsUtils::Length(throwVel));
		}

		a_slot.Clear();
		(void)a_player;
	}

	void TelekinesisController::PrepareThrownTargets(float a_dt)
	{
		if (_thrownTargets.empty()) {
			return;
		}

		for (auto it = _thrownTargets.begin(); it != _thrownTargets.end();) {
			it->remainingTime -= a_dt;
			auto  refPtr = it->targetHandle.get();
			auto* curRoot = refPtr ? refPtr->Get3D() : nullptr;
			if (it->remainingTime <= 0.0f || !refPtr || !curRoot) {
				it = _thrownTargets.erase(it);
				continue;
			}

			// If re-grabbed by either hand, stop tracking as thrown
			const bool regrabbed =
				(_hands[0].active && _hands[0].targetFormID == it->targetFormID) ||
				(_hands[1].active && _hands[1].targetFormID == it->targetFormID);
			if (regrabbed) {
				it = _thrownTargets.erase(it);
				continue;
			}

			// Resolve target body OUTSIDE worldLock using cached 3D root
			if (curRoot != it->cached3DRoot || !it->lastKnownBody) {
				it->cached3DRoot = curRoot;
				it->lastKnownBody = RE::hkRefPtr<RE::hkpRigidBody>(
					PhysicsUtils::ResolveTargetBody(refPtr.get(), it->boneName, it->lastKnownBody.get()));
			}

			if (!it->lastKnownBody) {
				it = _thrownTargets.erase(it);
				continue;
			}

			++it;
		}
	}

	void TelekinesisController::PollThrownTargetsLocked(RE::bhkWorld* a_world, float a_dt)
	{
		if (_thrownTargets.empty() || !a_world) {
			return;
		}

		const auto& cfg = Settings::Get();

		for (auto& tt : _thrownTargets) {
			if (tt.remainingTime <= 0.0f) {
				continue;
			}
			auto* body = tt.lastKnownBody.get();
			if (!PhysicsUtils::IsBodyValidInWorld(body, a_world)) {
				// Mark expired so PrepareThrownTargets erases and releases hkRefPtr OUTSIDE worldLock
				tt.remainingTime = 0.0f;
				continue;
			}

			const RE::NiPoint3 curVel = PhysicsUtils::FromHavok(body->motion.linearVelocity);
			const RE::NiPoint3 curPos = PhysicsUtils::LocalHavokToWorldSkyrim(body, RE::NiPoint3{});

			if (tt.hasLastVel) {
				// Account for natural gravity (~-9.8 m/s^2 ≈ -686 Skyrim units/s^2) on Z
				const RE::NiPoint3 expectedVel = tt.lastVel + RE::NiPoint3{ 0.0f, 0.0f, -686.0f * a_dt };
				const float        expSpeed = PhysicsUtils::Length(expectedVel);
				if (expSpeed > cfg.minImpactSpeed) {
					const RE::NiPoint3 dir = expectedVel * (1.0f / expSpeed);
					const float        velAlong = PhysicsUtils::Dot(curVel, dir);
					const float        decel = expSpeed - velAlong;
					if (decel >= cfg.minImpactSpeed) {
						PendingImpact imp{};
						imp.sourceHandle = tt.targetHandle;
						imp.sourceFormID = tt.targetFormID;
						imp.impactPos = curPos;
						imp.impactDir = dir;
						imp.impactSpeed = decel;
						imp.mass = std::max(1.0f, body->motion.GetMass());
						imp.sourceIsActor = tt.isActor;
						imp.hapticHand = -1;
						_pendingImpacts.push_back(imp);
					}
				}
			}

			tt.lastVel = curVel;
			tt.hasLastVel = true;

			if (PhysicsUtils::Length(curVel) < 60.0f && tt.remainingTime < cfg.thrownTrackDuration - 0.35f) {
				tt.remainingTime = 0.0f;
			}
		}
	}

	void TelekinesisController::ProcessPendingImpacts(
		RE::PlayerCharacter*              a_player,
		const std::vector<PendingImpact>& a_impacts)
	{
		const auto& cfg = Settings::Get();
		if (!cfg.enableImpactDamage || !a_player) {
			return;
		}

		for (const auto& imp : a_impacts) {
			const float threshold = (imp.hapticHand >= 0) ? cfg.minHeldImpactSpeed : cfg.minImpactSpeed;
			const float excessSpeed = std::max(0.0f, imp.impactSpeed - threshold);
			const float massFactor = std::clamp(0.75f + std::sqrt(imp.mass) * 0.12f, 0.75f, 2.5f);
			const float damage = std::clamp(excessSpeed * cfg.damagePerSpeed * massFactor, 1.0f, cfg.maxImpactDamage);

			// 1. Apply impact damage to the slammed/thrown Actor itself
			if (imp.sourceIsActor && CanApplyImpactTo(imp.sourceFormID)) {
				if (auto srcRef = imp.sourceHandle.get()) {
					if (auto* victim = srcRef->As<RE::Actor>(); victim && !victim->IsDead() && victim != a_player) {
						victim->DoDamage(damage, a_player, false);
						RecordImpactTime(imp.sourceFormID);

						if (imp.hapticHand == 0 || imp.hapticHand == 1) {
							PhysicsUtils::TriggerHaptic(imp.hapticHand == 0, std::clamp(damage / 120.0f, 0.15f, 0.70f));
						}

						if (cfg.debugLogging) {
							SKSE::log::info(
								"Impact damage {:.1f} to '{}' (decel={:.1f}, mass={:.1f})",
								damage, victim->GetName(), imp.impactSpeed, imp.mass);
						}
					}
				}
			}

			// 2. Collateral damage: if a thrown/held item or NPC slammed into another nearby NPC
			if (cfg.collateralRadius > 5.0f) {
				if (auto* tes = RE::TES::GetSingleton()) {
					if (auto srcRef = imp.sourceHandle.get()) {
						tes->ForEachReferenceInRange(srcRef.get(), cfg.collateralRadius, [&](RE::TESObjectREFR* a_otherRef) {
							if (!a_otherRef || a_otherRef == a_player || a_otherRef->GetFormID() == imp.sourceFormID) {
								return RE::BSContainer::ForEachResult::kContinue;
							}
							auto* otherActor = a_otherRef->As<RE::Actor>();
							if (!otherActor || otherActor->IsDead() || otherActor->IsGhost()) {
								return RE::BSContainer::ForEachResult::kContinue;
							}
							if (!CanApplyImpactTo(otherActor->GetFormID())) {
								return RE::BSContainer::ForEachResult::kContinue;
							}

							const float dist = PhysicsUtils::Length(otherActor->GetPosition() - imp.impactPos);
							if (dist > cfg.collateralRadius * 1.4f) {
								return RE::BSContainer::ForEachResult::kContinue;
							}

							otherActor->DoDamage(damage, a_player, false);
							RecordImpactTime(otherActor->GetFormID());

							if (cfg.ragdollLivingActors && imp.impactSpeed >= threshold * 1.25f) {
								PhysicsUtils::TriggerInstantRagdoll(otherActor, a_player, cfg.ragdollLargeCreatures, cfg.makeTargetHostile);
							} else if (cfg.makeTargetHostile && !otherActor->IsPlayerTeammate() && !otherActor->IsInCombat()) {
								otherActor->StartCombat(a_player);
							}

							if (imp.hapticHand == 0 || imp.hapticHand == 1) {
								PhysicsUtils::TriggerHaptic(imp.hapticHand == 0, 0.40f);
							}

							if (cfg.debugLogging) {
								SKSE::log::info(
									"Collateral impact damage {:.1f} to '{}' (decel={:.1f})",
									damage, otherActor->GetName(), imp.impactSpeed);
							}

							return RE::BSContainer::ForEachResult::kContinue;
						});
					}
				}
			}
		}
	}

	void TelekinesisController::IncrementActorGravityHold(RE::FormID a_actorFormID)
	{
		_actorGravityHoldCount[a_actorFormID] += 1;
	}

	void TelekinesisController::DecrementActorGravityHold(RE::Actor* a_actor, RE::bhkWorld* a_world)
	{
		if (!a_actor) {
			return;
		}
		const auto id = a_actor->GetFormID();
		auto       it = _actorGravityHoldCount.find(id);
		if (it == _actorGravityHoldCount.end()) {
			RestoreActorGravity(a_actor, a_world);
			return;
		}
		if (--it->second <= 0) {
			_actorGravityHoldCount.erase(it);
			RestoreActorGravity(a_actor, a_world);
		}
	}

	void TelekinesisController::RestoreActorGravity(RE::Actor* a_actor, RE::bhkWorld* a_world)
	{
		if (!a_actor || !a_world || !a_actor->Get3D()) {
			return;
		}
		std::vector<RE::hkRefPtr<RE::hkpRigidBody>> bodies;
		bodies.reserve(32);
		PhysicsUtils::CollectRigidBodiesRef(a_actor->Get3D(), bodies);

		RE::BSWriteLockGuard lock(a_world->worldLock);
		for (const auto& bPtr : bodies) {
			auto* b = bPtr.get();
			if (PhysicsUtils::IsBodyValidInWorld(b, a_world)) {
				b->motion.gravityFactor = 1.0f;
			}
		}
	}

	bool TelekinesisController::CanApplyImpactTo(RE::FormID a_formID) const
	{
		if (auto it = _impactCooldowns.find(a_formID); it != _impactCooldowns.end()) {
			return (_elapsedTime - it->second) >= Settings::Get().impactCooldownSeconds;
		}
		return true;
	}

	void TelekinesisController::RecordImpactTime(RE::FormID a_formID)
	{
		_impactCooldowns[a_formID] = _elapsedTime;
	}
}

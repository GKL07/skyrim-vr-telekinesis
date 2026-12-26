#pragma once

#include <algorithm>

namespace DTVR::Crush
{
	struct Buttons
	{
		bool valid{};
		bool grip{};
		bool trigger{};
	};

	struct HoldInput
	{
		Buttons last{};
		float missing{};
		bool triggerOwned{};

		// A failed poll is not a release. A real open sample cancels immediately.
		Buttons Update(Buttons sample, float dt)
		{
			missing = sample.valid ? 0.0f : missing + dt;
			if (sample.valid || missing >= 0.08f) {
				last = sample;
			}
			triggerOwned |= last.trigger;
			return last;
		}

		bool Released() const { return triggerOwned && last.valid && !last.trigger; }
		bool Continue(bool ispvr) const
		{
			return !Released() && (last.trigger || (ispvr && last.grip));
		}
	};

	// Per grab. Opening the hand cancels the partial pulse.
	struct Charge
	{
		float elapsed{};
		bool closed{};
		bool due{};

		void Advance(bool grip, float dt)
		{
			closed = grip;
			elapsed = grip ? elapsed + dt : 0.0f;
			due = elapsed >= 0.5f - 0.000001f;
			if (due) {
				elapsed = std::max(0.0f, elapsed - 0.5f);
			}
		}
	};

	// Mark both hands in the same frame. Each corpse gets one finish per hold.
	template <class Hands, class Id>
	bool MarkFinished(Hands& hands, Id id)
	{
		bool first = false;
		for (auto& hand : hands) {
			if (hand.active && hand.targetFormID == id && !hand.finishedCorpse) {
				hand.finishedCorpse = true;
				hand.InvalidateRagdoll();
				first = true;
			}
		}
		return first;
	}

	template <class Bodies, class Body, class Valid>
	Body* FindAnchor(const Bodies& bodies, Body* occupied, Valid valid)
	{
		Body* anchor = nullptr;
		float best = -1.0f;
		for (const auto& part : bodies) {
			auto* body = part.get();
			if (!valid(body)) {
				continue;
			}
			const float score = body == occupied ? 0.0f : body->motion.GetMass();
			if (score > best) {
				best = score;
				anchor = body;
			}
		}
		return anchor;
	}

	inline float BendOffset(float distance, float radius)
	{
		return std::clamp(distance - 0.45f * radius, -25.0f, 45.0f);
	}

	inline float Damage(float base, float alteration, float magicka)
	{
		const float skill = std::clamp(alteration - 15.0f, 0.0f, 100.0f);
		const float pool = std::clamp(magicka - 100.0f, 0.0f, 900.0f);
		return base * (1.0f + skill * 0.005f + pool * 0.001f);
	}
}

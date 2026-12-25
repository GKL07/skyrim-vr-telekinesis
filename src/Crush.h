#pragma once

#include <algorithm>

namespace DTVR::Crush
{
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

	inline float Damage(float base, float alteration, float magicka)
	{
		const float skill = std::clamp(alteration - 15.0f, 0.0f, 100.0f);
		const float pool = std::clamp(magicka - 100.0f, 0.0f, 900.0f);
		return base * (1.0f + skill * 0.005f + pool * 0.001f);
	}
}

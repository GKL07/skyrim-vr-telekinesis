#include "../src/Crush.h"
#include <cassert>
#include <cmath>

int main()
{
	using namespace DTVR::Crush;
	for (int fps : { 30, 60, 72, 90, 120, 144 }) {
		Charge left{}, right{};
		int pulses = 0;
		for (int i = 1; i <= fps * 10; ++i) {
			left.Advance(true, 1.0f / fps);
			right.Advance(i % (fps / 2) != 0, 1.0f / fps);
			assert(!right.due);
			pulses += left.due;
			assert(pulses == (2 * i) / fps);
		}
		left.Advance(false, 0.01f);
		assert(!left.closed && !left.due && left.elapsed == 0);
	}
	// ISPVR stops concentration on squeeze. Physical Trigger keeps only
	// the owning hand active even if an individual controller poll fails.
	HoldInput left{}, right{};
	Charge pulse{};
	constexpr Buttons grab{ true, false, true };
	constexpr Buttons squeeze{ true, true, true };
	constexpr Buttons released{ true, true, false };
	left.Update(grab, 0.01f);
	assert(left.Continue(false) && !right.Continue(true));
	for (int i = 0; i < 50; ++i) {
		auto buttons = left.Update(i == 10 ? Buttons{} : squeeze, 0.01f);
		assert(left.Continue(true) && left.Continue(false));
		pulse.Advance(buttons.grip, 0.01f);
		assert(pulse.due == (i == 49));
	}
	assert(!left.Update(grab, 0.01f).grip && left.Continue(true));
	left.Update(released, 0.01f);
	assert(left.Released() && !left.Continue(true));
	right.Update(released, 0.01f);
	assert(right.Continue(true) && !right.Continue(false));
	right.Update({}, 0.05f);
	right.Update({}, 0.05f);
	assert(!right.Continue(true));
	assert(BendOffset(0, 80) < 0 && BendOffset(80, 80) > 0);
	assert(BendOffset(0, 1000) == -25 && BendOffset(1000, 1000) == 45);
	assert(Damage(150, 15, 100) == 150);
	assert(Damage(150, 65, 100) > 150);
	assert(Damage(150, 15, 300) > 150);
	assert(Damage(150, 0, 0) == 150);
	assert(std::abs(Damage(150, 5000, 5000) - 360) < 0.001f);
}

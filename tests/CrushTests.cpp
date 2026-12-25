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
	assert(Damage(150, 15, 100) == 150);
	assert(Damage(150, 65, 100) > 150);
	assert(Damage(150, 15, 300) > 150);
	assert(Damage(150, 0, 0) == 150);
	assert(std::abs(Damage(150, 5000, 5000) - 360) < 0.001f);
}

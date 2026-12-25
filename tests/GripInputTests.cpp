#include "../src/GripInput.h"
#include <cassert>

int main()
{
	using namespace DTVR::Crush;
	const auto grip = vr::ButtonMaskFromId(vr::k_EButton_Grip);
	const auto trigger = vr::ButtonMaskFromId(vr::k_EButton_SteamVR_Trigger);
	const auto other = vr::ButtonMaskFromId(vr::k_EButton_A);
	vr::VRControllerState_t held{};
	held.ulButtonPressed = grip | trigger | other;
	held.ulButtonTouched = grip | other;
	auto free = held;
	const auto captured = ReadButtons(held, false, true);
	assert(captured.grip && captured.trigger);
	assert(held.ulButtonPressed == (trigger | other));
	assert(held.ulButtonTouched == other);
	assert(!ReadButtons(held, true, false).grip);  // downstream ISPVR
	assert(ReadButtons(free, false, false).grip);
	assert(free.ulButtonPressed == (grip | trigger | other));
	assert(free.ulButtonTouched == (grip | other));
	free.ulButtonPressed = 0;
	free.rAxis[1].x = 0.9f;
	assert(!ReadButtons(free, false, false).grip);
	auto touch = ReadButtons(free, true, true);
	assert(touch.grip && touch.trigger && free.rAxis[1].x == 0.9f);
}

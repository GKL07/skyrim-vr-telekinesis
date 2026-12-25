#pragma once

#include "Crush.h"
#include <openvr.h>

namespace DTVR::Crush
{
	// Read first, then consume only Grip on the hand that owns the grab.
	inline Buttons ReadButtons(vr::VRControllerState_t& state, bool acceptTouch, bool capture)
	{
		const auto grip = vr::ButtonMaskFromId(vr::k_EButton_Grip);
		const auto trigger = vr::ButtonMaskFromId(vr::k_EButton_SteamVR_Trigger);
		const Buttons buttons{
			.valid = true,
			.grip = (state.ulButtonPressed & grip) != 0 ||
				(acceptTouch && (state.ulButtonTouched & grip) != 0),
			.trigger = (state.ulButtonPressed & trigger) != 0 || state.rAxis[1].x >= 0.55f
		};
		if (capture) {
			state.ulButtonPressed &= ~grip;
			state.ulButtonTouched &= ~grip;
		}
		return buttons;
	}
}

#pragma once

namespace DTVR::Crush
{
	void Initialize();
	bool PalmClosed(bool physicalLeft);
	bool UsesGripCasting();
	void Feedback(RE::TESObjectREFR* target, bool left);
	void Dismember(RE::Actor* actor, RE::PlayerCharacter* player);
}

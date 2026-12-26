#pragma once

#include "Crush.h"

namespace DTVR::Crush
{
	void Initialize();
	void InstallInput(const SKSE::LoadInterface* skse);
	void CaptureGrip(bool left, bool active);
	Buttons GetButtons(bool physicalLeft);
	bool UsesGripCasting();
	void Feedback(RE::TESObjectREFR* target, bool left);
	void DeathBurst(RE::Actor* actor);
	void Dismember(RE::Actor* actor, RE::PlayerCharacter* player);
}

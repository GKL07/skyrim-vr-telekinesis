#include "ForceCrush.h"
#include "Config.h"
#include "PhysicsUtils.h"

#include <nlohmann/json.hpp>
#include <sstream>

namespace DTVR::Crush
{
	namespace
	{
		// First two slots of Seb263/SkyrimSE_DismemberingFramework src/API.h
		// v1.0.2. Null params request the named node with DF's API defaults.
		struct DismembermentParams;
		struct Framework
		{
			virtual std::size_t GetVersion() const = 0;
			virtual void Dismember(RE::Actor*, const RE::BSFixedString&, RE::Actor*,
				RE::TESObjectWEAP*, const DismembermentParams*) const = 0;
		};
		Framework* framework{};
		std::unordered_set<std::string> nodes;
		bool gripCasting{};
		RE::TESEffectShader* shader{};
		RE::BGSSoundDescriptorForm* sound{};

		// DF has no enumeration API. Index the node keys across installed packs
		// once, then let DF check race, skin, sex and remaining limb conditions.
		void IndexNodes()
		{
			std::error_code ec;
			std::filesystem::directory_iterator files("Data/SKSE/DismemberingFramework", ec);
			for (; !ec && files != std::filesystem::directory_iterator{}; files.increment(ec)) {
				const auto& path = files->path();
				if (path.extension() != ".json" || !path.stem().string().contains("_DATA")) {
					continue;
				}
				std::ifstream file(path);
				auto data = nlohmann::json::parse(file, nullptr, false);
				if (data.is_discarded()) {
					SKSE::log::warn("Cannot read DF pack {}", path.string());
					continue;
				}
				for (const auto& race : data) {
					for (const auto& skin : race) {
						for (const auto& sex : skin) {
							for (const auto& [key, entries] : sex.items()) {
								if (!entries.is_array()) {
									continue;
								}
								std::istringstream list(key);
								for (std::string name; std::getline(list, name, '|');) {
									if (!name.empty()) {
										nodes.insert(name);
									}
								}
							}
						}
					}
				}
			}
		}

		void LoadEffects()
		{
			// Borrow just the shader and one-shot sound, never cast these spells.
			for (auto id : { 0x2DD29u, 0x4DBA4u, 0x5AD5Fu }) {  // Lightning Bolt, Soul Trap, Paralyze
				auto* spell = RE::TESForm::LookupByID<RE::SpellItem>(id);
				if (!spell) {
					continue;
				}
				for (auto* effect : spell->effects) {
					auto* base = effect ? effect->baseEffect : nullptr;
					if (!base) {
						continue;
					}
					if (!shader) {
						shader = base->data.effectShader;
					}
					for (const auto& pair : base->effectSounds) {
						if (pair.sound && (pair.id == RE::MagicSystem::SoundID::kHit ||
							(!sound && pair.id == RE::MagicSystem::SoundID::kRelease))) {
							sound = pair.sound;
						}
					}
					if (shader && sound) {
						return;
					}
				}
			}
		}
	}

	void Initialize()
	{
		static bool initialized = false;
		if (initialized || !REL::Module::IsVR() || !Settings::Get().enableForceCrush) {
			return;
		}
		initialized = true;
		gripCasting = REX::W32::GetModuleHandleA("ISPVR.dll") != nullptr ||
			REX::W32::GetModuleHandleA("ImmersiveSpellcastingVR.dll") != nullptr;
		LoadEffects();
		if (Settings::Get().crushDismember) {
			// DF_API_TYPE_KEY = byteswap(uint32_t('DF')).
			SKSE::GetMessagingInterface()->Dispatch(0x46440000u, &framework, sizeof(framework), nullptr);
			if (framework && framework->GetVersion() == 0x010002) {
				IndexNodes();
			} else {
				framework = nullptr;
			}
		}
		SKSE::log::info("Force Crush: ISPVR={}, shader={}, sound={}, DF API={}, DF node keys={}",
			gripCasting, shader != nullptr, sound != nullptr, framework != nullptr, nodes.size());
	}

	bool UsesGripCasting()
	{
		return gripCasting && Settings::Get().bridgeISPVR;
	}

	bool PalmClosed(bool physicalLeft)
	{
		// Direct OpenVR state precedes the SKSEVR callbacks that mask grip.
		auto* system = vr::VRSystem();
		if (!system) {
			return false;
		}
		const auto index = system->GetTrackedDeviceIndexForControllerRole(
			physicalLeft ? vr::TrackedControllerRole_LeftHand : vr::TrackedControllerRole_RightHand);
		vr::VRControllerState_t state{};
		if (index == vr::k_unTrackedDeviceIndexInvalid || !system->GetControllerState(index, &state, sizeof(state))) {
			return false;
		}
		const auto buttons = Settings::Get().crushGripTouch ? state.ulButtonTouched : state.ulButtonPressed;
		return (buttons & vr::ButtonMaskFromId(vr::k_EButton_Grip)) != 0;
	}

	void Feedback(RE::TESObjectREFR* target, bool left)
	{
		PhysicsUtils::TriggerHaptic(left, 0.65f);
		if (shader) {
			target->ApplyEffectShader(shader, 0.36f);
		}
		if (auto* audio = RE::BSAudioManager::GetSingleton(); audio && sound) {
			RE::BSSoundHandle handle;
			if (audio->GetSoundHandle(handle, sound)) {
				handle.SetPosition(target->GetPosition());
				handle.Play();
			}
		}
	}

	void Dismember(RE::Actor* actor, RE::PlayerCharacter* player)
	{
		if (!framework || !actor->IsDead() || actor == player || actor->IsChild()) {
			return;
		}
		// Snapshot names only. A cut may invalidate the skeleton and its Havok bodies.
		std::vector<RE::BSFixedString> matches;
		for (const auto& name : nodes) {
			RE::BSFixedString bone(name.c_str());
			if (actor->GetNodeByName(bone)) {
				matches.push_back(bone);
			}
		}
		for (const auto& bone : matches) {
			if (!actor->IsDead() || actor->IsDeleted() || actor->IsDisabled() || !actor->Get3D()) {
				break;
			}
			framework->Dismember(actor, bone, player, nullptr, nullptr);
		}
	}
}

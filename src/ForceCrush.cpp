#include "ForceCrush.h"
#include "Config.h"
#include "GripInput.h"
#include "CrushPose.h"
#include "PhysicsUtils.h"

#include <nlohmann/json.hpp>
#include <sstream>
#include <atomic>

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
		RE::TESEffectShader* deathShader{};
		RE::BGSArtObject* deathArt{};
		RE::BGSSoundDescriptorForm* shock{};
		RE::BGSSoundDescriptorForm* crunch{};
		RE::BGSSoundDescriptorForm* killImpact{};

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

		// SKSEVR PluginAPI.h v1, interface 0x10. Callbacks run in increasing
		// sort order. ISPVR registers at INT_MAX and may clear the grip bits.
		struct VRInterface
		{
			using Callback = void (*)(std::uint32_t, vr::VRControllerState_t*, std::uint32_t, bool&);
			std::uint32_t version, sourceVersion, targetVersion;
			bool (*actionsEnabled)();
			void (*registerController)(SKSE::PluginHandle, std::int32_t, Callback);
		};

		struct Controller
		{
			std::atomic<std::int64_t> captureUntil{};
			std::atomic<std::uint64_t> sample{};
		};
		Controller controllers[2];

		std::int64_t Now()
		{
			return std::chrono::duration_cast<std::chrono::milliseconds>(
				std::chrono::steady_clock::now().time_since_epoch()).count();
		}

		void OnController(std::uint32_t index, vr::VRControllerState_t* state, std::uint32_t size, bool&)
		{
			if (!state || size < sizeof(*state)) {
				return;
			}
			auto* system = vr::VRSystem();
			if (!system) {
				return;
			}
			const auto role = system->GetControllerRoleForTrackedDeviceIndex(index);
			if (role != vr::TrackedControllerRole_LeftHand && role != vr::TrackedControllerRole_RightHand) {
				return;
			}
			auto& hand = controllers[role == vr::TrackedControllerRole_LeftHand ? 0 : 1];
			const auto now = Now();
			const auto buttons = ReadButtons(*state, Settings::Get().crushGripTouch, now < hand.captureUntil.load());
			// Publish one coherent sample. Never access game objects in this callback.
			hand.sample.store((static_cast<std::uint64_t>(now) << 2) |
				(buttons.grip ? 1u : 0u) | (buttons.trigger ? 2u : 0u));
		}

		void LoadEffects()
		{
			// Skyrim.esm. Reuse Lightning Bolt's actual shader, including any
			// visual replacer in the user's load order, without launching a spell.
			if (auto* bolt = RE::TESForm::LookupByID<RE::SpellItem>(0x2DD29)) {
				for (auto* effect : bolt->effects) {
					if (effect && effect->baseEffect && effect->baseEffect->data.effectShader) {
						shader = effect->baseEffect->data.effectShader;
						break;
					}
				}
			}
			if (!shader) {
				shader = RE::TESForm::LookupByID<RE::TESEffectShader>(0x57C67);  // ShockFXShader
			}
			deathShader = RE::TESForm::LookupByID<RE::TESEffectShader>(0xD22FC);  // ShockBigFXShader
			deathArt = RE::TESForm::LookupByID<RE::BGSArtObject>(0x592D6);  // LightningStormCastBodyFX
			shock = RE::TESForm::LookupByID<RE::BGSSoundDescriptorForm>(0x3F20D);  // MAGShockImpactSD
			crunch = RE::TESForm::LookupByID<RE::BGSSoundDescriptorForm>(0xF7B61);  // PHYBodyBonesH
			killImpact = RE::TESForm::LookupByID<RE::BGSSoundDescriptorForm>(0xDAB82);  // NPCKillGore
		}

		void PlayAt(RE::TESObjectREFR* target, RE::BGSSoundDescriptorForm* descriptor, float volume)
		{
			auto* audio = RE::BSAudioManager::GetSingleton();
			RE::BSSoundHandle handle;
			if (descriptor && audio && audio->GetSoundHandle(handle, descriptor)) {
				handle.SetPosition(target->Get3D() ? target->Get3D()->world.translate : target->GetPosition());
				handle.SetVolume(volume);
				handle.Play();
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
		InitializePose();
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
		SKSE::log::info("Force Crush: ISPVR={}, shader={}, crunch={}, deathArt={}, DF API={}, DF node keys={}",
			gripCasting, shader != nullptr, crunch != nullptr, deathArt != nullptr, framework != nullptr, nodes.size());
	}

	bool UsesGripCasting()
	{
		return gripCasting && Settings::Get().bridgeISPVR;
	}

	void InstallInput(const SKSE::LoadInterface* skse)
	{
		if (!REL::Module::IsVR() || !Settings::Get().enableForceCrush) {
			return;
		}
		auto* api = static_cast<VRInterface*>(skse->QueryInterface(0x10));
		if (!api || api->version != 1 || !api->registerController) {
			SKSE::log::warn("Force Crush: no SKSEVR controller callback, using OpenVR polling");
			return;
		}
		api->registerController(skse->GetPluginHandle(), std::numeric_limits<std::int32_t>::min(), OnController);
		SKSE::log::info("Force Crush: registered early SKSEVR controller callback");
	}

	void CaptureGrip(bool left, bool active)
	{
		// Renew only during gameplay. A paused update loop cannot keep masking grip.
		const auto& cfg = Settings::Get();
		controllers[left ? 0 : 1].captureUntil.store(
			active && cfg.enableForceCrush && cfg.bridgeISPVR ? Now() + 120 : 0);
	}

	Buttons GetButtons(bool physicalLeft)
	{
		const auto sample = controllers[physicalLeft ? 0 : 1].sample.load();
		if (sample && Now() - static_cast<std::int64_t>(sample >> 2) <= 80) {
			return { true, (sample & 1) != 0, (sample & 2) != 0 };
		}
		auto* system = vr::VRSystem();
		if (!system) {
			return {};
		}
		const auto index = system->GetTrackedDeviceIndexForControllerRole(
			physicalLeft ? vr::TrackedControllerRole_LeftHand : vr::TrackedControllerRole_RightHand);
		vr::VRControllerState_t state{};
		if (index == vr::k_unTrackedDeviceIndexInvalid || !system->GetControllerState(index, &state, sizeof(state))) {
			return {};
		}
		return ReadButtons(state, Settings::Get().crushGripTouch, false);
	}

	void Feedback(RE::TESObjectREFR* target, bool left)
	{
		PhysicsUtils::TriggerHaptic(left, 0.65f);
		if (shader) {
			target->ApplyEffectShader(shader, 0.36f);
		}
		PlayAt(target, shock, 0.55f);
		if (target->As<RE::Actor>()) {
			PlayAt(target, crunch, 1.0f);
		}
	}

	void DeathBurst(RE::Actor* actor)
	{
		if (auto* fx = deathShader ? deathShader : shader) {
			actor->ApplyEffectShader(fx, 1.15f);
		}
		if (deathArt) {
			actor->ApplyArtObject(deathArt, 0.85f);
		}
		PlayAt(actor, killImpact, 1.0f);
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

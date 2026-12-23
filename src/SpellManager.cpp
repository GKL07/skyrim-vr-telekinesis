#include "SpellManager.h"

#include "Config.h"

namespace DTVR
{
	SpellManager& SpellManager::Get()
	{
		static SpellManager instance{};
		return instance;
	}

	bool SpellManager::Initialize()
	{
		auto* dataHandler = RE::TESDataHandler::GetSingleton();
		if (!dataHandler) {
			SKSE::log::error("TESDataHandler singleton is null.");
			return false;
		}

		_effect = dataHandler->LookupForm<RE::EffectSetting>(kEffectLocalID, kPluginName);
		_spell = dataHandler->LookupForm<RE::SpellItem>(kSpellLocalID, kPluginName);

		if (!_spell || !_effect) {
			SKSE::log::error(
				"Failed to find DualTelekinesisVR forms in '{}'. Make sure DualTelekinesisVR.esp is enabled in MO2!",
				kPluginName);
			return false;
		}

		// Ensure EitherHand equip slot so it can be equipped in left, right, or both hands like Flames
		if (auto* dobj = RE::BGSDefaultObjectManager::GetSingleton()) {
			if (auto* eitherHand = dobj->GetObject<RE::BGSEquipSlot>(RE::DEFAULT_OBJECT::kEitherHandEquip)) {
				_spell->SetEquipSlot(eitherHand);
			}
		}

		const auto& cfg = Settings::Get();

		// Copy authentic Alteration Telekinesis hand art, sounds, and menu model from Skyrim.esm
		// Dynamic point light is optional (default off) to avoid GPU light overhead under Community Shaders / ENB Light
		if (auto* vanillaTk = RE::TESForm::LookupByID<RE::SpellItem>(kVanillaTelekinesisSpellID)) {
			if (vanillaTk->menuDispObject && !_spell->menuDispObject) {
				_spell->menuDispObject = vanillaTk->menuDispObject;
			}
			if (!vanillaTk->effects.empty() && vanillaTk->effects[0] && vanillaTk->effects[0]->baseEffect) {
				auto* srcEffect = vanillaTk->effects[0]->baseEffect;
				if (srcEffect->data.castingArt && !_effect->data.castingArt) {
					_effect->data.castingArt = srcEffect->data.castingArt;
				}
				_effect->data.light = cfg.enableHandLight ? srcEffect->data.light : nullptr;
				if (_effect->effectSounds.empty() && !srcEffect->effectSounds.empty()) {
					for (const auto& snd : srcEffect->effectSounds) {
						_effect->effectSounds.push_back(snd);
					}
				}
				SKSE::log::info(
					"Vanilla Telekinesis (0x0001A4CC): spellDelivery={}, mgefDelivery={}, archetype={}, hasProj={}, range={:.1f}",
					static_cast<int>(vanillaTk->data.delivery),
					static_cast<int>(srcEffect->data.delivery),
					static_cast<int>(srcEffect->data.archetype),
					srcEffect->data.projectileBase != nullptr,
					vanillaTk->data.range);
			}
		}

		// Apply configured Magicka cost per second (default 1.0/sec, free in God Mode)
		const float desiredCost = std::max(0.0f, cfg.magickaCostPerSecond);
		const float floorCost = std::floor(desiredCost);
		_extraFractionalCost = std::max(0.0f, desiredCost - floorCost);

		// TargetActor enables Skyrim VR's native 3D magic crosshair for both hands with zero projectiles or extra hooks.
		const auto desiredDelivery = cfg.enableCrosshair ? RE::MagicSystem::Delivery::kTargetActor : RE::MagicSystem::Delivery::kSelf;

		_spell->data.flags.set(RE::SpellItem::SpellFlag::kCostOverride);
		_spell->data.flags.set(RE::SpellItem::SpellFlag::kIgnoreResistance);
		_spell->data.flags.set(RE::SpellItem::SpellFlag::kNoAbsorb);
		_spell->data.flags.set(RE::SpellItem::SpellFlag::kNoDualCastMods);
		_spell->data.costOverride = static_cast<std::int32_t>(floorCost);
		_spell->data.chargeTime = 0.0f;
		_spell->data.castingType = RE::MagicSystem::CastingType::kConcentration;
		_spell->data.delivery = desiredDelivery;
		_spell->data.range = cfg.enableCrosshair ? cfg.maxGrabDistance : 0.0f;
		_spell->data.castingPerk = nullptr;

		if (!_spell->effects.empty() && _spell->effects[0]) {
			_spell->effects[0]->effectItem.duration = 1;
		}

		_effect->data.castingType = RE::MagicSystem::CastingType::kConcentration;
		_effect->data.delivery = desiredDelivery;
		_effect->data.flags.reset(RE::EffectSetting::EffectSettingData::Flag::kNoRecast);
		_effect->data.flags.reset(RE::EffectSetting::EffectSettingData::Flag::kNoDuration);
		_effect->data.flags.reset(RE::EffectSetting::EffectSettingData::Flag::kHostile);
		_effect->data.flags.set(RE::EffectSetting::EffectSettingData::Flag::kNoHitEvent);
		_effect->data.flags.set(RE::EffectSetting::EffectSettingData::Flag::kNoHitEffect);
		_effect->data.flags.set(RE::EffectSetting::EffectSettingData::Flag::kPainless);
		_effect->data.flags.set(RE::EffectSetting::EffectSettingData::Flag::kHideInUI);
		_effect->data.baseCost = desiredCost;
		_effect->data.dualCastScale = 1.0f;
		_effect->data.dualCastData = nullptr;

		SKSE::log::info(
			"Initialized '{}' (FormID {:08X}), delivery={}, range={:.0f}, Magicka/s={:.2f} (costOverride={}, extra={:.2f}).",
			_spell->GetFullName(),
			_spell->GetFormID(),
			static_cast<int>(desiredDelivery),
			_spell->data.range,
			desiredCost,
			_spell->data.costOverride,
			_extraFractionalCost);
		return true;
	}

	void SpellManager::EnsurePlayerHasSpell()
	{
		if (!Settings::Get().autoAddSpell || !_spell) {
			return;
		}

		auto* player = RE::PlayerCharacter::GetSingleton();
		if (!player) {
			return;
		}

		if (!player->HasSpell(_spell)) {
			player->AddSpell(_spell);
			SKSE::log::info("Automatically added '{}' to player.", _spell->GetFullName());
		}
	}
}

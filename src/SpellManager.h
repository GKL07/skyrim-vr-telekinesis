#pragma once

namespace DTVR
{
	class SpellManager
	{
	public:
		static constexpr std::string_view kPluginName = "DualTelekinesisVR.esp";
		static constexpr RE::FormID       kEffectLocalID = 0x800;
		static constexpr RE::FormID       kSpellLocalID = 0x801;
		static constexpr RE::FormID       kVanillaTelekinesisSpellID = 0x0001A4CC;

		static SpellManager& Get();

		bool Initialize();
		void EnsurePlayerHasSpell();

		[[nodiscard]] RE::SpellItem*     GetSpell() const noexcept { return _spell; }
		[[nodiscard]] RE::EffectSetting* GetEffect() const noexcept { return _effect; }
		[[nodiscard]] bool               IsOurSpell(const RE::MagicItem* a_item) const noexcept
		{
			return a_item != nullptr && a_item == _spell;
		}
		[[nodiscard]] float GetExtraFractionalCostPerSecond() const noexcept { return _extraFractionalCost; }

	private:
		RE::SpellItem*     _spell{ nullptr };
		RE::EffectSetting* _effect{ nullptr };
		float              _extraFractionalCost{ 0.0f };
	};
}

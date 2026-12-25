#include "Config.h"
#include "ForceCrush.h"
#include "SpellManager.h"
#include "TelekinesisController.h"
#include "Version.h"

namespace
{
	struct PlayerUpdateHook
	{
		static void Thunk(RE::PlayerCharacter* a_this, float a_delta)
		{
			func(a_this, a_delta);
			DTVR::TelekinesisController::Get().Update(a_this, a_delta);
		}

		static inline REL::Relocation<decltype(Thunk)> func;

		static void Install()
		{
			REL::Relocation<std::uintptr_t> vtbl{ RE::VTABLE_PlayerCharacter[0] };
			// Actor::Update vtable index is 0x0AF in Skyrim VR (0x0AD in SE/AE)
			constexpr std::size_t kVRUpdateVfuncIdx = 0x0AF;
			func = vtbl.write_vfunc(kVRUpdateVfuncIdx, Thunk);
			SKSE::log::info("Installed PlayerCharacter::Update VR hook at vtable slot 0x{:X}.", kVRUpdateVfuncIdx);
		}
	};

	void InitializeLogging()
	{
		auto path = SKSE::log::log_directory();
		if (!path) {
			return;
		}

		*path /= "DualTelekinesisVR.log";
		auto sink = std::make_shared<spdlog::sinks::basic_file_sink_mt>(path->string(), true);
		auto log = std::make_shared<spdlog::logger>("global", std::move(sink));

		log->set_level(spdlog::level::info);
		log->flush_on(spdlog::level::info);
		spdlog::set_default_logger(std::move(log));
		spdlog::set_pattern("[%H:%M:%S] [%l] %v"s);
	}

	void OnSKSEMessage(SKSE::MessagingInterface::Message* a_msg)
	{
		if (!a_msg) {
			return;
		}

		switch (a_msg->type) {
		case SKSE::MessagingInterface::kDataLoaded:
			if (!REL::Module::IsVR()) {
				SKSE::log::warn("DualTelekinesisVR requires Skyrim VR; disabling hooks on non-VR runtime.");
				break;
			}
			if (DTVR::SpellManager::Get().Initialize()) {
				PlayerUpdateHook::Install();
			}
			break;

		case SKSE::MessagingInterface::kPreLoadGame:
			DTVR::TelekinesisController::Get().ResetAll();
			break;

		case SKSE::MessagingInterface::kPostLoadGame:
		case SKSE::MessagingInterface::kNewGame:
			DTVR::TelekinesisController::Get().ResetAll();
			DTVR::SpellManager::Get().EnsurePlayerHasSpell();
			DTVR::Crush::Initialize();
			break;

		default:
			break;
		}
	}
}

SKSEPluginInfo(
	.Version = { DTVR_VERSION_MAJOR, DTVR_VERSION_MINOR, DTVR_VERSION_PATCH, 0 },
	.Name = DTVR_PLUGIN_NAME,
	.Author = "GKL07",
	.StructCompatibility = SKSE::StructCompatibility::Independent,
	.RuntimeCompatibility = SKSE::VersionIndependence::AddressLibrary
)

SKSEPluginLoad(const SKSE::LoadInterface* a_skse)
{
	InitializeLogging();
	SKSE::log::info("{} v{} loading...", DTVR_PLUGIN_NAME, DTVR_VERSION_STRING);

	SKSE::Init(a_skse);

	DTVR::Settings::Get().Load();
	DTVR::Crush::InstallInput(a_skse);
	if (DTVR::Settings::Get().debugLogging) {
		spdlog::set_level(spdlog::level::debug);
	}

	auto* messaging = SKSE::GetMessagingInterface();
	if (!messaging || !messaging->RegisterListener(OnSKSEMessage)) {
		SKSE::log::error("Failed to register SKSE messaging listener.");
		return false;
	}

	SKSE::log::info("{} initialized successfully.", DTVR_PLUGIN_NAME);
	return true;
}

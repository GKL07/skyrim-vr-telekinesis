#include "Config.h"

namespace DTVR
{
	namespace
	{
		std::string Trim(std::string_view a_sv)
		{
			std::size_t start = 0;
			while (start < a_sv.size() && std::isspace(static_cast<unsigned char>(a_sv[start]))) {
				++start;
			}
			std::size_t end = a_sv.size();
			while (end > start && std::isspace(static_cast<unsigned char>(a_sv[end - 1]))) {
				--end;
			}
			return std::string(a_sv.substr(start, end - start));
		}

		std::string ToLower(std::string a_str)
		{
			std::transform(a_str.begin(), a_str.end(), a_str.begin(), [](unsigned char c) {
				return static_cast<char>(std::tolower(c));
			});
			return a_str;
		}

		bool ParseBool(const std::string& a_val, bool a_fallback)
		{
			const auto lower = ToLower(a_val);
			if (lower == "true" || lower == "1" || lower == "yes" || lower == "on") {
				return true;
			}
			if (lower == "false" || lower == "0" || lower == "no" || lower == "off") {
				return false;
			}
			return a_fallback;
		}

		float ParseFloat(const std::string& a_val, float a_fallback)
		{
			try {
				return std::stof(a_val);
			} catch (...) {
				return a_fallback;
			}
		}
	}

	Settings& Settings::Get()
	{
		static Settings instance{};
		return instance;
	}

	void Settings::Load()
	{
		const std::filesystem::path iniPath = "Data/SKSE/Plugins/DualTelekinesisVR.ini";
		std::ifstream               file(iniPath);
		if (!file.is_open()) {
			SKSE::log::warn("Config file not found at '{}'; using built-in defaults.", iniPath.string());
			return;
		}

		std::string line;
		while (std::getline(file, line)) {
			if (const auto commentPos = line.find_first_of(";#"); commentPos != std::string::npos) {
				line.erase(commentPos);
			}
			line = Trim(line);
			if (line.empty() || line.front() == '[') {
				continue;
			}

			const auto eqPos = line.find('=');
			if (eqPos == std::string::npos) {
				continue;
			}

			const auto key = ToLower(Trim(std::string_view(line).substr(0, eqPos)));
			const auto val = Trim(std::string_view(line).substr(eqPos + 1));

			// [General]
			if (key == "bautoaddspell") {
				autoAddSpell = ParseBool(val, autoAddSpell);
			} else if (key == "fmagickacostpersecond") {
				magickaCostPerSecond = std::max(0.0f, ParseFloat(val, magickaCostPerSecond));
			} else if (key == "benablehaptics") {
				enableHaptics = ParseBool(val, enableHaptics);
			} else if (key == "benablecrosshair") {
				enableCrosshair = ParseBool(val, enableCrosshair);
			} else if (key == "fcrosshairscale") {
				crosshairScale = std::clamp(ParseFloat(val, crosshairScale), 0.2f, 4.0f);
			} else if (key == "benablehandlight") {
				enableHandLight = ParseBool(val, enableHandLight);
			} else if (key == "bdebuglogging") {
				debugLogging = ParseBool(val, debugLogging);
			}
			// [Grab]
			else if (key == "fmaxgrabdistance") {
				maxGrabDistance = std::clamp(ParseFloat(val, maxGrabDistance), 100.0f, 10000.0f);
			} else if (key == "fminholddistance") {
				minHoldDistance = std::clamp(ParseFloat(val, minHoldDistance), 20.0f, 500.0f);
			} else if (key == "fmaxholddistance") {
				maxHoldDistance = std::clamp(ParseFloat(val, maxHoldDistance), 200.0f, 12000.0f);
			} else if (key == "faimconeradius") {
				aimConeRadius = std::clamp(ParseFloat(val, aimConeRadius), 0.0f, 150.0f);
			} else if (key == "bragdolllivingactors") {
				ragdollLivingActors = ParseBool(val, ragdollLivingActors);
			} else if (key == "bragdolllargecreatures") {
				ragdollLargeCreatures = ParseBool(val, ragdollLargeCreatures);
			} else if (key == "bmaketargethostile") {
				makeTargetHostile = ParseBool(val, makeTargetHostile);
			}
			// [Physics]
			else if (key == "fweightdelayseconds") {
				weightDelaySeconds = std::clamp(ParseFloat(val, weightDelaySeconds), 0.01f, 2.0f);
			} else if (key == "fspringstiffness") {
				springStiffness = std::clamp(ParseFloat(val, springStiffness), 1.0f, 100.0f);
			} else if (key == "fspringdamping") {
				springDamping = std::clamp(ParseFloat(val, springDamping), 0.05f, 1.0f);
			} else if (key == "fmaxpullspeed") {
				maxPullSpeed = std::clamp(ParseFloat(val, maxPullSpeed), 100.0f, 10000.0f);
			} else if (key == "fragdollgravitycancel") {
				ragdollGravityCancel = std::clamp(ParseFloat(val, ragdollGravityCancel), 0.0f, 1.0f);
			} else if (key == "fheldbodyassistfactor") {
				heldBodyAssistFactor = std::clamp(ParseFloat(val, heldBodyAssistFactor), 0.0f, 1.0f);
			} else if (key == "fthrowmultiplier") {
				throwMultiplier = std::clamp(ParseFloat(val, throwMultiplier), 0.1f, 5.0f);
			} else if (key == "fmaxthrowspeed") {
				maxThrowSpeed = std::clamp(ParseFloat(val, maxThrowSpeed), 100.0f, 10000.0f);
			} else if (key == "fangulardamping") {
				angularDamping = std::clamp(ParseFloat(val, angularDamping), 0.0f, 1.0f);
			} else if (key == "fsecondarybonefollowfactor") {
				secondaryBoneFollowFactor = std::clamp(ParseFloat(val, secondaryBoneFollowFactor), 0.0f, 1.0f);
			} else if (key == "fmaxlinearvelocityclamp") {
				maxLinearVelocityClamp = std::clamp(ParseFloat(val, maxLinearVelocityClamp), 200.0f, 12000.0f);
			}
			// [WristControl]
			else if (key == "benablewristpushpull") {
				enableWristPushPull = ParseBool(val, enableWristPushPull);
			} else if (key == "fwristdeadzonedegrees") {
				wristDeadzoneDegrees = std::clamp(ParseFloat(val, wristDeadzoneDegrees), 2.0f, 60.0f);
			} else if (key == "fwristmaxtwistdegrees") {
				wristMaxTwistDegrees = std::clamp(ParseFloat(val, wristMaxTwistDegrees), 30.0f, 90.0f);
			} else if (key == "fwristpullpushspeed") {
				wristPullPushSpeed = std::clamp(ParseFloat(val, wristPullPushSpeed), 50.0f, 4000.0f);
			} else if (key == "fwristresponsecurve") {
				wristResponseCurve = std::clamp(ParseFloat(val, wristResponseCurve), 1.0f, 4.0f);
			} else if (key == "binvertwristdirection") {
				invertWristDirection = ParseBool(val, invertWristDirection);
			}
			// [ForceCrush]
			else if (key == "benableforcecrush") {
				enableForceCrush = ParseBool(val, enableForceCrush);
			} else if (key == "bcrushgriptouch") {
				crushGripTouch = ParseBool(val, crushGripTouch);
			} else if (key == "bbridgeispvr") {
				bridgeISPVR = ParseBool(val, bridgeISPVR);
			} else if (key == "bcrushdismember") {
				crushDismember = ParseBool(val, crushDismember);
			} else if (key == "bcrushobjects") {
				crushObjects = ParseBool(val, crushObjects);
			} else if (key == "fcrushdamage") {
				crushDamage = std::clamp(ParseFloat(val, crushDamage), 1.0f, 5000.0f);
			} else if (key == "fcrushfoldspeed") {
				crushFoldSpeed = std::clamp(ParseFloat(val, crushFoldSpeed), 0.0f, 500.0f);
			}
			// [Damage]
			else if (key == "benableimpactdamage") {
				enableImpactDamage = ParseBool(val, enableImpactDamage);
			} else if (key == "fgrabdamagegraceseconds") {
				grabDamageGraceSeconds = std::clamp(ParseFloat(val, grabDamageGraceSeconds), 0.0f, 5.0f);
			} else if (key == "fminimpactspeed") {
				minImpactSpeed = std::clamp(ParseFloat(val, minImpactSpeed), 50.0f, 4000.0f);
			} else if (key == "fminheldimpactspeed") {
				minHeldImpactSpeed = std::clamp(ParseFloat(val, minHeldImpactSpeed), 50.0f, 4000.0f);
			} else if (key == "fdamageperspeed") {
				damagePerSpeed = std::clamp(ParseFloat(val, damagePerSpeed), 0.001f, 5.0f);
			} else if (key == "fmaximpactdamage") {
				maxImpactDamage = std::clamp(ParseFloat(val, maxImpactDamage), 1.0f, 5000.0f);
			} else if (key == "fimpactcooldownseconds") {
				impactCooldownSeconds = std::clamp(ParseFloat(val, impactCooldownSeconds), 0.05f, 5.0f);
			} else if (key == "fcollateralradius") {
				collateralRadius = std::clamp(ParseFloat(val, collateralRadius), 0.0f, 400.0f);
			} else if (key == "fthrowntrackduration") {
				thrownTrackDuration = std::clamp(ParseFloat(val, thrownTrackDuration), 0.2f, 10.0f);
			}
		}

		if (maxHoldDistance < minHoldDistance) {
			maxHoldDistance = minHoldDistance + 100.0f;
		}
		if (wristMaxTwistDegrees <= wristDeadzoneDegrees) {
			wristMaxTwistDegrees = std::min(88.0f, wristDeadzoneDegrees + 30.0f);
		}

		SKSE::log::info(
			"Loaded config: AutoAdd={}, Magicka/s={:.2f}, Crosshair={}, HandLight={}, WeightDelay={:.2f}s, PalmSpeed={:.0f}, Grace={:.2f}s",
			autoAddSpell, magickaCostPerSecond, enableCrosshair, enableHandLight, weightDelaySeconds, wristPullPushSpeed, grabDamageGraceSeconds);
	}
}

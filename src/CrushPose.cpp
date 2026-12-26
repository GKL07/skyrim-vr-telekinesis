#include "CrushPose.h"

#include <format>

namespace DTVR::Crush
{
	namespace
	{
		// VRIK revision 1 ABI through restoreFingers (vrikinterface001.h).
		// No settings or gestures are changed by this plugin.
		struct Vrik
		{
			using Gesture = void (*)(int);
			virtual unsigned int getBuildNumber() = 0;
			virtual double getSettingDouble(const char*) = 0;
			virtual void setSettingDouble(const char*, double) = 0;
			virtual void getSettingString(const char*, char*, std::size_t) = 0;
			virtual void setSettingString(const char*, const char*) = 0;
			virtual void saveSettings() = 0;
			virtual void restoreSettings() = 0;
			virtual void addGestureAction(Gesture, const char*) = 0;
			virtual void beginGestureProfile() = 0;
			virtual void setProfileAction(int, Gesture) = 0;
			virtual void endGestureProfile() = 0;
			virtual float getFingerPos(bool, int) = 0;
			virtual void setFingerRange(bool, float, float, float, float, float, float,
				float, float, float, float) = 0;
			virtual void restoreFingers(bool) = 0;
		};
		Vrik* vrik{};

		// Vanilla first-person hands. Keep only the rotations we replaced.
		// Don't undo an animation that has already taken the joint back.
		struct Joint
		{
			RE::NiPointer<RE::NiAVObject> node;
			RE::NiMatrix3 original;
			RE::NiMatrix3 closed;

			void Restore()
			{
				if (node && node->local.rotate == closed) {
					node->local.rotate = original;
				}
				node.reset();
			}
		};

		struct Pose
		{
			bool active{};
			std::array<Joint, 15> joints{};
			RE::NiPointer<RE::NiAVObject> root;

			void Reset()
			{
				for (auto& joint : joints) {
					joint.Restore();
				}
				root.reset();
			}

			void CloseVanilla(bool left)
			{
				auto* player = RE::PlayerCharacter::GetSingleton();
				auto* handRoot = player ? player->Get3D(true) : nullptr;
				if (handRoot != root.get()) {
					Reset();
					if (!handRoot) {
						return;
					}
					root.reset(handRoot);
					const char side = left ? 'L' : 'R';
					for (int i = 0; i < 15; ++i) {
						const int digit = i / 3;
						const int joint = i % 3 + 1;
						const auto name = std::format("NPC {} Finger{}{} [{}F{}{}]", side, digit, joint, side, digit, joint);
						auto& j = joints[i];
						j.node.reset(handRoot->GetObjectByName(RE::BSFixedString(name.c_str())));
						if (!j.node) {
							continue;
						}
						j.original = j.node->local.rotate;
						// Fingers extend along local +Z and curl into the palm (-Y).
						constexpr float flex[] = { -1.20f, -1.55f, -0.92f };
						j.closed.MakeXRotation(digit ? flex[i % 3] : -0.60f);
						if (digit == 0 && joint == 1) {
							RE::NiMatrix3 across;
							across.MakeYRotation(left ? -0.72f : 0.72f);
							j.closed = across * j.closed;
						}
					}
				}
				for (auto& j : joints) {
					if (j.node) {
						j.node->local.rotate = j.closed;
					}
				}
			}
		};
		Pose hands[2];
	}

	void InitializePose()
	{
		struct Request
		{
			void* (*getInterface)(unsigned int){};
		} request;
		SKSE::GetMessagingInterface()->Dispatch(0xF2AFAEE6, &request, sizeof(request), "VRIK");
		if (request.getInterface) {
			vrik = static_cast<Vrik*>(request.getInterface(1));
		}
		SKSE::log::info("Force Crush hand pose: {}", vrik ? "VRIK" : "first-person joints");
	}

	void SetFist(bool left, bool closed)
	{
		auto& pose = hands[left ? 0 : 1];
		if (closed) {
			if (vrik) {
				// VRIK uses 0 for closed and 1 for open, thumb first.
				vrik->setFingerRange(left, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0);
			} else {
				pose.CloseVanilla(left);
			}
		} else if (pose.active) {
			if (vrik) {
				vrik->restoreFingers(left);
			} else {
				pose.Reset();
			}
		}
		pose.active = closed;
	}
}

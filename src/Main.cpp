#include "Main.h"
#include "I18n.h"
#include "Version.h"
#include <RE/M/MagicFormulas.h>
#include <RE/S/SpellItem.h>
#include <cmath>

namespace PASH
{
	namespace
	{
		using GetAttackStaminaFn = float(RE::ActorValueOwner*, RE::BGSAttackData*);
		GetAttackStaminaFn* g_getAttackStamina = nullptr;
		std::atomic_bool g_started{ false };

		Config g_cfg;
		std::filesystem::path g_cfgPath;
		std::atomic_bool g_menuSavePending{ false };
		std::atomic<long long> g_menuSaveAtMs{ 0 };
		std::atomic_bool g_menuReloadIniPending{ false };
		std::atomic_bool g_menuResetPending{ false };
		std::atomic_bool g_barProbeReq{ false };
		std::atomic_bool g_barProbeBusy{ false };
		std::mutex g_barIoMutex;
		std::vector<BarCandidateInfo> g_barProbeResults;
		bool g_barBindPending = false;
		bool g_barBindMagicka = false;
		std::string g_barBindMenu, g_barBindPath;
		std::atomic_bool g_magickaClearPathPending{ false };
		std::atomic_bool g_langChangePending{ false };
		std::mutex g_langMutex;
		std::string g_langPendingCode;

		constexpr const char* STAM_VAR_PATH = "_root.PASH_Membrane";
		constexpr const char* MAG_VAR_PATH = "_root.PASH_MembraneM";
		constexpr const char* STAM_CLIP_NAME = "PASH_Membrane";
		constexpr const char* MAG_CLIP_NAME = "PASH_MembraneM";

		// Fixed pool of unit-square clips created once; runtime only mutates native transform/color properties.
		constexpr int POOL_SIZE = 96;
		struct QuadSlot
		{
			RE::GFxValue clip;
			bool stateValid = false;
			bool vis = false;
			double x = 0, y = 0, xs = 100, ys = 100, alpha = 100, rot = 0;
			std::uint32_t color = 0xFFFFFF;
		};

		struct PoolState
		{
			RE::GFxValue container;
			std::array<QuadSlot, POOL_SIZE> slots{};
			bool built = false;
			int used = 0;
			double cachedMaskW = 0.0;
			double cachedMaskH = 0.0;
		};

		PoolState* g_poolStamina = nullptr;
		PoolState* g_poolMagicka = nullptr;
		PoolState* g_curPool = nullptr; // main-thread active pool during Emit* calls

		bool IsObjOrClip(const RE::GFxValue& v)
		{
			return v.IsObject() || v.IsDisplayObject();
		}

		bool GetNum(const RE::GFxValue& obj, const char* name, double& out)
		{
			RE::GFxValue v;
			if (!obj.GetMember(name, &v) || !v.IsNumber()) return false;
			out = v.GetNumber();
			return true;
		}

		void SetNum(RE::GFxValue& obj, const char* name, double val)
		{
			RE::GFxValue v(val);
			obj.SetMember(name, v);
		}

		std::uint32_t LerpColor(std::uint32_t c1, std::uint32_t c2, double t)
		{
			t = std::clamp(t, 0.0, 1.0);
			auto ch = [&](int shift) {
				const double a = (c1 >> shift) & 0xFFu;
				const double b = (c2 >> shift) & 0xFFu;
				return static_cast<std::uint32_t>(std::lround(a + (b - a) * t)) & 0xFFu;
			};
			return (ch(16) << 16) | (ch(8) << 8) | ch(0);
		}

		void FillSolidWhite(RE::GFxValue& mc, double w, double h)
		{
			std::array<RE::GFxValue, 2> bf = { RE::GFxValue(0xFFFFFF), RE::GFxValue(100.0) };
			mc.Invoke("beginFill", nullptr, bf.data(), 2);
			std::array<RE::GFxValue, 2> p0 = { RE::GFxValue(0.0), RE::GFxValue(0.0) };
			mc.Invoke("moveTo", nullptr, p0.data(), 2);
			std::array<RE::GFxValue, 2> p1 = { RE::GFxValue(w), RE::GFxValue(0.0) };
			mc.Invoke("lineTo", nullptr, p1.data(), 2);
			std::array<RE::GFxValue, 2> p2 = { RE::GFxValue(w), RE::GFxValue(h) };
			mc.Invoke("lineTo", nullptr, p2.data(), 2);
			std::array<RE::GFxValue, 2> p3 = { RE::GFxValue(0.0), RE::GFxValue(h) };
			mc.Invoke("lineTo", nullptr, p3.data(), 2);
			std::array<RE::GFxValue, 2> p4 = { RE::GFxValue(0.0), RE::GFxValue(0.0) };
			mc.Invoke("lineTo", nullptr, p4.data(), 2);
			mc.Invoke("endFill", nullptr);
		}

		bool ApplyColorMultiply(RE::GFxValue& clip, std::uint32_t rgb, double alphaPct = 100.0)
		{
			RE::GRenderer::Cxform cx;
			if (!clip.GetCxform(&cx)) return false;
			cx.SetIdentity();
			cx.matrix[RE::GRenderer::Cxform::kR][RE::GRenderer::Cxform::kMult] = ((rgb >> 16) & 0xFFu) / 255.0f;
			cx.matrix[RE::GRenderer::Cxform::kG][RE::GRenderer::Cxform::kMult] = ((rgb >> 8) & 0xFFu) / 255.0f;
			cx.matrix[RE::GRenderer::Cxform::kB][RE::GRenderer::Cxform::kMult] = (rgb & 0xFFu) / 255.0f;
			cx.matrix[RE::GRenderer::Cxform::kA][RE::GRenderer::Cxform::kMult] = static_cast<float>(std::clamp(alphaPct, 0.0, 100.0) / 100.0);
			return clip.SetCxform(cx);
		}

		void SetQuad(int idx, bool vis, double x, double y, double w, double h, std::uint32_t color, double alphaPct, double rot = 0.0)
		{
			if (!g_curPool || idx < 0 || idx >= POOL_SIZE) return;
			auto& s = g_curPool->slots[idx];
			if (!IsObjOrClip(s.clip)) return;
			auto diff = [](double a, double b) { return std::abs(a - b) > 0.01; };

			if (!s.stateValid || s.vis != vis) { s.clip.SetMember("_visible", RE::GFxValue(vis)); s.vis = vis; }
			if (!vis) { s.stateValid = true; return; }
			if (!s.stateValid || diff(s.x, x)) { SetNum(s.clip, "_x", x); s.x = x; }
			if (!s.stateValid || diff(s.y, y)) { SetNum(s.clip, "_y", y); s.y = y; }
			if (!s.stateValid || diff(s.xs, w)) { SetNum(s.clip, "_xscale", w); s.xs = w; }
			if (!s.stateValid || diff(s.ys, h)) { SetNum(s.clip, "_yscale", h); s.ys = h; }
			if (!s.stateValid || diff(s.rot, rot)) { SetNum(s.clip, "_rotation", rot); s.rot = rot; }
			const double clampedA = std::clamp(alphaPct, 0.0, 100.0);
			if (!s.stateValid || s.color != color || diff(s.alpha, clampedA)) {
				ApplyColorMultiply(s.clip, color, clampedA);
				s.color = color;
				s.alpha = clampedA;
			}
			s.stateValid = true;
		}

		void HideUnusedSlots(int usedCount)
		{
			if (!g_curPool) return;
			for (int i = usedCount; i < POOL_SIZE; ++i) {
				auto& s = g_curPool->slots[i];
				if (s.stateValid && s.vis) {
					s.clip.SetMember("_visible", RE::GFxValue(false));
					s.vis = false;
				}
			}
		}

		void EmitQuad(bool vis, double x, double y, double w, double h, std::uint32_t color, double alphaPct, double rot = 0.0)
		{
			if (!g_curPool || g_curPool->used >= POOL_SIZE) return;
			SetQuad(g_curPool->used++, vis, x, y, w, h, color, alphaPct, rot);
		}

		// Four non-overlapping side strips forming a ring; x,y,w,h define inner reference box.
		void EmitRing(double x, double y, double w, double h, double expand, double thickness, std::uint32_t color, double alphaPct)
		{
			const double a = std::clamp(alphaPct, 0.0, 100.0);
			if (a <= 0.05 || thickness <= 0.02 || !g_curPool || g_curPool->used + 4 > POOL_SIZE) return;
			const double ox = x - expand - thickness;
			const double oy = y - expand - thickness;
			const double totalW = w + 2.0 * (expand + thickness);
			const double midH = h + 2.0 * expand;
			EmitQuad(true, ox, oy, totalW, thickness, color, a);
			EmitQuad(true, ox, y + h + expand, totalW, thickness, color, a);
			EmitQuad(true, ox, y - expand, thickness, midH, color, a);
			EmitQuad(true, x + w + expand, y - expand, thickness, midH, color, a);
		}

		void EmitGlowBands(double w, double h, std::uint32_t col, double intensity)
		{
			const double g = std::max(0.0, GetConfig().membraneGlowPx);
			if (g <= 0.05 || intensity <= 0.005) return;
			const double ex0 = GetConfig().membraneExpandPx;
			constexpr int B = 10;
			const double step = g / B;
			for (int i = 0; i < B; ++i) {
				const double t = (i + 0.5) / B;
				const double curve = std::pow(1.0 - t, 2.4);
				const double alpha = 26.0 * curve * intensity;
				if (alpha < 0.15) continue;
				EmitRing(0, 0, w, h, ex0 + i * step, step, col, alpha);
			}
		}

		// Perimeter glow strips for one side of the bar without a center vertical glow line.
		void EmitChannelGlow(bool leftChannel, double w, double h, double splitX, std::uint32_t col, double intensity)
		{
			const double g = std::max(0.0, GetConfig().membraneGlowPx);
			if (g <= 0.05 || intensity <= 0.005) return;
			const double ex0 = GetConfig().membraneExpandPx;
			constexpr int B = 10;
			const double step = g / B;
			for (int i = 0; i < B; ++i) {
				const double t = (i + 0.5) / B;
				const double curve = std::pow(1.0 - t, 2.4);
				const double alpha = 26.0 * curve * intensity;
				if (alpha < 0.15) continue;
				const double th = step;
				const double expand = ex0 + i * step;
				if (leftChannel) {
					const double ox = -expand - th;
					const double span = splitX - ox;
					if (span > 0.05 && g_curPool && g_curPool->used + 3 <= POOL_SIZE) {
						EmitQuad(true, ox, -expand - th, span, th, col, alpha);
						EmitQuad(true, ox, h + expand, span, th, col, alpha);
						EmitQuad(true, ox, -expand, th, h + 2.0 * expand, col, alpha);
					}
				} else {
					const double endX = w + expand + th;
					const double span = endX - splitX;
					if (span > 0.05 && g_curPool && g_curPool->used + 3 <= POOL_SIZE) {
						EmitQuad(true, splitX, -expand - th, span, th, col, alpha);
						EmitQuad(true, splitX, h + expand, span, th, col, alpha);
						EmitQuad(true, w + expand, -expand, th, h + 2.0 * expand, col, alpha);
					}
				}
			}
		}

		bool TransformToRoot(RE::GFxValue clip, double x, double y, double& outX, double& outY)
		{
			if (!IsObjOrClip(clip)) return false;
			for (int i = 0; i < 24; ++i) {
				double cx = 0, cy = 0, xs = 100.0, ys = 100.0, rot = 0.0;
				if (!GetNum(clip, "_x", cx) || !GetNum(clip, "_y", cy)) return false;
				GetNum(clip, "_xscale", xs);
				GetNum(clip, "_yscale", ys);
				GetNum(clip, "_rotation", rot);
				const double rad = rot * (3.14159265358979323846 / 180.0);
				const double cs = std::cos(rad), sn = std::sin(rad);
				const double nx = cx + (x * (xs / 100.0)) * cs - (y * (ys / 100.0)) * sn;
				const double ny = cy + (x * (xs / 100.0)) * sn + (y * (ys / 100.0)) * cs;
				x = nx;
				y = ny;
				RE::GFxValue parent;
				if (!clip.GetMember("_parent", &parent) || !IsObjOrClip(parent)) {
					outX = x;
					outY = y;
					return true;
				}
				clip = parent;
			}
			return false;
		}

		struct BarBox
		{
			double x = 0.0, y = 0.0;
			double w = 0.0, h = 0.0;
			double angleDeg = 0.0;
		};

		bool ComputeBoxFromClip(RE::GFxValue target, double& cacheW, double& cacheH, BarBox& out)
		{
			if (!IsObjOrClip(target)) return false;
			RE::GFxValue holder;
			if (!target.GetMember("_parent", &holder) || !IsObjOrClip(holder)) return false;

			double tx = 0, ty = 0, tw = 0, th = 0, txs = 100.0, tys = 100.0;
			if (!GetNum(target, "_x", tx) || !GetNum(target, "_y", ty)) return false;
			if (!GetNum(target, "_width", tw) || !GetNum(target, "_height", th)) return false;
			GetNum(target, "_xscale", txs);
			GetNum(target, "_yscale", tys);

			if (txs >= 1.0 && tw > 0.05) cacheW = tw / (txs / 100.0);
			if (tys >= 1.0 && th > 0.05) cacheH = th / (tys / 100.0);
			if (cacheW <= 1.0 || cacheH <= 0.5) return false;

			double x0, y0, x1, y1, x2, y2;
			if (!TransformToRoot(holder, tx, ty, x0, y0) ||
				!TransformToRoot(holder, tx + cacheW, ty, x1, y1) ||
				!TransformToRoot(holder, tx, ty + cacheH, x2, y2)) {
				return false;
			}
			const double vxX = x1 - x0, vxY = y1 - y0;
			const double vyX = x2 - x0, vyY = y2 - y0;
			out.x = x0;
			out.y = y0;
			out.w = std::sqrt(vxX * vxX + vxY * vxY);
			out.h = std::sqrt(vyX * vyX + vyY * vyY);
			out.angleDeg = std::atan2(vxY, vxX) * (180.0 / 3.14159265358979323846);
			return out.w > 1.0 && out.h > 0.5;
		}

		bool BoxLooksCompatible(const BarBox& cand, const BarBox& refBox)
		{
			const double wr = cand.w / refBox.w;
			const double hr = cand.h / refBox.h;
			if (wr < 0.85 || wr > 1.5 || hr < 0.7 || hr > 2.5) return false;

			const double rad = refBox.angleDeg * (3.14159265358979323846 / 180.0);
			const double cs = std::cos(rad), sn = std::sin(rad);
			const double ccx = cand.x + 0.5 * (cand.w * cs - cand.h * sn);
			const double ccy = cand.y + 0.5 * (cand.w * sn + cand.h * cs);
			const double rcx = refBox.x + 0.5 * (refBox.w * cs - refBox.h * sn);
			const double rcy = refBox.y + 0.5 * (refBox.w * sn + refBox.h * cs);
			const double dx = ccx - rcx, dy = ccy - rcy;
			const double dist = std::sqrt(dx * dx + dy * dy);
			return dist <= std::max(8.0, refBox.w * 0.15);
		}

		double EffectiveAlpha(RE::GFxValue clip)
		{
			double alpha = 1.0;
			for (int i = 0; i < 10 && IsObjOrClip(clip); ++i) {
				double a = 100.0;
				if (GetNum(clip, "_alpha", a)) alpha *= a / 100.0;
				RE::GFxValue vis;
				if (clip.GetMember("_visible", &vis) && vis.IsBool() && !vis.GetBool()) return 0.0;
				RE::GFxValue parent;
				if (!clip.GetMember("_parent", &parent) || !IsObjOrClip(parent)) break;
				clip = parent;
			}
			return alpha;
		}

		float ComputePowerCost(RE::PlayerCharacter* player, bool leftHand)
		{
			alignas(RE::BGSAttackData) std::uint8_t raw[sizeof(RE::BGSAttackData)] = {};
			auto* atk = reinterpret_cast<RE::BGSAttackData*>(raw);
			std::uint32_t flags = static_cast<std::uint32_t>(RE::AttackData::AttackFlag::kPowerAttack);
			if (leftHand) flags |= static_cast<std::uint32_t>(RE::AttackData::AttackFlag::kChargeAttack);
			*reinterpret_cast<std::uint32_t*>(&atk->data.flags) = flags;
			atk->data.damageMult = 1.0f;
			atk->data.attackChance = 1.0f;
			atk->data.staminaMult = 1.0f;
			void* avOwner = reinterpret_cast<void*>(reinterpret_cast<std::uintptr_t>(player) + 0xB8);
			return g_getAttackStamina(reinterpret_cast<RE::ActorValueOwner*>(avOwner), atk);
		}

		bool IsPlayerWeaponDrawn(RE::PlayerCharacter* player)
		{
			if (!player) return false;
			auto* state = player->AsActorState();
			if (!state) return false;
			return state->GetWeaponState() != RE::WEAPON_STATE::kSheathed;
		}

		bool CanHandDoStaminaAction(RE::PlayerCharacter* player, bool leftHand)
		{
			if (!player) return false;
			auto* f = player->GetEquippedObject(leftHand);
			if (!f) return true; // bare fist / off-hand bash
			if (f->GetFormType() == RE::FormType::Weapon) {
				auto* w = static_cast<RE::TESObjectWEAP*>(f);
				if (w->GetWeaponType() == RE::WeaponTypes::kStaff) return false;
				return true; // melee weapon, bow, crossbow
			}
			if (f->GetFormType() == RE::FormType::Armor) return true; // shield bash
			return false; // spells, etc.
		}

		bool IsTwoHandOrBowWeapon(RE::TESForm* form)
		{
			if (!form || form->GetFormType() != RE::FormType::Weapon) return false;
			auto* w = static_cast<RE::TESObjectWEAP*>(form);
			switch (w->GetWeaponType()) {
				case RE::WeaponTypes::kTwoHandSword:
				case RE::WeaponTypes::kTwoHandAxe:
				case RE::WeaponTypes::kBow:
				case RE::WeaponTypes::kCrossbow:
					return true;
				default:
					return false;
			}
		}

		bool GetCurrentAVRaw(RE::PlayerCharacter* player, std::uint32_t avIndex, float& out)
		{
			const auto avAddr = reinterpret_cast<std::uintptr_t>(player) + 0xB8;
			const auto modBase = REL::Module::get().base();
			const auto vptr = *reinterpret_cast<const std::uintptr_t*>(avAddr);
			if (vptr < modBase || vptr > modBase + 0x4000000) {
				static auto lastVptrWarn = std::chrono::steady_clock::now() - std::chrono::seconds(30);
				if (std::chrono::steady_clock::now() - lastVptrWarn >= std::chrono::seconds(10)) {
					lastVptrWarn = std::chrono::steady_clock::now();
					SKSE::log::warn("GetCurrentAVRaw sanity failed: av={:#x} vptr={:#x}", avIndex, vptr);
				}
				return false;
			}
			using GetAV_t = float(*)(void*, std::uint32_t);
			auto vtbl = reinterpret_cast<const std::uintptr_t*>(vptr);
			out = reinterpret_cast<GetAV_t>(vtbl[1])(reinterpret_cast<void*>(avAddr), avIndex);
			return std::isfinite(out);
		}

		RE::SpellItem* GetHandSpell(RE::PlayerCharacter* player, bool leftHand)
		{
			if (!player) return nullptr;
			auto* form = player->GetEquippedObject(leftHand);
			if (!form || form->GetFormType() != RE::FormType::Spell) return nullptr;
			auto* sp = skyrim_cast<RE::SpellItem*>(form);
			if (!sp || sp->GetSpellType() != RE::MagicSystem::SpellType::kSpell) return nullptr;
			return sp;
		}

		bool SpellGatedByCastingType(RE::SpellItem* sp, const Config& cfg)
		{
			if (!sp) return false;
			const auto ct = sp->GetCastingType();
			if (ct == RE::MagicSystem::CastingType::kFireAndForget) return true;
			if (ct == RE::MagicSystem::CastingType::kConcentration && cfg.magickaIncludeConc) return true;
			return false;
		}

		float SafeSpellCost(RE::SpellItem* sp, RE::PlayerCharacter* player)
		{
			if (!sp || !player) return 0.0f;
			const float c = sp->CalculateMagickaCost(player);
			return std::isfinite(c) ? std::max(0.0f, c) : 0.0f;
		}

		bool EnsurePool(RE::GFxMovieView* movie, RE::GFxValue& rootClip, PoolState& pool,
			const char* clipName, int depth, const char* varPath)
		{
			RE::GFxValue container;
			movie->GetVariable(&container, varPath);
			if (pool.built && IsObjOrClip(container)) {
				RE::GFxValue qLast;
				const std::string qLastName = "q" + std::to_string(POOL_SIZE - 1);
				if (container.GetMember(qLastName.c_str(), &qLast) && IsObjOrClip(qLast)) {
					pool.container = container;
					for (int i = 0; i < POOL_SIZE; ++i) {
						const std::string name = "q" + std::to_string(i);
						container.GetMember(name.c_str(), &pool.slots[i].clip);
					}
					return true;
				}
				pool.built = false;
			}

			RE::GFxValue newContainer;
			rootClip.CreateEmptyMovieClip(&newContainer, clipName, depth);
			if (!IsObjOrClip(newContainer)) {
				SKSE::log::warn("Failed to create membrane container {}", clipName);
				return false;
			}

			pool.container = newContainer;
			bool cxOk = true;
			for (int i = 0; i < POOL_SIZE; ++i) {
				const std::string name = "q" + std::to_string(i);
				pool.slots[i] = QuadSlot{};
				newContainer.CreateEmptyMovieClip(&pool.slots[i].clip, name.c_str(), 10 + i);
				if (IsObjOrClip(pool.slots[i].clip)) {
					FillSolidWhite(pool.slots[i].clip, 100.0, 100.0);
					cxOk = ApplyColorMultiply(pool.slots[i].clip, 0xFFFFFF) && cxOk;
					pool.slots[i].clip.SetMember("_visible", RE::GFxValue(false));
					pool.slots[i].stateValid = false;
					pool.slots[i].vis = false;
				}
			}
			pool.built = true;
			SKSE::log::info("Built fixed membrane quad pool {} ({} quads, setCxformOk={})", clipName, POOL_SIZE, cxOk);
			return true;
		}

		bool ComputeChosenBox(RE::GFxValue& barClip, PoolState& pool, bool preferOuter, BarBox& chosenBox, std::string& geomSource)
		{
			RE::GFxValue barMC, maskHolder, maskClip, maskHolderTop, topMask;
			barClip.GetMember("Bar", &barMC);
			if (IsObjOrClip(barMC)) {
				barMC.GetMember("MaskHolder", &maskHolder);
				if (IsObjOrClip(maskHolder)) maskHolder.GetMember("Mask", &maskClip);
				if (!IsObjOrClip(maskClip)) barMC.GetMember("Mask", &maskClip);
			}
			if (!IsObjOrClip(maskClip)) {
				barClip.GetMember("MaskHolder", &maskHolderTop);
				if (IsObjOrClip(maskHolderTop)) maskHolderTop.GetMember("Mask", &maskClip);
			}
			if (!IsObjOrClip(maskClip)) {
				barClip.GetMember("Mask", &topMask);
				if (IsObjOrClip(topMask)) maskClip = topMask;
			}

			BarBox refBox;
			const bool refOk = ComputeBoxFromClip(maskClip, pool.cachedMaskW, pool.cachedMaskH, refBox);

			bool geomOk = false;
			if (preferOuter) {
				double fw = 0.0, fh = 0.0;
				const char* candNames[2] = { "Frame", "FrameMount" };
				for (int ci = 0; ci < 2 && !geomOk; ++ci) {
					RE::GFxValue frameC;
					barClip.GetMember(candNames[ci], &frameC);
					BarBox cand;
					if (ComputeBoxFromClip(frameC, fw, fh, cand) && (!refOk || BoxLooksCompatible(cand, refBox))) {
						chosenBox = cand;
						geomSource = candNames[ci];
						geomOk = true;
					}
				}
			}
			if (!geomOk && refOk) {
				chosenBox = refBox;
				geomSource = "Mask";
				geomOk = true;
			}
			return geomOk;
		}

		struct SideFx
		{
			std::uint32_t color;
			double lineAlpha;
			double glowMul;
		};

		SideFx ComputeSideFx(float cost, float curVal, bool ready, double blink01, const Config& cfg, std::uint32_t colReady, std::uint32_t colLow)
		{
			SideFx fx{ ready ? colReady : colLow, 100.0, 1.0 };
			if (ready || cost <= 0.01f || cfg.nearReadyMode == 0) return fx;
			const double windowPts = static_cast<double>(cost) * cfg.nearReadyRange;
			const double deficit = static_cast<double>(cost) - static_cast<double>(curVal);
			if (deficit > windowPts || windowPts <= 0.0) return fx;

			if (cfg.nearReadyMode == 1) {
				fx.lineAlpha = 40.0 + 60.0 * blink01;
				fx.glowMul = 0.85 + 0.90 * blink01;
			} else if (cfg.nearReadyMode == 2) {
				const double t = std::clamp(1.0 - deficit / windowPts, 0.0, 1.0);
				fx.color = LerpColor(colLow, colReady, t * 0.8);
			}
			return fx;
		}

		struct FlashTrack
		{
			bool init = false;
			bool prevSideL = false, prevSideR = false, prevU = false;
			double tSideL = -10.0, tSideR = -10.0, tU = -10.0;
		};

		struct RimSpec
		{
			bool split = false;
			float costSideLeft = 0.0f, costSideRight = 0.0f;
			bool readySideLeft = false, readySideRight = false;
			float uCost = 0.0f;
			bool uReady = false;
			double xOffset = 0.0, yOffset = 0.0, widthScale = 1.0;
			int splitStyle = 1;
			std::uint32_t colorReady = 0xDCC8A0, colorLow = 0xC25B50;
		};

		void RenderRimOnBar(PoolState& pool, const BarBox& chosenBox, double alphaFactor, float curVal,
			const RimSpec& spec, Config& cfg, FlashTrack& flash, double tSec, double blink01)
		{
			g_curPool = &pool;

			const double w = std::max(1.0, chosenBox.w * spec.widthScale);
			const double h = chosenBox.h;
			const double ex = cfg.membraneExpandPx;
			const double lw = std::max(0.5, cfg.membraneLinePx);

			const double arad = chosenBox.angleDeg * (3.14159265358979323846 / 180.0);
			const double ox = spec.xOffset * std::cos(arad) - spec.yOffset * std::sin(arad);
			const double oy = spec.xOffset * std::sin(arad) + spec.yOffset * std::cos(arad);

			pool.container.SetMember("_x", RE::GFxValue(chosenBox.x + ox));
			pool.container.SetMember("_y", RE::GFxValue(chosenBox.y + oy));
			pool.container.SetMember("_rotation", RE::GFxValue(chosenBox.angleDeg));
			pool.container.SetMember("_alpha", RE::GFxValue(std::clamp(cfg.opacity * alphaFactor, 0.0, 1.0) * 100.0));
			pool.container.SetMember("_visible", RE::GFxValue(true));

			if (!flash.init) {
				flash.prevSideL = spec.readySideLeft;
				flash.prevSideR = spec.readySideRight;
				flash.prevU = spec.uReady;
				flash.init = true;
			} else {
				if (!flash.prevSideL && spec.readySideLeft) flash.tSideL = tSec;
				if (!flash.prevSideR && spec.readySideRight) flash.tSideR = tSec;
				if (!flash.prevU && spec.uReady) flash.tU = tSec;
				flash.prevSideL = spec.readySideLeft;
				flash.prevSideR = spec.readySideRight;
				flash.prevU = spec.uReady;
			}
			const double fMult = cfg.flashIntensity;
			auto flashEnv = [&](double tStart) -> double {
				if (!cfg.flashOnReady || fMult <= 0.001 || tStart < 0.0) return 0.0;
				const double p = (tSec - tStart) / 0.32;
				if (p < 0.0 || p > 1.0) return 0.0;
				return std::sin(3.14159265358979323846 * p) * fMult;
			};

			pool.used = 0;
			if (spec.split) {
				SideFx fxL = ComputeSideFx(spec.costSideLeft, curVal, spec.readySideLeft, blink01, cfg, spec.colorReady, spec.colorLow);
				SideFx fxR = ComputeSideFx(spec.costSideRight, curVal, spec.readySideRight, blink01, cfg, spec.colorReady, spec.colorLow);
				const double envL = flashEnv(flash.tSideL);
				const double envR = flashEnv(flash.tSideR);
				fxL.glowMul *= (1.0 + 2.0 * envL);
				fxR.glowMul *= (1.0 + 2.0 * envR);
				const double lwL = lw * (1.0 + 1.1 * envL);
				const double lwR = lw * (1.0 + 1.1 * envR);
				const std::uint32_t colL = LerpColor(fxL.color, 0xFFF7EC, std::min(1.0, 0.35 * envL));
				const std::uint32_t colR = LerpColor(fxR.color, 0xFFF7EC, std::min(1.0, 0.35 * envR));

				const double midX = w * 0.5;
				EmitChannelGlow(true, w, h, midX, fxL.color, fxL.glowMul * cfg.membraneIntensity);
				EmitChannelGlow(false, w, h, midX, fxR.color, fxR.glowMul * cfg.membraneIntensity);

				if (spec.splitStyle == 1) {
					// Center index marks auto-harmonized to seam blend brightened toward warm white (no extra color key).
					const double tLen = std::max(4.0, lw * 2.4);
					const double twCore = std::max(1.2, lw * 1.1);
					const double twBack = twCore + 2.0;
					const std::uint32_t tickCol = LerpColor(LerpColor(colL, colR, 0.5), 0xFFFFFF, 0.45);
					EmitQuad(true, midX - twBack * 0.5, -ex - lwL - tLen, twBack, tLen + 1.5, 0x14110E, 85.0);
					EmitQuad(true, midX - twCore * 0.5, -ex - lwL - tLen + 1.0, twCore, tLen, tickCol, 95.0);
					EmitQuad(true, midX - twBack * 0.5, h + ex + lwL - 0.5, twBack, tLen + 1.5, 0x14110E, 85.0);
					EmitQuad(true, midX - twCore * 0.5, h + ex + lwL + 0.5, twCore, tLen, tickCol, 95.0);
				}

				const double blendFactor = (spec.splitStyle == 1) ? 0.06 : 0.12;
				const int N = 12;
				const double xStart = -ex, xEnd = w + ex;
				const double segW = (xEnd - xStart) / N;
				const double mid = (xStart + xEnd) * 0.5;
				const double blendHalf = std::min(16.0, (xEnd - xStart) * blendFactor);
				for (int i = 0; i < N; ++i) {
					const double cx = xStart + (i + 0.5) * segW;
					double u = std::clamp((cx - (mid - blendHalf)) / (2.0 * blendHalf), 0.0, 1.0);
					u = u * u * (3.0 - 2.0 * u);
					const std::uint32_t segCol = LerpColor(colL, colR, u);
					const double segAlpha = fxL.lineAlpha + (fxR.lineAlpha - fxL.lineAlpha) * u;
					const double segLw = lwL + (lwR - lwL) * u;
					const double sx = xStart + i * segW;
					EmitQuad(true, sx, -ex - segLw, segW + 0.05, segLw, segCol, segAlpha);
					EmitQuad(true, sx, h + ex, segW + 0.05, segLw, segCol, segAlpha);
				}
				EmitQuad(true, -ex - lwL, -ex, lwL, h + 2.0 * ex, colL, fxL.lineAlpha);
				EmitQuad(true, w + ex, -ex, lwR, h + 2.0 * ex, colR, fxR.lineAlpha);
			} else {
				SideFx fxU = ComputeSideFx(spec.uCost, curVal, spec.uReady, blink01, cfg, spec.colorReady, spec.colorLow);
				const double envU = flashEnv(flash.tU);
				fxU.glowMul *= (1.0 + 2.0 * envU);
				const double lwEff = lw * (1.0 + 1.1 * envU);
				const std::uint32_t uLineCol = LerpColor(fxU.color, 0xFFF7EC, std::min(1.0, 0.35 * envU));
				EmitGlowBands(w, h, fxU.color, cfg.membraneIntensity * fxU.glowMul);
				EmitRing(0, 0, w, h, ex, lwEff, uLineCol, fxU.lineAlpha);
			}

			HideUnusedSlots(pool.used);
			g_curPool = nullptr;
		}

		void EarlyOutLog(const char* reason)
		{
			static auto lastLog = std::chrono::steady_clock::now() - std::chrono::seconds(30);
			const auto now = std::chrono::steady_clock::now();
			if (now - lastLog >= std::chrono::seconds(10)) {
				lastLog = now;
				SKSE::log::warn("Tick early-out: {}", reason);
			}
		}

		void HideContainerIn(RE::GFxMovieView* movie, const char* varPath)
		{
			if (!movie) return;
			RE::GFxValue container;
			if (movie->GetVariable(&container, varPath) && IsObjOrClip(container)) {
				container.SetMember("_visible", RE::GFxValue(false));
			}
		}

		void HideAllContainersIn(RE::GFxMovieView* movie)
		{
			HideContainerIn(movie, STAM_VAR_PATH);
			HideContainerIn(movie, MAG_VAR_PATH);
		}

		RE::GFxValue GetClipByPath(RE::GFxMovieView* movie, const std::string& path)
		{
			if (movie && !path.empty()) {
				RE::GFxValue clip;
				if (movie->GetVariable(&clip, path.c_str()) && IsObjOrClip(clip)) return clip;
				clip.SetUndefined();
				if (path.rfind("_root.", 0) != 0) {
					const std::string full = "_root." + path;
					if (movie->GetVariable(&clip, full.c_str()) && IsObjOrClip(clip)) return clip;
				}
			}
			return RE::GFxValue();
		}

		RE::GFxValue FindPlayerWidget(RE::GFxMovieView* movie, const std::string& menuName)
		{
			RE::GFxValue pw;
			const std::string autoPwPath = "_root." + menuName + ".playerWidget";
			movie->GetVariable(&pw, autoPwPath.c_str());
			if (!IsObjOrClip(pw)) movie->GetVariable(&pw, "_root.TrueHUD.playerWidget");
			if (!IsObjOrClip(pw)) {
				const std::string rootPath = "_root." + menuName;
				RE::GFxValue thClip;
				movie->GetVariable(&thClip, rootPath.c_str());
				if (IsObjOrClip(thClip)) thClip.GetMember("playerWidget", &pw);
			}
			return pw;
		}

		std::string LowerCopy(std::string s)
		{
			for (char& c : s) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
			return s;
		}

		RE::GFxValue ResolveMagickaBarClip(RE::GFxMovieView* movie, const std::string& menuName,
			const std::string& stamCustomPath, const std::string& magCustomPath)
		{
			if (!magCustomPath.empty()) {
				return GetClipByPath(movie, magCustomPath);
			}

			// 1. Derive from bound stamina path (handles custom TrueHUD hierarchy like TrueHUD_MainVisibilityWidgets).
			if (!stamCustomPath.empty()) {
				const std::string low = LowerCopy(stamCustomPath);
				const size_t pos = low.rfind("stamina");
				if (pos != std::string::npos) {
					const std::string prefix = stamCustomPath.substr(0, pos);
					const std::string suffix = stamCustomPath.substr(pos + 7);
					RE::GFxValue c1 = GetClipByPath(movie, prefix + "Magicka" + suffix);
					if (IsObjOrClip(c1)) return c1;
					RE::GFxValue c2 = GetClipByPath(movie, prefix + "Mana" + suffix);
					if (IsObjOrClip(c2)) return c2;
				}
			}

			// 2. Standard playerWidget.Magicka / Mana member.
			RE::GFxValue pw = FindPlayerWidget(movie, menuName);
			if (IsObjOrClip(pw)) {
				RE::GFxValue c1, c2;
				if (pw.GetMember("Magicka", &c1) && IsObjOrClip(c1)) return c1;
				if (pw.GetMember("Mana", &c2) && IsObjOrClip(c2)) return c2;
			}
			return RE::GFxValue();
		}

		bool IsPathIdentChar(char c)
		{
			return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '$';
		}

		void ProbeHudBars()
		{
			std::vector<BarCandidateInfo> found;
			auto* ui = RE::UI::GetSingleton();
			if (ui) {
				auto [curMenu, curPath] = GetTargetStringsCopy();
				const std::string menuArr[3] = { curMenu, "TrueHUD", "HUDMenu" };
				std::vector<std::string> menus;
				for (const auto& s : menuArr) {
					if (s.empty()) continue;
					bool dup = false;
					for (const auto& e : menus) if (e == s) dup = true;
					if (!dup) menus.push_back(s);
				}

				struct BfsNode
				{
					RE::GFxValue clip;
					std::string path;
					int depth;
				};

				for (const auto& menuName : menus) {
					auto movieHandle = ui->GetMovieView(menuName);
					if (!movieHandle) continue;
					auto* movie = &*movieHandle;
					RE::GFxValue rootClip;
					if (!movie->GetVariable(&rootClip, "_root") || !IsObjOrClip(rootClip) || rootClip.IsArray()) continue;

					std::vector<BfsNode> q;
					q.reserve(256);
					q.push_back({ rootClip, "_root", 0 });
					size_t head = 0;
					int visited = 0;
					while (head < q.size() && visited < 1500) {
						BfsNode cur = q[head++];
						++visited;
						if (cur.depth >= 6 || cur.clip.IsArray()) continue;

						cur.clip.VisitMembers([&](const char* name, const RE::GFxValue& val) {
							if (!name || q.size() > 3000) return;
							const std::string nameStr(name);
							if (nameStr.empty() || nameStr.size() > 100 || nameStr.rfind("PASH_", 0) == 0) return;
							for (char ch : nameStr) if (!IsPathIdentChar(ch)) return;
							if (!IsObjOrClip(val) || val.IsArray()) return;

							const std::string childPath = cur.path + "." + nameStr;
							q.push_back({ val, childPath, cur.depth + 1 });

							const std::string lower = LowerCopy(nameStr);
							if (lower.find("stam") == std::string::npos &&
								lower.find("magicka") == std::string::npos &&
								lower.find("mana") == std::string::npos) return;

							for (const auto& f : found) if (f.menuName == menuName && f.path == childPath) return;
							double w = 0.0, h = 0.0;
							GetNum(val, "_width", w);
							GetNum(val, "_height", h);
							const bool visible = EffectiveAlpha(val) > 0.02;
							found.push_back({ menuName, childPath, w, h, visible });
						});
					}
				}
			}

			std::stable_sort(found.begin(), found.end(), [](const BarCandidateInfo& a, const BarCandidateInfo& b) {
				if (a.visible != b.visible) return a.visible > b.visible;
				return (a.w * a.h) > (b.w * b.h);
			});
			if (found.size() > 16) found.resize(16);

			SKSE::log::info("Bar probe finished: {} candidate(s) returned", found.size());
			for (const auto& f : found) {
				SKSE::log::info("  candidate [{}] {} (w={:.1f}, h={:.1f}, visible={})", f.menuName, f.path, f.w, f.h, f.visible);
			}

			std::lock_guard<std::mutex> lk(g_barIoMutex);
			g_barProbeResults = std::move(found);
		}

		void Tick()
		{
			auto& cfg = GetConfig();
			static auto lastCfgCheck = std::chrono::steady_clock::now();
			static bool s_wasEnabled = true;
			static std::string s_activeMenuName;
			static FlashTrack s_stamFlash, s_magFlash;
			const auto now = std::chrono::steady_clock::now();
			const auto nowMs = std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()).count();

			if (g_barProbeReq.exchange(false)) {
				ProbeHudBars();
				g_barProbeBusy.store(false);
			}

			std::string bindMenu, bindPath;
			bool bindMag = false;
			{
				std::lock_guard<std::mutex> lk(g_barIoMutex);
				if (g_barBindPending) {
					g_barBindPending = false;
					bindMenu = std::move(g_barBindMenu);
					bindPath = std::move(g_barBindPath);
					bindMag = g_barBindMagicka;
				}
			}
			if (!bindMenu.empty()) {
				{
					std::lock_guard<std::mutex> lk(g_targetStrMutex);
					cfg.hudMenuName = bindMenu;
					if (bindMag) cfg.magickaBarClipPath = bindPath;
					else cfg.barClipPath = bindPath;
				}
				g_menuSavePending.store(false);
				SaveConfig(cfg, g_cfgPath);
				lastCfgCheck = now;
				SKSE::log::info("Bar target bound via menu (magicka={}): menu={} path={}", bindMag, bindMenu, bindPath);
			}

			if (g_magickaClearPathPending.exchange(false)) {
				{
					std::lock_guard<std::mutex> lk(g_targetStrMutex);
					cfg.magickaBarClipPath.clear();
				}
				g_menuSavePending.store(false);
				SaveConfig(cfg, g_cfgPath);
				lastCfgCheck = now;
				SKSE::log::info("Magicka bar path reset to auto");
			}

			if (g_langChangePending.load()) {
				std::string code;
				{
					std::lock_guard<std::mutex> lk(g_langMutex);
					if (g_langChangePending.exchange(false)) code = g_langPendingCode;
				}
				if (!code.empty()) {
					{
						std::lock_guard<std::mutex> lk(g_targetStrMutex);
						cfg.language = code;
					}
					I18n::Init(code);
					g_menuSavePending.store(false);
					SaveConfig(cfg, g_cfgPath);
					lastCfgCheck = now;
					SKSE::log::info("Menu language set to {}", code);
				}
			}

			if (g_menuReloadIniPending.exchange(false)) {
				g_menuSavePending.store(false);
				LoadConfig(cfg, g_cfgPath);
				I18n::Init(GetLanguageCopy());
				lastCfgCheck = now;
				SKSE::log::info("Config reloaded from INI via menu");
			}
			if (g_menuResetPending.exchange(false)) {
				g_menuSavePending.store(false);
				const auto keepWt = cfg.lastWriteTime;
				cfg = Config{};
				cfg.lastWriteTime = keepWt;
				SaveConfig(cfg, g_cfgPath);
				lastCfgCheck = now;
				SKSE::log::info("Config reset to defaults via menu");
			}

			if (g_menuSavePending.load()) {
				if (nowMs - g_menuSaveAtMs.load() >= 400) {
					g_menuSavePending.store(false);
					SaveConfig(cfg, g_cfgPath);
					lastCfgCheck = now;
					SKSE::log::info("Config saved from SKSE menu");
				}
			}

			if (!g_menuSavePending.load() && now - lastCfgCheck >= std::chrono::milliseconds(1000)) {
				lastCfgCheck = now;
				std::error_code ec;
				auto wt = std::filesystem::last_write_time(g_cfgPath, ec);
				if (!ec && wt != cfg.lastWriteTime) {
					LoadConfig(cfg, g_cfgPath);
					I18n::Init(GetLanguageCopy());
					SKSE::log::info("Config hot-reloaded");
				}
			}

			auto [menuName, barPath] = GetTargetStringsCopy();
			if (!cfg.enabled || !g_getAttackStamina) {
				if (!cfg.enabled && s_wasEnabled) {
					s_wasEnabled = false;
					if (auto* ui = RE::UI::GetSingleton()) {
						if (auto mh = ui->GetMovieView(menuName)) HideAllContainersIn(&*mh);
						if (!s_activeMenuName.empty() && s_activeMenuName != menuName) {
							if (auto mh2 = ui->GetMovieView(s_activeMenuName)) HideAllContainersIn(&*mh2);
						}
					}
				}
				return;
			}
			s_wasEnabled = true;

			auto* player = RE::PlayerCharacter::GetSingleton();
			if (!player) return;
			auto* ui = RE::UI::GetSingleton();
			if (!ui) return;

			auto movieHandle = ui->GetMovieView(menuName);
			if (!movieHandle) { EarlyOutLog("HUD movie not found"); return; }
			auto* movie = &*movieHandle;

			if (s_activeMenuName != menuName) {
				if (!s_activeMenuName.empty()) {
					if (auto oldMovieHandle = ui->GetMovieView(s_activeMenuName)) HideAllContainersIn(&*oldMovieHandle);
				}
				s_activeMenuName = menuName;
			}

			if (!ui->IsMenuOpen(menuName)) {
				HideAllContainersIn(movie);
				return;
			}

			RE::GFxValue rootClip;
			if (!movie->GetVariable(&rootClip, "_root") || !IsObjOrClip(rootClip)) {
				HideAllContainersIn(movie);
				return;
			}

			const double tSec = std::chrono::duration<double>(now.time_since_epoch()).count();
			const double blink01 = 0.5 + 0.5 * std::sin(2.0 * 3.14159265358979323846 * 3.2 * tSec);

			// ---- Stamina membrane (PASH_Membrane) ----
			{
				const bool rCanPower = CanHandDoStaminaAction(player, false);
				const bool lCanPower = CanHandDoStaminaAction(player, true);
				const bool stamDraw = cfg.staminaEnabled && (!cfg.staminaOnlyWhenDrawn || IsPlayerWeaponDrawn(player)) &&
					(lCanPower || rCanPower);
				float curStamina = 0.0f;
				RE::GFxValue barClip;
				double alphaFactor = 0.0;
				bool stamBarOk = false;

				if (stamDraw) {
					if (!barPath.empty()) {
						barClip = GetClipByPath(movie, barPath);
						stamBarOk = IsObjOrClip(barClip);
						if (!stamBarOk) EarlyOutLog("custom BarClipPath not found");
					} else {
						RE::GFxValue pw = FindPlayerWidget(movie, menuName);
						if (!IsObjOrClip(pw)) {
							EarlyOutLog("playerWidget not found");
						} else {
							pw.GetMember("Stamina", &barClip);
							stamBarOk = IsObjOrClip(barClip);
							if (!stamBarOk) EarlyOutLog("Stamina bar not found");
						}
					}
					alphaFactor = stamBarOk ? EffectiveAlpha(barClip) : 0.0;
				}

				if (!stamDraw || !stamBarOk || alphaFactor < 0.02 || !GetCurrentAVRaw(player, 0x1A, curStamina)) {
					HideContainerIn(movie, STAM_VAR_PATH);
				} else {
					if (!g_poolStamina) g_poolStamina = new PoolState();
					BarBox chosenBox;
					std::string geomSource = "Mask";
					if (!EnsurePool(movie, rootClip, *g_poolStamina, STAM_CLIP_NAME, 999, STAM_VAR_PATH)) {
						HideContainerIn(movie, STAM_VAR_PATH);
					} else if (!ComputeChosenBox(barClip, *g_poolStamina, cfg.preferOuterFrame, chosenBox, geomSource)) {
						HideContainerIn(movie, STAM_VAR_PATH);
						EarlyOutLog("stamina bar frame geometry unavailable");
					} else {
						static std::string s_lastGeomLog;
						const std::string geomSig = geomSource + (cfg.preferOuterFrame ? "|p1" : "|p0");
						if (geomSig != s_lastGeomLog) {
							s_lastGeomLog = geomSig;
							SKSE::log::info("Stamina bar frame source={} w={:.2f} h={:.2f} angle={:.2f}",
								geomSource, chosenBox.w, chosenBox.h, chosenBox.angleDeg);
						}

						const float costRHand = rCanPower ? ComputePowerCost(player, false) : 0.0f; // mouse LMB power attack
						const float costLHand = lCanPower ? ComputePowerCost(player, true) : 0.0f;  // mouse RMB power attack when dual-wielding

						bool hasLeftMelee = false;
						auto* leftForm = player->GetEquippedObject(true);
						if (!IsTwoHandOrBowWeapon(player->GetEquippedObject(false)) &&
							!IsTwoHandOrBowWeapon(leftForm) &&
							leftForm && leftForm->GetFormType() == RE::FormType::Weapon) {
							hasLeftMelee = static_cast<RE::TESObjectWEAP*>(leftForm)->IsMelee();
						}

						const bool readyRHand = (costRHand <= 0.0f) || (curStamina >= costRHand);
						const bool readyLHand = (costLHand <= 0.0f) || (curStamina >= costLHand);

						const bool reverseSplit = (cfg.dualWieldMode == 3);
						const bool split = hasLeftMelee && lCanPower && rCanPower && (cfg.dualWieldMode == 0 || reverseSplit);

						RimSpec spec;
						spec.split = split;
						spec.splitStyle = cfg.splitStyle;
						spec.xOffset = cfg.xOffsetPx;
						spec.yOffset = cfg.yOffsetPx;
						spec.widthScale = cfg.widthScale;
						spec.colorReady = cfg.colorReady;
						spec.colorLow = cfg.colorLow;
						spec.costSideLeft = reverseSplit ? costLHand : costRHand;
						spec.costSideRight = reverseSplit ? costRHand : costLHand;
						spec.readySideLeft = reverseSplit ? readyLHand : readyRHand;
						spec.readySideRight = reverseSplit ? readyRHand : readyLHand;

						spec.uCost = rCanPower ? costRHand : costLHand;
						spec.uReady = (spec.uCost <= 0.0f) || (curStamina >= spec.uCost);
						if (lCanPower && rCanPower && cfg.dualWieldMode == 2) {
							spec.uCost = std::max(costRHand, costLHand);
							spec.uReady = (spec.uCost <= 0.0f) || (curStamina >= spec.uCost);
						}
						RenderRimOnBar(*g_poolStamina, chosenBox, alphaFactor, curStamina, spec, cfg, s_stamFlash, tSec, blink01);
					}
				}
			}

			// ---- Magicka membrane (PASH_MembraneM, independent container/pool) ----
			{
				if (!cfg.magickaEnabled || (cfg.magickaOnlyWhenDrawn && !IsPlayerWeaponDrawn(player))) {
					HideContainerIn(movie, MAG_VAR_PATH);
					return;
				}

				std::string magCustomPath;
				{
					std::lock_guard<std::mutex> lk(g_targetStrMutex);
					magCustomPath = cfg.magickaBarClipPath;
				}
				RE::GFxValue magClip = ResolveMagickaBarClip(movie, menuName, barPath, magCustomPath);
				const double magAlphaFactor = IsObjOrClip(magClip) ? EffectiveAlpha(magClip) : 0.0;
				float curMag = 0.0f;
				if (!IsObjOrClip(magClip) || magAlphaFactor < 0.02 || !GetCurrentAVRaw(player, 0x19, curMag)) {
					HideContainerIn(movie, MAG_VAR_PATH);
					if (!IsObjOrClip(magClip)) EarlyOutLog("Magicka bar not found");
					return;
				}

				auto* spL = GetHandSpell(player, true);
				auto* spR = GetHandSpell(player, false);
				const bool okL = SpellGatedByCastingType(spL, cfg);
				const bool okR = SpellGatedByCastingType(spR, cfg);
				if (!okL && !okR) {
					// No discrete cast threshold (unarmed spell slots / concentration-only default): stay completely hidden.
					HideContainerIn(movie, MAG_VAR_PATH);
					return;
				}

				RimSpec spec;
				spec.splitStyle = cfg.splitStyle;
				spec.colorReady = cfg.magickaColorReady;
				spec.colorLow = cfg.magickaColorLow;
				spec.xOffset = cfg.magickaXOffsetPx;
				spec.yOffset = cfg.magickaYOffsetPx;
				spec.widthScale = cfg.magickaWidthScale;

				if (okL && okR && spL->GetFormID() == spR->GetFormID() &&
					cfg.magickaDualCastCost && !spL->GetNoDualCastModifications()) {
					const float baseC = SafeSpellCost(spL, player);
					spec.split = false;
					spec.uCost = RE::MagicFormulas::CalcDualCastCost(baseC);
				} else if (okL && okR) {
					const float cL = SafeSpellCost(spL, player);
					const float cR = SafeSpellCost(spR, player);
					spec.uCost = std::max(cL, cR);
					if (cfg.magickaSplit && std::abs(cL - cR) > 0.5f) {
						spec.split = true;
						spec.costSideLeft = cL;
						spec.costSideRight = cR;
						spec.readySideLeft = (cL <= 0.0f) || (curMag >= cL);
						spec.readySideRight = (cR <= 0.0f) || (curMag >= cR);
					}
				} else if (okL) {
					spec.split = false;
					spec.uCost = SafeSpellCost(spL, player);
				} else {
					spec.split = false;
					spec.uCost = SafeSpellCost(spR, player);
				}

				if (!spec.split) {
					spec.uReady = (spec.uCost <= 0.0f) || (curMag >= spec.uCost);
					spec.readySideLeft = spec.uReady;
					spec.readySideRight = spec.uReady;
					spec.costSideLeft = spec.uCost;
					spec.costSideRight = spec.uCost;
				}

				if (!g_poolMagicka) g_poolMagicka = new PoolState();
				if (!EnsurePool(movie, rootClip, *g_poolMagicka, MAG_CLIP_NAME, 998, MAG_VAR_PATH)) return;

				BarBox magBox;
				std::string magGeomSource = "Mask";
				if (!ComputeChosenBox(magClip, *g_poolMagicka, cfg.preferOuterFrame, magBox, magGeomSource)) {
					HideContainerIn(movie, MAG_VAR_PATH);
					EarlyOutLog("magicka bar frame geometry unavailable");
					return;
				}
				RenderRimOnBar(*g_poolMagicka, magBox, magAlphaFactor, curMag, spec, cfg, s_magFlash, tSec, blink01);
			}
		}
	}

	Config& GetConfig()
	{
		return g_cfg;
	}

	void SetConfigPath(const std::filesystem::path& a_path)
	{
		g_cfgPath = a_path;
	}

	void RequestConfigSave()
	{
		const auto nowMs = std::chrono::duration_cast<std::chrono::milliseconds>(
			std::chrono::steady_clock::now().time_since_epoch()).count();
		g_menuSaveAtMs.store(nowMs);
		g_menuSavePending.store(true);
	}

	void RequestConfigReloadFromIni()
	{
		g_menuReloadIniPending.store(true);
	}

	void RequestConfigResetDefaults()
	{
		g_menuResetPending.store(true);
	}

	void RequestBarProbe()
	{
		g_barProbeBusy.store(true);
		g_barProbeReq.store(true);
	}

	bool IsBarProbeBusy()
	{
		return g_barProbeBusy.load();
	}

	std::vector<BarCandidateInfo> GetBarProbeResults()
	{
		std::lock_guard<std::mutex> lk(g_barIoMutex);
		return g_barProbeResults;
	}

	void RequestBarBind(const std::string& menuName, const std::string& path, bool isMagicka)
	{
		if (menuName.empty() || path.empty()) return;
		std::lock_guard<std::mutex> lk(g_barIoMutex);
		g_barBindMenu = menuName;
		g_barBindPath = path;
		g_barBindMagicka = isMagicka;
		g_barBindPending = true;
	}

	void RequestClearMagickaBarPath()
	{
		g_magickaClearPathPending.store(true);
	}

	std::string GetMagickaBarPathCopy()
	{
		std::lock_guard<std::mutex> lk(g_targetStrMutex);
		return g_cfg.magickaBarClipPath;
	}

	std::pair<std::string, std::string> GetTargetStringsCopy()
	{
		std::lock_guard<std::mutex> lk(g_targetStrMutex);
		return { g_cfg.hudMenuName, g_cfg.barClipPath };
	}

	std::string GetLanguageCopy()
	{
		std::lock_guard<std::mutex> lk(g_targetStrMutex);
		return g_cfg.language;
	}

	void RequestSetLanguage(const std::string& code)
	{
		if (code.empty()) return;
		{
			std::lock_guard<std::mutex> lk(g_langMutex);
			g_langPendingCode = code;
		}
		g_langChangePending.store(true);
	}

	void InstallAfterDataLoaded()
	{
		if (g_started.exchange(true)) return;

		InstallMenu();

		LoadConfig(g_cfg, g_cfgPath);
		I18n::Init(GetLanguageCopy());
		SKSE::log::info("Config loaded from {}", g_cfgPath.string());

		const auto addr = REL::ID(0x673D).address();
		const auto iddbOffset = REL::ID(0x673D).offset();
		SKSE::log::info("REL::ID(0x673D) offset=0x{:X} address=0x{:X}", iddbOffset, addr);
		if (!addr || iddbOffset == 0) {
			SKSE::log::critical("Failed to resolve GetAttackStamina (REL::ID 0x673D); membrane disabled");
			return;
		}
		g_getAttackStamina = reinterpret_cast<GetAttackStaminaFn*>(addr);

		std::thread([] {
			auto lastTick = std::chrono::steady_clock::now() - std::chrono::milliseconds(200);
			while (true) {
				std::this_thread::sleep_for(std::chrono::milliseconds(20));
				const auto now = std::chrono::steady_clock::now();
				const auto interval = std::max(16, g_cfg.updateIntervalMs);
				if (now - lastTick < std::chrono::milliseconds(interval)) continue;
				lastTick = now;
				if (auto* tasks = SKSE::GetTaskInterface()) {
					tasks->AddTask([] { Tick(); });
				}
			}
		}).detach();

		SKSE::log::info("ResourceMembrane pooled membrane worker started ({}ms interval)", g_cfg.updateIntervalMs);
	}
}

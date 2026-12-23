#include "Main.h"
#include "I18n.h"
#include "Version.h"

namespace PASH
{
	namespace
	{
		using RenderFn = void(__stdcall*)();
		using AddSectionItemFn = void(__cdecl*)(const char*, RenderFn);
		using IgCheckboxFn = bool(__cdecl*)(const char*, bool*);
		using IgTextFn = void(__cdecl*)(const char*, ...);
		using IgTextDisabledFn = void(__cdecl*)(const char*, ...);
		using IgSeparatorFn = void(__cdecl*)(float);
		using IgSliderFloatFn = bool(__cdecl*)(const char*, float*, float, float, const char*, int);
		using IgComboStrFn = bool(__cdecl*)(const char*, int*, const char* const*, int, int);
		using IgPushItemWidthFn = void(__cdecl*)(float);
		using IgPopItemWidthFn = void(__cdecl*)();
		using IgColorEdit3Fn = bool(__cdecl*)(const char*, float*, int);
		using IgSmallButtonFn = bool(__cdecl*)(const char*);
		using IgBeginTabBarFn = bool(__cdecl*)(const char*, int);
		using IgEndTabBarFn = void(__cdecl*)();
		using IgBeginTabItemFn = bool(__cdecl*)(const char*, bool*, int);
		using IgEndTabItemFn = void(__cdecl*)();

		struct Api
		{
			IgCheckboxFn Checkbox{ nullptr };
			IgTextFn Text{ nullptr };
			IgTextDisabledFn TextDisabled{ nullptr };
			IgSeparatorFn Separator{ nullptr };
			IgSliderFloatFn SliderFloat{ nullptr };
			IgComboStrFn ComboStr{ nullptr };
			IgPushItemWidthFn PushItemWidth{ nullptr };
			IgPopItemWidthFn PopItemWidth{ nullptr };
			IgColorEdit3Fn ColorEdit3{ nullptr };
			IgSmallButtonFn SmallButton{ nullptr };
			IgBeginTabBarFn BeginTabBar{ nullptr };
			IgEndTabBarFn EndTabBar{ nullptr };
			IgBeginTabItemFn BeginTabItem{ nullptr };
			IgEndTabItemFn EndTabItem{ nullptr };
		};

		Api g_api{};
		AddSectionItemFn g_addSectionItem{ nullptr };
		std::atomic_bool g_menuRegistered{ false };
		bool g_forceCustomStam = false, g_forceCustomMag = false;

		std::string WithId(const char* label, const char* id)
		{
			std::string s(label ? label : "");
			s += id;
			return s;
		}

		void MarkChanged()
		{
			RequestConfigSave();
		}

		void Txt(const char* s)
		{
			if (g_api.Text) g_api.Text("%s", s);
		}

		void TxtDim(const char* s)
		{
			if (g_api.TextDisabled) g_api.TextDisabled("%s", s);
		}

		void Sep()
		{
			if (g_api.Separator) g_api.Separator(0.0f);
		}

		void BeginWidth(float w)
		{
			if (g_api.PushItemWidth) g_api.PushItemWidth(w);
		}

		void EndWidth()
		{
			if (g_api.PopItemWidth) g_api.PopItemWidth();
		}

		void Check(const char* label, bool& v)
		{
			if (!g_api.Checkbox) return;
			bool b = v;
			if (g_api.Checkbox(label, &b) && b != v) {
				v = b;
				MarkChanged();
			}
		}

		void Slider(const char* label, double& v, double lo, double hi, const char* fmt)
		{
			if (!g_api.SliderFloat) return;
			float f = static_cast<float>(v);
			if (g_api.SliderFloat(label, &f, static_cast<float>(lo), static_cast<float>(hi), fmt, 0)) {
				const double nv = std::clamp(static_cast<double>(f), lo, hi);
				if (std::abs(nv - v) > 1e-6) {
					v = nv;
					MarkChanged();
				}
			}
		}

		void ColorEdit(const char* label, std::uint32_t& rgb)
		{
			if (!g_api.ColorEdit3) return;
			float c[3] = {
				static_cast<float>((rgb >> 16) & 0xFFu) / 255.0f,
				static_cast<float>((rgb >> 8) & 0xFFu) / 255.0f,
				static_cast<float>(rgb & 0xFFu) / 255.0f
			};
			if (g_api.ColorEdit3(label, c, 0)) {
				auto toByte = [](float x) {
					return static_cast<std::uint32_t>(std::lround(std::clamp(x, 0.0f, 1.0f) * 255.0f));
				};
				const std::uint32_t nv = (toByte(c[0]) << 16) | (toByte(c[1]) << 8) | toByte(c[2]);
				if (nv != rgb) {
					rgb = nv;
					MarkChanged();
				}
			}
		}

		void PresetCombo(Config& cfg, const I18n::Strings& t, std::uint32_t& colReady, std::uint32_t& colLow,
			const char* idSuffix, const char* crId, const char* clId, bool& forceCustom)
		{
			struct Preset { std::uint32_t ready, low; };
			static const Preset presets[] = {
				{ 0xDCC8A0, 0xC25B50 }, // 1 champagne sand / terracotta
				{ 0xD8E190, 0xB8453C }, // 2 bright sage gold / crimson brick
				{ 0xCFE2E0, 0xC47A68 }, // 3 mist cyan / dusty rose
				{ 0xE2B86B, 0xB8453C }, // 4 warm amber / dark scarlet
				{ 0xDCE2E8, 0xA84A56 }, // 5 frost silver / wine red
				{ 0x7FC8B8, 0xC86B42 }, // 6 jade emerald / rust orange
				{ 0x8FC1E3, 0xD96C5F }, // 7 sky azure / coral red
				{ 0xA9D6E5, 0xE07A45 }, // 8 glacier blue / lava orange
				{ 0xC9C2E3, 0xB85C78 }, // 9 lilac silver / dusky plum
				{ 0xF0E6D2, 0xC0392B }, // 10 ivory cream / garnet
				{ 0xB8E0C8, 0xB53B54 }, // 11 mint jade / cherry wine
				{ 0xD8F25B, 0xE03B2E }, // 12 lime highlight / vivid red
			};
			constexpr int N = static_cast<int>(sizeof(presets) / sizeof(presets[0]));
			const char* names[N] = {
				t.preset1, t.preset2, t.preset3, t.preset4, t.preset5, t.preset6,
				t.preset7, t.preset8, t.preset9, t.preset10, t.preset11, t.preset12
			};
			const char* items[N + 1]{};
			int match = N;
			for (int i = 0; i < N; ++i) {
				items[i] = names[i];
				if (colReady == presets[i].ready && colLow == presets[i].low) match = i;
			}
			items[N] = t.presetCustom;

			bool stillMatch = false;
			for (int i = 0; i < N; ++i) {
				if (colReady == presets[i].ready && colLow == presets[i].low) { stillMatch = true; break; }
			}
			int idx = (forceCustom || !stillMatch) ? N : match;
			BeginWidth(360.0f);
			const bool changed = g_api.ComboStr ? g_api.ComboStr(WithId(t.presetLabel, idSuffix).c_str(), &idx, items, N + 1, 13) : false;
			EndWidth();
			if (changed && idx >= 0 && idx <= N) {
				if (idx == N) {
					forceCustom = true; // show pickers immediately while keeping current colors as starting point
				} else {
					forceCustom = false;
					if (colReady != presets[idx].ready || colLow != presets[idx].low) {
						colReady = presets[idx].ready;
						colLow = presets[idx].low;
						MarkChanged();
					}
				}
			}

			if (forceCustom || !stillMatch) {
				ColorEdit(WithId(t.colorReady, crId).c_str(), colReady);
				ColorEdit(WithId(t.colorLow, clId).c_str(), colLow);
			}
		}

		void RenderStaminaTab(Config& cfg, const I18n::Strings& t)
		{
			Check(WithId(t.staminaEnabled, "##sen").c_str(), cfg.staminaEnabled);
			if (!cfg.staminaEnabled) return;
			Check(WithId(t.staminaOnlyDrawn, "##sod").c_str(), cfg.staminaOnlyWhenDrawn);

			{
				static const int dwVals[] = { 3, 0, 2 };
				const char* dwItems[3] = { t.dualOptHandmap, t.dualOptKeymap, t.dualOptMax };
				int curIdx = 0;
				for (int i = 0; i < 3; ++i) if (dwVals[i] == cfg.dualWieldMode) curIdx = i;
				int selIdx = curIdx;
				BeginWidth(460.0f);
				const bool dwChanged = g_api.ComboStr ? g_api.ComboStr(WithId(t.dualModeLabel, "##dualmode").c_str(), &selIdx, dwItems, 3, 3) : false;
				EndWidth();
				if (dwChanged && selIdx >= 0 && selIdx < 3 && selIdx != curIdx) {
					cfg.dualWieldMode = dwVals[selIdx];
					MarkChanged();
				}
			}
			TxtDim(t.dualHint1);
			if (cfg.dualWieldMode == 0 || cfg.dualWieldMode == 3) {
				static const int ssVals[2] = { 1, 2 };
				const char* ssItems[2] = { t.splitOptTick, t.splitOptSmooth };
				const int curSs = (cfg.splitStyle == 2) ? 1 : 0;
				int selSs = curSs;
				BeginWidth(450.0f);
				const bool ssCh = g_api.ComboStr && g_api.ComboStr(WithId(t.splitStyleLabel, "##splitstyle").c_str(), &selSs, ssItems, 2, 2);
				EndWidth();
				if (ssCh && selSs >= 0 && selSs < 2 && selSs != curSs) {
					cfg.splitStyle = ssVals[selSs];
					MarkChanged();
				}
			}

			Sep();
			PresetCombo(cfg, t, cfg.colorReady, cfg.colorLow, "##presetS", "##crS", "##clS", g_forceCustomStam);

			{
				const char* items[3] = { t.nrOptOff, t.nrOptBlink, t.nrOptGrad };
				if (g_api.ComboStr) {
					int idx = std::clamp(cfg.nearReadyMode, 0, 2);
					BeginWidth(430.0f);
					const bool ch = g_api.ComboStr(WithId(t.nearReadyLabel, "##nrm").c_str(), &idx, items, 3, 3);
					EndWidth();
					if (ch && idx != cfg.nearReadyMode) {
						cfg.nearReadyMode = idx;
						MarkChanged();
					}
				}
				if (cfg.nearReadyMode != 0) {
					BeginWidth(220.0f);
					Slider(WithId(t.nearRange, "##nrr").c_str(), cfg.nearReadyRange, 0.05, 0.60, "%.2f");
					EndWidth();
				}
			}
			Check(WithId(t.flashReady, "##for").c_str(), cfg.flashOnReady);
			if (cfg.flashOnReady) {
				BeginWidth(220.0f);
				Slider(WithId(t.flashIntensity, "##fi").c_str(), cfg.flashIntensity, 0.0, 3.0, "%.2f");
				EndWidth();
			}

			Sep();
			BeginWidth(220.0f);
			Slider(WithId(t.xOffset, "##xo").c_str(), cfg.xOffsetPx, -30.0, 30.0, "%.1f");
			Slider(WithId(t.yOffset, "##yo").c_str(), cfg.yOffsetPx, -30.0, 30.0, "%.1f");
			Slider(WithId(t.widthScale, "##ws").c_str(), cfg.widthScale, 0.85, 1.15, "%.3f");
			EndWidth();
		}

		void RenderMagickaTab(Config& cfg, const I18n::Strings& t)
		{
			Check(WithId(t.magickaEnabled, "##men").c_str(), cfg.magickaEnabled);
			if (!cfg.magickaEnabled) return;
			Check(WithId(t.magickaOnlyDrawn, "##mod").c_str(), cfg.magickaOnlyWhenDrawn);
			TxtDim(t.magickaHint);

			Sep();
			Check(WithId(t.magickaSplit, "##msp").c_str(), cfg.magickaSplit);
			Check(WithId(t.magickaDualCast, "##mdc").c_str(), cfg.magickaDualCastCost);
			Check(WithId(t.magickaConc, "##mcc").c_str(), cfg.magickaIncludeConc);

			Sep();
			PresetCombo(cfg, t, cfg.magickaColorReady, cfg.magickaColorLow, "##presetM", "##crM", "##clM", g_forceCustomMag);

			Sep();
			const std::string magPath = GetMagickaBarPathCopy();
			const std::string mPathStr = std::string(t.curPathPrefix) + (magPath.empty() ? t.autoPathText : magPath);
			TxtDim(mPathStr.c_str());
			if (g_api.SmallButton && !magPath.empty()) {
				if (g_api.SmallButton(WithId(t.magickaAutoBtn, "##mauto").c_str())) {
					RequestClearMagickaBarPath();
				}
			}
			BeginWidth(220.0f);
			Slider(WithId(t.xOffset, "##mxo").c_str(), cfg.magickaXOffsetPx, -30.0, 30.0, "%.1f");
			Slider(WithId(t.yOffset, "##myo").c_str(), cfg.magickaYOffsetPx, -30.0, 30.0, "%.1f");
			Slider(WithId(t.widthScale, "##mws").c_str(), cfg.magickaWidthScale, 0.85, 1.15, "%.3f");
			EndWidth();
		}

		bool IsMagickaCandidatePath(const std::string& path)
		{
			std::string low = path;
			for (char& c : low) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
			if (low.find("stam") != std::string::npos) return false;
			return low.find("magicka") != std::string::npos || low.find("mana") != std::string::npos;
		}

		void RenderAppearanceTab(Config& cfg, const I18n::Strings& t)
		{
			{
				static const int ssVals[2] = { 1, 2 };
				const char* ssItems[2] = { t.splitOptTick, t.splitOptSmooth };
				const int curSs = (cfg.splitStyle == 2) ? 1 : 0;
				int selSs = curSs;
				BeginWidth(450.0f);
				const bool ssCh = g_api.ComboStr && g_api.ComboStr(WithId(t.splitStyleLabel, "##splitstyleG").c_str(), &selSs, ssItems, 2, 2);
				EndWidth();
				if (ssCh && selSs >= 0 && selSs < 2 && selSs != curSs) {
					cfg.splitStyle = ssVals[selSs];
					MarkChanged();
				}
			}
			Sep();
			BeginWidth(260.0f);
			Slider(WithId(t.linePx, "##lw").c_str(), cfg.membraneLinePx, 0.5, 4.0, "%.2f");
			Slider(WithId(t.glowPx, "##gp").c_str(), cfg.membraneGlowPx, 0.0, 30.0, "%.1f");
			Slider(WithId(t.glowIntensity, "##gi").c_str(), cfg.membraneIntensity, 0.0, 6.0, "%.2f");
			Slider(WithId(t.expandPx, "##ex").c_str(), cfg.membraneExpandPx, -2.0, 6.0, "%.2f");
			Slider(WithId(t.opacity, "##op").c_str(), cfg.opacity, 0.05, 1.0, "%.2f");
			EndWidth();

			Sep();
			Txt(t.secFit);
			Check(WithId(t.preferOuter, "##pof").c_str(), cfg.preferOuterFrame);
			{
				auto [menuName, barPath] = GetTargetStringsCopy();
				const std::string menuStr = std::string(t.curMenuPrefix) + menuName;
				const std::string pathStr = std::string(t.curPathPrefix) + (barPath.empty() ? t.autoPathText : barPath);
				TxtDim(menuStr.c_str());
				TxtDim(pathStr.c_str());

				if (g_api.SmallButton && g_api.SmallButton(WithId(t.probeBtn, "##probe").c_str())) {
					RequestBarProbe();
				}
				if (IsBarProbeBusy()) {
					TxtDim(t.probingText);
				}
				TxtDim(t.probeHint);

				const auto cands = GetBarProbeResults();
				if (g_api.SmallButton && !cands.empty()) {
					for (size_t i = 0; i < cands.size(); ++i) {
						const auto& c = cands[i];
						const bool isMag = IsMagickaCandidatePath(c.path);
						const std::string text = (isMag ? std::string("[M] ") : std::string("[S] ")) + c.menuName + " | " + c.path;
						char dims[64]{};
						snprintf(dims, sizeof(dims), " (%.0fx%.0f, %s)", c.w, c.h, c.visible ? t.visibleTag : t.hiddenTag);
						std::string btn = text + dims + "##bindcand" + std::to_string(i);
						if (g_api.SmallButton(btn.c_str())) {
							RequestBarBind(c.menuName, c.path, isMag);
						}
					}
				}
			}

			Sep();
				if (g_api.SmallButton && g_api.SmallButton(WithId(t.reloadIni, "##reload").c_str())) {
				g_forceCustomStam = g_forceCustomMag = false;
				RequestConfigReloadFromIni();
			}
			if (g_api.SmallButton && g_api.SmallButton(WithId(t.resetDefaults, "##reset").c_str())) {
				g_forceCustomStam = g_forceCustomMag = false;
				RequestConfigResetDefaults();
			}

			Sep();
			Txt(t.languageLabel);
			if (g_api.ComboStr) {
				const std::string langCode = GetLanguageCopy();
				int idx = I18n::IndexForSetting(langCode);
				BeginWidth(210.0f);
				if (g_api.ComboStr("##language", &idx, I18n::NativeNames(), I18n::kLanguageCount, std::min(I18n::kLanguageCount, 12))) {
					if (idx >= 0 && idx < I18n::kLanguageCount) {
						RequestSetLanguage(I18n::kLanguageCodes[idx]);
					}
				}
				EndWidth();
			}
		}

		void __stdcall Render()
		{
			if (!g_api.Text) return;
			Config& cfg = GetConfig();
			const I18n::Strings& t = I18n::Get();

			static const std::string title = std::string("ResourceMembrane ") + PASH_VERSION_STRING;
			Txt(title.c_str());
			Check(WithId(t.enabled, "##enabled").c_str(), cfg.enabled);
			if (!cfg.enabled) return;
			Sep();

			const bool tabsOk = g_api.BeginTabBar && g_api.EndTabBar && g_api.BeginTabItem && g_api.EndTabItem;
			if (tabsOk) {
				if (g_api.BeginTabBar("##rm_tabs", 0)) {
					if (g_api.BeginTabItem(t.tabStamina, nullptr, 0)) {
						RenderStaminaTab(cfg, t);
						g_api.EndTabItem();
					}
					if (g_api.BeginTabItem(t.tabMagicka, nullptr, 0)) {
						RenderMagickaTab(cfg, t);
						g_api.EndTabItem();
					}
					if (g_api.BeginTabItem(t.tabAppearance, nullptr, 0)) {
						RenderAppearanceTab(cfg, t);
						g_api.EndTabItem();
					}
					g_api.EndTabBar();
				}
			} else {
				Txt(t.tabStamina);
				RenderStaminaTab(cfg, t);
				Sep();
				Txt(t.tabMagicka);
				RenderMagickaTab(cfg, t);
				Sep();
				Txt(t.tabAppearance);
				RenderAppearanceTab(cfg, t);
			}
		}

		template <class T>
		bool Resolve(HMODULE a_mod, const char* a_name, T& a_out)
		{
			a_out = reinterpret_cast<T>(GetProcAddress(a_mod, a_name));
			return a_out != nullptr;
		}
	}

	void InstallMenu()
	{
		if (g_menuRegistered.load()) return;

		HMODULE mod = GetModuleHandleA("SKSEMenuFramework.dll");
		if (!mod) {
			SKSE::log::info("SKSEMenuFramework.dll not loaded yet; menu skipped (INI hot-reload still active)");
			return;
		}

		int missing = 0;
		missing += Resolve(mod, "AddSectionItem", g_addSectionItem) ? 0 : 1;
		missing += Resolve(mod, "igCheckbox", g_api.Checkbox) ? 0 : 1;
		missing += Resolve(mod, "igText", g_api.Text) ? 0 : 1;
		missing += Resolve(mod, "igTextDisabled", g_api.TextDisabled) ? 0 : 1;
		missing += Resolve(mod, "igSeparator", g_api.Separator) ? 0 : 1;
		if (missing > 0) {
			SKSE::log::warn("SKSE Menu Framework missing {} required exports; menu skipped", missing);
			return;
		}

		Resolve(mod, "igSliderFloat", g_api.SliderFloat);
		Resolve(mod, "igCombo_Str_arr", g_api.ComboStr);
		Resolve(mod, "igPushItemWidth", g_api.PushItemWidth);
		Resolve(mod, "igPopItemWidth", g_api.PopItemWidth);
		Resolve(mod, "igColorEdit3", g_api.ColorEdit3);
		Resolve(mod, "igSmallButton", g_api.SmallButton);
		Resolve(mod, "igBeginTabBar", g_api.BeginTabBar);
		Resolve(mod, "igEndTabBar", g_api.EndTabBar);
		Resolve(mod, "igBeginTabItem", g_api.BeginTabItem);
		Resolve(mod, "igEndTabItem", g_api.EndTabItem);

		g_addSectionItem("ResourceMembrane/General", &Render);
		g_menuRegistered.store(true);
		SKSE::log::info("SKSE menu registered under ResourceMembrane/General");
	}
}

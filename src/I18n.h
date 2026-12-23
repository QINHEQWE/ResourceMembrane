#pragma once

#include <cctype>
#include <string>
#include <string_view>

namespace PASH::I18n
{
	struct Strings
	{
		const char* tagline;
		const char* enabled;
		const char* autosaveHint;
		const char* secDualWield;
		const char* dualModeLabel;
		const char* dualOptKeymap;
		const char* dualOptHandmap;
		const char* dualOptMax;
		const char* dualHint1;
		const char* dualHint2;
		const char* secColor;
		const char* presetLabel;
		const char* presetCustom;
		const char* preset1;
		const char* preset2;
		const char* preset3;
		const char* preset4;
		const char* preset5;
		const char* preset6;
		const char* preset7;
		const char* preset8;
		const char* preset9;
		const char* preset10;
		const char* preset11;
		const char* preset12;
		const char* colorReady;
		const char* colorLow;
		const char* linePx;
		const char* glowPx;
		const char* glowIntensity;
		const char* expandPx;
		const char* opacity;
		const char* nearReadyLabel;
		const char* nrOptOff;
		const char* nrOptBlink;
		const char* nrOptGrad;
		const char* nearRange;
		const char* nearRangeHint;
		const char* flashReady;
		const char* secFit;
		const char* preferOuter;
		const char* curMenuPrefix;
		const char* curPathPrefix;
		const char* autoPathText;
		const char* probeBtn;
		const char* probingText;
		const char* probeHint;
		const char* visibleTag;
		const char* hiddenTag;
		const char* xOffset;
		const char* yOffset;
		const char* widthScale;
		const char* reloadIni;
		const char* resetDefaults;
		const char* languageLabel;
		const char* splitStyleLabel = "Split style";
		const char* splitOptTick = "Center tick: closed rim with center index marks";
		const char* splitOptSmooth = "Smooth gradient (classic continuous ring)";
		const char* flashIntensity = "Flash intensity";
		const char* secMagicka = "Magicka membrane";
		const char* magickaEnabled = "Enable magicka membrane";
		const char* magickaSplit = "Split left/right hand spells when different";
		const char* magickaDualCast = "Dual-cast cost when both hands have same spell";
		const char* magickaConc = "Include concentration spells (use 1s drain as cost)";
		const char* magickaHint = "Fire-and-forget spells gate by default; membrane hides when no applicable spell is equipped.";
		const char* magickaAutoBtn = "Use auto magicka bar path";
		const char* staminaEnabled = "Enable stamina membrane";
		const char* staminaOnlyDrawn = "Only when weapon/hands drawn";
		const char* magickaOnlyDrawn = "Only when weapon/spells drawn";
		const char* tabStamina = "Stamina";
		const char* tabMagicka = "Magicka";
		const char* tabAppearance = "Appearance & Fit";
	};

	enum class Lang
	{
		English,
		ChineseSimplified,
		ChineseTraditional,
		Japanese,
		Korean,
		German,
		French,
		Italian,
		Spanish,
		Polish,
		Russian,
		PortugueseBrazil,
		PortuguesePortugal,
		Hungarian,
		Turkish,
		Ukrainian,
		Arabic
	};

	inline const char* LangCode(Lang a_lang)
	{
		switch (a_lang) {
		case Lang::ChineseSimplified: return "zhs";
		case Lang::ChineseTraditional: return "zht";
		case Lang::Japanese: return "ja";
		case Lang::Korean: return "ko";
		case Lang::German: return "de";
		case Lang::French: return "fr";
		case Lang::Italian: return "it";
		case Lang::Spanish: return "es";
		case Lang::Polish: return "pl";
		case Lang::Russian: return "ru";
		case Lang::PortugueseBrazil: return "ptbr";
		case Lang::PortuguesePortugal: return "pt";
		case Lang::Hungarian: return "hu";
		case Lang::Turkish: return "tr";
		case Lang::Ukrainian: return "uk";
		case Lang::Arabic: return "ar";
		default: return "en";
		}
	}

	inline bool EqualsNoCase(std::string_view a_lhs, std::string_view a_rhs)
	{
		if (a_lhs.size() != a_rhs.size()) return false;
		for (std::size_t i = 0; i < a_lhs.size(); ++i) {
			const char l = static_cast<char>(std::tolower(static_cast<unsigned char>(a_lhs[i])));
			const char r = static_cast<char>(std::tolower(static_cast<unsigned char>(a_rhs[i])));
			if (l != r) return false;
		}
		return true;
	}

	inline Lang DetectFromSystem()
	{
		const LANGID id = GetUserDefaultUILanguage();
		const WORD primary = PRIMARYLANGID(id);
		const WORD sub = SUBLANGID(id);

		switch (primary) {
		case LANG_CHINESE:
			if (sub == SUBLANG_CHINESE_SIMPLIFIED || sub == SUBLANG_CHINESE_SINGAPORE) return Lang::ChineseSimplified;
			return Lang::ChineseTraditional;
		case LANG_JAPANESE: return Lang::Japanese;
		case LANG_KOREAN: return Lang::Korean;
		case LANG_GERMAN: return Lang::German;
		case LANG_FRENCH: return Lang::French;
		case LANG_ITALIAN: return Lang::Italian;
		case LANG_SPANISH: return Lang::Spanish;
		case LANG_POLISH: return Lang::Polish;
		case LANG_RUSSIAN: return Lang::Russian;
		case LANG_PORTUGUESE:
			return (sub == SUBLANG_PORTUGUESE_BRAZILIAN) ? Lang::PortugueseBrazil : Lang::PortuguesePortugal;
		case LANG_HUNGARIAN: return Lang::Hungarian;
		case LANG_TURKISH: return Lang::Turkish;
		case LANG_UKRAINIAN: return Lang::Ukrainian;
		case LANG_ARABIC: return Lang::Arabic;
		default: return Lang::English;
		}
	}

	inline Lang FromCode(std::string_view a_code)
	{
		if (EqualsNoCase(a_code, "zhs") || EqualsNoCase(a_code, "zh-cn") || EqualsNoCase(a_code, "zh_hans")) return Lang::ChineseSimplified;
		if (EqualsNoCase(a_code, "zht") || EqualsNoCase(a_code, "zh-tw") || EqualsNoCase(a_code, "zh_hant")) return Lang::ChineseTraditional;
		if (EqualsNoCase(a_code, "ja")) return Lang::Japanese;
		if (EqualsNoCase(a_code, "ko")) return Lang::Korean;
		if (EqualsNoCase(a_code, "de")) return Lang::German;
		if (EqualsNoCase(a_code, "fr")) return Lang::French;
		if (EqualsNoCase(a_code, "it")) return Lang::Italian;
		if (EqualsNoCase(a_code, "es")) return Lang::Spanish;
		if (EqualsNoCase(a_code, "pl")) return Lang::Polish;
		if (EqualsNoCase(a_code, "ru")) return Lang::Russian;
		if (EqualsNoCase(a_code, "ptbr") || EqualsNoCase(a_code, "pt-br")) return Lang::PortugueseBrazil;
		if (EqualsNoCase(a_code, "pt") || EqualsNoCase(a_code, "pt-pt")) return Lang::PortuguesePortugal;
		if (EqualsNoCase(a_code, "hu")) return Lang::Hungarian;
		if (EqualsNoCase(a_code, "tr")) return Lang::Turkish;
		if (EqualsNoCase(a_code, "uk")) return Lang::Ukrainian;
		if (EqualsNoCase(a_code, "ar")) return Lang::Arabic;
		return Lang::English;
	}

	inline constexpr const char* kLanguageCodes[]{
		"auto", "zhs", "zht", "en", "ja", "ko", "de", "fr", "it",
		"es", "pl", "ru", "ptbr", "pt", "hu", "tr", "uk", "ar"
	};
	inline constexpr int kLanguageCount = static_cast<int>(sizeof(kLanguageCodes) / sizeof(kLanguageCodes[0]));

	inline int IndexOfCode(std::string_view a_code)
	{
		for (int i = 0; i < kLanguageCount; ++i) {
			if (EqualsNoCase(a_code, kLanguageCodes[i])) return i;
		}
		return 0;
	}

	inline const char* const* NativeNames()
	{
		static const char* const kNames[]{
			"Auto", "简体中文", "繁體中文", "English", "日本語", "한국어 (KO)",
			"Deutsch", "Français", "Italiano", "Español", "Polski", "Русский (RU)",
			"Português (BR)", "Português (PT)", "Magyar", "Türkçe", "Українська (UA)", "العربية (AR)"
		};
		static_assert(sizeof(kNames) / sizeof(kNames[0]) == static_cast<std::size_t>(kLanguageCount), "native names count mismatch");
		return kNames;
	}

	inline int IndexForSetting(std::string_view a_setting)
	{
		if (a_setting.empty() || EqualsNoCase(a_setting, "auto")) return 0;
		return IndexOfCode(LangCode(FromCode(a_setting)));
	}
}

#include "I18nTables.h"

namespace PASH::I18n
{
	inline const Strings& GetFor(Lang a_lang)
	{
		switch (a_lang) {
		case Lang::ChineseSimplified: return kChineseSimplified;
		case Lang::ChineseTraditional: return kChineseTraditional;
		case Lang::Japanese: return kJapanese;
		case Lang::Korean: return kKorean;
		case Lang::German: return kGerman;
		case Lang::French: return kFrench;
		case Lang::Italian: return kItalian;
		case Lang::Spanish: return kSpanish;
		case Lang::Polish: return kPolish;
		case Lang::Russian: return kRussian;
		case Lang::PortugueseBrazil: return kPortugueseBrazil;
		case Lang::PortuguesePortugal: return kPortuguesePortugal;
		case Lang::Hungarian: return kHungarian;
		case Lang::Turkish: return kTurkish;
		case Lang::Ukrainian: return kUkrainian;
		case Lang::Arabic: return kArabic;
		default: return kEnglish;
		}
	}

	inline Lang g_lang{ Lang::English };

	inline const Strings& Get()
	{
		return GetFor(g_lang);
	}

	inline Lang Init(const std::string& a_setting)
	{
		if (a_setting.empty() || EqualsNoCase(a_setting, "auto")) {
			g_lang = DetectFromSystem();
		} else {
			g_lang = FromCode(a_setting);
		}
		return g_lang;
	}
}

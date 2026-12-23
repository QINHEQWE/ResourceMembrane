#pragma once

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cwchar>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <string>

namespace PASH
{
	inline std::mutex g_targetStrMutex;

	struct Config
	{
		bool enabled = true;
		bool preferOuterFrame = true;
		std::string hudMenuName = "TrueHUD";
		std::string barClipPath;
		std::string language = "auto";

		bool staminaEnabled = true;
		bool staminaOnlyWhenDrawn = true;
		int dualWieldMode = 3;
		int splitStyle = 1;

		int nearReadyMode = 1;
		double nearReadyRange = 0.20;
		bool flashOnReady = true;
		double flashIntensity = 1.0;

		bool magickaEnabled = true;
		bool magickaOnlyWhenDrawn = true;
		bool magickaSplit = true;
		bool magickaDualCastCost = true;
		bool magickaIncludeConc = false;
		std::string magickaBarClipPath;
		double magickaXOffsetPx = 0.0;
		double magickaYOffsetPx = 0.0;
		double magickaWidthScale = 1.0;

		std::uint32_t colorReady = 0xDCC8A0;
		std::uint32_t colorLow = 0xC25B50;
		std::uint32_t magickaColorReady = 0xC9C2E3;
		std::uint32_t magickaColorLow = 0xB85C78;

		double membraneGlowPx = 7.0;
		double membraneIntensity = 1.0;
		double membraneExpandPx = 0.6;
		double membraneLinePx = 1.0;

		double xOffsetPx = 0.0;
		double yOffsetPx = 0.0;
		double widthScale = 1.0;
		double opacity = 1.0;
		int updateIntervalMs = 50;

		std::filesystem::file_time_type lastWriteTime{};
	};

	inline std::string Trim(std::string s)
	{
		const auto notSpace = [](unsigned char c) { return c > ' '; };
		s.erase(s.begin(), std::find_if(s.begin(), s.end(), notSpace));
		s.erase(std::find_if(s.rbegin(), s.rend(), notSpace).base(), s.end());
		return s;
	}

	inline std::uint32_t ParseColor(const std::string& s, std::uint32_t fallback)
	{
		try {
			std::string v = Trim(s);
			if (v.starts_with("0x") || v.starts_with("0X")) v = v.substr(2);
			else if (v.starts_with('#')) v = v.substr(1);
			return static_cast<std::uint32_t>(std::stoul(v, nullptr, 16)) & 0xFFFFFFu;
		} catch (...) {
			return fallback;
		}
	}

	inline std::wstring ToWide(const std::string& s)
	{
		if (s.empty()) return L"";
		const int len = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), nullptr, 0);
		if (len <= 0) return std::wstring(s.begin(), s.end());
		std::wstring out(len, L'\0');
		MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), out.data(), len);
		return out;
	}

	inline void LoadConfig(Config& cfg, const std::filesystem::path& path)
	{
		std::error_code ec;
		cfg.lastWriteTime = std::filesystem::last_write_time(path, ec);
		std::ifstream in(path);
		if (!in) return;

		auto boolVal = [](const std::string& v, bool def) {
			std::string t = Trim(v);
			if (t == "1" || t == "true" || t == "True" || t == "TRUE") return true;
			if (t == "0" || t == "false" || t == "False" || t == "FALSE") return false;
			return def;
		};
		auto setStr = [](std::string& dst, const std::string& v) {
			std::lock_guard<std::mutex> lk(g_targetStrMutex);
			dst = v;
		};

		std::string line;
		while (std::getline(in, line)) {
			const std::string trimmed = Trim(line);
			if (trimmed.empty() || trimmed[0] == '#' || trimmed[0] == ';' || trimmed[0] == '[') continue;
			auto commentPos = line.find(';');
			if (commentPos != std::string::npos) line.erase(commentPos);
			auto eq = line.find('=');
			if (eq == std::string::npos) continue;
			std::string key = Trim(line.substr(0, eq));
			std::string val = Trim(line.substr(eq + 1));
			try {
				if (key == "Enabled") cfg.enabled = boolVal(val, cfg.enabled);
				else if (key == "PreferOuterFrame") cfg.preferOuterFrame = boolVal(val, cfg.preferOuterFrame);
				else if (key == "HudMenuName") { if (!val.empty()) setStr(cfg.hudMenuName, val); }
				else if (key == "BarClipPath") setStr(cfg.barClipPath, val);
				else if (key == "MagickaBarClipPath") setStr(cfg.magickaBarClipPath, val);
				else if (key == "sLanguage") { if (!val.empty()) setStr(cfg.language, val); }
				else if (key == "StaminaEnabled") cfg.staminaEnabled = boolVal(val, cfg.staminaEnabled);
				else if (key == "StaminaOnlyWhenDrawn") cfg.staminaOnlyWhenDrawn = boolVal(val, cfg.staminaOnlyWhenDrawn);
				else if (key == "DualWieldMode") {
					int v = std::stoi(val);
					if (v == 1) v = 2;
					cfg.dualWieldMode = std::clamp(v, 0, 3);
				}
				else if (key == "SplitStyle") {
					int v = std::stoi(val);
					if (v == 0) v = 1;
					cfg.splitStyle = (v == 2) ? 2 : 1;
				}
				else if (key == "NearReadyMode") cfg.nearReadyMode = std::clamp(std::stoi(val), 0, 2);
				else if (key == "NearReadyRange") cfg.nearReadyRange = std::clamp(std::stod(val), 0.05, 0.60);
				else if (key == "FlashOnReady") cfg.flashOnReady = boolVal(val, cfg.flashOnReady);
				else if (key == "FlashIntensity") cfg.flashIntensity = std::clamp(std::stod(val), 0.0, 3.0);
				else if (key == "MagickaEnabled") cfg.magickaEnabled = boolVal(val, cfg.magickaEnabled);
				else if (key == "MagickaOnlyWhenDrawn") cfg.magickaOnlyWhenDrawn = boolVal(val, cfg.magickaOnlyWhenDrawn);
				else if (key == "MagickaSplit") cfg.magickaSplit = boolVal(val, cfg.magickaSplit);
				else if (key == "MagickaDualCastCost") cfg.magickaDualCastCost = boolVal(val, cfg.magickaDualCastCost);
				else if (key == "MagickaIncludeConc") cfg.magickaIncludeConc = boolVal(val, cfg.magickaIncludeConc);
				else if (key == "MagickaXOffsetPx") cfg.magickaXOffsetPx = std::clamp(std::stod(val), -200.0, 200.0);
				else if (key == "MagickaYOffsetPx") cfg.magickaYOffsetPx = std::clamp(std::stod(val), -200.0, 200.0);
				else if (key == "MagickaWidthScale") cfg.magickaWidthScale = std::clamp(std::stod(val), 0.5, 2.0);
				else if (key == "ColorReady") cfg.colorReady = ParseColor(val, cfg.colorReady);
				else if (key == "ColorLow") cfg.colorLow = ParseColor(val, cfg.colorLow);
				else if (key == "MagickaColorReady") cfg.magickaColorReady = ParseColor(val, cfg.magickaColorReady);
				else if (key == "MagickaColorLow") cfg.magickaColorLow = ParseColor(val, cfg.magickaColorLow);
				else if (key == "MembraneGlowPx") cfg.membraneGlowPx = std::clamp(std::stod(val), 0.0, 30.0);
				else if (key == "MembraneIntensity") cfg.membraneIntensity = std::clamp(std::stod(val), 0.0, 6.0);
				else if (key == "MembraneExpandPx") cfg.membraneExpandPx = std::clamp(std::stod(val), -20.0, 60.0);
				else if (key == "MembraneLinePx") cfg.membraneLinePx = std::clamp(std::stod(val), 0.5, 8.0);
				else if (key == "XOffsetPx") cfg.xOffsetPx = std::clamp(std::stod(val), -200.0, 200.0);
				else if (key == "YOffsetPx") cfg.yOffsetPx = std::clamp(std::stod(val), -200.0, 200.0);
				else if (key == "WidthScale") cfg.widthScale = std::clamp(std::stod(val), 0.5, 2.0);
				else if (key == "Opacity") cfg.opacity = std::clamp(std::stod(val), 0.0, 1.0);
				else if (key == "UpdateIntervalMs") cfg.updateIntervalMs = std::clamp(std::stoi(val), 16, 500);
			} catch (...) {
			}
		}
	}

	inline void SaveConfig(Config& cfg, const std::filesystem::path& path)
	{
		const wchar_t* sec = L"General";
		const wchar_t* p = path.wstring().c_str();
		auto writeBool = [&](const wchar_t* key, bool v) {
			WritePrivateProfileStringW(sec, key, v ? L"true" : L"false", p);
		};
		auto writeInt = [&](const wchar_t* key, int v) {
			wchar_t buf[32]{};
			swprintf_s(buf, L"%d", v);
			WritePrivateProfileStringW(sec, key, buf, p);
		};
		auto writeNum = [&](const wchar_t* key, double v) {
			char b[32]{};
			snprintf(b, sizeof(b), "%.4g", v);
			WritePrivateProfileStringW(sec, key, ToWide(b).c_str(), p);
		};
		auto writeColor = [&](const wchar_t* key, std::uint32_t rgb) {
			wchar_t b[16]{};
			swprintf_s(b, L"%06X", rgb & 0xFFFFFFu);
			WritePrivateProfileStringW(sec, key, b, p);
		};

		std::string menuName, barPath, magPath, lang;
		{
			std::lock_guard<std::mutex> lk(g_targetStrMutex);
			menuName = cfg.hudMenuName;
			barPath = cfg.barClipPath;
			magPath = cfg.magickaBarClipPath;
			lang = cfg.language;
		}

		writeBool(L"Enabled", cfg.enabled);
		writeBool(L"PreferOuterFrame", cfg.preferOuterFrame);
		WritePrivateProfileStringW(sec, L"HudMenuName", ToWide(menuName).c_str(), p);
		WritePrivateProfileStringW(sec, L"BarClipPath", ToWide(barPath).c_str(), p);
		WritePrivateProfileStringW(sec, L"MagickaBarClipPath", ToWide(magPath).c_str(), p);
		WritePrivateProfileStringW(sec, L"sLanguage", ToWide(lang).c_str(), p);
		writeBool(L"StaminaEnabled", cfg.staminaEnabled);
		writeBool(L"StaminaOnlyWhenDrawn", cfg.staminaOnlyWhenDrawn);
		writeInt(L"DualWieldMode", cfg.dualWieldMode);
		writeInt(L"SplitStyle", cfg.splitStyle);
		writeInt(L"NearReadyMode", cfg.nearReadyMode);
		writeNum(L"NearReadyRange", cfg.nearReadyRange);
		writeBool(L"FlashOnReady", cfg.flashOnReady);
		writeNum(L"FlashIntensity", cfg.flashIntensity);
		writeBool(L"MagickaEnabled", cfg.magickaEnabled);
		writeBool(L"MagickaOnlyWhenDrawn", cfg.magickaOnlyWhenDrawn);
		writeBool(L"MagickaSplit", cfg.magickaSplit);
		writeBool(L"MagickaDualCastCost", cfg.magickaDualCastCost);
		writeBool(L"MagickaIncludeConc", cfg.magickaIncludeConc);
		writeNum(L"MagickaXOffsetPx", cfg.magickaXOffsetPx);
		writeNum(L"MagickaYOffsetPx", cfg.magickaYOffsetPx);
		writeNum(L"MagickaWidthScale", cfg.magickaWidthScale);
		writeColor(L"ColorReady", cfg.colorReady);
		writeColor(L"ColorLow", cfg.colorLow);
		writeColor(L"MagickaColorReady", cfg.magickaColorReady);
		writeColor(L"MagickaColorLow", cfg.magickaColorLow);
		writeNum(L"MembraneGlowPx", cfg.membraneGlowPx);
		writeNum(L"MembraneIntensity", cfg.membraneIntensity);
		writeNum(L"MembraneExpandPx", cfg.membraneExpandPx);
		writeNum(L"MembraneLinePx", cfg.membraneLinePx);
		writeNum(L"XOffsetPx", cfg.xOffsetPx);
		writeNum(L"YOffsetPx", cfg.yOffsetPx);
		writeNum(L"WidthScale", cfg.widthScale);
		writeNum(L"Opacity", cfg.opacity);
		writeInt(L"UpdateIntervalMs", cfg.updateIntervalMs);

		std::error_code ec;
		cfg.lastWriteTime = std::filesystem::last_write_time(path, ec);
	}
}

#pragma once

#include "Config.h"
#include <vector>

namespace PASH
{
	struct BarCandidateInfo
	{
		std::string menuName;
		std::string path;
		double w = 0.0;
		double h = 0.0;
		bool visible = false;
	};

	Config& GetConfig();
	void SetConfigPath(const std::filesystem::path& a_path);
	void RequestConfigSave();
	void RequestConfigReloadFromIni();
	void RequestConfigResetDefaults();
	void RequestBarProbe();
	bool IsBarProbeBusy();
	std::vector<BarCandidateInfo> GetBarProbeResults();
	void RequestBarBind(const std::string& menuName, const std::string& path, bool isMagicka);
	void RequestClearMagickaBarPath();
	std::string GetMagickaBarPathCopy();
	std::pair<std::string, std::string> GetTargetStringsCopy();
	std::string GetLanguageCopy();
	void RequestSetLanguage(const std::string& code);
	void InstallMenu();
	void InstallAfterDataLoaded();
}

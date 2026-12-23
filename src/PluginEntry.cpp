#include "Main.h"
#include "Version.h"

using namespace std::literals;

SKSE_PLUGIN_LOAD(const SKSE::LoadInterface* a_skse)
{
	SKSE::Init(a_skse);

	HMODULE hModule = nullptr;
	GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
		reinterpret_cast<LPCWSTR>(&SKSEPlugin_Load), &hModule);
	wchar_t pathBuf[MAX_PATH]{};
	if (hModule && GetModuleFileNameW(hModule, pathBuf, MAX_PATH)) {
		std::filesystem::path iniPath(pathBuf);
		iniPath.replace_extension(L".ini");
		PASH::SetConfigPath(iniPath);
	} else {
		PASH::SetConfigPath(L"Data/SKSE/Plugins/ResourceMembrane.ini");
	}

	SKSE::log::info("ResourceMembrane {} loaded", PASH_VERSION_STRING);

	const auto messaging = SKSE::GetMessagingInterface();
	if (!messaging) {
		SKSE::log::critical("messaging interface unavailable");
		return false;
	}
	if (!messaging->RegisterListener([](SKSE::MessagingInterface::Message* a_msg) {
			if (!a_msg) return;
			if (a_msg->type == SKSE::MessagingInterface::kDataLoaded) {
				PASH::InstallAfterDataLoaded();
			} else if (a_msg->type == SKSE::MessagingInterface::kPostLoadGame) {
				PASH::InstallMenu();
			}
		})) {
		SKSE::log::error("failed to register messaging listener");
		return false;
	}
	return true;
}

SKSEPluginInfo(
	.Version = REL::Version{ PASH_VERSION_MAJOR, PASH_VERSION_MINOR, PASH_VERSION_PATCH, 0 },
	.Name = "ResourceMembrane"sv,
	.Author = "QINHEQWE"sv,
	.SupportEmail = ""sv,
	.StructCompatibility = SKSE::StructCompatibility::Independent,
	.RuntimeCompatibility = SKSE::VersionIndependence::AddressLibrary,
	.MinimumSKSEVersion = REL::Version{ 2, 0, 0 }
)

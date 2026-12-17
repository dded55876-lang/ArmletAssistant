#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <d3d11.h>
#include <dxgi.h>
#include <winsock2.h>
#include <ws2tcpip.h>
#include <thread>
#include <atomic>
#include <mutex>
#include <string>
#include <sstream>
#include <algorithm>
#include <chrono>
#include <cctype>
#include <regex>
#include <unordered_map>
#include <filesystem>
#include <fstream>
#include <cstdlib>
#include <ctime>
#include <shellapi.h>
#include <shlobj.h>
#include <commdlg.h>
#include <vector>
#include "imgui.h"
#include "imgui_impl_win32.h"
#include "imgui_impl_dx11.h"
#include "armlet_coach.h"
#include "dotabuff_meta.h"
#include "ultimate_features.h"

#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dxgi.lib")
#pragma comment(lib, "ws2_32.lib")
#pragma comment(lib, "winhttp.lib")

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND, UINT, WPARAM, LPARAM);

struct GameState {
    std::string map = "Waiting for Dota 2 GSI...";
    std::string player = "—";
    std::string team = "";
    int health = -1, maxHealth = -1, mana = -1, maxMana = -1, level = -1;
    int gold = -1, reliableGold = -1, unreliableGold = -1;
    int gpm = -1, xpm = -1, estimatedNetWorth = -1, unknownItemCount = 0;
    int kills = -1, deaths = -1, assists = -1, lastHits = -1, denies = -1;
    int buybackCost = -1, buybackCooldown = -1, respawnSeconds = -1;
    int gameTime = -1;
    bool heroAlive = false, heroAliveKnown = false;
    bool silenced = false, stunned = false, disarmed = false, magicImmune = false, smoked = false;
    bool connected = false;
    std::chrono::steady_clock::time_point lastPacket{};
    std::string lastUpdate = "No data received";
};
static GameState g_state;
static std::mutex g_stateMutex;
static std::atomic<bool> g_running{true};
static bool g_autoWithDota = true;
static bool g_wisdomAlerts = true;
static int g_theme = 0;
static bool g_customAccent = false;
static float g_accent[3] = {0.92f, 0.56f, 0.25f};
static float g_uiScale = 1.0f;
static float g_uiOpacity = 1.0f;
static bool g_showArmletCoach = true;
static int g_armletHpThreshold = 450;
static float g_armletRhythmSeconds = 0.8f;
static bool g_armletManualOn = false;
static armlet_coach::RhythmTimer g_armletRhythmTimer;
static int g_lastWisdomMark = -1;
static std::chrono::steady_clock::time_point g_wisdomNoticeUntil{};
static char g_enemyDraft[256] = "";
static char g_allyDraft[256] = "";
static int g_preferredRole = 0;
static ultimate::SessionAnalytics g_analytics;
static unsigned g_buildThreats = 0;
static int g_buildRole = 0;
static bool g_showBuildAdvisor = true;
static bool g_showAnalytics = true;
static bool g_showPersonalCoach = true;
static bool g_compactDensity = false;
static int g_draftWinCondition = 0;
static bool g_draftNeedsInitiation = false;
static bool g_draftNeedsFrontline = false;
static bool g_draftNeedsDisable = false;
static bool g_draftNeedsWaveclear = false;
static char g_draftPlanNotes[192] = "";
static int g_activeTab = 0;
static std::string g_launchStatus = "Steam launch ready";
static int g_lastHistorySample = -30;
static std::mutex g_historyMutex;
static std::wstring g_dotaRoot;
static int g_vpkLanguage = 0;
static int g_vpkSelected = 0;
static std::string g_vpkStatus = "Choose your Dota 2 installation folder.";

static std::wstring AppConfigPath() {
    wchar_t path[MAX_PATH]{};
    GetModuleFileNameW(nullptr, path, MAX_PATH);
    std::wstring full(path);
    const auto slash = full.find_last_of(L"\\/");
    return (slash == std::wstring::npos ? std::wstring(L".\\") : full.substr(0, slash + 1)) + L"ArmletAssistant.ini";
}
static std::filesystem::path HistoryFilePath() {
    wchar_t local[MAX_PATH]{};
    const DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", local, MAX_PATH);
    std::filesystem::path base = n > 0 && n < MAX_PATH ? std::filesystem::path(local) : std::filesystem::current_path();
    base /= L"DotaHelperByPeell";
    std::error_code ec;
    std::filesystem::create_directories(base, ec);
    return base / L"match_history.csv";
}
static void SaveHistorySample(const ultimate::LiveSample& sample) {
    if (sample.gameTime < 0) return;
    std::lock_guard<std::mutex> lock(g_historyMutex);
    if (sample.gameTime < g_lastHistorySample) g_lastHistorySample = -30;
    if (sample.gameTime - g_lastHistorySample < 30) return;
    try {
        const auto path = HistoryFilePath();
        const bool exists = std::filesystem::exists(path);
        std::ofstream out(path, std::ios::app);
        if (!out) return;
        if (!exists) out << "timestamp,game_time,gpm,xpm,gold,health,last_hits,denies,deaths\n";
        out << std::time(nullptr) << ',' << sample.gameTime << ',' << sample.gpm << ',' << sample.xpm << ','
            << sample.gold << ',' << sample.health << ',' << sample.lastHits << ',' << sample.denies << ',' << sample.deaths << '\n';
        if (out.good()) g_lastHistorySample = sample.gameTime;
    } catch (...) {}
}
static int HistoryRowCount() {
    try {
        std::ifstream in(HistoryFilePath());
        std::string line; int count = 0;
        while (std::getline(in, line)) if (!line.empty() && line.rfind("timestamp,", 0) != 0) ++count;
        return count;
    } catch (...) { return 0; }
}
static void LaunchDota2() {
    HINSTANCE result = ShellExecuteW(nullptr, L"open", L"steam://run/570", nullptr, nullptr, SW_SHOWNORMAL);
    if ((INT_PTR)result <= 32) g_launchStatus = "Could not open Steam protocol. Start Steam and retry.";
    else g_launchStatus = "Dota 2 launch requested through Steam.";
}

static std::filesystem::path VpkTargetDirectory() {
    if (g_dotaRoot.empty()) return {};
    return std::filesystem::path(g_dotaRoot) / L"game" / (g_vpkLanguage == 0 ? L"dota_russian" : L"dota_123");
}
static std::filesystem::path VpkBackupDirectory() {
    std::error_code ec;
    auto p = HistoryFilePath().parent_path() / L"vpk_backups";
    std::filesystem::create_directories(p, ec);
    return p;
}
static std::string WideToUtf8(const std::wstring& value) {
    if (value.empty()) return {};
    const int size = WideCharToMultiByte(CP_UTF8, 0, value.c_str(), (int)value.size(), nullptr, 0, nullptr, nullptr);
    std::string out(size, '\0');
    if (size > 0) WideCharToMultiByte(CP_UTF8, 0, value.c_str(), (int)value.size(), out.data(), size, nullptr, nullptr);
    return out;
}
static void BrowseDotaRoot() {
    BROWSEINFOW bi{};
    bi.lpszTitle = L"Select the Dota 2 beta folder (the folder containing game)";
    bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
    PIDLIST_ABSOLUTE pid = SHBrowseForFolderW(&bi);
    if (!pid) return;
    wchar_t path[MAX_PATH]{};
    if (SHGetPathFromIDListW(pid, path)) {
        std::filesystem::path root(path);
        if (std::filesystem::exists(root / L"game")) {
            g_dotaRoot = root.wstring();
            WritePrivateProfileStringW(L"VPK", L"DotaRoot", g_dotaRoot.c_str(), AppConfigPath().c_str());
            g_vpkStatus = "Dota 2 folder saved.";
        } else {
            g_vpkStatus = "Selected folder does not contain a game subfolder. Choose dota 2 beta.";
        }
    }
    CoTaskMemFree(pid);
}
static std::vector<std::filesystem::path> ListInstalledVpks() {
    std::vector<std::filesystem::path> files;
    const auto dir = VpkTargetDirectory();
    if (dir.empty()) return files;
    std::error_code ec;
    if (!std::filesystem::exists(dir, ec)) return files;
    for (const auto& entry : std::filesystem::directory_iterator(dir, ec)) {
        if (ec) break;
        if (entry.is_regular_file(ec) && _wcsicmp(entry.path().extension().c_str(), L".vpk") == 0)
            files.push_back(entry.path());
    }
    std::sort(files.begin(), files.end());
    return files;
}
static std::filesystem::path LatestVpkBackup(const std::wstring& filename) {
    const auto dir = VpkBackupDirectory();
    const std::wstring prefix = filename + L".";
    std::filesystem::path latest;
    std::error_code ec;
    for (const auto& entry : std::filesystem::directory_iterator(dir, ec)) {
        if (ec) break;
        const auto name = entry.path().filename().wstring();
        if (entry.is_regular_file(ec) && name.rfind(prefix, 0) == 0 && entry.path().extension() == L".bak" &&
            (latest.empty() || name > latest.filename().wstring())) latest = entry.path();
    }
    return latest;
}
static void ImportVpkFile() {
    if (g_dotaRoot.empty() || !std::filesystem::exists(std::filesystem::path(g_dotaRoot) / L"game")) {
        g_vpkStatus = "Set a valid Dota 2 beta folder first.";
        return;
    }
    wchar_t file[MAX_PATH]{};
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = nullptr;
    ofn.lpstrFile = file;
    ofn.nMaxFile = MAX_PATH;
    ofn.lpstrFilter = L"Dota VPK files (*.vpk)\0*.vpk\0All files (*.*)\0*.*\0";
    ofn.nFilterIndex = 1;
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    ofn.lpstrTitle = L"Select a VPK mod downloaded from Dota2PornFx";
    if (!GetOpenFileNameW(&ofn)) return;
    const std::filesystem::path source(file);
    if (_wcsicmp(source.extension().c_str(), L".vpk") != 0) {
        g_vpkStatus = "Only .vpk files are accepted. Extract ZIP archives first.";
        return;
    }
    try {
        const auto size = std::filesystem::file_size(source);
        if (size == 0 || size > 2ull * 1024ull * 1024ull * 1024ull) {
            g_vpkStatus = "VPK file is empty or larger than the 2 GB safety limit.";
            return;
        }
        const auto targetDir = VpkTargetDirectory();
        std::filesystem::create_directories(targetDir);
        const auto target = targetDir / source.filename();
        if (std::filesystem::exists(target)) {
            const auto now = std::time(nullptr);
            std::tm tm{}; localtime_s(&tm, &now);
            wchar_t stamp[32]{};
            wcsftime(stamp, _countof(stamp), L"%Y%m%d_%H%M%S", &tm);
            const auto backup = VpkBackupDirectory() / (target.filename().wstring() + L"." + stamp + L".bak");
            std::filesystem::copy_file(target, backup, std::filesystem::copy_options::none);
        }
        std::filesystem::copy_file(source, target, std::filesystem::copy_options::overwrite_existing);
        g_vpkStatus = "Installed " + WideToUtf8(target.filename().wstring()) + " (previous version backed up if it existed).";
    } catch (const std::exception& e) {
        g_vpkStatus = std::string("Install failed: ") + e.what();
    }
}
static void RestoreSelectedVpk(const std::filesystem::path& target) {
    try {
        const auto backup = LatestVpkBackup(target.filename().wstring());
        if (backup.empty()) {
            std::error_code ec;
            std::filesystem::remove(target, ec);
            g_vpkStatus = "No backup found; removed the selected managed VPK.";
            return;
        }
        std::filesystem::copy_file(backup, target, std::filesystem::copy_options::overwrite_existing);
        std::filesystem::remove(backup);
        g_vpkStatus = "Restored previous version of " + WideToUtf8(target.filename().wstring()) + ".";
    } catch (const std::exception& e) {
        g_vpkStatus = std::string("Restore failed: ") + e.what();
    }
}

static void LoadAppSettings() {
    const auto path = AppConfigPath();
    g_autoWithDota = GetPrivateProfileIntW(L"Automation", L"AutoWithDota", 1, path.c_str()) != 0;
    g_wisdomAlerts = GetPrivateProfileIntW(L"Features", L"WisdomAlerts", 1, path.c_str()) != 0;
    g_showArmletCoach = GetPrivateProfileIntW(L"Features", L"ArmletCoach", 1, path.c_str()) != 0;
    g_armletHpThreshold = (std::max)(100, (std::min)(1000, (int)GetPrivateProfileIntW(L"ArmletCoach", L"HpHintThreshold", 450, path.c_str())));
    g_armletRhythmSeconds = (std::max)(0.5f, (std::min)(3.0f, (float)GetPrivateProfileIntW(L"ArmletCoach", L"RhythmMs", 800, path.c_str()) / 1000.0f));
    g_theme = (std::max)(0, (std::min)(2, (int)GetPrivateProfileIntW(L"Appearance", L"Theme", 0, path.c_str())));
    g_customAccent = GetPrivateProfileIntW(L"Appearance", L"CustomAccent", 0, path.c_str()) != 0;
    g_accent[0] = (std::max)(0.0f, (std::min)(1.0f, (float)GetPrivateProfileIntW(L"Appearance", L"AccentR", 92, path.c_str()) / 100.0f));
    g_accent[1] = (std::max)(0.0f, (std::min)(1.0f, (float)GetPrivateProfileIntW(L"Appearance", L"AccentG", 56, path.c_str()) / 100.0f));
    g_accent[2] = (std::max)(0.0f, (std::min)(1.0f, (float)GetPrivateProfileIntW(L"Appearance", L"AccentB", 25, path.c_str()) / 100.0f));
    g_uiScale = (std::max)(0.80f, (std::min)(1.25f, (float)GetPrivateProfileIntW(L"Appearance", L"ScalePercent", 100, path.c_str()) / 100.0f));
    g_uiOpacity = (std::max)(0.55f, (std::min)(1.0f, (float)GetPrivateProfileIntW(L"Appearance", L"OpacityPercent", 100, path.c_str()) / 100.0f));
    wchar_t dotaRoot[MAX_PATH]{};
    GetPrivateProfileStringW(L"VPK", L"DotaRoot", L"", dotaRoot, MAX_PATH, path.c_str());
    g_dotaRoot = dotaRoot;
    g_vpkLanguage = (std::max)(0, (std::min)(1, (int)GetPrivateProfileIntW(L"VPK", L"LanguageFolder", 0, path.c_str())));
}
static void SaveAppSettings() {
    const auto path = AppConfigPath();
    WritePrivateProfileStringW(L"Automation", L"AutoWithDota", g_autoWithDota ? L"1" : L"0", path.c_str());
    WritePrivateProfileStringW(L"Features", L"WisdomAlerts", g_wisdomAlerts ? L"1" : L"0", path.c_str());
    WritePrivateProfileStringW(L"Features", L"ArmletCoach", g_showArmletCoach ? L"1" : L"0", path.c_str());
    wchar_t value[32]{};
    _snwprintf_s(value, _countof(value), _TRUNCATE, L"%d", g_armletHpThreshold); WritePrivateProfileStringW(L"ArmletCoach", L"HpHintThreshold", value, path.c_str());
    _snwprintf_s(value, _countof(value), _TRUNCATE, L"%d", (int)(g_armletRhythmSeconds * 1000.0f)); WritePrivateProfileStringW(L"ArmletCoach", L"RhythmMs", value, path.c_str());
    _snwprintf_s(value, _countof(value), _TRUNCATE, L"%d", g_theme); WritePrivateProfileStringW(L"Appearance", L"Theme", value, path.c_str());
    WritePrivateProfileStringW(L"Appearance", L"CustomAccent", g_customAccent ? L"1" : L"0", path.c_str());
    _snwprintf_s(value, _countof(value), _TRUNCATE, L"%d", (int)(g_accent[0] * 100.0f)); WritePrivateProfileStringW(L"Appearance", L"AccentR", value, path.c_str());
    _snwprintf_s(value, _countof(value), _TRUNCATE, L"%d", (int)(g_accent[1] * 100.0f)); WritePrivateProfileStringW(L"Appearance", L"AccentG", value, path.c_str());
    _snwprintf_s(value, _countof(value), _TRUNCATE, L"%d", (int)(g_accent[2] * 100.0f)); WritePrivateProfileStringW(L"Appearance", L"AccentB", value, path.c_str());
    _snwprintf_s(value, _countof(value), _TRUNCATE, L"%d", (int)(g_uiScale * 100.0f)); WritePrivateProfileStringW(L"Appearance", L"ScalePercent", value, path.c_str());
    _snwprintf_s(value, _countof(value), _TRUNCATE, L"%d", (int)(g_uiOpacity * 100.0f)); WritePrivateProfileStringW(L"Appearance", L"OpacityPercent", value, path.c_str());
}

static ID3D11Device* g_device = nullptr;
static ID3D11DeviceContext* g_context = nullptr;
static IDXGISwapChain* g_swapChain = nullptr;
static ID3D11RenderTargetView* g_rtv = nullptr;
static HWND g_hwnd = nullptr;

static std::string Lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c){ return (char)std::tolower(c); });
    return s;
}
static std::string JsonString(const std::string& body, const std::string& key) {
    const std::string needle = "\"" + key + "\"";
    auto p = body.find(needle);
    if (p == std::string::npos) return {};
    p = body.find(':', p + needle.size());
    if (p == std::string::npos) return {};
    p = body.find('"', p + 1);
    if (p == std::string::npos) return {};
    auto e = body.find('"', p + 1);
    if (e == std::string::npos) return {};
    return body.substr(p + 1, e - p - 1);
}
static std::string JsonObject(const std::string& body, const std::string& key) {
    const std::string needle = "\"" + key + "\"";
    auto p = body.find(needle);
    if (p == std::string::npos) return {};
    p = body.find('{', p + needle.size());
    if (p == std::string::npos) return {};
    const size_t start = p;
    int depth = 0; bool quoted = false, escaped = false;
    for (; p < body.size(); ++p) {
        const char ch = body[p];
        if (quoted) {
            if (escaped) escaped = false;
            else if (ch == '\\') escaped = true;
            else if (ch == '"') quoted = false;
        } else {
            if (ch == '"') quoted = true;
            else if (ch == '{') ++depth;
            else if (ch == '}' && --depth == 0) return body.substr(start, p - start + 1);
        }
    }
    return {};
}
static int ItemApproxCost(const std::string& item) {
    static const std::unordered_map<std::string, int> costs = {
        {"item_blink",2250},{"item_power_treads",1400},{"item_phase_boots",1500},
        {"item_arcane_boots",1300},{"item_tranquil_boots",900},{"item_boots",500},
        {"item_magic_wand",450},{"item_bracer",505},{"item_wraith_band",505},{"item_null_talisman",505},
        {"item_hand_of_midas",2200},{"item_maelstrom",2950},{"item_mjollnir",5500},
        {"item_bfury",4100},{"item_radiance",4700},{"item_desolator",3500},
        {"item_black_king_bar",4050},{"item_ultimate_scepter",4200},{"item_shivas_guard",5175},
        {"item_heart",5200},{"item_assault",5125},{"item_butterfly",5450},{"item_satanic",5050},
        {"item_skadi",5300},{"item_monkey_king_bar",4900},{"item_daedalus",5150},
        {"item_bloodthorn",6625},{"item_silver_edge",5450},{"item_shadow_blade",3000},
        {"item_diffusal_blade",2500},{"item_manta",4650},{"item_sphere",4600},
        {"item_linkens_sphere",4800},{"item_lotus_orb",3850},{"item_orchid",3275},
        {"item_scythe_of_vyse",5200},{"item_octarine_core",4800},{"item_refresher",5000},
        {"item_guardian_greaves",5050},{"item_pipe",3725},{"item_crimson_guard",3725},
        {"item_vladmir",2200},{"item_urn_of_shadows",880},{"item_spirit_vessel",2780},
        {"item_force_staff",2200},{"item_hurricane_pike",4450},{"item_glimmer_cape",2150},
        {"item_ghost",1500},{"item_aeon_disk",3000},{"item_eul",2625},{"item_wind_waker",6825},
        {"item_dagon",2850},{"item_ethereal_blade",4650},{"item_veil_of_discord",1725},
        {"item_rod_of_atos",2250},{"item_gungir",5600},{"item_kaya",2100},{"item_sange",2100},
        {"item_yasha",2100},{"item_sange_and_yasha",4200},{"item_kaya_and_sange",4200},
        {"item_yasha_and_kaya",4200},{"item_ultimate_orb",2050},{"item_reaver",2800},
        {"item_eagle",2800},{"item_mystic_staff",2800},{"item_energy_booster",800},
        {"item_vitality_booster",1000},{"item_point_booster",1200},{"item_ogre_axe",1000},
        {"item_blade_of_alacrity",1000},{"item_staff_of_wizardry",1000},{"item_claymore",1350},
        {"item_broadsword",1000},{"item_javelin",900},{"item_quarterstaff",875},
        {"item_gloves",450},{"item_blades_of_attack",450},{"item_chainmail",550},
        {"item_cloak",800},{"item_ring_of_health",700},{"item_void_stone",700},
        {"item_mithril_hammer",1600},{"item_tpscroll",100},{"item_dust",80},
        {"item_smoke_of_deceit",50},{"item_ward_sentry",50},{"item_flask",100},
        {"item_clarity",50},{"item_tango",90},{"item_faerie_fire",65},
        {"item_enchanted_mango",65},{"item_infused_raindrop",225}
    };
    const auto it = costs.find(item);
    return it == costs.end() ? -1 : it->second;
}
static int JsonInt(const std::string& body, const std::string& key, int fallback = -1) {
    const std::string needle = "\"" + key + "\"";
    auto p = body.find(needle);
    if (p == std::string::npos) return fallback;
    p = body.find(':', p + needle.size());
    if (p == std::string::npos) return fallback;
    ++p;
    while (p < body.size() && std::isspace((unsigned char)body[p])) ++p;
    try { return std::stoi(body.substr(p)); } catch (...) { return fallback; }
}
static bool JsonBool(const std::string& body, const std::string& key, bool fallback = false) {
    const std::string needle = "\"" + key + "\"";
    auto p = body.find(needle);
    if (p == std::string::npos) return fallback;
    p = body.find(':', p + needle.size());
    if (p == std::string::npos) return fallback;
    ++p;
    while (p < body.size() && std::isspace((unsigned char)body[p])) ++p;
    if (body.compare(p, 4, "true") == 0) return true;
    if (body.compare(p, 5, "false") == 0) return false;
    return fallback;
}
static void ParseGsi(const std::string& body) {
    GameState next;
    next.connected = true;
    next.map = JsonString(body, "name");
    next.gameTime = JsonInt(body, "game_time", -1);
    next.player = JsonString(body, "name"); // overwritten below if player.name is present
    // Locate the player object to avoid confusing map.name with player.name.
    auto pp = body.find("\"player\"");
    if (pp != std::string::npos) {
        auto end = body.find('}', pp);
        if (end != std::string::npos) {
            auto playerObj = body.substr(pp, end - pp + 1);
            auto n = JsonString(playerObj, "name");
            if (!n.empty()) next.player = n;
            next.team = Lower(JsonString(playerObj, "team"));
            next.health = JsonInt(playerObj, "health");
            next.maxHealth = JsonInt(playerObj, "max_health");
            next.mana = JsonInt(playerObj, "mana");
            next.maxMana = JsonInt(playerObj, "max_mana");
            next.level = JsonInt(playerObj, "level");
            next.gold = JsonInt(playerObj, "gold");
            next.reliableGold = JsonInt(playerObj, "gold_reliable");
            next.unreliableGold = JsonInt(playerObj, "gold_unreliable");
            next.gpm = JsonInt(playerObj, "gold_per_min");
            next.xpm = JsonInt(playerObj, "xp_per_min");
            next.kills = JsonInt(playerObj, "kills");
            next.deaths = JsonInt(playerObj, "deaths");
            next.assists = JsonInt(playerObj, "assists");
            next.lastHits = JsonInt(playerObj, "last_hits");
            next.denies = JsonInt(playerObj, "denies");
            next.buybackCost = JsonInt(playerObj, "buyback_cost");
            next.buybackCooldown = JsonInt(playerObj, "buyback_cooldown");
            next.respawnSeconds = JsonInt(playerObj, "respawn_seconds");
        }
    }
    const std::string heroObj = JsonObject(body, "hero");
    if (!heroObj.empty()) {
        next.heroAliveKnown = heroObj.find("\"alive\"") != std::string::npos;
        next.heroAlive = JsonBool(heroObj, "alive", false);
        next.silenced = JsonBool(heroObj, "silenced", false);
        next.stunned = JsonBool(heroObj, "stunned", false);
        next.disarmed = JsonBool(heroObj, "disarmed", false);
        next.magicImmune = JsonBool(heroObj, "magicimmune", false);
        next.smoked = JsonBool(heroObj, "smoked", false);
    }
    // GSI has no authoritative net-worth field; estimate current gold + known item costs.
    const std::string itemsObj = JsonObject(body, "items");
    if (!itemsObj.empty() && next.gold >= 0) {
        int itemValue = 0;
        const std::regex itemNameRe(R"rx("name"\s*:\s*"([^"]+)")rx");
        for (std::sregex_iterator it(itemsObj.begin(), itemsObj.end(), itemNameRe), end; it != end; ++it) {
            const std::string itemName = (*it)[1].str();
            if (itemName.empty() || itemName == "empty") continue;
            const int cost = ItemApproxCost(itemName);
            if (cost >= 0) itemValue += cost;
            else ++next.unknownItemCount;
        }
        next.estimatedNetWorth = next.gold + itemValue;
    }
    if (next.map.empty()) next.map = "Dota 2";
    next.lastUpdate = "Receiving live GSI data";
    next.lastPacket = std::chrono::steady_clock::now();
    std::lock_guard<std::mutex> lock(g_stateMutex);
    if (next.gameTime >= 0 && g_state.gameTime >= 0 && next.gameTime < g_state.gameTime) {
        g_lastWisdomMark = -1;
    }
    if (g_wisdomAlerts && next.gameTime >= 420 && g_state.gameTime >= 0 && next.gameTime >= g_state.gameTime) {
        const int mark = (next.gameTime / 420) * 420;
        if (mark > g_lastWisdomMark && g_state.gameTime < mark && next.gameTime >= mark) {
            g_lastWisdomMark = mark;
            g_wisdomNoticeUntil = std::chrono::steady_clock::now() + std::chrono::seconds(8);
            Beep(1100, 180);
            Beep(1450, 220);
        }
    }
    ultimate::LiveSample sample;
    sample.gameTime = next.gameTime; sample.gpm = next.gpm; sample.xpm = next.xpm;
    sample.gold = next.gold; sample.health = next.health; sample.lastHits = next.lastHits;
    sample.denies = next.denies; sample.deaths = next.deaths;
    g_analytics.Record(sample);
    SaveHistorySample(sample);
    g_state = std::move(next);
}
// Forward the already-accepted GSI payload to the optional Electron overlay.
// The main companion remains the sole listener on port 3000; Electron listens on 3001.
static void ForwardGsiToElectron(const std::string& body) {
    SOCKET target = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (target == INVALID_SOCKET) return;
    sockaddr_in dest{};
    dest.sin_family = AF_INET;
    dest.sin_port = htons(3001);
    dest.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (connect(target, (sockaddr*)&dest, sizeof(dest)) == 0) {
        const std::string header = "POST /gsi HTTP/1.1\r\nHost: 127.0.0.1:3001\r\nContent-Type: application/json\r\nContent-Length: " +
            std::to_string(body.size()) + "\r\nConnection: close\r\n\r\n";
        const std::string payload = header + body;
        size_t sent = 0;
        while (sent < payload.size()) {
            int n = send(target, payload.data() + sent, (int)(payload.size() - sent), 0);
            if (n <= 0) break;
            sent += (size_t)n;
        }
    }
    shutdown(target, SD_BOTH);
    closesocket(target);
}

static void GsiServer() {
    WSADATA wsa{};
    if (WSAStartup(MAKEWORD(2,2), &wsa) != 0) return;
    SOCKET server = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (server == INVALID_SOCKET) { WSACleanup(); return; }
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(3000);
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    int reuse = 1;
    setsockopt(server, SOL_SOCKET, SO_REUSEADDR, (const char*)&reuse, sizeof(reuse));
    if (bind(server, (sockaddr*)&addr, sizeof(addr)) == SOCKET_ERROR || listen(server, 8) == SOCKET_ERROR) {
        closesocket(server); WSACleanup(); return;
    }
    while (g_running) {
        SOCKET client = accept(server, nullptr, nullptr);
        if (client == INVALID_SOCKET) { if (!g_running) break; continue; }
        std::string request;
        char buffer[4096];
        int n = 0;
        while ((n = recv(client, buffer, sizeof(buffer), 0)) > 0) {
            request.append(buffer, buffer + n);
            if (request.find("\r\n\r\n") != std::string::npos) {
                auto headerEnd = request.find("\r\n\r\n");
                auto cl = request.find("Content-Length:");
                if (cl == std::string::npos) break;
                cl += 15;
                while (cl < request.size() && request[cl] == ' ') ++cl;
                int length = 0;
                try { length = std::stoi(request.substr(cl)); } catch (...) {}
                if ((int)request.size() >= (int)headerEnd + 4 + length) break;
            }
            if (request.size() > 1024 * 1024) break;
        }
        auto split = request.find("\r\n\r\n");
        if (split != std::string::npos) {
            auto body = request.substr(split + 4);
            ParseGsi(body);\n            ForwardGsiToElectron(body);
        }
        const char response[] = "HTTP/1.1 200 OK\r\nContent-Length: 2\r\nConnection: close\r\n\r\nOK";
        send(client, response, (int)sizeof(response)-1, 0);
        shutdown(client, SD_BOTH);
        closesocket(client);
    }
    closesocket(server);
    WSACleanup();
}

static void CreateRenderTarget() {
    ID3D11Texture2D* backBuffer = nullptr;
    if (SUCCEEDED(g_swapChain->GetBuffer(0, IID_PPV_ARGS(&backBuffer)))) {
        g_device->CreateRenderTargetView(backBuffer, nullptr, &g_rtv);
        backBuffer->Release();
    }
}
static void CleanupRenderTarget() { if (g_rtv) { g_rtv->Release(); g_rtv = nullptr; } }
static bool CreateDeviceD3D(HWND hwnd) {
    DXGI_SWAP_CHAIN_DESC sd{};
    sd.BufferCount = 2;
    sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.BufferDesc.RefreshRate.Numerator = 60;
    sd.BufferDesc.RefreshRate.Denominator = 1;
    sd.Flags = DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.OutputWindow = hwnd;
    sd.SampleDesc.Count = 1;
    sd.Windowed = TRUE;
    sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
    UINT flags = 0;
#if defined(_DEBUG)
    flags |= D3D11_CREATE_DEVICE_DEBUG;
#endif
    D3D_FEATURE_LEVEL levels[] = { D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_0 };
    D3D_FEATURE_LEVEL obtained{};
    HRESULT hr = D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, flags,
        levels, 2, D3D11_SDK_VERSION, &sd, &g_swapChain, &g_device, &obtained, &g_context);
    if (FAILED(hr)) return false;
    CreateRenderTarget();
    return g_rtv != nullptr;
}
static void CleanupDeviceD3D() {
    CleanupRenderTarget();
    if (g_swapChain) { g_swapChain->Release(); g_swapChain = nullptr; }
    if (g_context) { g_context->Release(); g_context = nullptr; }
    if (g_device) { g_device->Release(); g_device = nullptr; }
}
static LRESULT WINAPI WndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (ImGui_ImplWin32_WndProcHandler(hWnd, msg, wParam, lParam)) return 1;
    switch (msg) {
    case WM_SIZE:
        if (g_device && wParam != SIZE_MINIMIZED && LOWORD(lParam) > 0 && HIWORD(lParam) > 0) {
            CleanupRenderTarget();
            if (SUCCEEDED(g_swapChain->ResizeBuffers(0, (UINT)LOWORD(lParam), (UINT)HIWORD(lParam), DXGI_FORMAT_UNKNOWN, 0)))
                CreateRenderTarget();
        }
        return 0;
    case WM_GETMINMAXINFO: {
        auto* limits = reinterpret_cast<MINMAXINFO*>(lParam);
        limits->ptMinTrackSize.x = 520;
        limits->ptMinTrackSize.y = 420;
        return 0;
    }
    case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(hWnd, msg, wParam, lParam);
}

static void LaunchBundledOverlay() {
    wchar_t modulePath[MAX_PATH]{};
    const DWORD length = GetModuleFileNameW(nullptr, modulePath, MAX_PATH);
    if (!length || length >= MAX_PATH) return;
    const std::filesystem::path overlayExe = std::filesystem::path(modulePath).parent_path()
        / L"overlay" / L"DotaHelperOverlay.exe";
    if (!std::filesystem::exists(overlayExe)) return;
    std::wstring command = L"\"" + overlayExe.wstring() + L"\"";
    const std::wstring workingDirectory = overlayExe.parent_path().wstring();
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    if (CreateProcessW(overlayExe.c_str(), command.data(), nullptr, nullptr, FALSE,
        CREATE_NO_WINDOW, nullptr, workingDirectory.c_str(), &si, &pi)) {
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    }
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int) {
    LaunchBundledOverlay();
    std::thread gsi(GsiServer);
    WNDCLASSEXW wc{ sizeof(wc), CS_CLASSDC, WndProc, 0, 0, instance, nullptr, nullptr, nullptr, nullptr,
                    L"DotaHelperByPeellOverlay", nullptr };
    RegisterClassExW(&wc);
    // Standalone desktop application window (not an in-game overlay).
    // Standard Windows frame provides title bar, minimize/maximize and user resizing.
    g_hwnd = CreateWindowExW(0,
        wc.lpszClassName, L"DotaHelperByPeell — Dota 2 Companion",
        WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT, CW_USEDEFAULT, 920, 760,
        nullptr, nullptr, wc.hInstance, nullptr);
    if (!CreateDeviceD3D(g_hwnd)) {
        CleanupDeviceD3D(); DestroyWindow(g_hwnd); g_running = false;
        closesocket(INVALID_SOCKET); if (gsi.joinable()) gsi.detach(); return 1;
    }
    ShowWindow(g_hwnd, SW_SHOWDEFAULT);
    UpdateWindow(g_hwnd);
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGui::StyleColorsDark();
    ImGui::GetIO().IniFilename = nullptr;
    ImGuiStyle& style = ImGui::GetStyle();
    style.WindowRounding = 10.0f; style.ChildRounding = 9.0f;
    style.FrameRounding = 6.0f; style.GrabRounding = 6.0f;
    style.PopupRounding = 10.0f; style.ScrollbarRounding = 10.0f;
    style.WindowPadding = ImVec2(16, 14); style.FramePadding = ImVec2(10, 7);
    style.ItemSpacing = ImVec2(11, 10); style.ItemInnerSpacing = ImVec2(8, 7);
    style.WindowBorderSize = 0.0f; style.FrameBorderSize = 0.0f; style.IndentSpacing = 18.0f;
    ImVec4* colors = style.Colors;
    colors[ImGuiCol_WindowBg] = ImVec4(0.025f,0.028f,0.040f,0.99f);
    colors[ImGuiCol_ChildBg] = ImVec4(0.055f,0.060f,0.078f,0.98f);
    colors[ImGuiCol_Border] = ImVec4(0.16f,0.20f,0.28f,0.55f);
    colors[ImGuiCol_Text] = ImVec4(0.91f,0.94f,0.98f,1);
    colors[ImGuiCol_TextDisabled] = ImVec4(0.48f,0.55f,0.66f,1);
    colors[ImGuiCol_FrameBg] = ImVec4(0.10f,0.13f,0.19f,1);
    colors[ImGuiCol_FrameBgHovered] = ImVec4(0.14f,0.19f,0.27f,1);
    colors[ImGuiCol_CheckMark] = ImVec4(0.30f,0.82f,0.67f,1);
    colors[ImGuiCol_Button] = ImVec4(0.12f,0.28f,0.29f,1);
    colors[ImGuiCol_ButtonHovered] = ImVec4(0.16f,0.40f,0.38f,1);
    colors[ImGuiCol_Header] = ImVec4(0.12f,0.24f,0.27f,1);
    colors[ImGuiCol_PlotHistogram] = ImVec4(0.30f,0.82f,0.67f,1);
    colors[ImGuiCol_Separator] = ImVec4(0.18f,0.23f,0.31f,0.85f);
    ImGui_ImplWin32_Init(g_hwnd);
    ImGui_ImplDX11_Init(g_device, g_context);

    LoadAppSettings();
    std::thread([] { while (g_running) { dotabuff::RefreshMeta(); for (int i = 0; i < 1800 && g_running; ++i) Sleep(1000); } }).detach();
    bool show = true;
    MSG msg{};
    while (msg.message != WM_QUIT) {
        while (PeekMessageW(&msg, nullptr, 0U, 0U, PM_REMOVE)) { TranslateMessage(&msg); DispatchMessageW(&msg); }
        if (GetAsyncKeyState(VK_F7) & 1) {
            show = !show;
            ShowWindow(g_hwnd, show ? SW_SHOW : SW_HIDE);
        }
        if (!show) { Sleep(10); continue; }

        ImGui_ImplDX11_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();
        const ImVec2 clientSize = ImGui::GetIO().DisplaySize;
        ImGui::SetNextWindowPos(ImVec2(0, 0), ImGuiCond_Always);
        ImGui::SetNextWindowSize(clientSize, ImGuiCond_Always);
        ImGui::GetIO().FontGlobalScale = g_uiScale;
        ImGuiStyle& liveStyle = ImGui::GetStyle();
        liveStyle.Alpha = g_uiOpacity;
        liveStyle.WindowPadding = g_compactDensity ? ImVec2(12, 10) : ImVec2(20, 18);
        liveStyle.ItemSpacing = g_compactDensity ? ImVec2(7, 6) : ImVec2(11, 10);
        ImVec4* liveColors = liveStyle.Colors;
        if (g_theme == 1) {
            liveColors[ImGuiCol_WindowBg] = ImVec4(0.055f,0.035f,0.085f,0.97f);
            liveColors[ImGuiCol_ChildBg] = ImVec4(0.10f,0.065f,0.15f,0.92f);
            liveColors[ImGuiCol_Button] = ImVec4(0.28f,0.14f,0.40f,1);
            liveColors[ImGuiCol_ButtonHovered] = ImVec4(0.40f,0.20f,0.56f,1);
            liveColors[ImGuiCol_CheckMark] = ImVec4(0.78f,0.48f,1.0f,1);
        } else if (g_theme == 2) {
            liveColors[ImGuiCol_WindowBg] = ImVec4(0.055f,0.065f,0.07f,0.97f);
            liveColors[ImGuiCol_ChildBg] = ImVec4(0.085f,0.10f,0.11f,0.92f);
            liveColors[ImGuiCol_Button] = ImVec4(0.22f,0.25f,0.27f,1);
            liveColors[ImGuiCol_ButtonHovered] = ImVec4(0.32f,0.37f,0.39f,1);
            liveColors[ImGuiCol_CheckMark] = ImVec4(0.80f,0.85f,0.88f,1);
        } else {
            liveColors[ImGuiCol_WindowBg] = ImVec4(0.035f,0.047f,0.075f,0.97f);
            liveColors[ImGuiCol_ChildBg] = ImVec4(0.065f,0.082f,0.12f,0.92f);
            liveColors[ImGuiCol_Button] = ImVec4(0.12f,0.28f,0.29f,1);
            liveColors[ImGuiCol_ButtonHovered] = ImVec4(0.16f,0.40f,0.38f,1);
            liveColors[ImGuiCol_CheckMark] = ImVec4(0.30f,0.82f,0.67f,1);
        }
        const ImVec4 accent = ImVec4(g_accent[0], g_accent[1], g_accent[2], 1.0f);
        liveColors[ImGuiCol_CheckMark] = accent;
        liveColors[ImGuiCol_SliderGrab] = accent;
        liveColors[ImGuiCol_SliderGrabActive] = ImVec4(accent.x * 0.82f, accent.y * 0.82f, accent.z * 0.82f, 1.0f);
        liveColors[ImGuiCol_Button] = ImVec4(accent.x * 0.30f, accent.y * 0.30f, accent.z * 0.30f, 1.0f);
        liveColors[ImGuiCol_ButtonHovered] = ImVec4(accent.x * 0.48f, accent.y * 0.48f, accent.z * 0.48f, 1.0f);
        liveColors[ImGuiCol_Header] = ImVec4(accent.x * 0.28f, accent.y * 0.28f, accent.z * 0.28f, 1.0f);
        liveColors[ImGuiCol_HeaderHovered] = ImVec4(accent.x * 0.42f, accent.y * 0.42f, accent.z * 0.42f, 1.0f);
        ImGui::Begin("DotaHelperByPeell", nullptr, ImGuiWindowFlags_NoCollapse);
        GameState s;
        ultimate::AnalyticsSnapshot analytics;
        { std::lock_guard<std::mutex> lock(g_stateMutex); s = g_state; analytics = g_analytics.GetSnapshot(); }
        const bool liveConnected = s.connected && s.lastPacket.time_since_epoch().count() != 0 &&
            (std::chrono::steady_clock::now() - s.lastPacket) < std::chrono::seconds(5);

        // YouTube-inspired desktop shell: persistent left navigation + top command bar.
        ImGui::BeginChild("left_navigation", ImVec2(184.0f, 0.0f), true);
        ImGui::TextColored(ImVec4(g_accent[0], g_accent[1], g_accent[2], 1.0f), "◈  DOTAHELPER");
        ImGui::TextDisabled("DOTAHELPER  /  OVERPLUS-INSPIRED");
        ImGui::Spacing(); ImGui::Separator(); ImGui::Spacing();
        const char* navLabels[] = { "⌂  Обзор / Dota Plus", "⚔  Meta Tracker", "◈  AI Coach", "✦  Косметика и моды", "⚙  Настройки" };
        for (int tab = 0; tab < IM_ARRAYSIZE(navLabels); ++tab) {
            if (g_activeTab == tab) {
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(g_accent[0] * 0.36f, g_accent[1] * 0.36f, g_accent[2] * 0.36f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1,1,1,1));
            }
            if (ImGui::Button(navLabels[tab], ImVec2(-1.0f, 39.0f))) g_activeTab = tab;
            if (g_activeTab == tab) ImGui::PopStyleColor(2);
            ImGui::Spacing();
        }
        ImGui::SetCursorPosY(ImGui::GetWindowHeight() - 92.0f);
        ImGui::Separator();
        ImGui::TextDisabled("CONNECTION");
        ImGui::TextColored(liveConnected ? ImVec4(0.30f,0.86f,0.68f,1) : ImVec4(0.95f,0.66f,0.30f,1),
            "%s", liveConnected ? "● CONNECTED" : "● WAITING");
        ImGui::TextDisabled("GSI 127.0.0.1:3000");
        ImGui::EndChild();
        ImGui::SameLine(0.0f, 14.0f);
        ImGui::BeginChild("main_workspace", ImVec2(0.0f, 0.0f), false);
        const char* sectionNames[] = { "DOTA PLUS STYLE", "META TRACKER", "AI COACH", "COSMETICS", "SETTINGS" };
        ImGui::BeginChild("top_command_bar", ImVec2(0.0f, 58.0f), true);
        ImGui::TextColored(ImVec4(g_accent[0], g_accent[1], g_accent[2], 1.0f), "DOTA 2 COMPANION");
        ImGui::SameLine();
        ImGui::TextDisabled("/  %s", sectionNames[g_activeTab]);
        ImGui::SameLine(ImGui::GetWindowWidth() - 270.0f);
        if (ImGui::Button("▶  PLAY DOTA 2", ImVec2(142.0f, 30.0f))) LaunchDota2();
        ImGui::SameLine();
        ImGui::TextColored(liveConnected ? ImVec4(0.30f,0.86f,0.68f,1) : ImVec4(0.95f,0.66f,0.30f,1),
            "%s", liveConnected ? "● LIVE" : "● OFFLINE");
        ImGui::EndChild();
        ImGui::Spacing();
        if (g_activeTab == 0) {
        ImGui::BeginChild("player_card", ImVec2(0, 62), true);
        ImGui::TextDisabled("CURRENT PLAYER");
        ImGui::Text("%s", s.player.c_str());
        ImGui::SameLine(ImGui::GetWindowWidth() - 105.0f);
        if (s.level >= 0) ImGui::TextColored(ImVec4(0.48f,0.75f,1.0f,1), "LEVEL %d", s.level);
        ImGui::TextDisabled("%s", s.map.c_str());
        if (s.team == "radiant" || s.team == "dire") {
            const char* enemyTeam = s.team == "radiant" ? "DIRE" : "RADIANT";
            ImGui::TextColored(ImVec4(0.38f,0.82f,0.68f,1), "YOUR TEAM: %s", s.team == "radiant" ? "RADIANT" : "DIRE");
            ImGui::SameLine();
            ImGui::TextDisabled("| ENEMY: %s", enemyTeam);
        } else ImGui::TextDisabled("Team: waiting for GSI player.team");
        if (s.gameTime >= 0) {
            const int nextMark = ((s.gameTime / 420) + 1) * 420;
            const int remaining = nextMark - s.gameTime;
            ImGui::Text("GAME TIME  %02d:%02d", s.gameTime / 60, s.gameTime % 60);
            ImGui::TextColored(ImVec4(0.55f,0.82f,1.0f,1), "Wisdom Rune schedule: %02d:%02d remaining", remaining / 60, remaining % 60);
        } else {
            ImGui::TextDisabled("Game clock: waiting for GSI map data");
        }
        if (std::chrono::steady_clock::now() < g_wisdomNoticeUntil) {
            ImGui::Spacing();
            ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.18f,0.29f,0.13f,0.98f));
            ImGui::BeginChild("wisdom_alert", ImVec2(0,48), true);
            ImGui::TextColored(ImVec4(0.78f,1.0f,0.52f,1), "WISDOM RUNE — SCHEDULE CHECK");
            ImGui::TextDisabled("Schedule reminder only; GSI does not confirm rune pickup.");
            ImGui::EndChild();
            ImGui::PopStyleColor();
        }
        ImGui::EndChild();
        ImGui::Spacing();
        ImGui::Separator();
        }
        if (g_activeTab == 1) {
        ImGui::Text("CURRENT META  /  DOTABUFF");
        auto meta = dotabuff::GetSnapshot();
        const std::string metaLine = meta.status + (meta.updated.empty() ? "" : "  |  updated " + meta.updated);
        ImGui::TextDisabled("%s", metaLine.c_str());
        if (ImGui::Button("REFRESH META", ImVec2(130, 27)) && !meta.loading) {
            std::thread([] { dotabuff::RefreshMeta(); }).detach();
        }
        ImGui::SameLine();
        ImGui::TextDisabled("Top heroes by win rate");
        if (meta.meta.empty()) {
            ImGui::TextWrapped("Meta data will appear after Dotabuff responds. The app does not use a stale built-in tier list.");
        } else {
            const int count = (std::min)(5, (int)meta.meta.size());
            for (int i = 0; i < count; ++i) {
                const auto& h = meta.meta[i];
                ImGui::BulletText("%s  |  WR %.2f%%  |  Pick %.2f%%", h.name.c_str(), h.winRate, h.pickRate);
            }
        }
        ImGui::Separator();
        ImGui::Text("DRAFT COUNTER ADVISOR");
        if (s.team == "radiant" || s.team == "dire") {
            ImGui::TextDisabled("Detected side: %s. Enemy side: %s",
                s.team == "radiant" ? "Radiant" : "Dire",
                s.team == "radiant" ? "Dire" : "Radiant");
        } else {
            ImGui::TextDisabled("Side is not known yet; waiting for GSI.");
        }
        ImGui::TextDisabled("Enemy heroes visible to you, entered manually (comma-separated).");
        ImGui::SetNextItemWidth(-1);
        ImGui::InputText("Enemy picks##enemy_draft", g_enemyDraft, sizeof(g_enemyDraft));
        ImGui::TextDisabled("Your known allies (optional; manual input, not fetched from hidden draft data).");
        ImGui::SetNextItemWidth(-1);
        ImGui::InputText("Ally picks##ally_draft", g_allyDraft, sizeof(g_allyDraft));
        const char* roles[] = { "Any role", "Carry", "Mid", "Offlane", "Soft Support", "Hard Support" };
        ImGui::SetNextItemWidth(190.0f);
        ImGui::Combo("Preferred role", &g_preferredRole, roles, IM_ARRAYSIZE(roles));
        if (g_allyDraft[0] != '\0')
            ImGui::TextDisabled("Allied draft context: %s", g_allyDraft);
        ImGui::TextDisabled("Role is a planning preference; Dotabuff matchup tables do not expose reliable role-filtered counters.");
        if (ImGui::CollapsingHeader("Draft Lab 3.0 / team plan")) {
            const char* conditions[] = { "Balanced", "Early pressure", "Team fight", "Pick-off", "Late game" };
            ImGui::Combo("Win condition", &g_draftWinCondition, conditions, IM_ARRAYSIZE(conditions));
            ImGui::TextDisabled("Manual composition checklist — not inferred from hidden picks.");
            ImGui::Checkbox("Need initiation", &g_draftNeedsInitiation);
            ImGui::SameLine(); ImGui::Checkbox("Need frontline", &g_draftNeedsFrontline);
            ImGui::Checkbox("Need reliable disable", &g_draftNeedsDisable);
            ImGui::SameLine(); ImGui::Checkbox("Need wave clear", &g_draftNeedsWaveclear);
            ImGui::SetNextItemWidth(-1);
            ImGui::InputText("Team plan notes", g_draftPlanNotes, sizeof(g_draftPlanNotes));
            const char* plans[] = { "Balance damage and control", "Group for early objectives", "Play around team-fight cooldowns", "Create pick-off opportunities", "Protect scaling cores and extend safely" };
            ImGui::TextWrapped("Planning prompt: %s", plans[g_draftWinCondition]);
        }
        if (ImGui::Button("ANALYZE DRAFT", ImVec2(170, 30)) &&
            (g_enemyDraft[0] != '\0' || g_allyDraft[0] != '\0') && !meta.loading) {
            const std::string draft = g_enemyDraft;
            const std::string allies = g_allyDraft;
            std::thread([draft, allies] {
                if (!draft.empty()) dotabuff::RefreshCounters(draft);
                if (!allies.empty()) dotabuff::RefreshSynergy(allies);
            }).detach();
        }
        auto advice = dotabuff::GetSnapshot();
        if (!advice.counters.empty()) {
            ImGui::TextDisabled("Dotabuff counters aggregated across entered enemy heroes:");
            const int count = (std::min)(5, (int)advice.counters.size());
            for (int i = 0; i < count; ++i) {
                const auto& h = advice.counters[i];
                ImGui::BulletText("%s  |  avg. disadvantage %.2f%%  |  %d matchup(s)",
                    h.name.c_str(), h.disadvantage, h.samples);
            }
        } else {
            ImGui::TextWrapped("Enter visible enemy picks and analyze. Recommendations use each enemy hero's Dotabuff 'Worst Versus' matchup table; this is statistical guidance, not a guaranteed counter.");
        }
        if (!advice.synergies.empty()) {
            ImGui::TextDisabled("ALLY SYNERGY  /  DOTABUFF BEST WITH");
            const int synergyCount = (std::min)(5, (int)advice.synergies.size());
            for (int i = 0; i < synergyCount; ++i) {
                const auto& h = advice.synergies[i];
                ImGui::BulletText("%s  |  avg. listed win rate %.2f%%  |  %d ally matchup(s)",
                    h.name.c_str(), h.winRate, h.samples);
            }
        } else if (g_allyDraft[0] != '\0') {
            ImGui::TextDisabled("Allied synergy data will appear when Dotabuff Best With pages are available.");
        }
        ImGui::Spacing();
        }
        if (g_activeTab == 2) {
        if (g_showAnalytics && ImGui::CollapsingHeader("Live Match Analytics 2.0", ImGuiTreeNodeFlags_DefaultOpen)) {
            ImGui::TextDisabled("Local session samples from GSI; history is kept in memory for this session only.");
            ImGui::Text("Session: %d min  |  Samples: %d", analytics.sessionSeconds / 60, (int)analytics.samples.size());
            ImGui::Text("Peak GPM: %s%d   Peak XPM: %s%d", analytics.bestGpm >= 0 ? "" : "—", analytics.bestGpm >= 0 ? analytics.bestGpm : 0, analytics.bestXpm >= 0 ? "" : "—", analytics.bestXpm >= 0 ? analytics.bestXpm : 0);
            std::vector<float> gpmPlot, xpmPlot;
            for (const auto& point : analytics.samples) { if (point.gpm >= 0) gpmPlot.push_back((float)point.gpm); if (point.xpm >= 0) xpmPlot.push_back((float)point.xpm); }
            if (gpmPlot.size() > 1) ImGui::PlotLines("GPM trend", gpmPlot.data(), (int)gpmPlot.size(), 0, nullptr, 0.0f, 900.0f, ImVec2(0, 52));
            if (xpmPlot.size() > 1) ImGui::PlotLines("XPM trend", xpmPlot.data(), (int)xpmPlot.size(), 0, nullptr, 0.0f, 1000.0f, ImVec2(0, 52));
            if (analytics.samples.size() > 1) {
                const auto& first = analytics.samples.front(); const auto& last = analytics.samples.back();
                if (first.lastHits >= 0 && last.lastHits >= 0) ImGui::Text("Last hits gained in tracked window: %d", (std::max)(0, last.lastHits - first.lastHits));
                if (first.gold >= 0 && last.gold >= 0) ImGui::Text("Current gold change in tracked window: %+d", last.gold - first.gold);
            }
        }
        if (g_showPersonalCoach && ImGui::CollapsingHeader("Personal Coach 2.0", ImGuiTreeNodeFlags_DefaultOpen)) {
            ultimate::LiveSample coachSample; coachSample.gameTime=s.gameTime; coachSample.gpm=s.gpm; coachSample.xpm=s.xpm;
            coachSample.gold=s.gold; coachSample.health=s.health; coachSample.lastHits=s.lastHits; coachSample.denies=s.denies; coachSample.deaths=s.deaths;
            const auto tips = ultimate::BuildCoachTips(coachSample, s.heroAlive, s.respawnSeconds);
            for (const auto& tip : tips) {
                ImGui::BulletText("%s", tip.title.c_str());
                ImGui::Indent(); ImGui::TextWrapped("%s", tip.detail.c_str()); ImGui::Unindent();
            }
            ImGui::TextDisabled("Coaching uses simple session heuristics, not pro-player benchmarks or replay-level event analysis.");
        }
        if (g_showBuildAdvisor && ImGui::CollapsingHeader("Smart Build Advisor 2.0", ImGuiTreeNodeFlags_DefaultOpen)) {
            const char* buildRoles[] = { "Any role", "Carry", "Mid", "Offlane", "Soft Support", "Hard Support" };
            ImGui::Combo("Build role", &g_buildRole, buildRoles, IM_ARRAYSIZE(buildRoles));
            ImGui::TextDisabled("Select threats present in the enemy lineup; suggestions are situational item ideas, not a fixed build order.");
            bool magic = (g_buildThreats & ultimate::BurstMagic) != 0;
            bool physical = (g_buildThreats & ultimate::PhysicalDamage) != 0;
            bool disable = (g_buildThreats & ultimate::HeavyDisable) != 0;
            bool healing = (g_buildThreats & ultimate::Healing) != 0;
            bool mobile = (g_buildThreats & ultimate::MobileTargets) != 0;
            if (ImGui::Checkbox("Burst magic", &magic)) { if (magic) g_buildThreats |= ultimate::BurstMagic; else g_buildThreats &= ~ultimate::BurstMagic; }
            ImGui::SameLine(); if (ImGui::Checkbox("Physical damage", &physical)) { if (physical) g_buildThreats |= ultimate::PhysicalDamage; else g_buildThreats &= ~ultimate::PhysicalDamage; }
            if (ImGui::Checkbox("Heavy disables", &disable)) { if (disable) g_buildThreats |= ultimate::HeavyDisable; else g_buildThreats &= ~ultimate::HeavyDisable; }
            ImGui::SameLine(); if (ImGui::Checkbox("Healing / sustain", &healing)) { if (healing) g_buildThreats |= ultimate::Healing; else g_buildThreats &= ~ultimate::Healing; }
            if (ImGui::Checkbox("Mobile targets", &mobile)) { if (mobile) g_buildThreats |= ultimate::MobileTargets; else g_buildThreats &= ~ultimate::MobileTargets; }
            const auto items = ultimate::RecommendItems(g_buildRole, g_buildThreats);
            for (const auto& item : items) { ImGui::BulletText("%s", item.name); ImGui::Indent(); ImGui::TextWrapped("%s", item.purpose); ImGui::Unindent(); }
            if (items.empty()) ImGui::TextDisabled("No suggestions match this role/threat combination. Try Any role or select another threat.");
            ImGui::TextDisabled("Verify item effects, costs and patch relevance in the current Dota 2 version before buying.");
        }
        ImGui::Separator();
        if (ImGui::CollapsingHeader("Match History / Local Analytics", ImGuiTreeNodeFlags_DefaultOpen)) {
            ImGui::Text("Saved GSI samples: %d", HistoryRowCount());
            ImGui::TextDisabled("Stored locally in %%LOCALAPPDATA%%\\DotaHelperByPeell\\match_history.csv (one sample every 30 game seconds).");
        }
        }
        if (g_activeTab == 0) {
        ImGui::Text("PLAYER ECONOMY  /  DOTA PLUS STYLE");
        ImGui::BeginChild("economy_card", ImVec2(0, 86), true);
        if (s.estimatedNetWorth >= 0)
            ImGui::TextColored(ImVec4(0.95f,0.79f,0.35f,1), "EST. NET WORTH  %d", s.estimatedNetWorth);
        else ImGui::TextDisabled("EST. NET WORTH  Waiting for GSI item data");
        ImGui::SameLine(ImGui::GetWindowWidth() - 135.0f);
        if (s.gold >= 0) ImGui::Text("Gold: %d", s.gold);
        ImGui::Columns(2, "economy_cols", false);
        if (s.gpm >= 0) ImGui::Text("GPM  %d", s.gpm);
        else ImGui::TextDisabled("GPM  —");
        ImGui::NextColumn();
        if (s.xpm >= 0) ImGui::Text("XPM / OPM  %d", s.xpm);
        else ImGui::TextDisabled("XPM / OPM  —");
        ImGui::Columns(1);
        if (s.unknownItemCount > 0)
            ImGui::TextDisabled("Estimate excludes %d unknown item(s).", s.unknownItemCount);
        else
            ImGui::TextDisabled("Net worth estimate = current gold + known item costs.");
        ImGui::EndChild();
        ImGui::Separator();
        ImGui::Text("LIVE COMPANION  /  MATCH STATUS");
        ImGui::BeginChild("live_status_card", ImVec2(0, 112), true);
        if (s.kills >= 0 && s.deaths >= 0 && s.assists >= 0)
            ImGui::TextColored(ImVec4(0.92f,0.82f,0.48f,1), "K / D / A    %d / %d / %d", s.kills, s.deaths, s.assists);
        else ImGui::TextDisabled("K / D / A    Waiting for GSI player stats");
        if (s.lastHits >= 0 || s.denies >= 0)
            ImGui::Text("Last hits  %d     Denies  %d", s.lastHits, s.denies);
        else ImGui::TextDisabled("Last hits / denies  —");
        if (s.buybackCost >= 0 || s.buybackCooldown > 0) {
            if (s.buybackCooldown > 0)
                ImGui::TextColored(ImVec4(0.98f,0.60f,0.38f,1), "Buyback cooldown  %d sec", s.buybackCooldown);
            else if (s.gold >= s.buybackCost && s.buybackCost >= 0)
                ImGui::TextColored(ImVec4(0.42f,0.86f,0.62f,1), "Buyback cost  %d  / gold available", s.buybackCost);
            else if (s.buybackCost >= 0)
                ImGui::Text("Buyback cost  %d", s.buybackCost);
        } else ImGui::TextDisabled("Buyback data  —");
        if (s.respawnSeconds > 0)
            ImGui::TextColored(ImVec4(0.98f,0.60f,0.38f,1), "Respawn in  %d sec", s.respawnSeconds);
        else if (s.heroAliveKnown)
            ImGui::TextColored(s.heroAlive ? ImVec4(0.42f,0.86f,0.62f,1) : ImVec4(0.98f,0.60f,0.38f,1),
                "%s", s.heroAlive ? "Hero alive" : "Hero dead");
        if (s.silenced || s.stunned || s.disarmed || s.magicImmune || s.smoked) {
            ImGui::TextDisabled("Hero state:");
            if (s.silenced) { ImGui::SameLine(); ImGui::TextColored(ImVec4(1,0.55f,0.42f,1), "SILENCED"); }
            if (s.stunned) { ImGui::SameLine(); ImGui::TextColored(ImVec4(1,0.55f,0.42f,1), "STUNNED"); }
            if (s.disarmed) { ImGui::SameLine(); ImGui::TextColored(ImVec4(1,0.72f,0.40f,1), "DISARMED"); }
            if (s.magicImmune) { ImGui::SameLine(); ImGui::TextColored(ImVec4(0.55f,0.75f,1,1), "MAGIC IMMUNE"); }
            if (s.smoked) { ImGui::SameLine(); ImGui::TextColored(ImVec4(0.65f,0.65f,0.75f,1), "SMOKED"); }
        }
        ImGui::EndChild();
        ImGui::Text("VITALS");
        if (s.health >= 0 && s.maxHealth > 0) {
            ImGui::TextColored(ImVec4(0.98f,0.43f,0.47f,1), "HP   %d / %d", s.health, s.maxHealth);
            ImGui::PushStyleColor(ImGuiCol_PlotHistogram, ImVec4(0.88f,0.29f,0.36f,1));
            ImGui::ProgressBar((float)s.health / (float)s.maxHealth, ImVec2(-1,12), "");
            ImGui::PopStyleColor();
        } else ImGui::TextDisabled("HP   Waiting for player data");
        if (s.mana >= 0 && s.maxMana > 0) {
            ImGui::TextColored(ImVec4(0.40f,0.68f,1.0f,1), "MANA %d / %d", s.mana, s.maxMana);
            ImGui::PushStyleColor(ImGuiCol_PlotHistogram, ImVec4(0.27f,0.55f,0.92f,1));
            ImGui::ProgressBar((float)s.mana / (float)s.maxMana, ImVec2(-1,9), "");
            ImGui::PopStyleColor();
        } else ImGui::TextDisabled("MANA Waiting for player data");
        ImGui::Separator();
        ImGui::Separator();
        }
        if (g_activeTab == 3) {
        if (ImGui::CollapsingHeader("VPK MOD MANAGER  /  DOTA2PORNFX", ImGuiTreeNodeFlags_DefaultOpen)) {
            ImGui::TextWrapped("Install community VPK mods into a separate language folder. Original base game VPK archives are never overwritten.");
            if (ImGui::Button("OPEN DOTA2PORNFX CATALOG", ImVec2(230, 30)))
                ShellExecuteW(nullptr, L"open", L"https://dota2pornfx.blog/", nullptr, nullptr, SW_SHOWNORMAL);
            ImGui::SameLine();
            if (ImGui::Button("BACKGROUND MODS"))
                ShellExecuteW(nullptr, L"open", L"https://dota2pornfx.blog/category/backgrounds/", nullptr, nullptr, SW_SHOWNORMAL);
            if (ImGui::Button("HERO MODS"))
                ShellExecuteW(nullptr, L"open", L"https://dota2pornfx.blog/category/heroes/", nullptr, nullptr, SW_SHOWNORMAL);
            ImGui::SameLine();
            if (ImGui::Button("TOOLS / GUIDES"))
                ShellExecuteW(nullptr, L"open", L"https://dota2pornfx.blog/category/tools/", nullptr, nullptr, SW_SHOWNORMAL);
            ImGui::TextDisabled("Download a VPK in your browser, then import it below. ZIP files must be extracted first.");
            if (ImGui::Button("SELECT DOTA 2 FOLDER", ImVec2(190, 30))) BrowseDotaRoot();
            ImGui::SameLine();
            ImGui::TextWrapped("%s", g_dotaRoot.empty() ? "Not selected" : WideToUtf8(g_dotaRoot).c_str());
            const char* folders[] = { "Russian (dota_russian)", "Custom English (dota_123)" };
            if (ImGui::Combo("Install language folder", &g_vpkLanguage, folders, IM_ARRAYSIZE(folders))) {
                WritePrivateProfileStringW(L"VPK", L"LanguageFolder", g_vpkLanguage == 0 ? L"0" : L"1", AppConfigPath().c_str());
            }
            if (g_vpkLanguage == 0)
                ImGui::TextDisabled("Steam launch option recommended by the mod guide: -language russian");
            else
                ImGui::TextDisabled("Steam launch option for this custom folder: -language 123");
            if (ImGui::Button("IMPORT / INSTALL VPK", ImVec2(190, 34))) ImportVpkFile();
            ImGui::SameLine();
            if (ImGui::Button("OPEN MOD FOLDER")) {
                const auto dir = VpkTargetDirectory();
                if (!dir.empty()) {
                    std::error_code ec; std::filesystem::create_directories(dir, ec);
                    ShellExecuteW(nullptr, L"open", dir.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
                }
            }
            auto installedVpks = ListInstalledVpks();
            if (!installedVpks.empty()) {
                if (g_vpkSelected >= (int)installedVpks.size()) g_vpkSelected = 0;
                auto preview = [](void* data, int index, const char** out) -> bool {
                    auto* list = static_cast<std::vector<std::filesystem::path>*>(data);
                    if (index < 0 || index >= (int)list->size()) return false;
                    static thread_local std::string label;
                    label = (*list)[index].filename().string();
                    *out = label.c_str(); return true;
                };
                ImGui::Combo("Installed VPK", &g_vpkSelected, preview, &installedVpks, (int)installedVpks.size());
                if (ImGui::Button("RESTORE PREVIOUS / REMOVE", ImVec2(220, 32)))
                    RestoreSelectedVpk(installedVpks[g_vpkSelected]);
            } else {
                ImGui::TextDisabled("No VPK mods found in the selected language folder.");
            }
            ImGui::TextWrapped("Status: %s", g_vpkStatus.c_str());
            ImGui::TextDisabled("Backups are stored in %%LOCALAPPDATA%%\\DotaHelperByPeell\\vpk_backups. Mods are community files; review them before use.");
        }
        ImGui::Separator();
        }
        if (g_activeTab == 4) {
        ImGui::Text("APPEARANCE  /  OVERLAY LAYOUT");
        ImGui::Checkbox("Compact interface spacing", &g_compactDensity);
        ImGui::Checkbox("Show Live Match Analytics", &g_showAnalytics);
        ImGui::Checkbox("Show Personal Coach", &g_showPersonalCoach);
        ImGui::Checkbox("Show Smart Build Advisor", &g_showBuildAdvisor);
        ImGui::TextDisabled("Panel visibility and compact spacing are session settings in this prototype.");
        ImGui::TextDisabled("Make the companion feel like your own.");
        const char* themes[] = { "Ember Gold", "Royal Purple", "Graphite" };
        if (ImGui::Combo("Base theme", &g_theme, themes, IM_ARRAYSIZE(themes))) SaveAppSettings();
        if (ImGui::Checkbox("Use custom accent color", &g_customAccent)) SaveAppSettings();
        if (g_customAccent) {
            ImGui::SetNextItemWidth(220.0f);
            if (ImGui::ColorEdit3("Accent color", g_accent, ImGuiColorEditFlags_DisplayRGB | ImGuiColorEditFlags_NoInputs)) SaveAppSettings();
            ImGui::SameLine();
            if (ImGui::Button("Reset accent")) {
                g_accent[0] = 0.92f; g_accent[1] = 0.56f; g_accent[2] = 0.25f;
                SaveAppSettings();
            }
        } else {
            if (g_theme == 1) { g_accent[0] = 0.78f; g_accent[1] = 0.48f; g_accent[2] = 1.0f; }
            else if (g_theme == 2) { g_accent[0] = 0.80f; g_accent[1] = 0.85f; g_accent[2] = 0.88f; }
            else { g_accent[0] = 0.92f; g_accent[1] = 0.56f; g_accent[2] = 0.25f; }
        }
        if (ImGui::SliderFloat("Interface scale", &g_uiScale, 0.80f, 1.25f, "%.0f%%")) SaveAppSettings();
        if (ImGui::SliderFloat("Panel opacity", &g_uiOpacity, 0.55f, 1.0f, "%.0f%%")) SaveAppSettings();
        ImGui::TextDisabled("Settings are saved automatically on change.");
        ImGui::Separator();
        ImGui::Text("FEATURES");
        if (ImGui::Checkbox("Auto launch and close with Dota 2", &g_autoWithDota)) SaveAppSettings();
        if (ImGui::Checkbox("Wisdom Rune schedule reminders (sound + overlay)", &g_wisdomAlerts)) SaveAppSettings();
        if (ImGui::Checkbox("Armlet practice coach (visual hints)", &g_showArmletCoach)) SaveAppSettings();
        if (g_showArmletCoach) {
            ImGui::TextDisabled("ARMLET COACH  /  MANUAL TRAINING");
            ImGui::Text("HP hint threshold");
            if (ImGui::SliderInt("Warn below HP", &g_armletHpThreshold, 100, 1000)) SaveAppSettings();
            if (armlet_coach::EvaluateHealth(s.health, g_armletHpThreshold) == armlet_coach::HealthAdvice::Low) {
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f,0.62f,0.30f,1));
                ImGui::TextWrapped("LOW HP: review your Armlet timing and make the decision manually.");
                ImGui::PopStyleColor();
            } else if (armlet_coach::EvaluateHealth(s.health, g_armletHpThreshold) == armlet_coach::HealthAdvice::Normal) {
                ImGui::TextColored(ImVec4(0.40f,0.82f,0.63f,1), "HP above your reminder threshold.");
            } else {
                ImGui::TextDisabled("HP hint appears when GSI player HP is available.");
            }
            ImGui::Separator();
            ImGui::Text("Manual Armlet state tracker");
            ImGui::TextDisabled("This is your own marker; the app does not read the item's toggle state.");
            if (ImGui::Button(g_armletManualOn ? "MARK ARMLET: ON" : "MARK ARMLET: OFF", ImVec2(190, 34))) {
                g_armletManualOn = !g_armletManualOn;
            }
            ImGui::SameLine();
            ImGui::TextColored(g_armletManualOn ? ImVec4(0.35f,0.86f,0.62f,1) : ImVec4(0.85f,0.68f,0.38f,1),
                "%s (manual)", g_armletManualOn ? "ON" : "OFF");
            ImGui::Separator();
            ImGui::Text("Practice rhythm timer");
            if (ImGui::SliderFloat("Cue interval", &g_armletRhythmSeconds, 0.5f, 3.0f, "%.1f sec")) SaveAppSettings();
            if (!g_armletRhythmTimer.IsRunning()) {
                if (ImGui::Button("START RHYTHM", ImVec2(150, 32))) {
                    g_armletRhythmTimer.Start(g_armletRhythmSeconds);
                }
            } else {
                if (ImGui::Button("STOP RHYTHM", ImVec2(150, 32))) g_armletRhythmTimer.Stop();
                ImGui::SameLine();
                ImGui::Text("Next cue: %.1f s", g_armletRhythmTimer.SecondsUntilCue());
                if (g_armletRhythmTimer.ConsumeCueIfDue(g_armletRhythmSeconds)) {
                    Beep(900, 90);
                }
            }
            ImGui::TextDisabled("Visual/audio cues only. No game input automation or hidden-state access.");
        }
        }
        ImGui::TextDisabled("F7  Hide / show     |     GSI  127.0.0.1:3000");
        ImGui::EndChild(); // main_workspace
        ImGui::End();
        ImGui::Render();
        const float clear[4] = {0,0,0,1};
        g_context->OMSetRenderTargets(1, &g_rtv, nullptr);
        g_context->ClearRenderTargetView(g_rtv, clear);
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
        g_swapChain->Present(1, 0);
    }

    g_running = false;
    ImGui_ImplDX11_Shutdown(); ImGui_ImplWin32_Shutdown(); ImGui::DestroyContext();
    CleanupDeviceD3D(); DestroyWindow(g_hwnd); UnregisterClassW(wc.lpszClassName, instance);
    // accept() may be blocked; closing the listener is handled by process shutdown.
    if (gsi.joinable()) gsi.detach();
    return 0;
}

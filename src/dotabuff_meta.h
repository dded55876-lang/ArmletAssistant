#pragma once
#ifndef ARMLET_DOTABUFF_META_H
#define ARMLET_DOTABUFF_META_H

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <winhttp.h>
#include <string>
#include <vector>
#include <mutex>
#include <regex>
#include <algorithm>
#include <cctype>
#include <map>
#include <cstring>
#include <sstream>
#include <cstdio>

namespace dotabuff {
struct HeroStat {
    std::string name;
    std::string slug;
    double winRate = 0.0;
    double pickRate = 0.0;
};
struct CounterStat {
    std::string name;
    double disadvantage = 0.0;
    int samples = 0;
};
struct SynergyStat {
    std::string name;
    double winRate = 0.0;
    int samples = 0;
};
struct Snapshot {
    std::vector<HeroStat> meta;
    std::vector<CounterStat> counters;
    std::vector<SynergyStat> synergies;
    std::string status = "Not loaded";
    std::string updated = "";
    bool loading = false;
};
inline std::mutex g_mutex;
inline Snapshot g_snapshot;

inline std::string StripTags(std::string s) {
    s = std::regex_replace(s, std::regex("<[^>]*>"), "");
    const std::pair<const char*, const char*> entities[] = {
        {"&amp;", "&"}, {"&#39;", "'"}, {"&quot;", "\""}, {"&#x27;", "'"}, {"&nbsp;", " "}
    };
    for (const auto& e : entities) {
        size_t p = 0;
        while ((p = s.find(e.first, p)) != std::string::npos) {
            s.replace(p, std::strlen(e.first), e.second);
            p += std::strlen(e.second);
        }
    }
    return s;
}
inline bool HttpGet(const std::wstring& path, std::string& output) {
    HINTERNET session = WinHttpOpen(L"ArmletAssistant/1.0 (Dotabuff meta viewer)",
        WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!session) return false;
    WinHttpSetTimeouts(session, 5000, 5000, 7000, 7000);
    HINTERNET connect = WinHttpConnect(session, L"www.dotabuff.com", INTERNET_DEFAULT_HTTPS_PORT, 0);
    if (!connect) { WinHttpCloseHandle(session); return false; }
    HINTERNET request = WinHttpOpenRequest(connect, L"GET", path.c_str(), nullptr,
        WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE);
    if (!request) { WinHttpCloseHandle(connect); WinHttpCloseHandle(session); return false; }
    BOOL ok = WinHttpAddRequestHeaders(request,
        L"Accept: text/html\r\nAccept-Language: en-US,en;q=0.9\r\n",
        (DWORD)-1L, WINHTTP_ADDREQ_FLAG_ADD) &&
        WinHttpSendRequest(request, WINHTTP_NO_ADDITIONAL_HEADERS, 0,
            WINHTTP_NO_REQUEST_DATA, 0, 0, 0) && WinHttpReceiveResponse(request, nullptr);
    DWORD status = 0, statusSize = sizeof(status);
    if (ok) ok = WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
        WINHTTP_HEADER_NAME_BY_INDEX, &status, &statusSize, WINHTTP_NO_HEADER_INDEX) && status == 200;
    output.clear();
    if (ok) {
        DWORD available = 0;
        while (WinHttpQueryDataAvailable(request, &available) && available) {
            std::string chunk(available, '\0');
            DWORD read = 0;
            if (!WinHttpReadData(request, chunk.data(), available, &read) || read == 0) break;
            chunk.resize(read);
            output += chunk;
            if (output.size() > 5 * 1024 * 1024) break;
        }
    }
    WinHttpCloseHandle(request);
    WinHttpCloseHandle(connect);
    WinHttpCloseHandle(session);
    return ok && !output.empty();
}
inline std::vector<HeroStat> ParseMeta(const std::string& html) {
    std::vector<HeroStat> result;
    const std::regex rowRe(R"rx(<tr[^>]*>([\s\S]*?)</tr>)rx", std::regex_constants::icase);
    const std::regex heroRe(R"rx(<a[^>]*href="/heroes/([^"]+)"[^>]*>([\s\S]*?)</a>)rx", std::regex_constants::icase);
    const std::regex pctRe(R"rx(([0-9]+(?:\.[0-9]+)?)%)rx");
    for (std::sregex_iterator it(html.begin(), html.end(), rowRe), end; it != end; ++it) {
        const std::string row = (*it)[1].str();
        std::smatch hero;
        if (!std::regex_search(row, hero, heroRe)) continue;
        std::vector<double> pcts;
        for (std::sregex_iterator pi(row.begin(), row.end(), pctRe), pe; pi != pe; ++pi) {
            try { pcts.push_back(std::stod((*pi)[1].str())); } catch (...) {}
        }
        if (pcts.size() < 2) continue;
        HeroStat h;
        h.slug = hero[1].str();
        h.name = StripTags(hero[2].str());
        h.winRate = pcts[0];
        h.pickRate = pcts.size() >= 4 ? pcts[2] : pcts[1];
        if (!h.name.empty() && h.winRate > 0 && h.winRate <= 100) result.push_back(h);
    }
    return result;
}
inline std::vector<CounterStat> ParseWorstVersus(const std::string& html) {
    std::vector<CounterStat> result;
    const auto section = html.find("Worst Versus");
    if (section == std::string::npos) return result;
    const auto endSection = html.find("Last Updated", section);
    const std::string part = html.substr(section, endSection == std::string::npos ? std::string::npos : endSection - section);
    const std::regex rowRe(R"rx(<tr[^>]*>([\s\S]*?)</tr>)rx", std::regex_constants::icase);
    const std::regex heroRe(R"rx(<a[^>]*href="/heroes/([^"]+)"[^>]*>([\s\S]*?)</a>)rx", std::regex_constants::icase);
    const std::regex pctRe(R"rx(([0-9]+(?:\.[0-9]+)?)%)rx");
    for (std::sregex_iterator it(part.begin(), part.end(), rowRe), end; it != end; ++it) {
        const std::string row = (*it)[1].str();
        std::smatch hero;
        if (!std::regex_search(row, hero, heroRe)) continue;
        std::smatch pct;
        if (!std::regex_search(row, pct, pctRe)) continue;
        CounterStat c;
        c.name = StripTags(hero[2].str());
        try { c.disadvantage = std::stod(pct[1].str()); } catch (...) { continue; }
        if (!c.name.empty() && c.disadvantage > 0) result.push_back(c);
    }
    return result;
}
inline void RefreshMeta() {
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        if (g_snapshot.loading) return;
        g_snapshot.loading = true;
        g_snapshot.status = "Connecting to Dotabuff...";
    }
    std::string html;
    const bool ok = HttpGet(L"/heroes/meta", html);
    auto heroes = ok ? ParseMeta(html) : std::vector<HeroStat>{};
    std::lock_guard<std::mutex> lock(g_mutex);
    g_snapshot.loading = false;
    if (!heroes.empty()) {
        std::sort(heroes.begin(), heroes.end(), [](const HeroStat& a, const HeroStat& b) {
            return a.winRate > b.winRate;
        });
        g_snapshot.meta = std::move(heroes);
        g_snapshot.status = "Live Dotabuff data";
        SYSTEMTIME st{}; GetLocalTime(&st);
        char stamp[64]{};
        sprintf_s(stamp, "%02u:%02u:%02u", st.wHour, st.wMinute, st.wSecond);
        g_snapshot.updated = stamp;
    } else {
        g_snapshot.status = ok ? "Dotabuff page format unavailable" : "Dotabuff unavailable (network / access)";
    }
}
inline std::string Slugify(std::string name) {
    std::string out;
    for (unsigned char c : name) {
        if (std::isalnum(c)) out.push_back((char)std::tolower(c));
        else if ((c == ' ' || c == '-' || c == '_') && !out.empty() && out.back() != '-') out.push_back('-');
    }
    while (!out.empty() && out.back() == '-') out.pop_back();
    return out;
}
inline std::vector<SynergyStat> ParseBestWith(const std::string& html) {
    std::vector<SynergyStat> result;
    const auto section = html.find("Best With");
    if (section == std::string::npos) return result;
    auto endSection = html.find("Worst Versus", section);
    if (endSection == std::string::npos) endSection = html.find("Last Updated", section);
    const std::string part = html.substr(section, endSection == std::string::npos ? std::string::npos : endSection - section);
    const std::regex rowRe(R"rx(<tr[^>]*>([\\s\\S]*?)</tr>)rx", std::regex_constants::icase);
    const std::regex heroRe(R"rx(<a[^>]*href="/heroes/([^"]+)"[^>]*>([\\s\\S]*?)</a>)rx", std::regex_constants::icase);
    const std::regex pctRe(R"rx(([0-9]+(?:\\.[0-9]+)?)%)rx");
    for (std::sregex_iterator it(part.begin(), part.end(), rowRe), end; it != end; ++it) {
        const std::string row = (*it)[1].str();
        std::smatch hero, pct;
        if (!std::regex_search(row, hero, heroRe) || !std::regex_search(row, pct, pctRe)) continue;
        SynergyStat item;
        item.name = StripTags(hero[2].str());
        try { item.winRate = std::stod(pct[1].str()); } catch (...) { continue; }
        if (!item.name.empty() && item.winRate > 0.0 && item.winRate <= 100.0) result.push_back(item);
    }
    return result;
}
inline void RefreshSynergy(const std::string& allyList) {
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        g_snapshot.loading = true;
        g_snapshot.status = "Loading allied synergy pages...";
        g_snapshot.synergies.clear();
    }
    std::map<std::string, SynergyStat> totals;
    std::stringstream ss(allyList);
    std::string ally;
    while (std::getline(ss, ally, ',')) {
        const auto first = ally.find_first_not_of(" \\t");
        const auto last = ally.find_last_not_of(" \\t");
        if (first == std::string::npos) continue;
        ally = ally.substr(first, last - first + 1);
        const std::string slug = Slugify(ally);
        if (slug.empty()) continue;
        std::string html;
        if (!HttpGet(L"/heroes/" + std::wstring(slug.begin(), slug.end()), html)) continue;
        for (const auto& item : ParseBestWith(html)) {
            auto& dst = totals[item.name];
            dst.name = item.name;
            dst.winRate += item.winRate;
            dst.samples += 1;
        }
    }
    std::vector<SynergyStat> result;
    for (auto& kv : totals) {
        kv.second.winRate /= (double)kv.second.samples;
        result.push_back(kv.second);
    }
    std::sort(result.begin(), result.end(), [](const SynergyStat& a, const SynergyStat& b) {
        return a.winRate > b.winRate;
    });
    std::lock_guard<std::mutex> lock(g_mutex);
    g_snapshot.synergies = std::move(result);
    g_snapshot.loading = false;
    g_snapshot.status = g_snapshot.synergies.empty()
        ? "No allied synergy data parsed. Check hero names / Dotabuff access."
        : "Synergy data from Dotabuff Best With tables";
}
inline void RefreshCounters(const std::string& enemyList) {
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        g_snapshot.loading = true;
        g_snapshot.status = "Loading enemy matchup pages...";
        g_snapshot.counters.clear();
    }
    std::map<std::string, CounterStat> totals;
    std::stringstream ss(enemyList);
    std::string enemy;
    while (std::getline(ss, enemy, ',')) {
        const auto first = enemy.find_first_not_of(" \t");
        const auto last = enemy.find_last_not_of(" \t");
        if (first == std::string::npos) continue;
        enemy = enemy.substr(first, last - first + 1);
        const std::string slug = Slugify(enemy);
        if (slug.empty()) continue;
        std::string html;
        if (!HttpGet(L"/heroes/" + std::wstring(slug.begin(), slug.end()), html)) continue;
        for (const auto& c : ParseWorstVersus(html)) {
            auto& dst = totals[c.name];
            dst.name = c.name;
            dst.disadvantage += c.disadvantage;
            dst.samples += 1;
        }
    }
    std::vector<CounterStat> counters;
    for (auto& kv : totals) {
        kv.second.disadvantage /= (double)kv.second.samples;
        counters.push_back(kv.second);
    }
    std::sort(counters.begin(), counters.end(), [](const CounterStat& a, const CounterStat& b) {
        return a.disadvantage > b.disadvantage;
    });
    std::lock_guard<std::mutex> lock(g_mutex);
    g_snapshot.counters = std::move(counters);
    g_snapshot.loading = false;
    g_snapshot.status = g_snapshot.counters.empty()
        ? "No matchup data parsed. Check hero spelling / Dotabuff access."
        : "Counter data from Dotabuff hero matchup pages";
}
inline Snapshot GetSnapshot() {
    std::lock_guard<std::mutex> lock(g_mutex);
    return g_snapshot;
}
} // namespace dotabuff
#endif

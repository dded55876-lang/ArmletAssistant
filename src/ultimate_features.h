#pragma once
#include <algorithm>
#include <chrono>
#include <string>
#include <vector>

namespace ultimate {

struct LiveSample {
    int gameTime = -1;
    int gpm = -1;
    int xpm = -1;
    int gold = -1;
    int health = -1;
    int lastHits = -1;
    int denies = -1;
    int deaths = -1;
};

struct AnalyticsSnapshot {
    std::vector<LiveSample> samples;
    int bestGpm = -1;
    int bestXpm = -1;
    int sessionSeconds = 0;
};

class SessionAnalytics {
public:
    void Record(const LiveSample& sample) {
        if (sample.gameTime < 0) return;
        if (started_.time_since_epoch().count() == 0)
            started_ = std::chrono::steady_clock::now();
        if (lastGameTime_ >= 0 && sample.gameTime < lastGameTime_) {
            samples_.clear();
            bestGpm_ = -1;
            bestXpm_ = -1;
            started_ = std::chrono::steady_clock::now();
        }
        lastGameTime_ = sample.gameTime;
        if (!samples_.empty() && samples_.back().gameTime == sample.gameTime) {
            samples_.back() = sample;
            return;
        }
        samples_.push_back(sample);
        if (samples_.size() > 180) samples_.erase(samples_.begin());
        if (sample.gpm >= 0) bestGpm_ = (std::max)(bestGpm_, sample.gpm);
        if (sample.xpm >= 0) bestXpm_ = (std::max)(bestXpm_, sample.xpm);
    }

    AnalyticsSnapshot GetSnapshot() const {
        AnalyticsSnapshot out;
        out.samples = samples_;
        out.bestGpm = bestGpm_;
        out.bestXpm = bestXpm_;
        if (started_.time_since_epoch().count() != 0) {
            out.sessionSeconds = (int)std::chrono::duration_cast<std::chrono::seconds>(
                std::chrono::steady_clock::now() - started_).count();
        }
        return out;
    }

private:
    std::vector<LiveSample> samples_;
    int lastGameTime_ = -1;
    int bestGpm_ = -1;
    int bestXpm_ = -1;
    std::chrono::steady_clock::time_point started_{};
};

struct CoachTip {
    std::string title;
    std::string detail;
    int priority = 0;
};

inline std::vector<CoachTip> BuildCoachTips(const LiveSample& s, bool heroAlive, int respawnSeconds) {
    std::vector<CoachTip> tips;
    if (s.gameTime < 0) {
        tips.push_back({"Waiting for live data", "Connect Dota 2 GSI to start session coaching.", 0});
        return tips;
    }
    const int minutes = (std::max)(1, s.gameTime / 60);
    if (s.lastHits >= 0 && minutes >= 8) {
        const int pace = s.lastHits * 60 / minutes;
        if (pace < 35) tips.push_back({"Review lane farm", "Your current last-hit pace is below 35 per minute. Check lane efficiency and missed waves.", 2});
        else if (pace >= 65) tips.push_back({"Strong farm pace", "Your current last-hit pace is 65+ per minute. Keep checking map safety before farming deeper.", 0});
    }
    if (s.gpm >= 0 && minutes >= 12) {
        if (s.gpm < 300) tips.push_back({"Review economy", "GPM is below 300. Check downtime, wave collection and avoidable deaths.", 2});
        else if (s.gpm >= 550) tips.push_back({"High income pace", "Your GPM is 550+. Convert the advantage into objectives with your team.", 0});
    }
    if (s.deaths >= 0 && s.deaths >= 5 && minutes >= 15)
        tips.push_back({"Death review", "You have 5+ deaths. Review the last few deaths for repeated positioning or vision mistakes.", 2});
    if (!heroAlive && respawnSeconds > 0)
        tips.push_back({"Use death time", "Check buyback value, next objective timing and where your team can safely defend.", 1});
    if (s.health >= 0 && s.health < 350)
        tips.push_back({"Low health", "Avoid committing without checking nearby threats and available defensive resources.", 2});
    if (tips.empty())
        tips.push_back({"Stay proactive", "Check the next objective, keep waves pushed safely and spend available gold before the next fight.", 0});
    std::stable_sort(tips.begin(), tips.end(), [](const CoachTip& a, const CoachTip& b) {
        return a.priority > b.priority;
    });
    return tips;
}

struct BuildItem {
    const char* name;
    const char* purpose;
    int threatMask;
    int roleMask;
};

enum Threat : unsigned {
    BurstMagic = 1u << 0,
    PhysicalDamage = 1u << 1,
    HeavyDisable = 1u << 2,
    Healing = 1u << 3,
    MobileTargets = 1u << 4
};

enum Role : int { Any = 0, Carry = 1, Mid = 2, Offlane = 3, SoftSupport = 4, HardSupport = 5 };

inline const std::vector<BuildItem>& BuildCatalog() {
    static const std::vector<BuildItem> items = {
        {"Black King Bar", "Spell immunity window against heavy magic and disables.", BurstMagic | HeavyDisable, 0x3E},
        {"Linken's Sphere", "Single-target spell protection against key initiations.", HeavyDisable, 0x3E},
        {"Lotus Orb", "Dispel and reflect utility against targeted spells.", HeavyDisable | BurstMagic, 0x3C},
        {"Pipe of Insight", "Team protection against sustained magic damage.", BurstMagic, (1 << Offlane) | (1 << SoftSupport) | (1 << HardSupport)},
        {"Shiva's Guard", "Armor and area control against physical pressure and healing.", PhysicalDamage | Healing, (1 << Mid) | (1 << Offlane)},
        {"Heaven's Halberd", "Disarm utility against dangerous right-click cores.", PhysicalDamage, (1 << Mid) | (1 << Offlane)},
        {"Force Staff", "Reposition yourself or an ally away from danger.", HeavyDisable | MobileTargets, (1 << Mid) | (1 << Offlane) | (1 << SoftSupport) | (1 << HardSupport)},
        {"Scythe of Vyse", "Reliable disable to catch elusive targets.", MobileTargets, (1 << Carry) | (1 << Mid) | (1 << Offlane)},
        {"Orchid / Bloodthorn", "Silence pressure against spell-dependent mobile heroes.", MobileTargets, (1 << Carry) | (1 << Mid)},
        {"Spirit Vessel", "Anti-heal pressure against strong sustain and regeneration.", Healing, (1 << Mid) | (1 << Offlane) | (1 << SoftSupport)},
        {"Assault Cuirass", "Team armor and attack-speed aura for physical lineups.", PhysicalDamage, (1 << Carry) | (1 << Offlane)},
        {"Glimmer Cape", "Save and magic resistance utility for an ally.", BurstMagic | HeavyDisable, (1 << SoftSupport) | (1 << HardSupport)}
    };
    return items;
}

inline std::vector<BuildItem> RecommendItems(int role, unsigned threats) {
    std::vector<BuildItem> out;
    for (const auto& item : BuildCatalog()) {
        const bool threatMatch = threats == 0 || (item.threatMask & threats) != 0;
        const bool roleMatch = role == Any || (item.roleMask & (1 << role)) != 0;
        if (threatMatch && roleMatch) out.push_back(item);
    }
    return out;
}

} // namespace ultimate

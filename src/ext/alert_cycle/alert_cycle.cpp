// ============================================================================
// src/ext/alert_cycle/alert_cycle.cpp -- NOT RETAIL. ext.alert_cycle (alert_cycle.h has the contract)
// ============================================================================

#include "ext/alert_cycle/alert_cycle.h"
#include "ext/alert_cycle/alert_order.h"
#include "ext/alert_cycle/building_words.h"

#include "math/Math.h"
#include "Entity/ComponentEntity.h"
#include "Game/EventLog.h"
#include "Game/GameUpdateLoop.h"
#include "Game/Map.h"
#include "Game/PlayerController.h"

#include <algorithm>
#include <unordered_set>
#include <vector>

namespace Ext {
namespace AlertCycle {

namespace {

constexpr int32_t kRedSeverity = 3;     // EventLog's: deaths, fires, disasters
constexpr int32_t kLastEvents = 3;
constexpr int32_t kAmongEntries = 12;   // an older message is no news

const void* g_log = nullptr;            // compared, never read: another town starts from the top
Alert g_last;
bool g_any = false;

void AddEvents(const EventLog& log, std::vector<Alert>& out) {
    const int32_t count = log.entries.GetSize();
    int32_t taken = 0;
    for (int32_t i = count - 1; i >= 0 && i >= count - kAmongEntries && taken < kLastEvents; --i) {
        const EventLogEntry& entry = log.entries.GetData()[i];
        if (entry.severity != kRedSeverity || entry.tileIndex < 0) continue;
        Alert a;
        a.rank = kEventRank;
        a.place = -i;   // the newest first
        a.cell = entry.tileIndex;
        a.words = entry.text._data != nullptr ? entry.text._data : "";
        out.push_back(a);
        ++taken;
    }
}

void AddBuildings(const Map& map, std::vector<Alert>& out) {
    std::unordered_set<const ComponentEntity*> seen;
    const MapCell* cells = map.cells.GetData();
    for (int32_t i = 0; i < map.size * map.size; ++i) {
        const ComponentEntity* entity = cells[i].blocker.Get();
        if (entity == nullptr) entity = cells[i].occupant.Get();
        if (entity == nullptr || !seen.insert(entity).second) continue;
        const char* words = "";
        Alert a;
        a.rank = RankOfMask(IconOf(*entity), &words);
        if (a.rank < 0) continue;
        a.place = i;
        a.cell = i;
        a.words = NameOf(*entity) + ": " + words;
        out.push_back(a);
    }
}

}  // namespace

std::string Next() {
    const GameUpdateLoop* game = GameUpdateLoop::_singleton;
    if (game == nullptr || game->m_game == nullptr || game->m_playerController == nullptr) return std::string();
    if (g_log != game->m_eventNotifier) g_any = false;
    g_log = game->m_eventNotifier;
    std::vector<Alert> list;
    if (game->m_eventNotifier != nullptr) AddEvents(*game->m_eventNotifier, list);
    AddBuildings(*game->m_game, list);
    std::sort(list.begin(), list.end(), Before);
    const int32_t next = After(list, g_last, g_any);
    if (next < 0) {
        g_any = false;
        return "Nothing needs you right now";
    }
    g_last = list[static_cast<size_t>(next)];
    g_any = true;

    // As a message's own button goes there (EventNotifyDialog::NavigateToEvent).
    Map* map = game->m_game;
    const float half = static_cast<float>(map->size >> 1) - 0.5f;
    const float at[3] = { static_cast<float>(g_last.cell % map->size) - half,
                          static_cast<float>(g_last.cell / map->size) - half, 0.0f };
    float ground[3] = { 0.0f, 0.0f, 0.0f };
    map->GetTerrainPos(ground, at, '\0', nullptr);
    game->m_playerController->target = Math::Vector3(ground[0], ground[1], ground[2]);
    return std::to_string(next + 1) + " of " + std::to_string(list.size()) + ": " + g_last.words;
}

}  // namespace AlertCycle
}  // namespace Ext

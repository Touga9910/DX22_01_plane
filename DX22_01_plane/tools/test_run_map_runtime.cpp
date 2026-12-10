#include "../RunMap.h"
#include "../RunProgressController.h"
#include <cassert>
#include <chrono>
#include <cmath>
#include <iostream>
#include <limits>

struct EventPathMetrics
{
    int minimum = 0;
    int maximum = 0;
    int longestSequence = 0;
};

// グラフは階層順のDAGである。生成マップの任意の1経路だけを
// 調べるのではなく、全ての可能な経路を網羅する.
EventPathMetrics MeasureEventPaths(const RunMap& map)
{
    const auto count = map.Nodes().size();
    std::vector<int> minimum(count), maximum(count), sequence(count);
    EventPathMetrics result;
    result.minimum = (std::numeric_limits<int>::max)();
    for (std::size_t index = count; index-- > 0;)
    {
        const auto& node = map.Nodes()[index];
        const bool event = node.type == StageRouteType::Event;
        int childMinimum = node.next.empty() ? 0 : (std::numeric_limits<int>::max)();
        int childMaximum = 0;
        int childSequence = 0;
        for (int next : node.next)
        {
            assert(next > static_cast<int>(index));
            childMinimum = (std::min)(childMinimum, minimum[next]);
            childMaximum = (std::max)(childMaximum, maximum[next]);
            childSequence = (std::max)(childSequence, sequence[next]);
        }
        minimum[index] = childMinimum + (event ? 1 : 0);
        maximum[index] = childMaximum + (event ? 1 : 0);
        sequence[index] = event ? childSequence + 1 : 0;
        result.longestSequence = (std::max)(result.longestSequence, sequence[index]);
    }
    for (int start : map.Available())
    {
        result.minimum = (std::min)(result.minimum, minimum[start]);
        result.maximum = (std::max)(result.maximum, maximum[start]);
    }
    return result;
}

/// <summary>
/// 複数のシードとマップ版で、経路の再現性や到達可能性、保存と破損データの扱いを検証する。
/// </summary>
void TestPathFirstMaps()
{
    using Route = StageRouteType;
    using Clock = std::chrono::steady_clock;
    constexpr int samples = 200;
    constexpr int routeCount = static_cast<int>(Route::Treasure) + 1;
    std::array<int, routeCount> totals{}, minima{}, maxima{};
    minima.fill((std::numeric_limits<int>::max)());
    int misses = 0, duplicateSeeds = 0, retries = 0, maxRetries = 0;
    int eventResolutions = 0, eventBattles = 0, maximumChance = 10;
    double ratioSum = 0, minRatio = 1, maxRatio = 0, totalMs = 0, maxMs = 0;
    for (unsigned seed = 0; seed < samples; ++seed)
    {
        RunMap map;
        const auto start = Clock::now();
        map.Generate(seed, 0, 15, 6);
        const double ms = std::chrono::duration<double, std::milli>(Clock::now() - start).count();
        totalMs += ms;
        maxMs = (std::max)(maxMs, ms);
        assert(map.Available().size() >= 2);
        assert(map.CenterLane() == 3);
        std::array<int, routeCount> counts{};
        std::vector<bool> reachesBoss(map.Nodes().size(), false);
        bool duplicate = false;
        int variableCount = 0;
        int fixedBattles = 0;
        for (auto it = map.Nodes().rbegin(); it != map.Nodes().rend(); ++it)
        {
            const auto& node = *it;
            ++counts[static_cast<int>(node.type)];
            const int area = node.floor + 1;
            assert(map.Reachable(node.id));
            assert(node.lane >= 0 && node.lane < 7);
            if (area > 1 && area < 15 && area != 9) ++variableCount;
            if (area == 1) ++fixedBattles;
            if (area == 1) assert(node.type == Route::NormalBattle);
            assert((area == 9) == (node.type == Route::Treasure));
            if (area == 15) assert(node.type == Route::RestSite);
            if (area <= 5) assert(node.type != Route::MidBoss && node.type != Route::RestSite);
            if (area == 14) assert(node.type != Route::RestSite);
            std::array<bool, routeCount> destinations{};
            bool reaches = node.type == Route::FinalBoss;
            for (int nextId : node.next)
            {
                const auto& next = *map.Node(nextId);
                assert(next.floor == node.floor + 1);
                if (area < 15)
                {
                    assert(std::abs(next.lane - node.lane) <= 1);
                    for (const auto& other : map.Nodes())
                        if (other.floor == node.floor && other.lane > node.lane)
                            for (int end : other.next) assert(map.Node(end)->lane >= next.lane);
                }
                if (node.type == Route::Shop || node.type == Route::MidBoss || node.type == Route::RestSite)
                    assert(node.type != next.type);
                const int type = static_cast<int>(next.type);
                if (area != 8 && area != 14) duplicate |= destinations[type];
                destinations[type] = true;
                reaches |= reachesBoss[nextId];
            }
            assert(reaches);
            reachesBoss[node.id] = reaches;
        }
        const auto snapshot = map.Snapshot();
        assert(RunMap::Restore(map.Save()).Snapshot() == snapshot);
        assert(duplicate == (snapshot["generation"]["duplicate_branch_pairs"].get<int>() > 0));
        const int seedRetries = snapshot["generation"]["assignment_retries"].get<int>();
        retries += seedRetries;
        maxRetries = (std::max)(maxRetries, seedRetries);
        auto route = map;
        for (auto choices = route.Available(); !choices.empty(); choices = route.Available())
        {
            const auto event = std::find_if(choices.begin(), choices.end(),
                [&](int id) { return route.Node(id)->type == Route::Event; });
            const int chosen = event != choices.end() ? *event : choices.front();
            assert(route.Choose(chosen));
            const int before = route.EventBattleChance();
            if (event != choices.end())
            {
                ++eventResolutions;
                const bool battle = route.ResolveActiveEvent();
                eventBattles += battle;
                const int after = battle ? 10 : (std::min)(50, before + 10);
                maximumChance = (std::max)(maximumChance, after);
                assert(route.EventBattleChance() == after && route.ActiveEventBattle() == battle);
                assert(route.Node(chosen)->type == Route::Event);
                auto resumed = RunMap::Restore(route.Save());
                assert(resumed.ResolveActiveEvent() == battle && resumed.EventBattleChance() == after);
                resumed.CancelActive();
                assert(resumed.EventBattleChance() == before && !resumed.ActiveEventBattle());
            }
            else
            {
                assert(!route.ResolveActiveEvent() && route.EventBattleChance() == before);
            }
            assert(route.CompleteActive());
        }
        duplicateSeeds += duplicate;
        const int events = counts[static_cast<int>(Route::Event)];
        const int battles = counts[static_cast<int>(Route::NormalBattle)];
        const int targetPool = variableCount + fixedBattles - (variableCount * 8 + 50) / 100
            - (variableCount * 5 + 50) / 100 - (variableCount * 12 + 50) / 100;
        misses += events != (targetPool * 4 + 5) / 10;
        const double ratio = static_cast<double>(events) / (events + battles);
        ratioSum += ratio;
        minRatio = (std::min)(minRatio, ratio);
        maxRatio = (std::max)(maxRatio, ratio);
        for (int i = 0; i < routeCount; ++i)
        {
            totals[i] += counts[i];
            minima[i] = (std::min)(minima[i], counts[i]);
            maxima[i] = (std::max)(maxima[i], counts[i]);
        }
    }
    assert(misses == 0 && duplicateSeeds == 0);
    assert(eventBattles > 0 && eventBattles < eventResolutions && maximumChance == 50);
    for (int i = 0; i < routeCount; ++i)
        std::cout << RunMapRouteId(static_cast<Route>(i)) << " mean/min/max "
            << static_cast<double>(totals[i]) / samples << ' ' << minima[i] << ' ' << maxima[i] << '\n';
    std::cout << "event ratio mean/min/max " << ratioSum / samples << ' ' << minRatio << ' ' << maxRatio
        << "\ntarget misses " << misses << ", duplicate seeds " << duplicateSeeds
        << ", assignment retries total/max " << retries << '/' << maxRetries
        << "\nevent route resolutions/battles " << eventResolutions << '/' << eventBattles << "\ngeneration ms mean/max " << totalMs / samples << ' ' << maxMs << '\n';
}

int main()
{
    TestPathFirstMaps();
    for (unsigned seed = 0; seed < 200; ++seed)
    {
        RunMap map; map.Generate(seed, 0, 15, 1);
        RunMap same; same.Generate(seed, 0, 15, 1);
        assert(map.Snapshot() == same.Snapshot());
        assert(map.Nodes().size() == 47);
        assert(!map.Choose(-1) && !map.Choose(3) && !map.Choose(46));
        for (const auto& n : map.Nodes())
        {
            assert(map.Reachable(n.id));
            if (n.id != 46) assert(!n.next.empty());
            for (int next : n.next) assert(map.Node(next)->floor == n.floor + 1);
            if (n.floor == 2 || n.floor == 6 || n.floor == 10)
            {
                // 入ってくる3つのレーン全てで、保証された回復ノードを選択できる.
                const int rest = (n.floor + 1) * 3 + 1;
                assert(std::find(n.next.begin(), n.next.end(), rest) != n.next.end());
                assert(map.Node(rest)->type == StageRouteType::RestSite);
            }
        }
        for (int area = 1; area <= 15; ++area)
        {
            auto has = [&](StageRouteType type) {
                for (int lane = 0; lane < 3; ++lane)
                    if (map.Node((area - 1) * 3 + lane)->type == type) return true;
                return false;
            };
            assert(has(StageRouteType::NormalBattle));
            if (area == 3 || area == 7 || area == 11 || area == 14) assert(has(StageRouteType::Shop));
            if (area % 5 == 0) assert(has(StageRouteType::MidBoss));
        }
        for (int area = 0; area < 15; ++area)
        {
            auto choices = map.Available();
            assert(!choices.empty());
            const int id = choices[(seed + area) % choices.size()];
            assert(map.Choose(id));
            assert(map.Available().empty() && !map.Choose(id));
            assert(RunMap::Restore(map.Save()).Snapshot() == map.Snapshot());
            assert(map.CompletedAreas() == area);
            assert(map.CompleteActive() && !map.CompleteActive());
            assert(map.CompletedAreas() == area + 1);
            assert(RunMap::Restore(map.Save()).Snapshot() == map.Snapshot());
            assert(!map.Choose(id));
        }
        assert(map.Available() == std::vector<int>{45});
        assert(!map.Choose(46));
        assert(map.Choose(45) && map.CompleteActive());
        assert(map.CompletedAreas() == 15);
        assert(map.Choose(46) && map.CompleteActive());
        assert(map.Available().empty());
        assert(RunMap::Restore(map.Save()).Snapshot() == map.Snapshot());
    }
    bool sawEarlyEvent = false;
    bool sawLateEvent = false;
    bool selectedEvent = false;
    for (unsigned seed = 0; seed < 200; ++seed)
    {
        RunMap map;
        map.Generate(seed, 0, 15, 3);
        const auto initial = map.Save();
        assert(initial.at("version") == 3);
        assert(RunMap::Restore(initial).Snapshot() == map.Snapshot());
        assert(map.Available() == std::vector<int>({0, 1, 2}));

        RunMap previousVersion;
        previousVersion.Generate(seed, 0, 15, 2);
        assert(previousVersion.Nodes().size() == map.Nodes().size());
        assert(RunMap::Restore(previousVersion.Save()).Snapshot() == previousVersion.Snapshot());

        int earlyEvents = 0;
        int lateEvents = 0;
        int finalApproaches = 0;
        for (const auto& node : map.Nodes())
        {
            const auto& previousNode = *previousVersion.Node(node.id);
            assert(node.floor == previousNode.floor && node.lane == previousNode.lane);
            assert(node.next == previousNode.next);
            if (node.type == StageRouteType::Event)
            {
                assert(previousNode.type == StageRouteType::NormalBattle);
                assert(node.floor >= 2 && node.floor <= 12);
                if (node.floor <= 6) ++earlyEvents;
                else ++lateEvents;
                for (const auto& incoming : map.Nodes())
                    assert(incoming.next.size() != 1 || incoming.next.front() != node.id);
            }
            else
            {
                assert(node.type == previousNode.type);
            }
            assert(map.Reachable(node.id));
            if (node.type != StageRouteType::FinalBoss) assert(!node.next.empty());
            for (int id : node.next)
            {
                const auto& next = *map.Node(id);
                assert(next.floor == node.floor + 1);
                for (const auto& other : map.Nodes())
                    if (other.floor == node.floor && other.lane > node.lane)
                        for (int end : other.next)
                            assert(map.Node(end)->lane >= next.lane);
            }
            if (node.floor == 14)
            {
                ++finalApproaches;
                assert(node.next.size() == 1);
                assert(map.Node(node.next.front())->type == StageRouteType::BossPreparation);
            }
        }
        assert(finalApproaches == 5);
        assert(earlyEvents <= 1 && lateEvents <= 1);
        sawEarlyEvent |= earlyEvents == 1;
        sawLateEvent |= lateEvents == 1;
        for (int floor = 0; floor < 15; ++floor)
        {
            assert(std::any_of(map.Nodes().begin(), map.Nodes().end(), [floor](const RunMapNode& node)
            {
                return node.floor == floor && node.type == StageRouteType::NormalBattle;
            }));
        }
        for (int floor = 0; floor < 17; ++floor)
        {
            const auto choices = map.Available();
            assert(!choices.empty());
            const int choice = choices[(seed + floor) % choices.size()];
            assert(map.Choose(choice));
            if (map.Node(choice)->type == StageRouteType::Event)
            {
                selectedEvent = true;
                const RunMap restored = RunMap::Restore(map.Save());
                assert(restored.Active() == choice && restored.Node(choice)->type == StageRouteType::Event);
            }
            else
            {
                assert(RunMap::Restore(map.Save()).Save() == map.Save());
            }
            assert(map.CompleteActive());
            assert(map.CompletedAreas() == (std::min)(15, floor + 1));
        }
        assert(map.Available().empty());
    }
    assert(sawEarlyEvent && sawLateEvent && selectedEvent);
    assert(std::string(RunMapRouteId(StageRouteType::Event)) == "event");

    int normalAndEventCount = 0;
    int eventCount = 0;
    int maximumEventsPerRoute = 0;
    int maximumConsecutiveEvents = 0;
    for (int version : {4, 5})
    {
        normalAndEventCount = eventCount = maximumEventsPerRoute = maximumConsecutiveEvents = 0;
        for (unsigned seed = 0; seed < 200; ++seed)
        {
            RunMap map;
            map.Generate(seed, 0, 15, version);
            const auto eventPaths = MeasureEventPaths(map);
            // 全ての選択地点から、イベント以外のルートが残っている.
            assert(eventPaths.minimum == 0);
            assert(eventPaths.maximum <= map.AreaCount() - 2);
            assert(eventPaths.longestSequence <= eventPaths.maximum);
            if (version == 5) assert(eventPaths.longestSequence <= 2);
            maximumEventsPerRoute = (std::max)(maximumEventsPerRoute, eventPaths.maximum);
            maximumConsecutiveEvents = (std::max)(maximumConsecutiveEvents, eventPaths.longestSequence);
            assert(map.Version() == version);
            assert(RunMap::Restore(map.Save()).Snapshot() == map.Snapshot());

            RunMap original;
            original.Generate(seed, 0, 15, 2);
            assert(original.Nodes().size() == map.Nodes().size());
            int mapPoolSize = 0;
            int mapEvents = 0;
            for (const auto& node : map.Nodes())
            {
                const auto& originalNode = *original.Node(node.id);
                assert(node.floor == originalNode.floor && node.lane == originalNode.lane);
                assert(node.next == originalNode.next);
                if (node.type == StageRouteType::Event)
                {
                    assert(node.floor >= 2 && node.floor < 15);
                    assert(originalNode.type == StageRouteType::NormalBattle);
                    ++mapEvents;
                }
                else
                {
                    assert(node.type == originalNode.type);
                }
                if (node.type == StageRouteType::NormalBattle || node.type == StageRouteType::Event)
                    ++mapPoolSize;
                if (!node.next.empty())
                {
                    assert(std::any_of(node.next.begin(), node.next.end(), [&map](int next)
                    {
                        return map.Node(next)->type != StageRouteType::Event;
                    }));
                }
            }
            for (int floor = 0; floor < 15; ++floor)
            {
                assert(std::any_of(map.Nodes().begin(), map.Nodes().end(), [floor](const RunMapNode& node)
                {
                    return node.floor == floor && node.type == StageRouteType::NormalBattle;
                }));
            }
            assert(mapEvents <= (mapPoolSize + 2) / 4);
            normalAndEventCount += mapPoolSize;
            eventCount += mapEvents;
        }
        assert(eventCount * 100 >= normalAndEventCount * 24);
        assert(eventCount * 100 <= normalAndEventCount * 26);
        std::cout << "Run map v" << version << ": event ratio " << eventCount << "/" << normalAndEventCount
            << ", all-path event range 0-" << maximumEventsPerRoute
            << ", longest event sequence " << maximumConsecutiveEvents << ".\n";
    }

    RunMap newest;
    newest.Generate(20261125);
    assert(newest.Version() == 5);

    for (int version : {1, 2, 3, 4, 5})
    {
        RunProgressController progress;
        RunProgressState state;
        state.map.Generate(20261124, 0, 15, version);
        progress.Restore(std::move(state));
        for (int area = 1; area <= 15; ++area)
        {
            const auto available = progress.GetMap().Available();
            assert(!available.empty() && progress.ChooseNode(available.front()));
            assert(progress.CompleteNormalArea(false, 15, 0) == (area < 15
                ? AreaCompletionResult::Advanced : AreaCompletionResult::BossPreparationEntered));
        }
        const RunMap& map = progress.GetMap();
        assert(progress.IsBossPreparation());
        const RunMapNode* active = map.Node(map.Active());
        assert(active != nullptr && active->type == StageRouteType::BossPreparation);
        assert(progress.CompleteBossPreparation());
        assert(progress.IsFinalBossReady());
        const auto available = map.Available();
        assert(available.size() == 1 && map.Node(available.front())->type == StageRouteType::FinalBoss);
    }

    RunMap legacy; legacy.Generate(20260817, 6, 9);
    legacy.MigrateEntry(StageRouteType::Shop);
    assert(legacy.Active() == 0 && legacy.CompletedAreas() == 6);
    assert(RunMap::Restore(legacy.Save()).Snapshot() == legacy.Snapshot());
    legacy.CompleteActive(); assert(legacy.CompletedAreas() == 7);

    RunMap debugEvent;
    assert(!debugEvent.SetDebugEventEntry());
    debugEvent.Generate(20261124, 6, 9);
    assert(debugEvent.SetDebugEventEntry());
    assert(!debugEvent.SetDebugEventEntry() && debugEvent.Active() == -1);
    assert(debugEvent.Available().front() == 0 && debugEvent.Node(0)->type == StageRouteType::Event);
    assert(RunMap::Restore(debugEvent.Save()).Snapshot() == debugEvent.Snapshot());
    assert(debugEvent.Choose(0));
    assert(RunMap::Restore(debugEvent.Save()).Snapshot() == debugEvent.Snapshot());
    RunMap old;
    old.Generate(20261124, 6, 9, 3);
    assert(!old.SetDebugEventEntry());

    RunMap prep; prep.Generate(1, 15, 0);
    assert(prep.Available() == std::vector<int>{0});
    assert(prep.Choose(0) && prep.CompleteActive() && prep.Choose(1));
    assert(RunMap::Restore(prep.Save()).Snapshot() == prep.Snapshot());
    RunMap base; base.Generate(1);
    for (const auto& mutation : {"jump", "repeat", "active", "version", "size", "entry"})
    {
        auto saved = base.Save();
        const std::string name(mutation);
        if (name == "jump") saved["path"] = {0, 9};
        if (name == "repeat") saved["path"] = {0, 0};
        if (name == "active") saved["active_node_id"] = 46;
        if (name == "version") saved["version"] = 999;
        if (name == "size") saved["area_count"] = 1000000;
        if (name == "entry") saved["legacy_entry_type"] = 5;
        bool rejected = false;
        try { RunMap::Restore(saved); } catch (const std::exception&) { rejected = true; }
        assert(rejected);
    }
    std::cout << "Run map: 200 seeds, all versions, reachability, event ratio ("
        << eventCount << "/" << normalAndEventCount
        << "), all-path event range 0-" << maximumEventsPerRoute
        << ", longest event sequence " << maximumConsecutiveEvents
        << ", boss preparation, save round trips, entry overrides and corrupt paths passed.\n";
}

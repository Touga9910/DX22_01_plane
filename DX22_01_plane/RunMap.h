#pragma once
#include "json/json.hpp"
#include <algorithm>
#include <array>
#include <limits>
#include <bit>
#include <cstdint>
#include <random>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>
#include <utility>

enum class StageRouteType { NormalBattle, MidBoss, Shop, RestSite, FinalBoss, BossPreparation, Event, Treasure };

// ルート種別をセーブデータやMCP出力で使用する文字列IDへ変換
/// <summary>
/// ルート種別をセーブやMCP出力に使う文字列IDに変換する。
/// </summary>
inline const char* RunMapRouteId(StageRouteType type)
{
    switch (type)
    {
    case StageRouteType::NormalBattle: return "battle";
    case StageRouteType::MidBoss: return "midboss";
    case StageRouteType::Shop: return "shop";
    case StageRouteType::RestSite: return "rest";
    case StageRouteType::FinalBoss: return "final_boss";
    case StageRouteType::BossPreparation: return "boss_preparation";
    case StageRouteType::Event: return "event";
    case StageRouteType::Treasure: return "treasure";
    default: return "unknown";
    }
}

struct RunMapNode
{
    int id = -1;
    int floor = 0;
    int lane = 0;
    StageRouteType type = StageRouteType::NormalBattle;
    std::vector<int> next;
};

// 抽選対象はデッキ内の並び順ではなく、球の個体IDで保持する。
struct RunEventDrawState
{
    std::string eventId;
    int actions = 0;
    std::vector<std::uint64_t> targets;
    std::vector<std::uint64_t> history;
    std::vector<std::uint64_t> cycle;
};

// バージョン1のマップ生成規則は固定されている。
// 乱数エンジンの出力に剰余演算を行うことで、STLの分布実装に依存せず、
// 同じSeedから同じマップを再生成できる。
// セーブデータにはSeedと実際に通過した経路を保存
class RunMap
{
    std::uint32_t m_Seed = 0;
    int m_StartArea = 0;
    int m_Version = 5;
    int m_AreaCount = 15;
    int m_EntryOverride = -1;    // セーブ移行やデバッグ試遊で指定した先頭ノードの種類（通常時は-1）
    std::vector<RunMapNode> m_Nodes;
    std::vector<int> m_Path;
    int m_Active = -1;
    std::vector<std::string> m_EventHistory;
    int m_EventSelectionChoice = -1;
    std::vector<std::uint64_t> m_EventSelectedInstances;
    RunEventDrawState m_EventDraw;
    int m_EventBattleChance = 10;
    int m_ActiveEventRollChance = 0;
    bool m_ActiveEventBattle = false;
    bool m_ActiveForestBattle = false;
    int m_AssignmentAttempts = 0;
    int m_DuplicateBranches = 0;
    int m_AssignmentShortfall = 0;

    // 指定した2ノード間を接続重複を除外し、接続先IDを昇順に保つ。
    /// <summary>
    /// ノードから接続先へ向かう経路を、重複を除いて昇順で登録する。
    /// </summary>
    void Connect(int from, int to)
    {
        auto& next = m_Nodes.at(from).next;
        if (std::find(next.begin(), next.end(), to) == next.end()) next.push_back(to);
        std::sort(next.begin(), next.end());
    }

    /// <summary>
    /// 各エリアに複数の候補を並べ、隣接する行を結んだ分岐ルートを生成する。
    /// </summary>
    void GenerateBranching(std::mt19937& rng)
    {
        std::vector<int> previous;
        for (int row = 0; row < m_AreaCount; ++row)
        {
            const int area = m_StartArea + row + 1;
            const int width = row == 0 ? 3 : row + 1 == m_AreaCount ? 5 : 3 + rng() % 3;
            std::vector<int> lanes{0, 1, 2, 3, 4};
            if (row == 0) lanes = {0, 2, 4};
            while (static_cast<int>(lanes.size()) > width)
                lanes.erase(lanes.begin() + rng() % lanes.size());

            std::vector<int> current;
            for (int lane : lanes)
            {
                const unsigned roll = rng() % 150;
                const auto type = area <= 2 || roll < 95 || (area < 4 && roll < 114)
                    ? StageRouteType::NormalBattle :
                    roll < 114 ? StageRouteType::MidBoss :
                    roll < 132 ? StageRouteType::Shop : StageRouteType::RestSite;
                const int id = static_cast<int>(m_Nodes.size());
                current.push_back(id);
                m_Nodes.push_back({id, m_StartArea + row, lane, type, {}});
            }
            m_Nodes[current[0]].type = StageRouteType::NormalBattle;
            if (area % 4 == 0) m_Nodes[current[width / 2]].type = StageRouteType::RestSite;
            if (area == 3 || area == 7 || area == 11 || area == 14)
                m_Nodes[current.back()].type = StageRouteType::Shop;
            if (area % 5 == 0) m_Nodes[current.back()].type = StageRouteType::MidBoss;

            if (!previous.empty())
            {
                // 追加の分岐を加える前に、順序を保った辺で両方の行をつなぐ。
                const int fromCount = static_cast<int>(previous.size());
                const int samples = (std::max)(fromCount, width);
                for (int i = 0; i < samples; ++i)
                    Connect(previous[i * fromCount / samples], current[i * width / samples]);

                std::vector<std::pair<int, int>> candidates;
                for (int from : previous)
                    for (int to : current)
                        if (m_Nodes[from].lane >= m_Nodes[to].lane - 1 &&
                            m_Nodes[from].lane <= m_Nodes[to].lane + 1)
                            candidates.emplace_back(from, to);
                while (!candidates.empty())
                {
                    const auto index = rng() % candidates.size();
                    const auto [from, to] = candidates[index];
                    candidates.erase(candidates.begin() + index);
                    if (m_Nodes[from].next.size() >= 3 || rng() % 3 == 0) continue;
                    bool crosses = false;
                    for (int other : previous)
                        for (int end : m_Nodes[other].next)
                            crosses |= (from < other && to > end) || (from > other && to < end);
                    if (!crosses) Connect(from, to);
                }
            }
            previous = std::move(current);
        }
        const int prep = static_cast<int>(m_Nodes.size());
        m_Nodes.push_back({prep, m_StartArea + m_AreaCount, CenterLane(), StageRouteType::BossPreparation, {prep + 1}});
        m_Nodes.push_back({prep + 1, m_StartArea + m_AreaCount + 1, CenterLane(), StageRouteType::FinalBoss, {}});
        for (int from : previous) Connect(from, prep);
    }

    /// <summary>
    /// 通常戦と分岐の選択肢を残しながら、各区間に最大1つのイベントを配置する。
    /// </summary>
    void PlaceEvents(std::mt19937& rng)
    {
        const int areaRanges[][2] = {{3, 7}, {8, 13}};
        for (const auto& [firstArea, lastArea] : areaRanges)
        {
            std::vector<int> candidates;
            for (const RunMapNode& node : m_Nodes)
            {
                const int area = node.floor + 1;
                if (area < firstArea || area > lastArea || node.type != StageRouteType::NormalBattle)
                    continue;

                // 各行の先頭に確保した通常戦を残す。
                if (node.id == 0 || m_Nodes[node.id - 1].floor != node.floor)
                    continue;

                const bool required = std::any_of(m_Nodes.begin(), m_Nodes.end(),
                    [&node](const RunMapNode& previous)
                    {
                        return previous.next.size() == 1 && previous.next.front() == node.id;
                    });
                if (!required)
                    candidates.push_back(node.id);
            }

            if (!candidates.empty())
                m_Nodes[candidates[rng() % candidates.size()]].type = StageRouteType::Event;
        }
    }

    /// <summary>
    /// 序盤の通常戦と各行の代替ルートを確保し、通常戦・イベント候補の約4分の1をイベントにする。
    /// </summary>
    void PlaceRatioEvents(std::mt19937& rng)
    {
        const auto battleCount = std::count_if(m_Nodes.begin(), m_Nodes.end(),
            [](const RunMapNode& node) { return node.type == StageRouteType::NormalBattle; });
        const auto eventTarget = static_cast<std::size_t>((battleCount + 2) / 4);
        std::vector<int> candidates;
        for (int floor = (std::max)(2, m_StartArea); floor < m_StartArea + m_AreaCount; ++floor)
        {
            unsigned battleLanes = 0;
            std::vector<unsigned> incomingChoices;
            for (const RunMapNode& node : m_Nodes)
            {
                if (node.floor == floor && node.type == StageRouteType::NormalBattle)
                    battleLanes |= 1u << node.lane;
                if (node.floor == floor - 1)
                {
                    unsigned choices = 0;
                    for (int next : node.next)
                        choices |= 1u << m_Nodes[next].lane;
                    incomingChoices.push_back(choices);
                }
            }

            // 5レーンの組み合わせを検査し、通常戦とイベント以外の行き先を残す。
            constexpr unsigned laneCombinations = 1u << 5;
            int bestCount = 0;
            std::vector<unsigned> bestCombinations;
            for (unsigned lanes = 1; lanes < laneCombinations; ++lanes)
            {
                if ((lanes & battleLanes) != lanes || lanes == battleLanes)
                    continue;
                const int count = std::popcount(lanes);
                if (count < bestCount || std::any_of(incomingChoices.begin(), incomingChoices.end(),
                    [lanes](unsigned choices) { return (choices & lanes) == choices; }))
                    continue;
                if (count > bestCount)
                {
                    bestCount = count;
                    bestCombinations.clear();
                }
                bestCombinations.push_back(lanes);
            }

            if (bestCombinations.empty())
                continue;
            const unsigned lanes = bestCombinations[rng() % bestCombinations.size()];
            for (const RunMapNode& node : m_Nodes)
                if (node.floor == floor && (lanes & (1u << node.lane)) != 0)
                    candidates.push_back(node.id);
        }

        // 各行の候補から間引いても、通常戦と代替ルートは確保される。
        for (std::size_t i = 0; i < eventTarget && !candidates.empty(); ++i)
        {
            const auto index = rng() % candidates.size();
            m_Nodes[candidates[index]].type = StageRouteType::Event;
            candidates[index] = candidates.back();
            candidates.pop_back();
        }
    }

    // バージョン5では通常の選択肢を維持しつつ、分岐DAG内のどの経路でも
    // イベントだけが3回連続することを防ぐ。
    bool WouldCreateThreeEventPath(int candidate) const
    {
        std::vector<int> chain(m_Nodes.size(), 0);
        for (const auto& node : m_Nodes)
        {
            if (node.id != candidate && node.type != StageRouteType::Event) continue;
            chain[node.id] = (std::max)(1, chain[node.id]);
            if (chain[node.id] > 2) return true;
            for (int next : node.next)
                chain[next] = (std::max)(chain[next], chain[node.id] + 1);
        }
        return false;
    }

    void PlacePacedEvents(std::mt19937& rng)
    {
        const auto battleCount = std::count_if(m_Nodes.begin(), m_Nodes.end(),
            [](const RunMapNode& node) { return node.type == StageRouteType::NormalBattle; });
        const auto eventTarget = static_cast<std::size_t>((battleCount + 2) / 4);
        std::vector<int> candidates;
        for (int floor = (std::max)(2, m_StartArea); floor < m_StartArea + m_AreaCount; ++floor)
        {
            unsigned battleLanes = 0;
            std::vector<unsigned> incomingChoices;
            for (const RunMapNode& node : m_Nodes)
            {
                if (node.floor == floor && node.type == StageRouteType::NormalBattle)
                    battleLanes |= 1u << node.lane;
                if (node.floor == floor - 1)
                {
                    unsigned choices = 0;
                    for (int next : node.next)
                        choices |= 1u << m_Nodes[next].lane;
                    incomingChoices.push_back(choices);
                }
            }

            // 5レーンの組み合わせを検査し、通常戦とイベント以外の行き先を残す。
            constexpr unsigned laneCombinations = 1u << 5;
            int bestCount = 0;
            std::vector<unsigned> bestCombinations;
            for (unsigned lanes = 1; lanes < laneCombinations; ++lanes)
            {
                if ((lanes & battleLanes) != lanes || lanes == battleLanes)
                    continue;
                const int count = std::popcount(lanes);
                if (count < bestCount || std::any_of(incomingChoices.begin(), incomingChoices.end(),
                    [lanes](unsigned choices) { return (choices & lanes) == choices; }))
                    continue;
                if (count > bestCount)
                {
                    bestCount = count;
                    bestCombinations.clear();
                }
                bestCombinations.push_back(lanes);
            }

            if (bestCombinations.empty())
                continue;
            const unsigned lanes = bestCombinations[rng() % bestCombinations.size()];
            for (const RunMapNode& node : m_Nodes)
                if (node.floor == floor && (lanes & (1u << node.lane)) != 0)
                    candidates.push_back(node.id);
        }

        // 各行の候補から間引いても、通常戦と代替ルートは確保される。
        std::size_t placed = 0;
        while (placed < eventTarget && !candidates.empty())
        {
            const auto index = rng() % candidates.size();
            const int candidate = candidates[index];
            candidates[index] = candidates.back();
            candidates.pop_back();
            if (WouldCreateThreeEventPath(candidate)) continue;
            m_Nodes[candidate].type = StageRouteType::Event;
            ++placed;
        }
    }

    void GeneratePaths(std::mt19937& rng)
    {
        constexpr int lanes = 7;
        using Row = std::array<unsigned, lanes>;
        std::vector<Row> edges(m_AreaCount);
        std::vector<unsigned> occupied(m_AreaCount);
        int firstStart = 0;
        for (int path = 0; path < 6 && m_AreaCount > 0; ++path)
        {
            int lane = static_cast<int>(rng() % (path == 1 ? lanes - 1 : lanes));
            if (path == 0) firstStart = lane;
            if (path == 1 && lane >= firstStart) ++lane;
            int previousLane = -1;
            for (int row = 0; row < m_AreaCount; ++row)
            {
                occupied[row] |= 1u << lane;
                if (row + 1 == m_AreaCount) break;
                std::vector<int> candidates;
                std::vector<int> preferred;
                for (int to = (std::max)(0, lane - 1); to <= (std::min)(lanes - 1, lane + 1); ++to)
                {
                    bool crosses = false;
                    for (int from = 0; from < lanes; ++from)
                        for (int end = 0; end < lanes; ++end)
                            if ((edges[row][from] & (1u << end)) != 0)
                                crosses |= (from < lane && end > to) || (from > lane && end < to);
                    if (crosses) continue;
                    candidates.push_back(to);
                    bool rejoins = false;
                    if (previousLane >= 0)
                        for (int sibling = 0; sibling < lanes; ++sibling)
                            if (sibling != lane && (edges[row - 1][previousLane] & (1u << sibling)) &&
                                (edges[row][sibling] & (1u << to)))
                                rejoins = true;
                    if (!rejoins) preferred.push_back(to);
                }
                const auto& choices = preferred.empty() ? candidates : preferred;
                const int to = choices[rng() % choices.size()];
                edges[row][lane] |= 1u << to;
                previousLane = lane;
                lane = to;
            }
        }

        std::vector<std::array<int, lanes>> ids(m_AreaCount);
        for (int row = 0; row < m_AreaCount; ++row)
            for (int lane = 0; lane < lanes; ++lane)
                if (occupied[row] & (1u << lane))
                {
                    const int id = static_cast<int>(m_Nodes.size());
                    ids[row][lane] = id;
                    m_Nodes.push_back({id, m_StartArea + row, lane, StageRouteType::NormalBattle, {}});
                }
        for (int row = 0; row + 1 < m_AreaCount; ++row)
            for (int from = 0; from < lanes; ++from)
                for (int to = 0; to < lanes; ++to)
                    if (edges[row][from] & (1u << to))
                        Connect(ids[row][from], ids[row + 1][to]);

        const int prep = static_cast<int>(m_Nodes.size());
        m_Nodes.push_back({prep, m_StartArea + m_AreaCount, CenterLane(), StageRouteType::BossPreparation, {prep + 1}});
        m_Nodes.push_back({prep + 1, m_StartArea + m_AreaCount + 1, CenterLane(), StageRouteType::FinalBoss, {}});
        for (int id = 0; id < prep; ++id)
            if (m_Nodes[id].floor + 1 == m_StartArea + m_AreaCount) Connect(id, prep);
    }

    void AssignPathTypes(std::mt19937& rng)
    {
        using Route = StageRouteType;
        constexpr std::array<Route, 5> types{
            Route::NormalBattle, Route::Event, Route::MidBoss, Route::Shop, Route::RestSite};
        std::vector<int> variable;
        std::vector<std::vector<int>> parents(m_Nodes.size());
        int fixedBattles = 0;
        for (auto& node : m_Nodes)
        {
            for (int next : node.next) parents[next].push_back(node.id);
            if (node.floor >= m_StartArea + m_AreaCount) continue;
            switch (node.floor + 1)
            {
            case 1: ++fixedBattles; break;
            case 9: node.type = Route::Treasure; break;
            case 15: node.type = Route::RestSite; break;
            default: variable.push_back(node.id); break;
            }
        }

        const int count = static_cast<int>(variable.size());
        std::array<int, 5> targets{0, 0, (count * 8 + 50) / 100,
            (count * 5 + 50) / 100, (count * 12 + 50) / 100};
        const int battleOrEvent = count - targets[2] - targets[3] - targets[4];
        targets[1] = (std::min)(battleOrEvent, ((battleOrEvent + fixedBattles) * 4 + 5) / 10);
        targets[0] = battleOrEvent - targets[1];

        std::vector<Route> best(m_Nodes.size());
        int bestScore = (std::numeric_limits<int>::max)();
        for (int attempt = 0; attempt < 128; ++attempt)
        {
            ++m_AssignmentAttempts;
            auto order = variable;
            for (std::size_t i = order.size(); i > 1; --i)
                std::swap(order[i - 1], order[rng() % i]);
            std::vector<bool> assigned(m_Nodes.size(), true);
            for (int id : variable) assigned[id] = false;
            auto remaining = targets;
            int duplicates = 0;
            for (int id : order)
            {
                const auto& node = m_Nodes[id];
                const int area = node.floor + 1;
                int selected = 0;
                int selectedDuplicates = 0;
                int bestCandidate = (std::numeric_limits<int>::min)();
                for (int index = 0; index < static_cast<int>(types.size()); ++index)
                {
                    const Route type = types[index];
                    if ((area <= 5 && (type == Route::MidBoss || type == Route::RestSite)) ||
                        (area == 14 && type == Route::RestSite)) continue;
                    const auto isSame = [&](int other) { return assigned[other] && m_Nodes[other].type == type; };
                    if (index >= 2 && (std::any_of(parents[id].begin(), parents[id].end(), isSame) ||
                        std::any_of(node.next.begin(), node.next.end(), isSame))) continue;

                    int matches = 0;
                    for (int from : parents[id])
                        for (int sibling : m_Nodes[from].next)
                            matches += isSame(sibling) ? 1 : 0;
                    const int score = -10000 * matches + (remaining[index] > 0 ? 1000 : 0)
                        + remaining[index] * 2 + static_cast<int>(rng() % 32);
                    if (score <= bestCandidate) continue;
                    selected = index;
                    selectedDuplicates = matches;
                    bestCandidate = score;
                }
                m_Nodes[id].type = types[selected];
                assigned[id] = true;
                --remaining[selected];
                duplicates += selectedDuplicates;
            }
            int shortfall = 0;
            for (int missing : remaining) shortfall += (std::max)(0, missing);
            const int score = duplicates * (count + 1) + shortfall;
            if (score < bestScore)
            {
                bestScore = score;
                m_DuplicateBranches = duplicates;
                m_AssignmentShortfall = shortfall;
                for (const auto& node : m_Nodes) best[node.id] = node.type;
            }
            if (score == 0) break;
        }
        for (auto& node : m_Nodes) node.type = best[node.id];
    }

public:
    /// <summary>
    /// ルート生成方式のバージョンに合わせて、中央レーンの番号を返す。
    /// </summary>
    int CenterLane() const { return m_Version >= 6 ? 3 : m_Version == 1 ? 1 : 2; }
    /// <summary>
    /// 現在のルート生成に使ったシードを返す。
    /// </summary>
    std::uint32_t Seed() const { return m_Seed; }
    int Version() const { return m_Version; }
    // 指定Seedから3レーン構成のランマップを生成し、進行状態を初期化
    // 通常エリアの後ろには、ボス準備ノードと最終ボスノードが必ず追加される。
    /// <summary>
    /// 生成条件を検証して通常エリアを作り、最後にボス準備と最終ボスのノードを追加する。
    /// </summary>
    void Generate(std::uint32_t seed, int startArea = 0, int areaCount = 15, int version = 5)
    {
        if (startArea < 0 || startArea > 1000000 || areaCount < 0 || areaCount > 15)
            throw std::runtime_error("Invalid run map extent");
        if (version < 1 || version > 6) throw std::runtime_error("Unsupported run map version");
        m_Version = version;
        m_Seed = seed; m_StartArea = startArea; m_AreaCount = areaCount;
        m_EntryOverride = -1; m_Nodes.clear(); m_Path.clear(); m_Active = -1;
        m_EventHistory.clear();
        m_EventDraw = {};
        ClearEventSelection();
        m_EventBattleChance = 10;
        m_ActiveEventRollChance = 0;
        m_ActiveEventBattle = false;
        m_ActiveForestBattle = false;
        m_AssignmentAttempts = m_DuplicateBranches = m_AssignmentShortfall = 0;
        std::mt19937 rng(seed);
        if (m_Version == 6)
        {
            GeneratePaths(rng);
            AssignPathTypes(rng);
            return;
        }
        if (m_Version >= 2)
        {
            GenerateBranching(rng);
            if (m_Version == 3)
                PlaceEvents(rng);
            if (m_Version == 4)
                PlaceRatioEvents(rng);
            if (m_Version == 5)
                PlacePacedEvents(rng);
            return;
        }
        for (int row = 0; row < areaCount; ++row)
        {
            const int area = startArea + row + 1;
            for (int lane = 0; lane < 3; ++lane)
            {
                const unsigned roll = rng() % 150;
                auto type = roll < 95 ? StageRouteType::NormalBattle :
                    roll < 114 ? StageRouteType::MidBoss :
                    roll < 132 ? StageRouteType::Shop : StageRouteType::RestSite;
                if (area <= 2 || (area < 4 && type == StageRouteType::MidBoss))
                    type = StageRouteType::NormalBattle;
                m_Nodes.push_back({ row * 3 + lane, startArea + row, lane, type, {} });
            }
            int protectedLane = -1;
            
            // 4エリアごとに中央レーンを休憩所にする。
            if (area % 4 == 0) m_Nodes[row * 3 + 1].type = StageRouteType::RestSite;
            
            // 特定エリアでは左右どちらかのレーンをショップとして確保
            if (area == 3 || area == 7 || area == 11 || area == 14)
            {
                protectedLane = static_cast<int>((rng() % 2) * 2);
                m_Nodes[row * 3 + protectedLane].type = StageRouteType::Shop;
            }
            
            // 5エリアごとに左右どちらかのレーンを中ボスとして確保
            if (area % 5 == 0)
            {
                protectedLane = static_cast<int>((rng() % 2) * 2);
                m_Nodes[row * 3 + protectedLane].type = StageRouteType::MidBoss;
            }
            
            // 各行に最低1つは通常戦闘を用意
            if (std::none_of(m_Nodes.end() - 3, m_Nodes.end(), [](const RunMapNode& n)
                { return n.type == StageRouteType::NormalBattle; }))
            {
                for (int lane = 0; lane < 3; ++lane)
                {
                    if (lane == protectedLane || (area % 4 == 0 && lane == 1)) continue;
                    m_Nodes[row * 3 + lane].type = StageRouteType::NormalBattle;
                    break;
                }
            }
        }
        const int prep = areaCount * 3;
        m_Nodes.push_back({ prep, startArea + areaCount, 1, StageRouteType::BossPreparation, { prep + 1 } });
        m_Nodes.push_back({ prep + 1, startArea + areaCount + 1, 1, StageRouteType::FinalBoss, {} });
        for (int row = 0; row + 1 < areaCount; ++row)
        {
            for (int lane = 0; lane < 3; ++lane) Connect(row * 3 + lane, (row + 1) * 3 + lane);
            for (int pair = 0; pair < 2; ++pair)
            {
                const bool right = rng() % 2 != 0;
                const bool recoveryRow = (startArea + row + 2) % 4 == 0;
                const int from = recoveryRow ? pair * 2 : pair + (right ? 0 : 1);
                const int to = recoveryRow ? 1 : pair + (right ? 1 : 0);
                Connect(row * 3 + from, (row + 1) * 3 + to);
            }
        }
        if (areaCount > 0)
            for (int lane = 0; lane < 3; ++lane) Connect((areaCount - 1) * 3 + lane, prep);
    }

    // 生成済みの全ノードを読み取り専用で返す。
    /// <summary>
    /// 生成した全ノードを読み取り専用の参照で返す。
    /// </summary>
    const std::vector<RunMapNode>& Nodes() const { return m_Nodes; }

    // 完了済みノードを、通過した順番で返す。
    /// <summary>
    /// クリア済みのノードを通過順に返す。
    /// </summary>
    const std::vector<int>& Path() const { return m_Path; }

    // 現在進行中のノードIDを返す。未選択の場合は-1を返す。
    /// <summary>
    /// 進行中のノードIDを返し、未選択の場合は-1を返す。
    /// </summary>
    int Active() const { return m_Active; }

    // このマップ生成時に指定された開始エリア番号を返す。
    /// <summary>
    /// ルート生成時に指定した開始エリア番号を返す。
    /// </summary>
    int StartArea() const { return m_StartArea; }

    // このマップに含まれる通常エリアの行数を返す。
    /// <summary>
    /// ルートに含まれる通常エリアの行数を返す。
    /// </summary>
    int AreaCount() const { return m_AreaCount; }

    // IDに対応するノードを返す。範囲外のIDの場合はnullptrを返す。
    /// <summary>
    /// IDに対応するノードを返し、範囲外では空のポインターを返す。
    /// </summary>
    const RunMapNode* Node(int id) const
    {
        return id >= 0 && id < static_cast<int>(m_Nodes.size()) ? &m_Nodes[id] : nullptr;
    }
    // 指定ノードが完了済みの経路に含まれているかを判定
    /// <summary>
    /// 指定したノードがクリア済みの経路に含まれるかを判定する。
    /// </summary>
    bool Visited(int id) const { return std::find(m_Path.begin(), m_Path.end(), id) != m_Path.end(); }

    // 現在選択できる次のノードID一覧を返す。
    // ノード進行中は空、開始時は先頭3レーン、以降は直前ノードの接続先となる。
    /// <summary>
    /// マップの進行状況と接続に基づき、次に選べるノードの一覧を返す。
    /// </summary>
    std::vector<int> Available() const
    {
        if (m_Nodes.empty() || m_Active >= 0) return {};
        if (!m_Path.empty()) return m_Nodes[m_Path.back()].next;
        std::vector<int> starts;
        for (const auto& node : m_Nodes)
        {
            if (node.floor != m_StartArea) break;
            starts.push_back(node.id);
        }
        return starts;
    }
    
    // 選択可能なノードを進行中として設定選択できない場合はfalseを返す。
    /// <summary>
    /// 指定ノードが選択可能なら、進行中のノードとして設定する。
    /// </summary>
    bool Choose(int id)
    {
        const auto options = Available();
        if (std::find(options.begin(), options.end(), id) == options.end()) return false;
        m_Active = id;
        return true;
    }
    
    // 現在進行中のノード選択を取り消し、再選択できる状態に戻す。
    /// <summary>
    /// 進行中のノード選択を取り消し、経路を選び直せる状態にする。
    /// </summary>
    void CancelActive()
    {
        m_EventDraw = {};
        ClearEventSelection();
        if (m_ActiveEventRollChance != 0) m_EventBattleChance = m_ActiveEventRollChance;
        m_Active = -1;
        m_ActiveEventRollChance = 0;
        m_ActiveEventBattle = false;
        m_ActiveForestBattle = false;
    }

    bool ResolveActiveEvent()
    {
        const auto* node = Node(m_Active);
        if (!node || node->type != StageRouteType::Event || m_ActiveEventRollChance != 0)
            return m_ActiveEventBattle;
        std::seed_seq seed{m_Seed, static_cast<unsigned>(node->id), 3083u};
        std::mt19937 rng(seed);
        m_ActiveEventRollChance = m_EventBattleChance;
        m_ActiveEventBattle = static_cast<int>(rng() % 100) < m_EventBattleChance;
        m_EventBattleChance = m_ActiveEventBattle ? 10 : (std::min)(50, m_EventBattleChance + 10);
        return m_ActiveEventBattle;
    }

    int EventSelectionChoice() const { return m_EventSelectionChoice; }
    const RunEventDrawState& EventDraw() const { return m_EventDraw; }
    void SetEventDraw(RunEventDrawState state) { m_EventDraw = std::move(state); }
    const std::vector<std::uint64_t>& EventSelectedInstances() const { return m_EventSelectedInstances; }

    void ClearEventSelection()
    {
        m_EventSelectionChoice = -1;
        m_EventSelectedInstances.clear();
    }

    bool ToggleEventTarget(int choice, std::uint64_t instance, int required)
    {
        if (m_EventSelectionChoice != choice) ClearEventSelection();
        auto& selected = m_EventSelectedInstances;
        const auto found = std::find(selected.begin(), selected.end(), instance);
        if (found != selected.end()) selected.erase(found);
        else
        {
            if (static_cast<int>(selected.size()) >= required) return false;
            selected.push_back(instance);
        }
        m_EventSelectionChoice = choice;
        return true;
    }

    const std::vector<std::string>& EventHistory() const { return m_EventHistory; }

    void RecordEvent(std::string_view id)
    {
        if (std::find(m_EventHistory.begin(), m_EventHistory.end(), id) == m_EventHistory.end())
            m_EventHistory.emplace_back(id);
    }

    int EventBattleChance() const { return m_EventBattleChance; }
    bool ActiveEventBattle() const { return m_ActiveEventBattle; }
    bool ActiveForestBattle() const { return m_ActiveForestBattle; }
    void CancelForestBattle() { m_ActiveForestBattle = false; }

    void BeginForestBattle()
    {
        const auto* node = Node(m_Active);
        if (node && node->type == StageRouteType::Event && !m_ActiveEventBattle)
            m_ActiveForestBattle = true;
    }

    // 進行中ノードを完了済み経路へ追加進行中でない場合はfalseを返す。
    /// <summary>
    /// 進行中ノードをクリア済みの経路に追加し、そのノードの進行を終える。
    /// </summary>
    bool CompleteActive()
    {
        if (m_Active < 0) return false;
        m_EventDraw = {};
        ClearEventSelection();
        m_Path.push_back(m_Active);
        m_Active = -1;
        m_ActiveEventRollChance = 0;
        m_ActiveEventBattle = false;
        m_ActiveForestBattle = false;
        return true;
    }
    
    // 完了した通常エリア数に開始エリア番号を加え、ラン全体での到達数を返す。
    // ボス準備ノードと最終ボスノードは通常エリア数に含めない。
    /// <summary>
    /// ボス用ノードを除いて、開始位置からの通常エリアの進行数を求める。
    /// </summary>
    int CompletedAreas() const
    {
        return m_StartArea + static_cast<int>(std::count_if(m_Path.begin(), m_Path.end(),
            [this](int id) { return m_Nodes[id].floor < m_StartArea + m_AreaCount; }));
    }
    
    // 現在位置または次の選択候補から、指定ノードへ将来到達できるかを探索
    // 存在しないノードと既に完了したノードは到達不可として扱う。
    /// <summary>
    /// 現在の接続関係をたどり、指定の未訪問ノードに到達できるかを判定する。
    /// </summary>
    bool Reachable(int id) const
    {
        if (!Node(id) || Visited(id)) return false;
        std::vector<int> pending = m_Active >= 0 ? std::vector<int>{m_Active} : Available();
        std::vector<bool> seen(m_Nodes.size(), false);
        for (std::size_t i = 0; i < pending.size(); ++i)
        {
            const int current = pending[i];
            if (current == id) return true;
            if (seen[current]) continue;
            seen[current] = true;
            for (int next : m_Nodes[current].next) pending.push_back(next);
        }
        return false;
    }
    
    // 旧形式セーブの開始地点を先頭ノードへ移し、施設・戦闘内の状態を再現
    // 新規マップの開始前にのみ使用でき、通常戦闘から休憩所までを受け付ける。
    /// <summary>
    /// まだ進んでいないルートの入口を旧データに対応する種別に変更する。
    /// </summary>
    void MigrateEntry(StageRouteType type)
    {
        if (m_AreaCount == 0 || !m_Path.empty() || m_Active != -1 ||
            type > StageRouteType::RestSite) throw std::runtime_error("Invalid legacy map entry");
        m_EntryOverride = static_cast<int>(type);
        m_Nodes[0].type = type;
        Choose(0);
    }

    /// <summary>
    /// デバッグ試遊用に、選択前の先頭ノードをイベントへ差し替える。
    /// </summary>
    bool SetDebugEventEntry()
    {
        if (m_Version < 4 || m_Nodes.empty() || m_AreaCount == 0 || m_EntryOverride != -1 ||
            !m_Path.empty() || m_Active != -1)
            return false;

        m_EntryOverride = static_cast<int>(StageRouteType::Event);
        m_Nodes.front().type = StageRouteType::Event;
        return true;
    }
    
    // マップを再生成・復元するための最小情報をJSONへ保存
    // ノード本体は固定生成規則に従ってSeedから再生成するため保存しない。
    /// <summary>
    /// シード、進行経路、生成条件などマップを再現するための情報をJSONにする。
    /// </summary>
    nlohmann::json Save() const
    {
        return { {"version", m_Version}, {"seed", m_Seed}, {"start_area", m_StartArea},
            {"area_count", m_AreaCount}, {"path", m_Path}, {"active_node_id", m_Active},
            {"legacy_entry_type", m_EntryOverride}, {"event_battle_chance", m_EventBattleChance},
            {"active_event_roll_chance", m_ActiveEventRollChance}, {"active_event_battle", m_ActiveEventBattle}, {"active_forest_battle", m_ActiveForestBattle},
            {"event_history", m_EventHistory}, {"event_selection_choice", m_EventSelectionChoice},
            {"event_selected_instances", m_EventSelectedInstances},
            {"event_draw", m_EventDraw.eventId.empty() ? nlohmann::json(nullptr) : nlohmann::json{
                {"event_id", m_EventDraw.eventId}, {"actions", m_EventDraw.actions},
                {"target_instances", m_EventDraw.targets}, {"history_instances", m_EventDraw.history},
                {"cycle_instances", m_EventDraw.cycle}}} };
    }
    
    // JSONのSeedからマップを再生成し、完了経路と進行中ノードを検証しながら復元
    // バージョン不一致や接続しない経路など、不正なデータの場合は例外を送出
    /// <summary>
    /// 保存された条件でマップを再生成し、経路の接続関係を検証して状態を復元する。
    /// </summary>
    static RunMap Restore(const nlohmann::json& data)
    {
        RunMap result;
        result.Generate(data.at("seed").get<std::uint32_t>(), data.at("start_area").get<int>(), data.at("area_count").get<int>(), data.at("version").get<int>());
        const int entry = data.value("legacy_entry_type", -1);
        if (entry == static_cast<int>(StageRouteType::Event))
        {
            if (!result.SetDebugEventEntry())
                throw std::runtime_error("Invalid debug event map entry");
        }
        else if (entry < -1 || entry > static_cast<int>(StageRouteType::RestSite))
        {
            throw std::runtime_error("Invalid legacy map entry type");
        }
        else if (entry >= 0)
        {
            result.MigrateEntry(static_cast<StageRouteType>(entry));
            result.m_Active = -1;
        }
        const auto& path = data.at("path");
        if (!path.is_array() || path.size() > 17) throw std::runtime_error("Invalid run map path");
        for (const auto& value : path)
        {
            if (!value.is_number_integer() || !result.Choose(value.get<int>())) throw std::runtime_error("Disconnected run map path");
            result.CompleteActive();
        }
        const int active = data.at("active_node_id").get<int>();
        if (active < -1 || (active >= 0 && !result.Choose(active))) throw std::runtime_error("Invalid active map node");
        const int chance = data.value("event_battle_chance", 10);
        const int rollChance = data.value("active_event_roll_chance", 0);
        const bool eventBattle = data.value("active_event_battle", false);
        const auto validChance = [](int n) { return n >= 10 && n <= 50 && n % 10 == 0; };
        if (!validChance(chance) ||
            (rollChance != 0 && (!validChance(rollChance) || active < 0 ||
                result.Node(active)->type != StageRouteType::Event ||
                chance != (eventBattle ? 10 : (std::min)(50, rollChance + 10)))) ||
            (rollChance == 0 && eventBattle))
            throw std::runtime_error("Invalid event battle state");
        const int choice = data.value("event_selection_choice", -1);
        const auto selected = data.value("event_selected_instances", std::vector<std::uint64_t>{});
        if (choice < -1 || choice > 1 || selected.size() > 5 ||
            (choice == -1 && !selected.empty()) ||
            (choice >= 0 && (active < 0 || result.Node(active)->type != StageRouteType::Event || eventBattle)))
            throw std::runtime_error("Invalid event target selection");
        for (auto instance : selected)
        {
            if (instance == 0 || std::find(result.m_EventSelectedInstances.begin(), result.m_EventSelectedInstances.end(),
                instance) != result.m_EventSelectedInstances.end())
                throw std::runtime_error("Invalid selected event ball");
            result.m_EventSelectedInstances.push_back(instance);
        }
        result.m_EventSelectionChoice = choice;
        if (data.contains("event_draw") && !data.at("event_draw").is_null())
        {
            const auto& saved = data.at("event_draw");
            RunEventDrawState draw{saved.at("event_id").get<std::string>(), saved.at("actions").get<int>(),
                saved.at("target_instances").get<std::vector<std::uint64_t>>(),
                saved.value("history_instances", std::vector<std::uint64_t>{}),
                saved.value("cycle_instances", std::vector<std::uint64_t>{})};
            const bool bridge = draw.eventId == "crumbling_bridge";
            const int slots = draw.eventId == "kind_spirit" ? 3 : 1;
            if (active < 0 || result.Node(active)->type != StageRouteType::Event || eventBattle ||
                (!bridge && draw.eventId != "trade_workshop" && draw.eventId != "kind_spirit") ||
                draw.actions < 0 || draw.actions > 1000000 || draw.targets.size() != slots ||
                draw.history.size() > 4096 || draw.cycle.size() > 4096 ||
                (!bridge && (!draw.history.empty() || !draw.cycle.empty())) ||
                (bridge && (draw.history.empty() || draw.cycle.empty() ||
                    draw.history.back() != draw.targets.front() || draw.cycle.back() != draw.targets.front())))
                throw std::runtime_error("Invalid fixed event targets");
            for (const auto id : draw.history) if (id == 0) throw std::runtime_error("Invalid event target history");
            for (std::size_t i = 0; i < draw.cycle.size(); ++i)
                if (draw.cycle[i] == 0 || std::find(draw.cycle.begin(), draw.cycle.begin() + i, draw.cycle[i]) != draw.cycle.begin() + i)
                    throw std::runtime_error("Invalid event target cycle");
            if (draw.eventId != "kind_spirit" && draw.targets.front() == 0)
                throw std::runtime_error("Invalid event target instance");
            result.m_EventDraw = std::move(draw);
        }
        const auto history = data.value("event_history", std::vector<std::string>{});
        if (history.size() > 32) throw std::runtime_error("Invalid event history");
        for (const auto& id : history)
        {
            if (id.empty() || id.size() > 64) throw std::runtime_error("Invalid event ID");
            result.RecordEvent(id);
        }
        result.m_EventBattleChance = chance;
        result.m_ActiveEventRollChance = rollChance;
        result.m_ActiveEventBattle = eventBattle;
        if (data.value("active_forest_battle", false))
        {
            result.BeginForestBattle();
            if (!result.ActiveForestBattle()) throw std::runtime_error("Invalid forest battle state");
        }
        return result;
    }

    // セーブ情報に全ノードの表示・進行状態を加えた参照用JSONを生成
    // 
    // 
    // 
    // 
    // 
    // 
    // 
    // UI、デバッグ表示、MCPからのゲーム状態取得で扱いやすい形式を返す。
    /// <summary>
    /// UIやMCPで使えるよう、マップをセーブ情報と各ノードの一覧にまとめる。
    /// </summary>
    nlohmann::json Snapshot() const
    {
        auto result = Save();
        if (m_Version >= 6)
            result["generation"] = {{"assignment_retries", m_AssignmentAttempts - 1},
                {"duplicate_branch_pairs", m_DuplicateBranches}, {"assignment_shortfall", m_AssignmentShortfall}};
        const auto* active = Node(m_Active);
        result["active_destination"] = active
            ? nlohmann::json(m_ActiveEventBattle || m_ActiveForestBattle ? "battle" : RunMapRouteId(active->type))
            : nlohmann::json(nullptr);
        result["nodes"] = nlohmann::json::array();
        result["route_counts"] = nlohmann::json::object();
        for (const auto& node : m_Nodes)
        {
            auto& count = result["route_counts"][RunMapRouteId(node.type)];
            count = count.is_null() ? 1 : count.get<int>() + 1;
        }
        const auto options = Available();
        for (const auto& n : m_Nodes)
            result["nodes"].push_back({ {"node_id", n.id}, {"area", n.floor + 1}, {"lane", n.lane},
                {"destination", RunMapRouteId(n.type)}, {"next_node_ids", n.next}, {"visited", Visited(n.id)},
                {"active", n.id == m_Active}, {"reachable", Reachable(n.id)},
                {"selectable", std::find(options.begin(), options.end(), n.id) != options.end()} });
        return result;
    }
};

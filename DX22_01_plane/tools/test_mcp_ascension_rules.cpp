// 明示難易度のMCP解析・既定動作と、実際の敵性能への共通補正を検証する。
#include "../RunAscensionRules.h"
#include "../DynamicBalanceController.h"
#include "../EnemyData.h"
#include <cassert>
#include <crtdbg.h>
#include <cstdint>
#include <iostream>
#include <limits>

using json = nlohmann::json;

namespace
{
void CheckRequests()
{
    using namespace RunAscensionRules;
    const auto omitted = ParseMcpRequest(json::object(), 6);
    assert(omitted.error == Error::None && !omitted.value.has_value());
    assert(Resolve(false, 6, omitted.value) == 0); // 従来のMCP/autoplay/debug/phaseは未指定A0。
    assert(Resolve(true, 6, omitted.value) == 6);  // 従来の通常humanは選択中の難易度。
    for (int selected = 0; selected <= ProgressionProfile::MaximumAscension; ++selected)
    {
        assert(Resolve(false, selected, std::nullopt) == 0);
        assert(Resolve(true, selected, std::nullopt) == selected);
        const json arguments{{"run_seed", 1001}, {"ascension", selected}};
        const auto original = arguments.dump();
        const auto request = ParseMcpRequest(arguments, selected);
        assert(request.error == Error::None && request.value == selected);
        assert(Resolve(false, 6, request.value) == selected);
        assert(arguments.dump() == original);
    }
    const auto a6 = ParseMcpRequest(json{{"ascension", 6}}, 6);
    assert(a6.error == Error::None && a6.value == 6);
    assert(Resolve(false, 6, a6.value) == 6);
    const auto explicitZero = ParseMcpRequest(json{{"ascension", 0}}, 6);
    assert(explicitZero.error == Error::None && explicitZero.value == 0);
    assert(Resolve(true, 6, explicitZero.value) == 0);
    const auto unsignedSix = ParseMcpRequest(json{{"ascension", std::uint64_t{6}}}, 6);
    assert(unsignedSix.error == Error::None && unsignedSix.value == 6);
    for (const auto& value : {json(true), json(false), json(6.0), json("6"), json(nullptr), json::array(), json::object()})
    {
        const auto rejected = ParseMcpRequest(json{{"ascension", value}}, 6);
        assert(rejected.error == Error::IntegerRequired && !rejected.value.has_value());
        assert(!ErrorMessage(rejected.error).empty());
    }
    for (const auto& value : {json(-1), json(11), json(std::numeric_limits<std::int64_t>::min()),
        json(std::numeric_limits<std::uint64_t>::max())})
    {
        const auto rejected = ParseMcpRequest(json{{"ascension", value}}, 10);
        assert(rejected.error == Error::OutOfRange && !rejected.value.has_value());
    }
    const auto locked = ParseMcpRequest(json{{"ascension", 7}}, 6);
    assert(locked.error == Error::Locked && !locked.value.has_value());
    assert(Validate(6, 6) == Error::None && Validate(10, 10) == Error::None);
    assert(Validate(6, 5) == Error::Locked);
    assert(Validate(-1, 10) == Error::OutOfRange && Validate(11, 10) == Error::OutOfRange);
    ProgressionProfile profile;
    profile.highestUnlockedAscension = profile.selectedAscension = 6;
    profile.totalRuns = 42;
    const auto parsed = ParseMcpRequest(json{{"ascension", 6}}, profile.highestUnlockedAscension);
    assert(Resolve(false, profile.selectedAscension, parsed.value) == 6);
    assert(profile.selectedAscension == 6 && profile.highestUnlockedAscension == 6 && profile.totalRuns == 42);
}

void CheckActualDifficultyScaling()
{
    const auto a6 = RunAscensionRules::Resolve(false, 6,
        RunAscensionRules::ParseMcpRequest(json{{"ascension", 6}}, 6).value);
    const auto a0 = RunAscensionRules::Resolve(false, 6, std::nullopt);
    assert(a6 == 6 && a0 == 0);
    assert(ProgressionProfile::StartingHp(50, a6) == 40);
    assert(ProgressionProfile::StartingHp(50, a0) == 50);
    assert(ProgressionProfile::StartingHp(5, a6) == 1);
    assert(ProgressionProfile::EnemyHpMultiplier(a6) == 1.20f);
    assert(ProgressionProfile::EnemyAttackBonus(a6) == 2);
    DynamicBalanceController scaling;
    for (const char* id : {"enemy_default", "enemy_boss_core"})
    {
        EnemyData base;
        base.id = id;
        base.maxHp = 10;
        base.status.attack = 1;
        auto normal = base;
        scaling.ApplyToEnemyData(normal, 1.f, 0, 1, a0, false);
        assert(normal.maxHp == 10 && normal.status.attack == 1);
        auto harder = base;
        scaling.ApplyToEnemyData(harder, 1.f, 0, 1, a6, false);
        assert(harder.maxHp == 12 && harder.status.attack == 3);
        auto nextPhase = base;
        scaling.ApplyToEnemyData(nextPhase, 1.f, 0, 1, a6, false);
        assert(nextPhase.maxHp == harder.maxHp && nextPhase.status.attack == harder.status.attack);
        assert(base.maxHp == 10 && base.status.attack == 1);
    }
    EnemyData lowHpEnemy;
    lowHpEnemy.maxHp = 3;
    lowHpEnemy.status.attack = 0;
    scaling.ApplyToEnemyData(lowHpEnemy, 1.f, 0, 1, a6, false);
    assert(lowHpEnemy.maxHp == 4 && lowHpEnemy.status.attack == 2);
}
}

int main()
{
    _CrtSetReportMode(_CRT_ASSERT, _CRTDBG_MODE_FILE);
    _CrtSetReportFile(_CRT_ASSERT, _CRTDBG_FILE_STDERR);
    _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
    CheckRequests();
    CheckActualDifficultyScaling();
    std::cout << "MCP ascension: strict optional/unlocked requests, omitted A0/human selected compatibility, A6 startingHP and real normal/boss/phase scaling passed\n";
}

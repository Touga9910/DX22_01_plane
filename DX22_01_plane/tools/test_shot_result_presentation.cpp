#include "../ShotResultPresentation.h"
#include "../CollisionPresentationRules.h"
#include <cassert>

int main()
{
	std::uint64_t last = 0;
	assert(CollisionPresentationRules::AcceptEpisode(1, last));
	assert(!CollisionPresentationRules::AcceptEpisode(1, last));
	assert(CollisionPresentationRules::AcceptEpisode(3, last));
	assert(!CollisionPresentationRules::AcceptEpisode(2, last));
	last = 0; // A new shot can count its first accepted episode again.
	assert(CollisionPresentationRules::AcceptEpisode(1, last));
	assert(CollisionPresentationRules::AcceptEpisode(0, last));
    using namespace ShotResultPresentation;
    const std::array<std::string, 4> labels{ "HEAVY", "PIERCE", "REFLECT", "ANCHOR" };
    std::array<AxisOutcome, 4> outcomes{};
    assert(BuildAxisLines(outcomes, labels).empty());
    outcomes[0] = { 0, 5, 3, 2, 8, 0, true };
    outcomes[1] = { 2, 15, 0, 0, 0, 5, true };
    outcomes[2] = { 1, 6, 0, 0, 0, 0, true };
    outcomes[3] = { 0, 8, 3, 1, 5, 0, true };
    const auto all = BuildAxisLines(outcomes, labels);
    assert(all.size() == 4); // Cross-axis shots must not silently drop axis 3/4.
    assert(all[0].find("COST5 -> AREA x3 / BREAK x2") != std::string::npos);
    assert(all[1].find("COST15 -> SHOT x5") != std::string::npos);
    assert(all[1].find("BREAK") == std::string::npos); // Launches never imply kills.
    assert(all[2].find("REFLECT") != std::string::npos && all[3].find("ANCHOR") != std::string::npos);
    outcomes[3].consumed = 13; // Full-shot totals may include automatic defeat recovery.
    outcomes[3].abilityConsumed = 8;
    const auto precise = BuildAxisLines(outcomes, labels);
    assert(precise[3].find("MARK8 -> AREA x3") != std::string::npos);
    assert(precise[3].find("MARK13") == std::string::npos);
    outcomes[3].gained = 3;
    outcomes[3].consumed = 1;
    const auto owner = BuildAxisLines(outcomes, labels);
    assert(owner[3].find("SELF+2 MARK8") != std::string::npos);
    outcomes = {};
    outcomes[3].consumed = 1;
    const auto selfCost = BuildAxisLines(outcomes, labels);
    assert(selfCost[0] == "ANCHOR SELF-1");
    outcomes = {};
    outcomes[0].gained = 3;
    const auto gain = BuildAxisLines(outcomes, labels);
    assert(gain.size() == 1 && gain[0] == "HEAVY +3");
    outcomes = {};
    outcomes[3].appliedDamage = 4;
    const auto damage = BuildAxisLines(outcomes, labels);
    assert(damage.size() == 1 && damage[0] == "ANCHOR / DMG 4");
}

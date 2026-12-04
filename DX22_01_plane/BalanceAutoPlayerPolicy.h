#pragma once

struct PlayerBallData;

// 共有する方策の値。状態と乱数生成器は引き続き BalanceAutoPlayer が所有する。
namespace BalanceAutoPolicy
{
    inline constexpr int kExtraRewardMoney = 10;
    inline constexpr int kAutoShopRemoveCost = 15;
    inline constexpr int kAutoShopBallCost = 20;
    inline constexpr int kAutoMaximumDeckSize = 8;

    float GetAutoBallValue(const PlayerBallData& ball);
}

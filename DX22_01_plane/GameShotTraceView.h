#pragma once

#include "PierceTraceRules.h"

// プレイヤー球の描画に使う、有効なショット軌跡の読み取り専用ビュー.
// 重量の軌跡状態は、一般的な戦闘ビューの境界から切り離す.
class GameShotTraceView final
{
public:
    static const PierceTraceRules::State& Current();
    static std::size_t SelectedMinionTraceCount();

    /// <summary>
    /// 静的なショット軌跡参照インターフェースのインスタンス化を禁止する。
    /// </summary>
    GameShotTraceView() = delete;
};

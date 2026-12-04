#pragma once

#include <string>
#include <vector>

// 経路の検証、記録、遷移を1つの操作で行うことで、人間、自動プレイ、.
// 外部の呼び出し側が誤って一部の処理だけを適用することを防ぐ.
class RunRouteCommands final
{
public:
    static bool Choose(
        int nodeId,
        int selectedIndex,
        const std::vector<int>& offeredNodeIds,
        const std::string& controllerType);

    /// <summary>
    /// ルート操作用の静的インターフェースのインスタンス化を禁止する。
    /// </summary>
    RunRouteCommands() = delete;
};

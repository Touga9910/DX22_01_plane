#pragma once

// ワールドの検索とタグコンポーネントで使う、安定したオブジェクト分類。
enum class GameObjectTag
{
    None,
    Player,
    Enemy,
    Ground,
    Rail,
    Pocket,
    Goal,
    WorldUi,
    ScreenUi,
};

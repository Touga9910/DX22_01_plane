#pragma once

#include <cstdint>
#include <vector>

struct PlayerBallData;

namespace DeckGalleryPresentation
{
    enum class Mode { Inspect, Upgrade, Remove, SelectMaterials };
    // 表示用の並びだけを変更し、デッキ自体の順序や乱数状態は変更しない。
    enum class SortOrder { Original, Category, Upgrade, Attack };

    struct Entry
    {
        const PlayerBallData* ball = nullptr;
        bool available = true;
        int cost = -1;
        bool usedThisBattle = false;
        bool selected = false;
        bool grayscale = false;
    };

    struct State
    {
        bool open = false;
        int selectedIndex = -1;
        int focusedIndex = -1;
        bool started = false;
        bool inputReady = false;
        std::uint64_t selectedInstanceId = 0;
        // ショップの削除だけ、確定後も一覧を開いて次の球を選べるようにする。
        bool keepOpenAfterRemove = false;
        bool showCardHoverPreview = false;
        // イベントの単体削除用。ショップ等は従来の確認を既定で維持する。
        bool immediateSelection = false;
        SortOrder sortOrder = SortOrder::Original;
    };

    struct Filters
    {
        const char* const* labels = nullptr;
        int count = 0;
        int current = 0;
    };

    struct Intent
    {
        bool closed = false;
        int confirmedIndex = -1;
        int filterIndex = -1;
        int toggledIndex = -1;
        bool confirmSelection = false;
    };

    struct SelectionOptions
    {
        const char* title = "素材の球を選ぶ";
        const char* detail = "";
        int requiredCount = 0;
    };

    // 使用できない枠を一覧から省く場合も、各項目は元のインデックスを保持する。
    // 呼び出し側が確定した操作を適用し、フィルター変更時に項目を置き換える。
    Intent Draw(const char* id, Mode mode, const std::vector<Entry>& entries, State& state,
        int money = -1, Filters filters = {});
    // 削除イベントの確認画面では、所持金以外による支払いも表示できる。
    Intent Draw(const char* id, Mode mode, const std::vector<Entry>& entries, State& state,
        int money, Filters filters, const char* costText);
    // 選択状態は呼出し側が個体IDで保持し、各Entry.selectedへ反映する。
    Intent DrawSelection(const char* id, const std::vector<Entry>& entries, State& state,
        const SelectionOptions& selection);

    bool OwnsBackShortcut();
}

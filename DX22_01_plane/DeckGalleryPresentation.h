#pragma once

#include <cstdint>
#include <vector>

struct PlayerBallData;

namespace DeckGalleryPresentation
{
    enum class Mode { Inspect, Upgrade, Remove };

    struct Entry
    {
        const PlayerBallData* ball = nullptr;
        bool available = true;
        int cost = -1;
    };

    struct State
    {
        bool open = false;
        int selectedIndex = -1;
        int focusedIndex = -1;
        bool started = false;
        bool inputReady = false;
        std::uint64_t selectedInstanceId = 0;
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
    };

    // Entries keep their original indexes when an unavailable slot is omitted from the grid.
    // The caller applies confirmed actions and replaces entries when a filter changes.
    Intent Draw(const char* id, Mode mode, const std::vector<Entry>& entries, State& state,
        int money = -1, Filters filters = {});
    // A removal event can display a non-gold payment in the confirmation.
    Intent Draw(const char* id, Mode mode, const std::vector<Entry>& entries, State& state,
        int money, Filters filters, const char* costText);

    bool OwnsBackShortcut();
}

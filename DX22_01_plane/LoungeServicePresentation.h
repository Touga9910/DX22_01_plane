#pragma once
#include "DeckGalleryPresentation.h"
#include <string>
#include <vector>
struct PlayerBallData;
struct RelicDefinition;

namespace LoungeServiceUi
{
    inline constexpr int ShopInspectDeck = 4;
    inline constexpr int ShopMenuCount = ShopInspectDeck + 1;

    // Presentation returns the existing scene menu's action; it never spends
    // money, upgrades a ball, or changes scene state directly.
    struct State
    {
        int pendingAction = -1;
        int pendingIndex = -1;
        int detailIndex = -1;
        DeckGalleryPresentation::Mode galleryMode = DeckGalleryPresentation::Mode::Inspect;
        // Scene navigation requests the same secondary screen as mouse input.
        int requestedAction = -1;
        int requestedIndex = -1;
        bool modalOpen = false;
        DeckGalleryPresentation::State gallery;
    };
    struct Intent { int action = -1; int index = -1; };
    struct ShopModel
    {
        int money = 0, ballPrice = 20, removePrice = 15, minimumDeck = 5;
        int selectedAction = 0, selectedBall = 0, selectedRelic = 0;
        std::vector<const PlayerBallData*> balls, deck;
        std::vector<const RelicDefinition*> relics;
        std::vector<bool> relicOwned;
        std::string message;
    };
    struct RestModel
    {
        int hp = 0, maxHp = 1, money = 0, healAmount = 0, healPercent = 0;
        bool canHeal = false, availableBenefit = false, used = false, bossPreparation = false;
        int selectedAction = 0;
        std::vector<const PlayerBallData*> deck;
        std::string message;
    };
    int ActualRestHealAmount(const RestModel& model) noexcept;
    Intent DrawShop(const ShopModel& model, State& state);
    Intent DrawShop(const ShopModel& model, State& state, const std::vector<int>& ballCatalogIndices,
        int& pendingBallCatalogIndex);
    Intent DrawRest(const RestModel& model, State& state);
}

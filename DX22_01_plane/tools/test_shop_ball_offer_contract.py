from __future__ import annotations

import re
import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]


def source(name: str) -> str:
    return (ROOT / name).read_text(encoding="utf-8-sig")


def function_body(filename: str, function_name: str) -> str:
    match = re.search(
        re.escape(function_name) + r"\s*\([^)]*\)\s*\{(.*?)^\}",
        source(filename),
        re.DOTALL | re.MULTILINE,
    )
    if match is None:
        raise AssertionError(f"Missing function: {function_name}")
    return match.group(1)


class ShopBallOfferContractTests(unittest.TestCase):
    def test_shop_rolls_and_displays_three_ball_offers(self) -> None:
        game_header = source("Game.h")
        roll = function_body("GameShopOperations.cpp", "Game::RollShopBallOffers")
        scene = source("ShopScene.cpp")

        self.assertIn("kShopBallOfferSize = 3", game_header)
        # true は重複なしの指定。ビルドの不足役を補う現在の入口を通す。
        self.assertRegex(
            roll,
            r"RollBuildContinuationOffers\(\s*kShopBallOfferSize,\s*true\s*\)",
        )
        self.assertRegex(roll, r"ShopBallOffers\(\)\s*=\s*roll\.catalogIndices\s*;")
        self.assertIn("GameSceneCommands::RollShopBallOffers()", scene)
        self.assertIn("view.shopBallOfferCount", scene)
        self.assertIn("GameView::ShopBallOffer(index)", scene)

    def test_shop_continuation_uses_only_the_normal_catalog(self) -> None:
        catalog = function_body("PlayerDeck.cpp", "PlayerDeck::SetCatalog")
        exclusive = function_body("PlayerBallData.h", "IsEventExclusiveBall")
        ordinary = function_body("PlayerDeck.cpp", "PlayerDeck::RollDistinctCatalogOfferIndices")
        continuation = function_body("PlayerDeck.cpp", "PlayerDeck::RollBuildContinuationOffers")

        # 回復球を含むイベント限定球は、通常抽選の元カタログから除外する。
        self.assertRegex(
            catalog,
            r"std::erase_if\(\s*m_Catalog,\s*\[\s*\]\s*\([^)]*\)\s*\{\s*"
            r"return\s+IsEventExclusiveBall\(\s*ball\.definitionId\s*\)\s*;",
        )
        for ball_id in (
            "player_healing", "player_vampire",
            "player_ultimate_standard", "player_ultimate_guard",
        ):
            self.assertRegex(exclusive, rf'\bid\s*==\s*"{ball_id}"')
        self.assertIn("m_Catalog.size()", ordinary)
        self.assertNotIn("m_EventDefinitions", ordinary)
        self.assertRegex(
            continuation,
            r"result\.catalogIndices\s*=\s*distinct\s*\?\s*RollDistinctCatalogOfferIndices\(offerSize\)",
        )
        self.assertIn("GetCatalogCount()", continuation)
        self.assertIn("m_Catalog[i].definitionId", continuation)
        self.assertNotIn("m_EventDefinitions", continuation)

    def test_purchase_maps_offer_index_to_catalog_index(self) -> None:
        progression = source("GameShopOperations.cpp")
        controller = source("RunController.cpp")
        scene = source("ShopScene.cpp")

        self.assertIn(
            "m_RunController->BuyShopBallOffer(offerIndex, cost, expectedCatalogIndex)",
            progression,
        )
        self.assertIn("int& offer = offers[offerIndex]", controller)
        self.assertIn("BuyShopBallOffer(m_SelectedBuyBall, kBallPrice, catalogIndex)", scene)

    def test_shop_ball_offers_round_trip_through_run_save(self) -> None:
        save_state = source("GameRunSaveState.h")
        save_bridge = source("GameSaveBridge.cpp")
        save_manager = source("GameSaveManager.cpp")

        self.assertIn("shopBallOffers", save_state)
        self.assertIn("snapshot.shopBallOffers", save_bridge)
        self.assertIn('"shop_ball_offers"', save_manager)
        self.assertIn("savedDeckRandomEngine", save_bridge)


if __name__ == "__main__":
    unittest.main()

#pragma once

#include <string>
#include <vector>
#include "RunEventView.h"
#include "BallAcquisitionResult.h"
#include "SceneTransitionTiming.h"

struct PlayerBallData;
class ProgressionProfile;
struct RelicDefinition;
struct RunResultSnapshot;

// 各 UI シーンには必要な不変の値だけを渡す。これらのビューを分離することで、.
// セーブの検査のような高負荷の問い合わせが、無関係なフレームごとの
// 処理経路へ入り込むことも防ぐ.
struct RestSiteViewSnapshot
{
    int playerCurrentHp = 0;
    int playerMaxHp = 0;
    int deckBallCount = 0;
    int restHealAmount = 0;
    int restHealPercent = 0;
    bool bossPreparation = false;
    bool canRestHeal = false;
    bool availableRestBenefit = false;
};

struct ShopViewSnapshot
{
    BallAcquisitionResult acquisition;
    int playerMoney = 0;
    int deckBallCount = 0;
    int shopBallOfferCount = 0;
    int shopRelicOfferCount = 0;
    int ownedRelicCount = 0;
    int relicCount = 0;
    int minimumDeckSize = 0;
};

struct TitleViewSnapshot
{
    SceneTransitionTiming transitionTiming;
    bool validRunSave = false;
};

struct ResultViewSnapshot
{
    int activeAscension = 0;
};

class GameView final
{
public:
    static RestSiteViewSnapshot CaptureRestSite();
    static RunEventViewSnapshot CaptureRunEvent();
    static ShopViewSnapshot CaptureShop();
    static TitleViewSnapshot CaptureTitle();
    static bool IsTitleInputBlocked();
    static ResultViewSnapshot CaptureResult();

    static const PlayerBallData* DeckBall(int index);
    static const PlayerBallData* RunEventBallOffer(int catalogIndex);
    static const PlayerBallData* ShopBall(int index);
    static const PlayerBallData* ShopBallOffer(int index);
    static int ShopBallOfferCatalogIndex(int index);
    static int EffectivePlayerBallAttack(const PlayerBallData* ball);
    static const RelicDefinition* ShopRelicOffer(int index);
    static bool IsShopRelicOfferOwned(int index);

    static const ProgressionProfile& Progression();
    static const RunResultSnapshot& LastRunResult();
    static const std::vector<std::string>& LastProgressionUnlocks();
    static std::string RunSaveSummary();
    static std::string SaveLoadMessage();

    /// <summary>
    /// 静的な画面表示用データ取得インターフェースのインスタンス化を禁止する。
    /// </summary>
    GameView() = delete;
};

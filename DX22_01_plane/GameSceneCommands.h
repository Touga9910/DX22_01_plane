#pragma once

#include "GameTypes.h"

// 戦闘以外のシーンが使う、検証済みの状態変更の入口。UI コードは
// Game の統括処理へアクセスしてランの状態を直接変更しない.
struct CollisionImpactEvent;
class Scene;
class GameSceneCommands final
{
public:
    static void ChangeScene(SceneType sceneType);
    static void StartNewRun();
    static bool LoadSavedRun();
    static bool IsCurrentScene(const Scene* scene);
    static void OpenDebugMode();
    static void OpenStagePractice();
    static void OpenTitleSettings();
    static void PlayTitleCue(bool shot, float strength);
    static bool TitleShakeEnabled();
    static void PlayTitleCollision(const CollisionImpactEvent& event);
    static bool TitleEffectsEnabled();
    static int TitleEffectDensity();
    static void SetSelectedAscension(int level);

    static void RollShopBallOffers();
    static void RollShopRelicOffers();
    static bool BuyShopRelicOffer(int index);
    static bool BuyShopBallOffer(int index, int cost, int expectedCatalogIndex);
    static bool RemoveShopBall(int index, int cost);
    static void LeaveShop();

    static bool RestHeal();
    static bool RestUpgradeBall(int index);
    static void LeaveRestSite();
    static bool ChooseRunEvent(int choiceIndex, int targetIndex);
    static bool ContinueRunEvent(bool repeat = false);

    /// <summary>
    /// 静的なシーン操作インターフェースのインスタンス化を禁止する。
    /// </summary>
    GameSceneCommands() = delete;
};

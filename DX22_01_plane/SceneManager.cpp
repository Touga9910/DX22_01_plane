#include "SceneManager.h"

#include "RestSiteScene.h"
#include "ResultScene.h"
#include "RunEventScene.h"
#include "Scene.h"
#include "ShopScene.h"
#include "StageSelectScene.h"
#include "TitleScene.h"

#include <utility>

// 管理対象と生成関数が空の既定状態を使う。
SceneManager::SceneManager() = default;

// 所有シーンと保存済みの生成関数をメンバーの破棄に任せる。
SceneManager::~SceneManager() = default;

// 次回の戦闘シーン生成に使う関数を置き換える。
void SceneManager::SetBattleSceneFactory(BattleSceneFactory factory)
{
	m_BattleSceneFactory = std::move(factory);
}

// 既に管理対象があれば再初期化せず、それ以外は通常の切り替えを行う。
bool SceneManager::Initialize(SceneType sceneType)
{
	if (m_Current != nullptr)
	{
		return false;
	}
	return Change(sceneType);
}

// 範囲を検証し、旧シーンを破棄してから遷移先を生成する。
bool SceneManager::Change(SceneType sceneType)
{
	if (sceneType < SceneType::Title || sceneType >= SceneType::Max)
	{
		return false;
	}

	// 旧シーンのデストラクタが旧シーン用オブジェクトへ削除要求を送ってから、
	// 新しいシーンのコンストラクタがオブジェクトを生成する順序を維持する。
	m_Current.reset();
	std::unique_ptr<Scene> next = Create(sceneType);
	if (next == nullptr)
	{
		m_CurrentType = SceneType::Max;
		return false;
	}

	m_Current = std::move(next);
	m_CurrentType = sceneType;
	return true;
}

// シーンと種別を初期化し、登録済みの生成関数は維持する。
void SceneManager::Reset()
{
	m_Current.reset();
	m_CurrentType = SceneType::Max;
}

// 戦闘だけは登録関数へ委譲し、ほかは対応するシーンの生成処理を呼ぶ。
std::unique_ptr<Scene> SceneManager::Create(SceneType sceneType) const
{
	switch (sceneType)
	{
	case SceneType::Title:
		return std::make_unique<TitleScene>();
	case SceneType::Select:
		return std::make_unique<StageSelectScene>();
	case SceneType::Battle:
		return m_BattleSceneFactory
			? m_BattleSceneFactory()
			: nullptr;
	case SceneType::RestSite:
		return RestSiteScene::Create();
	case SceneType::Shop:
		return ShopScene::Create();
	case SceneType::Event:
		return RunEventScene::Create();
	case SceneType::Result:
		return std::make_unique<ResultScene>();
	default:
		return nullptr;
	}
}

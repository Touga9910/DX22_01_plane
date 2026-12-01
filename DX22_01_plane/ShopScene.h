#pragma once

#include "Scene.h"
#include "MenuSelection.h"
#include "LoungeServicePresentation.h"

#include <cstdint>
#include <string>
#include <vector>

class GameObject;

class ShopScene : public Scene
{
public:
	ShopScene();
	~ShopScene() override;

	static std::unique_ptr<Scene> Create();
	void Update() override;
	void DrawUI() override;

private:
	void Init();
	void Uninit();

	static constexpr int kBallPrice = 20;
	static constexpr int kRemovePrice = 15;

	std::vector<GameObject*> m_SceneGameObjects;
	MenuSelection m_Menu;
	LoungeServiceUi::State m_UiState;
	int m_SelectedBuyBall = 0;
	int m_SelectedRemoveBall = 0;
	int m_SelectedRelic = 0;
	bool m_ConfirmedByUi = false;
	std::string m_Message;
	std::uint64_t m_PendingRemovalInstanceId = 0;
	int m_PendingBallCatalogIndex = -1;
};

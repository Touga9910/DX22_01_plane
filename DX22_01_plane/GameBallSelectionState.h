#pragma once

// 人間の入力と自動操作で共有する、一時的なカード選択を所有する.
// デッキや描画の詳細を知らずに、インデックスを検証する.
class GameBallSelectionState final
{
public:
	enum class FlowState
	{
		Selecting,
		Hiding,
		ShotReady,
		Showing,
	};

	int SelectedOfferIndex() const;
	// 初期プレビューのインデックスと、操作で明示された選択の強調表示を分ける。
	bool IsSelectionVisible() const { return m_SelectionVisible; }
	int HeldOfferIndex() const;
	/// <summary>
	/// 球選択とショット準備の現在の進行状態を返す。
	/// </summary>
	FlowState GetFlowState() const { return m_FlowState; }
	/// <summary>
	/// 手札が隠れている割合を返す。
	/// </summary>
	float HandHiddenRatio() const { return m_HandHiddenRatio; }
	/// <summary>
	/// 球候補を選択できる状態かを返す。
	/// </summary>
	bool IsSelectionInteractive() const
	{
		return m_FlowState == FlowState::Selecting;
	}
	/// <summary>
	/// ショット操作に進める状態かを返す。
	/// </summary>
	bool IsShotReady() const
	{
		return m_FlowState == FlowState::ShotReady;
	}

	void Begin(int offerCount, int heldOfferIndex);
	void Update(float deltaSeconds);
	bool SelectOffer(int offerIndex, int offerCount);
	bool ConfirmSelection(int offerCount);
	bool CancelShotPreparation();
	bool ApplyPresentationSelection(
		int selectedOfferIndex,
		int heldOfferIndex,
		int offerCount);

private:
	int m_SelectedOfferIndex = 0;
	bool m_SelectionVisible = false;
	FlowState m_FlowState = FlowState::Selecting;
	float m_HandHiddenRatio = 0.0f;
};

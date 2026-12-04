#pragma once

// ポーズメニューの状態と、Game の更新ループが消費する一回限りの UI 要求を
// 所有する。この状態を限定した境界の内部に置き、UI の詳細が
// Game の公開ヘッダーの一部になることを防ぐ。
class GamePauseState final
{
private:
	bool m_Paused = false;
	bool m_PauseToggleRequested = false;
	bool m_ManualSaveRequested = false;
	bool m_FullscreenToggleRequested = false;
	bool m_ReturnToTitleConfirmationActive = false;
	bool m_DisplayApplyRequested = false;

public:
	bool IsPaused() const;
	void SetPaused(bool paused);
	bool TogglePaused();
	void ResumeAndDismissConfirmation();

	void RequestPauseToggle();
	bool ConsumePauseToggleRequest();
	void RequestManualSave();
	bool ConsumeManualSaveRequest();
	void RequestFullscreenToggle();
	bool ConsumeFullscreenToggleRequest();

	bool IsReturnToTitleConfirmationActive() const;
	void RequestReturnToTitleConfirmation();
	void CancelReturnToTitleConfirmation();

	void RequestDisplayApply();
	bool ConsumeDisplayApplyRequest();
};

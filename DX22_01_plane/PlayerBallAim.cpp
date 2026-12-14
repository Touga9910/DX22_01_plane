#include "PlayerBall.h"
#include "GameBattleCommands.h"
#include "GameBattleEvents.h"
#include "GameBattleView.h"
#include "GameRuntime.h"
#include "GameShotPrediction.h"
#include "Camera.h"
#include "Application.h"
#include "ShotDragInputPolicy.h"
#include "input.h"
#include "imgui/imgui.h"

#include <algorithm>
#include <chrono>
#include <cmath>

using namespace DirectX::SimpleMath;

// マウスによる照準とショットの準備を行う。物理状態はPlayerBall.cppで管理する。
/// <summary>
/// 照準とパワーの選択状態に応じてマウス入力を処理し、発射の準備を進める。
/// </summary>
void PlayerBall::UpdateAim()
{
	BattleState battleState = GameBattleView::State();

	const bool aiming = battleState == BattleState::AimingDirection ||
		battleState == BattleState::AimingPower;
	const bool preparationAllowed = aiming && GameBattleView::AcceptsHumanInput();
	const bool hasImGui = ImGui::GetCurrentContext() != nullptr;
	const bool imguiWantsMouse = hasImGui && ImGui::GetIO().WantCaptureMouse;
	const bool popupOpen = hasImGui && ImGui::IsPopupOpen(nullptr,
		ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel);

	RECT client{};
	GetClientRect(Application::GetWindow(), &client);
	const auto mouse = Input::GetMousePosition();
	const bool focused = GetForegroundWindow() == Application::GetWindow();
	const bool mouseInGame = mouse.x >= 0 && mouse.y >= 0 &&
		mouse.x < client.right && mouse.y < client.bottom;
	const auto action = ShotDragInputPolicy::Evaluate({
		m_IsPowerDragging, preparationAllowed, focused, mouseInGame,
		imguiWantsMouse, popupOpen,
		Input::GetKeyTrigger(VK_LBUTTON), Input::GetKeyPress(VK_LBUTTON),
		Input::GetKeyRelease(VK_LBUTTON), Input::GetKeyTrigger(VK_RBUTTON) });
	if (!preparationAllowed || !focused || popupOpen)
	{
		if (action == ShotDragInputPolicy::Action::Cancel) CancelMousePowerDrag();
		return;
	}

	if (m_IsPowerDragging)
	{
		if (action == ShotDragInputPolicy::Action::Cancel)
		{
			CancelMousePowerDrag();
		}
		else if (action == ShotDragInputPolicy::Action::Fire)
		{
			UpdateShotPowerFromMouseDrag();
			FireMouseShot();
			return;
		}
		else
		{
			UpdateShotPowerFromMouseDrag();
		}
	}
	else
	{
		if (battleState != BattleState::AimingDirection)
		{
			GameBattleCommands::BeginAimDirection();
		}

		UpdateAimDirectionFromMouse();

		if (action == ShotDragInputPolicy::Action::Begin)
		{
			BeginMousePowerDrag();
		}
		else if (action == ShotDragInputPolicy::Action::Cancel)
		{
			CancelMousePowerDrag();
		}
	}

	const auto worldKeyStarted = std::chrono::steady_clock::now();
	const std::uint64_t currentPreviewWorldKey =
		GameShotPrediction::PreviewWorldKey();
	GameRuntime::RecordTrajectoryPreviewWorldKey(
		std::chrono::duration<double, std::milli>(
			std::chrono::steady_clock::now() - worldKeyStarted).count());
	bool previewChanged =
		fabs(m_AimAngle - m_LastPreviewAimAngle) > 0.001f ||
		fabs(m_ShotPower - m_LastPreviewShotPower) > 0.001f ||
		(m_Ball->GetPosition() - m_LastPreviewPosition).LengthSquared() > 0.01f ||
		m_LastPreviewWorldKey != currentPreviewWorldKey;

	constexpr int kPreviewRefreshCooldownFrames = 1;
	const bool immediateRefresh =
		m_PreTrajectoryDirty || m_PrePositions.empty();
	const bool delayedRefresh =
		previewChanged && m_PreviewRefreshFramesRemaining <= 0;
	if (immediateRefresh || delayedRefresh)
	{
		GameRuntime::RecordTrajectoryPreviewRefresh();
		GeneratePreTrajectory(
			GetShotVector(), currentPreviewWorldKey);

		m_LastPreviewAimAngle = m_AimAngle;
		m_LastPreviewShotPower = m_ShotPower;
		m_LastPreviewPosition = m_Ball->GetPosition();
		m_PreTrajectoryDirty = false;
		m_PreviewRefreshFramesRemaining =
			kPreviewRefreshCooldownFrames;
	}
	else if (previewChanged)
	{
		--m_PreviewRefreshFramesRemaining;
	}
	else
	{
		m_PreviewRefreshFramesRemaining = 0;
		GameRuntime::RecordTrajectoryPreviewCacheReuse();
	}
}

/// <summary>
/// マウスの画面座標から照準に使う盤面上の座標を求める。
/// </summary>
bool PlayerBall::TryGetMouseAimPosition(Vector3& aimPosition) const
{
	const auto mouse = Input::GetMousePosition();
	return GameRuntime::MainCamera().TryUnprojectToPlane(mouse.x, mouse.y,
		m_Ball->GetPosition().y, aimPosition);
}

/// <summary>
/// 球からマウスが示す盤面座標への方向を求め、照準角を更新する。
/// </summary>
void PlayerBall::UpdateAimDirectionFromMouse()
{
	Vector3 aimPosition;                         // マウスが指している床上の座標
	if (!TryGetMouseAimPosition(aimPosition))
	{
		return;
	}

	Vector3 aimVector = aimPosition - m_Ball->GetPosition();
	aimVector.y = 0.0f;                           // 水平方向だけで角度を決める
	if (aimVector.LengthSquared() <= 0.0001f)
	{
		return;
	}

	m_AimAngle = static_cast<float>(std::atan2(aimVector.x, aimVector.z));
}

/// <summary>
/// 現在の照準を固定し、マウスによるショットの強さの調整を開始する。
/// </summary>
void PlayerBall::BeginMousePowerDrag()
{
	m_IsPowerDragging = true;                                             // パワードラッグ中にする
	m_LockedAimAngle = m_AimAngle;                                        // クリック時点の角度を固定する
	m_LockedShotDirection = Vector3(sin(m_LockedAimAngle), 0.0f, cos(m_LockedAimAngle));
	m_LockedShotDirection.Normalize();                                    // ショット方向として使えるよう正規化する
	m_PowerDragStartMousePos = Input::GetMousePosition();                 // パワー計算の基準位置を保存する
	m_ShotPower = m_MinShotPower;                                         // ドラッグ開始時は最小パワーにする
	m_PreTrajectoryDirty = true;                                          // 予測線を再計算対象にする
	GameBattleCommands::BeginPowerSelection();
}

/// <summary>
/// 固定した照準を使い、マウスのドラッグ量からショットの強さを更新する。
/// </summary>
void PlayerBall::UpdateShotPowerFromMouseDrag()
{
	m_AimAngle = m_LockedAimAngle;                                        // ドラッグ中は方向を固定する

	DirectX::XMFLOAT2 mousePos = Input::GetMousePosition();               // 現在のマウス座標を取得する

	const float dx = mousePos.x - m_PowerDragStartMousePos.x;             // ドラッグ開始位置からのX差分
	const float dy = mousePos.y - m_PowerDragStartMousePos.y;             // ドラッグ開始位置からのY差分
	const float dragDistance = std::sqrt(dx * dx + dy * dy);              // ドラッグ距離を計算する

	const float powerRatio =
		std::clamp(dragDistance / m_PixelsForMaxShotPower, 0.0f, 1.0f);    // 距離を0.0〜1.0の割合にする

	const float rawPower =
		m_MinShotPower + (m_MaxShotPower - m_MinShotPower) * powerRatio;   // 割合からパワー値を計算する

	const float steppedPower =
		std::floor(rawPower / m_PowerPreviewStep + 0.5f) * m_PowerPreviewStep; // 予測線の揺れを抑えるため丸める

	m_ShotPower = std::clamp(steppedPower, m_MinShotPower, m_MaxShotPower);
}

/// <summary>
/// パワー調整のドラッグを取り消し、予測弾道を更新できる状態にする。
/// </summary>
void PlayerBall::CancelMousePowerDrag()
{
	m_IsPowerDragging = false;                                      // パワードラッグを終了する
	m_ShotPower = m_MinShotPower;
	m_PowerDragStartMousePos = {};
	m_LockedAimAngle = m_AimAngle;
	m_LockedShotDirection = Vector3::Zero;
	m_PreTrajectoryDirty = true;                                    // 方向合わせに戻るため予測線を更新対象にする
	const auto battleState = GameBattleView::State();
	if (battleState == BattleState::AimingDirection || battleState == BattleState::AimingPower)
		GameBattleCommands::CancelShot(); // 物理進行や敵ターンへ移った後は巻き戻さない。
}

/// <summary>
/// マウスドラッグ中のショット準備を取り消す。
/// </summary>
void PlayerBall::CancelShotPreparationInput()
{
	CancelMousePowerDrag();
}

/// <summary>
/// ドラッグで決めた向きと強さで球を発射し、戦闘側にショット開始を通知する。
/// </summary>
void PlayerBall::FireMouseShot()
{
	// 従来のマウスショットは、次のティックで摩擦が適用される前に一度移動する。
	m_SkipSimulationOnNextFixedUpdate = true;
	m_AimAngle = m_LockedAimAngle;                                  // 固定していた角度を現在角度に反映する
	Shot(GetShotVector());                                          // 固定方向と現在パワーで速度を設定する
	m_IsPowerDragging = false;                                      // パワードラッグを終了する
	m_State = State::Simulation;                                    // 物理演算中に切り替える
	m_PrePositions.clear();                                         // ショット開始後は予測線を消す
	m_PreTrajectoryDirty = true;                                    // 次回停止後に予測線を再計算できるようにする
	m_StopCount = 0;                                                // 停止判定カウントをリセットする
	GameShotPrediction::WriteVerification(
		*this, GetVelocity(), m_SkipSimulationOnNextFixedUpdate);
	GameBattleEvents::PlayerShotFired(this);
}


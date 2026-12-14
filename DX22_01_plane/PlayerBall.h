#pragma once
#include "ShotPowerRules.h"

#include "BallComponent.h"
#include "BallTrajectoryPreview.h"
#include "BallRenderComponent.h"
#include "Texture.h"
#include "MeshRenderer.h"
#include "StaticMesh.h"
#include "utility.h"
#include "Material.h"
#include <cstdint>
#include "Mesh.h"

#include <algorithm>
#include <vector>
#include <memory>

class Camera;

//=======================================
// 軌跡の1点分の情報
//=======================================
struct TrailPoint
{
	DirectX::SimpleMath::Vector3 position;
	int timestamp;
	float lifeRatio;
	float intensity = 0.0f;
};

//=======================================
// プレイヤーボール
//=======================================
class PlayerBall final : public Component
{
public:
	//=======================================
	// プレイヤー状態
	//=======================================
	enum class State
	{
		Simulation, // 物理演算中
		Idle,       // ショット待ち
		Goal,       // ゴール
		Dead        // 死亡
	};

public:
	//=======================================
	// 基本処理
	//=======================================
	void Awake() override;
	void Update() override;
	void FixedUpdate() override;
	void Draw() override;
	void OnDestroy() override;

	//=======================================
	// イベント処理
	//=======================================
	void Defeat();
	void OnPocketHit();
	void EnterPocketQueue();
	void ReturnFromPocket(
		const DirectX::SimpleMath::Vector3& position);

	//=======================================
	// 状態管理
	//=======================================
	/// <summary>
	/// プレイヤー球の操作状態を設定する。
	/// </summary>
	void SetState(State state) { m_State = state; }
	/// <summary>
	/// プレイヤー球の現在の操作状態を返す。
	/// </summary>
	State GetState() const { return m_State; }
	/// <summary>
	/// 球が盤面上で入力待ちの状態かを判定する。
	/// </summary>
	bool IsIdle() const { return !m_IsPocketed && m_State == State::Idle; }
	/// <summary>
	/// 球がポケット待機中かを返す。
	/// </summary>
	bool IsPocketed() const { return m_IsPocketed; }

	//=======================================
	// ステータス系
	//=======================================
	void TakeDamage(int damage);
	/// <summary>
	/// 被ダメージの下限を1にして返す。
	/// </summary>
	static int CalculateIncomingDamage(int damage)
	{
		return (std::max)(1, damage);
	}
	void RefreshNuisanceDebuffs();

	//=======================================
	// ショット・軌跡系
	//=======================================
	/// <summary>
	/// 指定された発射速度を球に設定する。
	/// </summary>
	void Shot(DirectX::SimpleMath::Vector3 velocity) { m_Ball->GetMutableVelocity() = velocity; }
	void FireAutomatedShot(
		const DirectX::SimpleMath::Vector3& velocity);
	/// <summary>
	/// 実際の移動を記録した軌跡点を消去する。
	/// </summary>
	void ClearTrajectory() { m_TrajectoryPositions.clear(); }

	/// <summary>
	/// 球のステータスを設定し、予測弾道を再計算する状態にする。
	/// </summary>
	void SetStatus(const BallStatus& status)
	{
		m_Ball->SetStatus(status);
		m_PreTrajectoryDirty = true;
	}
	/// <summary>
	/// 球の現在のステータスを読み取り専用の参照で返す。
	/// </summary>
	const BallStatus& GetStatus() const { return m_Ball->GetStatus(); }
	/// <summary>
	/// 球の現在HPを設定する。
	/// </summary>
	void SetHP(int hp) { m_Ball->SetHP(hp); }
	/// <summary>
	/// 球の最大HPを設定する。
	/// </summary>
	void SetMaxHP(int maxHp) { m_Ball->SetMaxHP(maxHp); }
	/// <summary>
	/// 球の現在HPを返す。
	/// </summary>
	int GetHP() const { return m_Ball->GetHP(); }
	/// <summary>
	/// 球の最大HPを返す。
	/// </summary>
	int GetMaxHP() const { return m_Ball->GetMaxHP(); }
	/// <summary>
	/// 球の攻撃力を返す。
	/// </summary>
	int GetAttack() const { return m_Ball->GetAttack(); }
	/// <summary>
	/// 球がオーラによって受けている状態効果を返す。
	/// </summary>
	const StatusEffectCollection& GetAuraStatusEffects() const
	{
		return m_Ball->GetAuraStatusEffects();
	}
	/// <summary>
	/// プレイヤー球が撃破されたかを返す。
	/// </summary>
	bool IsDefeated() const { return m_Ball->IsDefeated(); }
	/// <summary>
	/// 球の物理コンポーネントが停止状態かを返す。
	/// </summary>
	bool IsStopped() const { return m_Ball->IsStopped(); }
	/// <summary>
	/// 球の現在の速度を返す。
	/// </summary>
	DirectX::SimpleMath::Vector3 GetVelocity() const { return m_Ball->GetVelocity(); }
	/// <summary>
	/// 球の現在のワールド座標を返す。
	/// </summary>
	DirectX::SimpleMath::Vector3 GetPosition() const { return m_Ball->GetPosition(); }
	/// <summary>
	/// 球の移動軌跡を描画に使う点列を返す。
	/// </summary>
	const std::vector<TrailPoint>& GetTrailPoints() const noexcept
	{
		return m_TrajectoryPositions;
	}
	/// <summary>
	/// マウスでショットの強さを調整中かを返す。
	/// </summary>
	bool IsPowerDragging() const noexcept { return m_IsPowerDragging; }
	/// <summary>
	/// ショット威力のドラッグを始めたクライアント座標（ピクセル）を返す。
	/// </summary>
	DirectX::XMFLOAT2 GetPowerDragStartMousePosition() const noexcept
	{
		return m_PowerDragStartMousePos;
	}
	void CancelShotPreparationInput();
	/// <summary>
	/// 現在のショットの強さを返す。
	/// </summary>
	float GetShotPower() const noexcept { return m_ShotPower; }
	/// <summary>
	/// ショットの強さを設定範囲内で0から1に換算する。
	/// </summary>
	float GetShotPowerRatio() const noexcept
	{
		const float range = m_MaxShotPower - m_MinShotPower;
		return range > 0.0f
			? std::clamp((m_ShotPower - m_MinShotPower) / range, 0.0f, 1.0f)
			: 0.0f;
	}
	/// <summary>
	/// プレイヤー球が利用する球コンポーネントを返す。
	/// </summary>
	BallComponent* GetBall() const { return m_Ball; }

	/// <summary>
	/// 球を盤面に表示できる状態かを返す。
	/// </summary>
	bool IsBallVisible() const;

	//=======================================
	// 弾道予測系
	//=======================================
	void GeneratePreTrajectory(
		const DirectX::SimpleMath::Vector3& initialVelocity,
		std::uint64_t worldKey);


	//=======================================
	// デバッグUI
	//=======================================
	void DrawImGui();

private:
	void Init();
	void Draw(Camera* cam);
	void Uninit();

	/// <summary>
	/// 描画コンポーネントにモデルとテクスチャの読み込みを依頼する。
	/// </summary>
	void LoadModel(const char* modelFilePath, const char* textureDirectory)
	{
		if (m_RenderComponent == nullptr || m_Ball == nullptr) return;
		m_RenderComponent->LoadModel(modelFilePath, textureDirectory);
		m_Ball->UpdateRadius();
	}
	/// <summary>
	/// 球の初期位置を設定する。
	/// </summary>
	void SetInitialPosition(const DirectX::SimpleMath::Vector3& position)
	{
		m_Ball->SetInitialPosition(position);
	}
	/// <summary>
	/// 球のステータスに合わせて物理コンポーネントの半径を更新する。
	/// </summary>
	void UpdateRadius() { m_Ball->UpdateRadius(); }
	/// <summary>
	/// 指定されたワールド変換を使って球のメッシュを描画する。
	/// </summary>
	void DrawMesh(const DirectX::SimpleMath::Matrix& worldMatrix)
	{
		if (m_RenderComponent != nullptr)
			m_RenderComponent->DrawMesh(worldMatrix);
	}
	/// <summary>
	/// 指定のダメージを球コンポーネントに反映する。
	/// </summary>
	void Damage(int damage) { m_Ball->Damage(damage); }

	//=======================================
	// Update内部処理
	//=======================================
	void UpdateSimulation();
	void UpdateDebugMove();
	void UpdateStopByFriction();
	void CheckFallRespawn();

	//=======================================
	// 軌跡更新
	//=======================================
	void AddTrailPoint();
	void UpdateTrailLife();

	//=======================================
	// マウスエイム・ショット操作
	//=======================================
	void UpdateAim();
	bool TryGetMouseAimPosition(DirectX::SimpleMath::Vector3& aimPosition) const;
	void UpdateAimDirectionFromMouse();
	void BeginMousePowerDrag();
	void UpdateShotPowerFromMouseDrag();
	void CancelMousePowerDrag();
	void FireMouseShot();
	DirectX::SimpleMath::Vector3 GetShotVector() const;

	//=======================================
	// 弾道予測の描画
	//=======================================
	void InitTrajectoryVisualModel();
	void DrawTrajectoryLine();

	void DrawGuideSegment(
		const DirectX::SimpleMath::Vector3& start,
		const DirectX::SimpleMath::Vector3& end,
		float thickness,
		float yOffset,
		int materialIndex);

	void DrawGuideCircle(
		const DirectX::SimpleMath::Vector3& center,
		float radius,
		float thickness,
		float yOffset,
		int materialIndex);

private:
	BallComponent* m_Ball = nullptr;
	BallRenderComponent* m_RenderComponent = nullptr;
	bool m_IsPocketed = false;

	//=======================================
	// 弾道予測用の簡易メッシュ
	//=======================================
	class PreviewMesh : public Mesh
	{
	public:
		/// <summary>
		/// 両面から描ける四角形の頂点とインデックスを設定する。
		/// </summary>
		void InitQuad()
		{
			m_vertices =
			{
				{
					DirectX::SimpleMath::Vector3(-0.5f, 0.0f, -0.5f),
					DirectX::SimpleMath::Vector3(0.0f, 1.0f, 0.0f),
					DirectX::SimpleMath::Color(1.0f, 1.0f, 1.0f, 1.0f),
					DirectX::SimpleMath::Vector2(0.0f, 1.0f)
				},
				{
					DirectX::SimpleMath::Vector3(0.5f, 0.0f, -0.5f),
					DirectX::SimpleMath::Vector3(0.0f, 1.0f, 0.0f),
					DirectX::SimpleMath::Color(1.0f, 1.0f, 1.0f, 1.0f),
					DirectX::SimpleMath::Vector2(1.0f, 1.0f)
				},
				{
					DirectX::SimpleMath::Vector3(0.5f, 0.0f, 0.5f),
					DirectX::SimpleMath::Vector3(0.0f, 1.0f, 0.0f),
					DirectX::SimpleMath::Color(1.0f, 1.0f, 1.0f, 1.0f),
					DirectX::SimpleMath::Vector2(1.0f, 0.0f)
				},
				{
					DirectX::SimpleMath::Vector3(-0.5f, 0.0f, 0.5f),
					DirectX::SimpleMath::Vector3(0.0f, 1.0f, 0.0f),
					DirectX::SimpleMath::Color(1.0f, 1.0f, 1.0f, 1.0f),
					DirectX::SimpleMath::Vector2(0.0f, 0.0f)
				}
			};

			// 両面描画用
			m_indices =
			{
				0, 2, 1,
				0, 3, 2,
				0, 1, 2,
				0, 2, 3
			};
		}
	};

private:
	//=======================================
	// 状態管理
	//=======================================
	State m_State = State::Idle;
	int m_StopCount = 0;
	bool m_SkipSimulationOnNextFixedUpdate = false;
	DirectX::SimpleMath::Vector3 m_DebugMoveInput = DirectX::SimpleMath::Vector3::Zero;

	//=======================================
	// フレーム管理
	//=======================================
	int m_CurrentFrame = 0;
	const int TRAIL_DURATION_FRAMES = 60;

	//=======================================
	// 軌跡
	//=======================================
	std::vector<TrailPoint> m_TrajectoryPositions;
	DirectX::SimpleMath::Vector3 m_LastTrailPos;

	//=======================================
	// 弾道予測データ
	//=======================================
	std::vector<TrailPoint> m_PrePositions;

	bool m_PreTrajectoryDirty = true;
	int m_PreviewRefreshFramesRemaining = 0;
	float m_LastPreviewAimAngle = 99999.0f;
	float m_LastPreviewShotPower = -1.0f;

	DirectX::SimpleMath::Vector3 m_LastPreviewPosition =
		DirectX::SimpleMath::Vector3(99999.0f, 99999.0f, 99999.0f);

	std::uint64_t m_LastPreviewWorldKey = 0;
	bool m_PreviewComplete = false;
	float m_PreviewReachableDistance = 0.0f;
	bool m_MaximumPowerPreviewValid = false;
	std::uint64_t m_MaximumPowerPreviewWorldKey = 0;
	DirectX::SimpleMath::Vector3 m_MaximumPowerPreviewDirection =
		DirectX::SimpleMath::Vector3::Zero;
	float m_MaximumPowerPreviewPower = 0.0f;
	float m_MaximumPowerPreviewDistance = 0.0f;
	bool m_MaximumPowerPreviewReachedBlockingContact = false;
	std::vector<DirectX::SimpleMath::Vector3> m_MaximumPowerPreviewPath;
	BallTrajectoryPreview::ContactGuide m_MaximumPowerPreviewContactGuide;

	//=======================================
	// 弾道予測描画
	//=======================================
	PreviewMesh m_PreviewMesh;
	MeshRenderer m_PreviewMeshRenderer;
	std::vector<std::unique_ptr<Material>> m_PreviewMaterials;
	std::vector<SUBSET> m_PreviewSubsets;

	bool m_PreviewHitBall = false;
	bool m_PreviewHitEnemy = false;

	DirectX::SimpleMath::Vector3 m_PreviewGhostBallPosition =
		DirectX::SimpleMath::Vector3::Zero;

	DirectX::SimpleMath::Vector3 m_PreviewHitBallPosition =
		DirectX::SimpleMath::Vector3::Zero;

	DirectX::SimpleMath::Vector3 m_PreviewObjectBallDirection =
		DirectX::SimpleMath::Vector3::Zero;

	//=======================================
	// エイム・ショット入力
	//=======================================
	float m_AimAngle = 0.0f;
	float m_ShotPower = 5.0f;

	const float m_MinShotPower = ShotPowerRules::Minimum;
	const float m_MaxShotPower = ShotPowerRules::Maximum;
	const float m_PowerStep = 0.1f;

	bool m_IsPowerDragging = false;
	float m_LockedAimAngle = 0.0f;

	DirectX::SimpleMath::Vector3 m_LockedShotDirection =
		DirectX::SimpleMath::Vector3::UnitZ;

	DirectX::XMFLOAT2 m_PowerDragStartMousePos{};

	const float m_PixelsForMaxShotPower = 300.0f;
	const float m_PowerPreviewStep = 0.1f;
};

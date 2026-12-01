#include "Renderer.h"
#include "Camera.h"
#include "Application.h"
#include "BattleViewportLayout.h"

#if defined(_DEBUG)
#include <optional>
#endif

using namespace DirectX::SimpleMath;

namespace
{
	// Keep the battle preference and viewport on the singleton's implementation
	// side so existing Camera storage remains compatible.
	bool battleViewOblique = false;
	Camera::Viewport battleViewport;
#if defined(_DEBUG)
	std::optional<Camera::BattleCameraAngles> debugBattleAngles;
#endif
}

/// <summary>
/// カメラを生成し、各メンバーを宣言時の初期値で初期化する。
/// </summary>
Camera::Camera()
{
	//必要ならば初期化処理を
}

/// <summary>
/// カメラを破棄する。
/// </summary>
Camera::~Camera()
{
}

/// <summary>
/// カメラの初期位置、注視点、水平角と高さを設定する。
/// </summary>
void Camera::Init()
{
	battleViewOblique = false;
	battleViewport = {};
#if defined(_DEBUG)
	ResetDebugBattleAngles();
#endif
	m_Position = Vector3(0.0f, 20.0f, -50.0f);	// カメラがどの位置にいるのか （X,Y,Z）
	m_Target = Vector3(0.0f, 0.0f, 0.0f);		// カメラがどの座標に向いているのか ＝ 中心点がどこなのか（X,Y,Z）
	m_CameraDirection = 3.14f;

	m_CameraDistanceY = 150.0f;
	m_TargetDistanceY = 150.0f;

}


/// <summary>
/// 現在の注視点を基準にカメラの位置を更新し、ビュー行列を再計算する。
/// </summary>
void Camera::Update()
{
	battleViewport = {};
	RefreshPosition();	// カメラの位置を更新
	UpdateViewMatrix(); // ビュー行列の更新
}

/// <summary>
/// 指定位置を注視点に設定し、カメラの位置とビュー行列を更新する。
/// </summary>
void Camera::Update(const Vector3& targetPos)
{
	// 視線はキャラクターに向ける
	m_Target = targetPos;

	// 位置の計算は引数なしのUpdate()に任せる（処理の共通化）
	Update();

	// ※もしUpdateViewMatrixがここで必要な場合は残します
	UpdateViewMatrix();
}

bool Camera::IsBattleViewOblique() const noexcept
{
	return battleViewOblique;
}

void Camera::ToggleBattleView() noexcept
{
	battleViewOblique = !battleViewOblique;
#if defined(_DEBUG)
	ResetDebugBattleAngles();
#endif
}

#if defined(_DEBUG)
Camera::BattleCameraAngles Camera::GetDebugBattleAngles() const noexcept
{
	const float presetPitch = battleViewOblique ? 90.0f - BattleViewportLayout::ObliqueElevationDegrees : 0.0f;
	return debugBattleAngles.value_or(BattleCameraAngles{presetPitch});
}

void Camera::SetDebugBattleAngles(const BattleCameraAngles& angles) noexcept
{
	const auto current = GetDebugBattleAngles();
	const auto clampAngle = [](float angle, float limit, float fallback) {
		return std::isfinite(angle) ? std::clamp(angle, -limit, limit) : fallback;
	};
	debugBattleAngles = BattleCameraAngles{
		clampAngle(angles.pitch, DebugPitchLimit, current.pitch),
		clampAngle(angles.yaw, DebugRotationLimit, current.yaw),
		clampAngle(angles.roll, DebugRotationLimit, current.roll)};
}

void Camera::ResetDebugBattleAngles() noexcept
{
	debugBattleAngles.reset();
}

bool Camera::HasDebugBattleAngles() const noexcept
{
	return debugBattleAngles.has_value();
}
#endif

Camera::Viewport Camera::GetViewport() const noexcept
{
	if (battleViewport.width > 0.0f && battleViewport.height > 0.0f) return battleViewport;
	return {0.0f, 0.0f, static_cast<float>(Application::GetWidth()),
		static_cast<float>(Application::GetHeight())};
}

void Camera::UpdateBattleView()
{
	battleViewport = {};
	if (auto* context = Renderer::GetDeviceContext())
	{
		UINT count = 1;
		D3D11_VIEWPORT viewport{};
		context->RSGetViewports(&count, &viewport);
		if (count == 1) battleViewport = {viewport.TopLeftX, viewport.TopLeftY, viewport.Width, viewport.Height};
	}
	const auto viewport = GetViewport();
	auto layout = BattleViewportLayout::Calculate(viewport.width, viewport.height, battleViewOblique, viewport.y);
	Vector3 up(0.0f, layout.cameraElevationCos, layout.cameraElevationSin);
	Vector3 eyeDirection(0.0f, layout.cameraElevationSin, -layout.cameraElevationCos);
#if defined(_DEBUG)
	if (debugBattleAngles)
	{
		const float pitch = DirectX::XMConvertToRadians(debugBattleAngles->pitch);
		const float yaw = DirectX::XMConvertToRadians(debugBattleAngles->yaw);
		const float roll = DirectX::XMConvertToRadians(debugBattleAngles->roll);
		const float sinPitch = std::sin(pitch), cosPitch = std::cos(pitch);
		const float sinYaw = std::sin(yaw), cosYaw = std::cos(yaw);
		const Vector3 forward(sinYaw * sinPitch, -cosPitch, cosYaw * sinPitch);
		const Vector3 unrolledRight(cosYaw, 0.0f, -sinYaw);
		const Vector3 unrolledUp(sinYaw * cosPitch, sinPitch, cosYaw * cosPitch);
		const float sinRoll = std::sin(roll), cosRoll = std::cos(roll);
		const Vector3 right = unrolledRight * cosRoll - unrolledUp * sinRoll;
		up = unrolledUp * cosRoll + unrolledRight * sinRoll;
		eyeDirection = -forward;
		const float centerSlope = -layout.cameraCenterOffset / layout.cameraDistance;
		layout = BattleViewportLayout::CalculateForAxes(viewport.width, viewport.height, viewport.y,
			{right.x, right.y, right.z}, {up.x, up.y, up.z}, {forward.x, forward.y, forward.z}, centerSlope);
	}
#endif
	const Vector3 tableCenter(0.0f, TableConfig::FIELD_HEIGHT, 0.0f);
	const Vector3 target = tableCenter + m_Target + up * layout.cameraCenterOffset;
	m_Position = target + eyeDirection * layout.cameraDistance;
	m_ViewMatrix = DirectX::XMMatrixLookAtLH(m_Position, target, up);
}

Matrix Camera::GetProjectionMatrix() const
{
	const auto viewport = GetViewport();
	const float width = (std::max)(1.0f, viewport.width);
	const float height = (std::max)(1.0f, viewport.height);
	return DirectX::XMMatrixPerspectiveFovLH(
		DirectX::XMConvertToRadians(BattleViewportLayout::VerticalFieldOfViewDegrees), width / height,
		BattleViewportLayout::NearPlane, BattleViewportLayout::FarPlane);
}

bool Camera::TryProjectToViewport(const Vector3& position, Vector2& screen) const
{
	const auto viewport = GetViewport();
	if (viewport.width <= 0.0f || viewport.height <= 0.0f) return false;

	Vector3 projected;
	DirectX::XMStoreFloat3(&projected, DirectX::XMVector3Project(position,
		viewport.x, viewport.y, viewport.width, viewport.height, 0.0f, 1.0f,
		GetProjectionMatrix(), m_ViewMatrix, Matrix::Identity));
	if (!std::isfinite(projected.x) || !std::isfinite(projected.y) ||
		!std::isfinite(projected.z) || projected.z < 0.0f || projected.z > 1.0f) return false;

	screen = Vector2(projected.x, projected.y);
	return true;
}

bool Camera::TryUnprojectToPlane(float mouseX, float mouseY, float planeY, Vector3& position) const
{
	const auto viewport = GetViewport();
	if (viewport.width <= 0.0f || viewport.height <= 0.0f) return false;

	const float x = std::clamp(mouseX, viewport.x, viewport.x + viewport.width);
	const float y = std::clamp(mouseY, viewport.y, viewport.y + viewport.height);
	const Matrix projection = GetProjectionMatrix();
	const auto unproject = [&](float depth)
	{
		Vector3 world;
		DirectX::XMStoreFloat3(&world, DirectX::XMVector3Unproject(DirectX::XMVectorSet(x, y, depth, 1.0f),
			viewport.x, viewport.y, viewport.width, viewport.height, 0.0f, 1.0f,
			projection, m_ViewMatrix, Matrix::Identity));
		return world;
	};
	const Vector3 nearPoint = unproject(0.0f);
	const Vector3 ray = unproject(1.0f) - nearPoint;
	if (std::fabs(ray.y) <= 0.0001f) return false;

	const float intersection = (planeY - nearPoint.y) / ray.y;
	if (!std::isfinite(intersection) || intersection < 0.0f) return false;
	position = nearPoint + ray * intersection;
	position.y = planeY;
	return true;
}

/// <summary>
/// 2Dまたは3D描画のビュー行列と射影行列を設定し、3D描画では指定された上書き設定を優先する。
/// </summary>
void Camera::SetCamera(int mode)
{
    if (mode == 0 && RenderViewOverride::current)
    {
        auto view = RenderViewOverride::current->view;
        auto projection = RenderViewOverride::current->projection;
        Renderer::SetViewMatrix(&view);
        Renderer::SetProjectionMatrix(&projection);
        return;
    }
	//3Dカメラ設定
	if (mode == 0)
	{
		// ビュー変換行列作成
		Renderer::SetViewMatrix(&m_ViewMatrix);

		Matrix projectionMatrix = GetProjectionMatrix();
		Renderer::SetProjectionMatrix(&projectionMatrix);
	}
	//2Dカメラ設定
	else if (mode == 1)
	{
		// ビュー変換行列作成
		Vector3 pos = { 0.0f, 0.0f, -10.0f };
		Vector3 tgt = {0.0f, 0.0f, 1.0f};
		Vector3 up = Vector3(0.0f, 1.0f, 0.0f);
		Matrix viewMatrix = DirectX::XMMatrixLookAtLH(pos, tgt, up); //左手系
		Renderer::SetViewMatrix(&viewMatrix);

		//プロジェクション行列の生成
		float nearPlane = 1.0f;       // ニアクリップ
		float farPlane = 1000.0f;     // ファークリップ

		//プロジェクション行列の生成
		Matrix projectionMatrix;
		projectionMatrix = DirectX::XMMatrixOrthographicLH(
			static_cast<float>(Application::GetWidth()),
			static_cast<float>(Application::GetHeight()),
			nearPlane, farPlane);

		projectionMatrix = DirectX::XMMatrixTranspose(projectionMatrix);
		Renderer::SetProjectionMatrix(&projectionMatrix);
	}
}


/// <summary>
/// ゲーム終了時のカメラの後処理として呼び出される。
/// </summary>
void Camera::Uninit()
{

}

/// <summary>
/// カメラの位置と注視点から左手系のビュー行列を計算する。
/// </summary>
void Camera::UpdateViewMatrix()
{
	Vector3 up = Vector3(0.0f, 1.0f, 0.0f);
	m_ViewMatrix = DirectX::XMMatrixLookAtLH(m_Position, m_Target, up);
}

/// <summary>
/// 注視点を設定し、その点を見下ろす位置にカメラを移動する。
/// </summary>
void Camera::SetTarget(DirectX::SimpleMath::Vector3 target)
{
	//カメラの注視点を更新
	m_Target = target;

	RefreshPosition();
}

/// <summary>
/// 注視点からの高さを設定し、見下ろしカメラの位置を更新する。
/// </summary>
void Camera::SetDistanceY(float dist)
{
	m_CameraDistanceY = dist;
	RefreshPosition();

}

/// <summary>
/// 注視点から設定された高さだけ離れた位置に、見下ろし用カメラを配置する。
/// </summary>
void Camera::RefreshPosition()
{
	m_Position = m_Target + Vector3(0.0f, m_CameraDistanceY, -0.1f);
}

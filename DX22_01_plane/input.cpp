#include "input.h"
#include "Application.h"

Input* Input::m_Instance = {};

// 入力管理のインスタンスを生成し、振動の残り時間とマウス座標の初期値を設定する。
void Input::Create()
{
	if (m_Instance)return;
	m_Instance = new Input;

	m_Instance->VibrationTime = 0;

	GetCursorPos(&m_Instance->mousePos);
	ScreenToClient(Application::GetWindow(), &m_Instance->mousePos);
	m_Instance->mousePos_old = m_Instance->mousePos;
}

// 前回値を保存して機器別に取得し、振動残回数をUpdate呼び出し単位で減らす。
void Input::Update()
{
	for (int i = 0; i < 256; i++) { m_Instance->keyState_old[i] = m_Instance->keyState[i]; }
	m_Instance->controllerState_old = m_Instance->controllerState;
	m_Instance->mousePos_old = m_Instance->mousePos;

	if (!GetKeyboardState(m_Instance->keyState))
	{
		ZeroMemory(m_Instance->keyState, sizeof(m_Instance->keyState));
		ZeroMemory(m_Instance->keyState_old, sizeof(m_Instance->keyState_old));
	}

	GetCursorPos(&m_Instance->mousePos);
	ScreenToClient(Application::GetWindow(), &m_Instance->mousePos);

	if (XInputGetState(0, &(m_Instance->controllerState)) != ERROR_SUCCESS)
	{
		m_Instance->controllerState = {};
		m_Instance->controllerState_old = {};
	}

	if (m_Instance->VibrationTime > 0) {
		m_Instance->VibrationTime--;
		if (m_Instance->VibrationTime == 0) {
			XINPUT_VIBRATION vibration;
			ZeroMemory(&vibration, sizeof(XINPUT_VIBRATION));
			vibration.wLeftMotorSpeed = 0;
			vibration.wRightMotorSpeed = 0;
			XInputSetState(0, &vibration);
		}
	}
}

// コントローラーの振動を止め、入力管理のインスタンスを解放する。
void Input::Release()
{
	//振動を終了させる
	XINPUT_VIBRATION vibration;
	ZeroMemory(&vibration, sizeof(XINPUT_VIBRATION));
	vibration.wLeftMotorSpeed = 0;
	vibration.wRightMotorSpeed = 0;
	XInputSetState(0, &vibration);

	//解放
	if (m_Instance)
	{
		delete m_Instance;
		m_Instance = NULL;
	}
}

// 保存した現在のキー押下ビットを返す。
bool Input::GetKeyPress(int key)
{
	return m_Instance->keyState[key] & 0x80;
}
// 保存したキーの新旧値が未押下から押下へ変わったかを返す。
bool Input::GetKeyTrigger(int key)
{
	return (m_Instance->keyState[key] & 0x80) && !(m_Instance->keyState_old[key] & 0x80);
}
// 保存したキーの新旧値が押下から未押下へ変わったかを返す。
bool Input::GetKeyRelease(int key)
{
	return !(m_Instance->keyState[key] & 0x80) && (m_Instance->keyState_old[key] & 0x80);
}

// 保存した左スティックの各成分を32767で割る。デッドゾーンや長さの正規化は行わない。
DirectX::XMFLOAT2 Input::GetLeftAnalogStick(void)
{
	SHORT x = m_Instance->controllerState.Gamepad.sThumbLX; // -32768～32767
	SHORT y = m_Instance->controllerState.Gamepad.sThumbLY; // -32768～32767

	DirectX::XMFLOAT2 res;
	res.x = x / 32767.0f; // -32768/32767～1（クランプなし）
	res.y = y / 32767.0f; // -32768/32767～1（クランプなし）
	return res;
}
// 保存した右スティックの各成分を32767で割る。デッドゾーンや長さの正規化は行わない。
DirectX::XMFLOAT2 Input::GetRightAnalogStick(void)
{
	SHORT x = m_Instance->controllerState.Gamepad.sThumbRX; // -32768～32767
	SHORT y = m_Instance->controllerState.Gamepad.sThumbRY; // -32768～32767

	DirectX::XMFLOAT2 res;
	res.x = x / 32767.0f; // -32768/32767～1（クランプなし）
	res.y = y / 32767.0f; // -32768/32767～1（クランプなし）
	return res;
}

// 左トリガーの入力値を0から1の範囲に変換して返す。
float Input::GetLeftTrigger(void)
{
	BYTE t = m_Instance->controllerState.Gamepad.bLeftTrigger; // 0～255
	return t / 255.0f;
}
// 右トリガーの入力値を0から1の範囲に変換して返す。
float Input::GetRightTrigger(void)
{
	BYTE t = m_Instance->controllerState.Gamepad.bRightTrigger; // 0～255
	return t / 255.0f;
}

// 保存した現在値で、マスク内のいずれかのボタンが押されているかを返す。
bool Input::GetButtonPress(WORD btn)
{
	return (m_Instance->controllerState.Gamepad.wButtons & btn) != 0;
}
// 保存した新旧値で、指定ボタン集合が未押下から押下ありへ変わったかを返す。
bool Input::GetButtonTrigger(WORD btn)
{
	return (m_Instance->controllerState.Gamepad.wButtons & btn) != 0 && (m_Instance->controllerState_old.Gamepad.wButtons & btn) == 0;
}
// 保存した新旧値で、指定ボタン集合が押下ありから未押下へ変わったかを返す。
bool Input::GetButtonRelease(WORD btn)
{
	return (m_Instance->controllerState.Gamepad.wButtons & btn) == 0 && (m_Instance->controllerState_old.Gamepad.wButtons & btn) != 0;
}

// コントローラーの両方のモーターを指定した強さで動かし、持続フレーム数を設定する。
void Input::SetVibration(int frame, float powor)
{
	// XINPUT_VIBRATION構造体のインスタンスを作成
	XINPUT_VIBRATION vibration;
	ZeroMemory(&vibration, sizeof(XINPUT_VIBRATION));

	// 指定強度をWORDへ変換する。範囲補正や有限性の検査は行わない。
	vibration.wLeftMotorSpeed = (WORD)(powor * 65535.0f);
	vibration.wRightMotorSpeed = (WORD)(powor * 65535.0f);
	XInputSetState(0, &vibration);

	// 自動停止までのUpdate残回数を上書きする。
	m_Instance->VibrationTime = frame;
}

// マウスの現在位置を取得
// 現在のマウス位置を2次元座標で返す。
DirectX::XMFLOAT2 Input::GetMousePosition()
{
	return DirectX::XMFLOAT2((float)m_Instance->mousePos.x, (float)m_Instance->mousePos.y);
}

// 前回Updateと現在の保存マウス位置の差を取得する。
// 現在と前回のマウス位置の差を返す。
DirectX::XMFLOAT2 Input::GetMouseMove()
{
	float dx = (float)(m_Instance->mousePos.x - m_Instance->mousePos_old.x);
	float dy = (float)(m_Instance->mousePos.y - m_Instance->mousePos_old.y);

	return DirectX::XMFLOAT2(dx, dy);
}
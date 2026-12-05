/// @file input.h
/// @brief 保存入力の静的APIと、キーボード・コントローラー用の自作コード定義。
#pragma once
#include <d3d11.h>  // DirectX11を使うためのヘッダーファイル
#include <DirectXMath.h> // DirectXの数学関連のヘッダーファイル

#include <Xinput.h> //XInputを使うためのヘッダーファイル
#pragma comment (lib, "xinput.lib") //XInputを使うために必要

/// @def XINPUT_A
/// @brief Aボタン用の入力ビットマスク（0x1000）。
#define XINPUT_A              0x1000
/// @def XINPUT_B
/// @brief Bボタン用の入力ビットマスク（0x2000）。
#define XINPUT_B              0x2000
/// @def XINPUT_X
/// @brief Xボタン用の入力ビットマスク（0x4000）。
#define XINPUT_X              0x4000
/// @def XINPUT_Y
/// @brief Yボタン用の入力ビットマスク（0x8000）。
#define XINPUT_Y              0x8000
/// @def XINPUT_UP
/// @brief 方向パッド上用の入力ビットマスク（0x0001）。
#define XINPUT_UP             0x0001
/// @def XINPUT_DOWN
/// @brief 方向パッド下用の入力ビットマスク（0x0002）。
#define XINPUT_DOWN           0x0002
/// @def XINPUT_LEFT
/// @brief 方向パッド左用の入力ビットマスク（0x0004）。
#define XINPUT_LEFT           0x0004
/// @def XINPUT_RIGHT
/// @brief 方向パッド右用の入力ビットマスク（0x0008）。
#define XINPUT_RIGHT          0x0008
/// @def XINPUT_START
/// @brief STARTボタン用の入力ビットマスク（0x0010）。
#define XINPUT_START          0x0010
/// @def XINPUT_BACK
/// @brief BACKボタン用の入力ビットマスク（0x0020）。
#define XINPUT_BACK           0x0020
/// @def XINPUT_LEFT_THUMB
/// @brief 左スティック押し込み用の入力ビットマスク（0x0040）。
#define XINPUT_LEFT_THUMB     0x0040 //左スティック押し込み
/// @def XINPUT_RIGHT_THUMB
/// @brief 右スティック押し込み用の入力ビットマスク（0x0080）。
#define XINPUT_RIGHT_THUMB    0x0080 //右スティック押し込み
/// @def XINPUT_LEFT_SHOULDER
/// @brief 左ショルダーボタン用の入力ビットマスク（0x0100）。
#define XINPUT_LEFT_SHOULDER  0x0100 // 左ショルダーボタン
/// @def XINPUT_RIGHT_SHOULDER
/// @brief 右ショルダーボタン用の入力ビットマスク（0x0200）。
#define XINPUT_RIGHT_SHOULDER 0x0200 // 右ショルダーボタン

/// @def VK_0
/// @brief 0用のキーコード（0x30）。
#define VK_0 0x30
/// @def VK_1
/// @brief 1用のキーコード（0x31）。
#define VK_1 0x31
/// @def VK_2
/// @brief 2用のキーコード（0x32）。
#define VK_2 0x32
/// @def VK_3
/// @brief 3用のキーコード（0x33）。
#define VK_3 0x33
/// @def VK_4
/// @brief 4用のキーコード（0x34）。
#define VK_4 0x34
/// @def VK_5
/// @brief 5用のキーコード（0x35）。
#define VK_5 0x35
/// @def VK_6
/// @brief 6用のキーコード（0x36）。
#define VK_6 0x36
/// @def VK_7
/// @brief 7用のキーコード（0x37）。
#define VK_7 0x37
/// @def VK_8
/// @brief 8用のキーコード（0x38）。
#define VK_8 0x38
/// @def VK_9
/// @brief 9用のキーコード（0x39）。
#define VK_9 0x39
/// @def VK_A
/// @brief A用のキーコード（0x41）。
#define VK_A 0x41
/// @def VK_B
/// @brief B用のキーコード（0x42）。
#define VK_B 0x42
/// @def VK_C
/// @brief C用のキーコード（0x43）。
#define VK_C 0x43
/// @def VK_D
/// @brief D用のキーコード（0x44）。
#define VK_D 0x44
/// @def VK_E
/// @brief E用のキーコード（0x45）。
#define VK_E 0x45
/// @def VK_F
/// @brief F用のキーコード（0x46）。
#define VK_F 0x46
/// @def VK_G
/// @brief G用のキーコード（0x47）。
#define VK_G 0x47
/// @def VK_H
/// @brief H用のキーコード（0x48）。
#define VK_H 0x48
/// @def VK_I
/// @brief I用のキーコード（0x49）。
#define VK_I 0x49
/// @def VK_J
/// @brief J用のキーコード（0x4A）。
#define VK_J 0x4A
/// @def VK_K
/// @brief K用のキーコード（0x4B）。
#define VK_K 0x4B
/// @def VK_L
/// @brief L用のキーコード（0x4C）。
#define VK_L 0x4C
/// @def VK_M
/// @brief M用のキーコード（0x4D）。
#define VK_M 0x4D
/// @def VK_N
/// @brief N用のキーコード（0x4E）。
#define VK_N 0x4E
/// @def VK_O
/// @brief O用のキーコード（0x4F）。
#define VK_O 0x4F
/// @def VK_P
/// @brief P用のキーコード（0x50）。
#define VK_P 0x50
/// @def VK_Q
/// @brief Q用のキーコード（0x51）。
#define VK_Q 0x51
/// @def VK_R
/// @brief R用のキーコード（0x52）。
#define VK_R 0x52
/// @def VK_S
/// @brief S用のキーコード（0x53）。
#define VK_S 0x53
/// @def VK_T
/// @brief T用のキーコード（0x54）。
#define VK_T 0x54
/// @def VK_U
/// @brief 既存VK_U定義のキーコード0x45。VK_Eと同値。
/// @note VK_Eと同じ保存キーを参照する既存値であり、別のコードへ補正しない。
#define VK_U 0x45
/// @def VK_V
/// @brief V用のキーコード（0x56）。
#define VK_V 0x56
/// @def VK_W
/// @brief W用のキーコード（0x57）。
#define VK_W 0x57
/// @def VK_X
/// @brief X用のキーコード（0x58）。
#define VK_X 0x58
/// @def VK_Y
/// @brief Y用のキーコード（0x59）。
#define VK_Y 0x59
/// @def VK_Z
/// @brief Z用のキーコード（0x5A）。
#define VK_Z 0x5A

/// @brief キーボード・コントローラー0・マウスの保存入力を静的APIから参照する窓口。
/// @details Create()とRelease()が共通インスタンスを管理する。取得関数は保存値を読むだけでOS入力を取り直さず、押下エッジも消費しない。
/// @note Update()・各取得関数・SetVibration()はCreate()済みかつRelease()前であることが必要。未生成時に0やfalseを返す保護はない。
/// 更新履歴と振動のフレーム数はUpdate()呼び出し単位で、固定物理tickや実時間とは別。マウスのクライアント座標への変換には有効なApplicationのウィンドウを使う。
class Input {
private:
	//自身のインスタンス
	static Input* m_Instance;

	//キー入力情報を保存する変数
	BYTE keyState[256]{};
	BYTE keyState_old[256]{};

	//コントローラー入力情報を保存する変数
	XINPUT_STATE controllerState{};
	XINPUT_STATE controllerState_old{};

	int VibrationTime; //振動継続時間をカウントする変数

	//マウス入力情報を保存する変数
	POINT mousePos{};       // 現在のマウス座標
	POINT mousePos_old{};   // 1フレーム前のマウス座標

public:

	/// @brief 共通の入力インスタンスを、まだなければ生成する。
	/// @details キーとコントローラーの保存状態は0、振動残回数は0とし、マウスの現在値を取得して前回値も同じにする。
	/// 既に生成済みなら何もせず、保存状態を初期化し直さない。キーボードとコントローラーの取得はUpdate()まで行わない。
	/// @note 有効なクライアント座標への変換にはApplicationのウィンドウが必要。マウス取得・座標変換の成否は検査しない。
	static void Create(); //作成
	/// @brief 前回値を保存し、各機器の状態と振動残回数を更新する。
	/// @pre Create()済みで、Release()を呼んでいないこと。
	/// @details 現在のキー・コントローラー・マウス値を前回値へコピーしてから、キーボード、マウス、コントローラー0を取得する。
	/// キーボード取得失敗時はキーの新旧配列だけを0にし、コントローラー取得失敗時はコントローラーの新旧状態だけを0にする。
	/// @note 失敗した機器の解放エッジは新旧とも0になるため通知されない。マウス取得・クライアント座標変換の成否は検査しない。
	/// 振動残回数が正なら1減らし、0になった時にコントローラー0へ停止を要求する。秒や固定物理tick数ではなく、この関数の呼び出し回数で数える。
	static void Update(); //更新
	/// @brief コントローラー0へ振動停止を要求し、共通入力インスタンスを解放する。
	/// @details インスタンスがなければ解放せず、停止要求だけを送る。繰り返し呼べる。
	/// @note 停止要求の成否は検査しない。解放後にUpdate()・取得関数・SetVibration()を使うには再度Create()が必要。
	static void Release(); //解放

	//キー入力
	/// @brief 保存した現在のキー状態が押下中かを返す。
	/// @param[in] key 256要素の保存配列へ渡す0から255のキーコード。範囲は検査しない。
	/// @return 現在値の0x80ビットが立っていればtrue。
	/// @pre Create()済みでRelease()前、かつkeyが0から255であること。
	/// @note OS状態を取り直さず、取得しても状態を消費しない。押下の立ち上がりやトグル用の下位ビットは判定しない。
	static bool GetKeyPress(int key);   //プレス(押している間ずっと)
	/// @brief 保存したキーの新旧値から、未押下から押下への変化を返す。
	/// @param[in] key 0から255のキーコード。範囲は検査しない。
	/// @return 現在の0x80ビットが立ち、前回は立っていなければtrue。
	/// @pre Create()済みでRelease()前、かつkeyが0から255であること。
	/// @note エッジはUpdate()間の保存値で判定する。呼び出しても消費せず、次のUpdate()まで同じ結果を返す。
	static bool GetKeyTrigger(int key); //トリガー(押し始めた時)
	/// @brief 保存したキーの新旧値から、押下から未押下への変化を返す。
	/// @param[in] key 0から255のキーコード。範囲は検査しない。
	/// @return 現在の0x80ビットがなく、前回は立っていればtrue。
	/// @pre Create()済みでRelease()前、かつkeyが0から255であること。
	/// @note Update()間の保存値を読み、取得しても消費しない。キーボード取得失敗時は新旧とも0となるためfalse。
	static bool GetKeyRelease(int key); //リリース(押し終わった時)

	//アナログスティック(コントローラー)
	/// @brief 保存した左スティックの各軸を32767で除算して返す。
	/// @return コントローラー0のsThumbLX、sThumbLYをそれぞれ32767.0fで割った無次元の値。
	/// @pre Create()済みでRelease()前であること。
	/// @note デッドゾーン処理やクランプは行わない。最小入力-32768は-32768/32767で約-1.00003となる。
	/// 各成分の変換であり、ベクトル長を1に制限しない。コントローラー取得失敗後の保存値は0。
	static DirectX::XMFLOAT2 GetLeftAnalogStick(void);
	/// @brief 保存した右スティックの各軸を32767で除算して返す。
	/// @return コントローラー0のsThumbRX、sThumbRYをそれぞれ32767.0fで割った無次元の値。
	/// @pre Create()済みでRelease()前であること。
	/// @note デッドゾーン処理やクランプは行わず、最小入力-32768は約-1.00003。ベクトル長も1に制限しない。
	/// コントローラー取得失敗後の保存値は0で、この取得関数自身は取得処理を行わない。
	static DirectX::XMFLOAT2 GetRightAnalogStick(void);

	//トリガー(コントローラー)
	/// @brief 保存した左トリガーの押し込み量を0から1へ換算する。
	/// @return コントローラー0のbLeftTriggerを255.0fで割った無次元の値。
	/// @pre Create()済みでRelease()前であること。
	/// @note ボタンの押下エッジではなく連続量。しきい値やデッドゾーンを設けず、コントローラー取得失敗後の保存値は0。
	static float GetLeftTrigger(void);
	/// @brief 保存した右トリガーの押し込み量を0から1へ換算する。
	/// @return コントローラー0のbRightTriggerを255.0fで割った無次元の値。
	/// @pre Create()済みでRelease()前であること。
	/// @note ボタンの押下エッジではなく連続量。しきい値やデッドゾーンを設けず、コントローラー取得失敗後の保存値は0。
	static float GetRightTrigger(void);

	//ボタン入力(コントローラー)
	/// @brief 指定マスクに含まれるボタンのいずれかが、保存状態で押されているかを返す。
	/// @param[in] btn XINPUT系のボタンビットマスク。複数ビットの指定もできる。
	/// @return 現在のwButtonsとbtnに共通ビットがあればtrue。btnが0ならfalse。
	/// @pre Create()済みでRelease()前であること。
	/// @note 複数ビットのすべてが押されている条件ではない。コントローラー0の保存値を読むだけで、取得や消費は行わない。
	static bool GetButtonPress(WORD btn);   //プレス(押している間ずっと)
	/// @brief 指定ボタン集合が未押下から押下ありへ変わったかを返す。
	/// @param[in] btn 押下有無をまとめて判定するボタンビットマスク。
	/// @return 現在はマスク内のいずれかが押され、前回はすべて未押下ならtrue。
	/// @pre Create()済みでRelease()前であること。
	/// @note 複数ビットの個別エッジではなく、集合の未押下から押下ありへの変化。取得しても消費しない。
	static bool GetButtonTrigger(WORD btn); //トリガー(押し始めた時)
	/// @brief 指定ボタン集合が押下ありから未押下へ変わったかを返す。
	/// @param[in] btn 押下有無をまとめて判定するボタンビットマスク。
	/// @return 現在はマスク内のすべてが未押下で、前回はいずれかが押されていればtrue。
	/// @pre Create()済みでRelease()前であること。
	/// @note 集合の押下ありから未押下への変化で、複数ビットの一部を離すだけでは成立しない。取得失敗で新旧とも0になる場合もfalse。
	static bool GetButtonRelease(WORD btn); //リリース(押し終わった時)

	//振動(コントローラー)
	/// @brief コントローラー0の両モーターへ同じ強度を要求し、振動残回数を上書きする。
	/// @param[in] frame 自動停止までのUpdate()呼び出し回数。正値なら呼び出しごとに減算する。
	/// @param[in] powor 強度として0から1の有限値を渡す。既存の引数名を使い、範囲補正は行わない。
	/// @pre Create()済みでRelease()前であり、poworが有限の0から1であること。
	/// @details powor*65535.0fをWORDへ変換して両モーターへ渡し、残回数をframeに設定する。要求の成否は検査しない。
	/// @note frameは秒や固定tick数ではない。0以下では自動停止のカウントを進めず、即時停止の指定にもならない。
	/// poworのクランプや非有限値の検査は行わず、範囲外の変換結果も保証しない。
	static void SetVibration(int frame = 1, float powor = 1);

	//マウス入力
	/// @brief 最後に保存したマウス位置を返す。
	/// @return 保存したX/Yの値。保存時の取得と変換が成功していれば、ウィンドウのクライアント座標（ピクセル）。
	/// @pre Create()済みでRelease()前であること。
	/// @note Create()またはUpdate()で保存した値を読み、この取得関数はOSを再取得しない。保存時のAPI失敗に対する代替座標は用意しない。
	static DirectX::XMFLOAT2 GetMousePosition(); // マウスの現在座標を取得
	/// @brief 現在と前回の保存マウス位置の差を返す。
	/// @return X/Yそれぞれの現在値から前回値を引いた移動量（ピクセル）。
	/// @pre Create()済みでRelease()前であること。
	/// @details Update()間の差分であり、秒当たりの速度ではない。Create()直後は新旧が同じなので0。
	/// @note 取得で差分を消費せず、次のUpdate()まで保持する。
	static DirectX::XMFLOAT2 GetMouseMove();     // マウスの移動量（デルタ）を取得
};


#pragma once
#include <memory>

/// @brief シーン固有の更新処理と任意のUI描画を定義する基底クラス。
/// @details Update() の実装は派生クラスが提供し、シーンの所有や切り替えは呼び出し側が扱う。
/// @note この型は更新や描画を自動実行せず、呼び出し頻度・順序やワールドの更新順を規定しない。
class Scene
{
public:

	/// @brief シーンの基底部分を構築する。
	/// @details 基底実装は空で、ゲームオブジェクトの生成やワールドの初期化は行わない。
	Scene();
	/// @brief 基底ポインターを通じて派生シーンを破棄できるようにする。
	/// @details 基底実装は空で、派生クラス固有のリソースの後始末は派生側が担う。
	virtual ~Scene();

	/// @brief シーン固有の更新処理を実行する。
	/// @details 派生クラスが実装する。呼び出し時点や頻度は呼び出し側が決める。
	virtual void Update() = 0;
	/// @brief シーン固有のUIを必要に応じて描画する。
	/// @details 基底実装は空で、UIが必要な派生クラスが上書きする。
	/// @note Update() との呼び出し順序や描画対象の準備は呼び出し側が管理する。
	virtual void DrawUI() {}
};

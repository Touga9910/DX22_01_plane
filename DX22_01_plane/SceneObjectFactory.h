#pragma once

class Texture2D;

/// @brief Game をUIコードへ公開せず、現在のワールドへ画面UI用オブジェクトを登録する静的な窓口。
/// @note 生成物は Scene が直接所有するのではなく、現在の Game の GameWorld が所有する。
class SceneObjectFactory final
{
public:
    /// @brief ScreenUi タグと Texture2D を持つ新しいゲームオブジェクトを現在のワールドへ登録する。
    /// @return 生成した GameObject が所有する Texture2D への借用ポインター。正常に戻る場合は非 null。
    /// @pre GameRuntime の初期化が成功し、終了前であること。Texture2D の Awake() で必要な描画器も有効であること。
    /// @details 型名をオブジェクト名として登録し、ScreenUi タグを付けて Texture2D を追加する。追加時に Awake() が呼ばれ、描画用バッファーなどを準備する。
    /// @note 呼び出し側へ所有権は移らず、delete しない。所有元オブジェクトの削除・ワールドの全消去や破棄後は使用できない。
    /// 画像の選択・読み込みは別途行う。生成・コンポーネント追加中の例外は捕捉せず、後段の失敗時に登録済みオブジェクトを元へ戻す処理もない。
    static Texture2D* CreateTexture2D();

    /// @brief 静的な生成窓口のインスタンス生成を禁止する。
    SceneObjectFactory() = delete;
};

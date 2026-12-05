#pragma once
#include <SimpleMath.h>
/// @brief 描画呼び出し中に使う、借用のビュー上書きを管理する。
/// @details current が設定されている間、Camera::SetCamera() の3D描画は View の行列を使い、
/// Camera::GetPosition() はその eye を返す。カメラ自身が保存する位置・行列を書き換える処理ではない。
/// @note 保存済みの行列を読むgetterや座標変換まで、すべて上書きする仕組みではない。
/// 上書き対象の選択と、GPUへの行列設定は呼び出し側のカメラ処理に従う。
/// @note current は共有のグローバル変数であり、スレッドごとの分離や同期は行わない。
/// 同時に書き換える用途ではなく、同じ描画スレッドで寿命と入れ子を管理する。
namespace RenderViewOverride
{
    /// @brief 上書き用のビュー行列・投影行列・視点位置を、値として所有する。
    /// @note Scope はこの構造体の値をコピーせず、構造体自身へのポインターを借用する。
    struct View { DirectX::SimpleMath::Matrix view,/**< @brief 3D描画でカメラ処理へ渡すビュー行列の値。 */projection;/**< @brief 3D描画でカメラ処理へ渡す投影行列の値。 */ DirectX::SimpleMath::Vector3 eye;/**< @brief 上書き中にカメラの位置取得が返す視点位置（ワールド座標）。 */ };
    /// @brief 現在の上書きビューへの借用ポインター。nullptr なら上書きを使わない。
    /// @note 所有権は持たず、参照先の存在や寿命を検査しない。Scope の使用中に手動で上書きすると、
    /// Scope 終了時にはその変更値ではなく、Scope が保存した previous へ戻る。
    inline const View* current=nullptr;
    /// @brief 上書き先を借用し、破棄時に保存した current のポインター値へ戻す。
    /// @details 入れ子は、後で作った Scope を先に破棄する順で使う。View の実体は保持・延命しない。
    /// @note 復元するのは current だけであり、GPUの定数バッファ、描画先、ビューポートは復元しない。
    /// GPU側の状態が必要な場合は、復元後の描画でも適切なカメラ設定を行う。
    struct Scope
    {
        /// @brief 構築時の current を保存した借用ポインター。破棄時の復元先となる。
        /// @note public な値だが、通常は呼び出し側で変更しない。変更すれば、その値が復元先になる。
        const View* previous;
        /// @brief current を保存し、value をこの Scope の上書き先にする。
        /// @param[in] value この Scope が有効な間に参照する View。コピーせず借用する。
        /// @pre value の実体を、この Scope の生存期間を通して有効な同じアドレスで保持すること。
        /// @note 一時的な View を渡して Scope だけを長く保持しても、View の寿命は延長されない。
        explicit Scope(const View& value):previous(current){current=&value;}
        /// @brief current に previous の保存値を代入する。
        /// @note 参照先の View は破棄せず、GPU状態も戻さない。復元先の View も、以後参照する間は生存させる。
        ~Scope(){current=previous;}
        /// @brief 復元責務の重複を避けるため、コピー構築を禁止する。
        /// @param[in] 1 コピー元に当たる Scope。削除済みのため渡して構築することはできない。
        Scope(const Scope&)=delete;
        /// @brief 保存済みの復元先をコピー代入で置き換えることを禁止する。
        /// @param[in] 1 コピー元に当たる Scope。削除済みのため代入には使えない。
        /// @return 削除済みのため、戻り値を取得する呼び出しはできない。
        Scope& operator=(const Scope&)=delete;
    };
}

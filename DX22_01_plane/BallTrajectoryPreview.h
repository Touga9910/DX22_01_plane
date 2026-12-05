#pragma once

#include "BallPhysicsRules.h"
#include "Collision.h"

#include <cstddef>
#include <cstdint>
#include <vector>

class BallComponent;
class GameWorld;
class Pocket;
class TableFrame;

/// @brief 照準表示用に、ショット球の進入軌道と最初の遮断接触を予測する。
/// @details 値のスナップショットに共通の接触・摩擦ルールを適用し、ワールドへ書き戻さない。
/// 位置はゲームのワールド座標、速度は1固定ティック当たりの移動量として扱う。1ティックはゲームの1/60秒に対応する。
/// @note HPの減算、ダメージ、報酬、戦闘イベントや接触後の連鎖は計算しない。
/// 能力・戦闘参加可否など、接触や減速に必要な分類値は物理入力として利用する。
namespace BallTrajectoryPreview
{
	/// @brief 1球の物理状態と接触ガイド用分類を保持する値のコピー。
	/// @note IDは照合用の値として扱い、予測中にポインターへ戻して参照しない。
	struct BallSnapshot final
	{
		/// @brief ID、位置・速度、半径・質量・反発・摩擦、能力と接触履歴を持つ物理状態。
		/// @note Capture() は BallStatus 全体もコピーするが、HPや攻撃値に対する戦闘処理は行わない。
		BallPhysicsRules::Body physics;
		/// @brief 摩擦処理が更新する1ティック分の速度差。
		/// @note 初期値を独立した加速力として積分する処理は行わない。
		DirectX::SimpleMath::Vector3 acceleration =
			DirectX::SimpleMath::Vector3::Zero;
		/// @brief true なら予測の選択・接触対象に含める。Capture() では CanSimulate() の結果。
		bool active = true;
		/// @brief 遮断接触の相手を敵として表示するか。物理応答そのものとは別のガイド用分類。
		bool guideEnemy = false;
		/// @brief 遮断接触の相手を連鎖衝撃の中心候補として表示するか。効果の発動を保証する値ではない。
		bool guideChainCenter = false;
	};

	/// @brief 予測が所有して使う球・壁・ポケットとショット球IDのスナップショット。
	/// @details 各配列の順序をそのまま接触探索に使う。同時刻の候補では先に見つけたものを優先する。
	/// @note 手動で作る場合は、球ごとに重複しないIDを与え、playerId とショット球のID・player分類を対応させる。
	/// 位置・速度、正の半径・質量など、共有の物理ルールが扱える値を呼び出し側で用意する。
	struct Input final
	{
		/// @brief 列挙順を保持した球のコピー。非アクティブな球も格納できるが、予測中は読み飛ばす。
		std::vector<BallSnapshot> balls;
		/// @brief ワールド座標の壁線分。配列順に接触時刻を調べ、反射後の軌道は生成しない。
		std::vector<Collision::Segment> walls;
		/// @brief ワールド座標のポケット中心と半径。到達すると遮断接触の通知なしで予測を完了する。
		std::vector<Collision::Sphere> pockets;
		/// @brief 予測中に位置を進める球のID。balls 内で一致する最初のアクティブな球を選ぶ。
		std::uintptr_t playerId = 0;
	};

	/// @brief 最初に受理された、貫通で通過しない球接触の表示情報。
	/// @note 壁・ポケット・摩擦停止では設定しない。hitBall が false のときは他の値を接触結果として使わない。
	struct ContactGuide final
	{
		/// @brief 貫通回数が増えない球接触を受理し、ガイド情報を設定したか。
		bool hitBall = false;
		/// @brief 相手の guideEnemy をコピーした値。与ダメージや撃破を表すものではない。
		bool hitEnemy = false;
		/// @brief 相手の guideChainCenter をコピーした値。連鎖効果を実行したことは表さない。
		bool chainImpactCenter = false;
		/// @brief 接触解決直後のショット球の中心位置（ワールド座標）。
		DirectX::SimpleMath::Vector3 playerPosition =
			DirectX::SimpleMath::Vector3::Zero;
		/// @brief 接触解決直後の相手球の中心位置（ワールド座標）。
		DirectX::SimpleMath::Vector3 ballPosition =
			DirectX::SimpleMath::Vector3::Zero;
		/// @brief 接触解決後の相手速度をXZ平面へ投影した表示方向。
		/// @note 長さの二乗が0.0001を超える場合だけ正規化する。それ以下ではゼロまたは微小なベクトルが残る。
		DirectX::SimpleMath::Vector3 ballDirection =
			DirectX::SimpleMath::Vector3::Zero;
	};

	/// @brief 進入軌道、遮断接触ガイドと予測処理の完了状態・計測値。
	struct Result final
	{
		/// @brief 開始点から終了位置までの表示用中心座標列（最大1000点）。
		/// @note 通常点は直前から1ワールド単位以上離れた場合に追加し、接触点と端点は間隔に関係なく追加を試みる。
		/// 同一位置は重複させず、上限後の点は保存しないため、常に最終位置を含むとは限らない。
		std::vector<DirectX::SimpleMath::Vector3> path;
		/// @brief 最初の非貫通の球接触の情報。該当接触がなければ既定値のまま。
		ContactGuide initialContactGuide;
		/// @brief 壁、または受理された非貫通の球接触で進入軌道を終了したか。
		/// @note ポケット到達や摩擦停止だけでは true にしない。
		bool reachedBlockingContact = false;
		/// @brief 摩擦停止、ポケット到達、壁または非貫通の球接触のいずれかで終了したか。
		/// @note 入力速度が無効・微小、対応するアクティブな球がない場合や、終了条件を満たさず1200ティック上限に達した場合は false のまま。
		/// 全ショットや戦闘連鎖の完了を意味せず、pathTruncated とも独立する。
		bool complete = false;
		/// @brief 1000点の保存上限により、追加しようとした新しい軌跡点を捨てたか。
		/// @note 物理予測の打ち切りそのものは表さない。この値が true でも complete は true になり得る。
		bool pathTruncated = false;
		/// @brief 移動・接触探索を行った外側ループの回数（最大1200）。
		/// @note ティック先頭の摩擦で停止を検出した回は加算しない。
		int ticks = 0;
		/// @brief 受け取った input.balls の要素数。非アクティブな球を含み、早期終了でも設定する。
		std::size_t copiedBalls = 0;
		/// @brief Predict() 本体の実測経過時間（ミリ秒）。シミュレーション上の経過時間ではない。
		/// @note 入力速度やショット球の確認で早期終了した場合は0のまま。呼び出し前の値渡し用コピー時間は含めない。
		double milliseconds = 0.0;
	};

	/// @brief 指定された球・台枠・ポケットを列挙順に値へコピーする。
	/// @param[in] balls 球の一覧。null、所有元なし、衝突コンポーネントなしの要素は除く。
	/// @param[in] tableFrames 壁を取得する台枠の一覧。有効かつ所有元がアクティブな要素を使う。
	/// @param[in] pockets ポケットの一覧。所有元がアクティブな要素を使い、ポケット自身の有効フラグは判定しない。
	/// @param[in] player playerId とplayer分類の基準になるショット球。balls に含まれることはこの関数では保証しない。
	/// @param[in] pierceMaximumUses ショット球へ設定する貫通回数の上限。
	/// @param[in] pierceSpeedRetention 貫通後の速度へ掛ける保持率（無次元）。
	/// @return 有効な取得対象をコピーした入力。非アクティブな球も active=false で含まれ得る。
	/// @details 球のIDとplayerIdには BallComponent のアドレス値を使う。物理コンポーネントがあれば、
	/// 半径・質量・反発・摩擦と加速度をそこから取得する。敵・ブレイク球などの物理分類とガイド用分類も設定する。
	/// @note 過去の貫通使用回数・接触相手の履歴は取得せず、新規 Body の初期値を基準にする。
	/// 入力ポインターは取得中だけ参照し、返したIDは以後の予測で参照先として使わない。ワールドへの書き戻しは行わない。
	Input Capture(
		const std::vector<BallComponent*>& balls,
		const std::vector<TableFrame*>& tableFrames,
		const std::vector<Pocket*>& pockets,
		const BallComponent& player,
		int pierceMaximumUses,
		float pierceSpeedRetention);
	/// @brief ワールドの列挙順に球・台枠・ポケットの入力をコピーする。
	/// @param[in] world 取得元のワールド。ForEachComponent() の列挙対象から取得する。
	/// @param[in] player playerId とplayer分類の基準になるショット球。world 内にあるかは検証しない。
	/// @param[in] pierceMaximumUses ショット球へ設定する貫通回数の上限。
	/// @param[in] pierceSpeedRetention 貫通後の速度へ掛ける保持率（無次元）。
	/// @return 球の物理状態と、対象となる壁・ポケットを所有する入力。
	/// @details 所有元が破棄要求済みの要素はワールドの列挙で除かれる。取得後の絞り込みと値の作り方は一覧を渡す版と同じで、
	/// 非アクティブな球はコピーされても予測対象にはしない。過去の貫通使用回数・接触履歴は引き継がない。
	/// @note 元のワールドを変更せず、HP・ダメージ・報酬や戦闘イベントも計算しない。
	Input Capture(
		const GameWorld& world,
		const BallComponent& player,
		int pierceMaximumUses,
		float pierceSpeedRetention);

	/// @brief コピーした入力から、最初の遮断接触までの表示用進入軌道を求める。
	/// @param[in] input 値として受け取り、この呼び出しの内部だけで更新する球・壁・ポケット。
	/// @param[in] velocity 選択したショット球へ上書きする初速度（ワールド単位/固定ティック）。
	/// @param[in] skipFirstPlayerFriction true なら最初のティックだけ、ショット球の摩擦・停止判定を省略する。
	/// @return 保存した軌跡、最初の非貫通の球接触ガイド、完了状態と計測値。
	/// @details playerId に一致する最初のアクティブな球だけを移動させる。他球の位置は速度で積分せず、
	/// 接触解決による位置・速度の補正だけが起こり得る。最短の接触をポケット、壁、球の順に探索し、同時刻なら先の候補を保つ。
	/// 貫通回数が増える接触では進行を続け、壁や受理された非貫通の球接触では反射後・衝突後の軌道へ進まない。
	/// @note 速度が非有限、長さの二乗が0.0001以下、またはショット球が見つからない場合は、球数以外が既定値の結果を返す。
	/// 他の入力値を包括的に検証する処理ではない。探索は最大1200ティック、1ティックの接触は32回までとし、残りの移動を処理しきらない場合がある。
	/// @note HP・ダメージ・戦闘状態や接触後の連鎖を生成せず、元ワールドにも書き戻さない。
	/// complete はこの限定した予測の終了理由、pathTruncated は保存点上限の通知として別々に確認する。
	Result Predict(
		Input input,
		const DirectX::SimpleMath::Vector3& velocity,
		bool skipFirstPlayerFriction);

	/// @brief フレームごとの弾道プレビュー再利用判定を補助する64ビットのキーを求める。
	/// @param[in] world 球・台枠・ポケットを列挙して物理入力を読み取るワールド。
	/// @param[in] pierceMaximumUses キーへ含める貫通回数の上限。
	/// @param[in] pierceSpeedRetention キーへ含める貫通後の速度保持率（無次元）。
	/// @return アドレス、列挙順、選択された物理値・分類値を順に混ぜたハッシュ値。
	/// @details 浮動小数点値はビット表現のまま使い、球の位置・速度、物理係数、接触に使う能力・参加可否、壁とポケットなどを含める。
	/// 入力全体のスナップショットは作らないが、壁を得る GetWalls() の一時ベクター確保は起こり得る。
	/// @note playerId、照準速度、skipFirstPlayerFriction を引数に持たず、全ての状態の同値やハッシュの無衝突を保証しない。
	/// キャッシュには必要な他の呼び出し条件も併せて用い、プロセスをまたぐ永続IDや戦闘結果の識別値として使わない。
	std::uint64_t WorldKey(
		const GameWorld& world,
		int pierceMaximumUses,
		float pierceSpeedRetention);
}

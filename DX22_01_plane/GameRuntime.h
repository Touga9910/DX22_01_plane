#pragma once

#include <cstddef>
#include <string>

class Camera;
class Game;
class GameObject;
class GameWorld;
class SceneObjectFactory;

/// @brief アプリケーションからゲームの実行・計測・オブジェクト基盤へアクセスする静的な窓口。
/// @details ゲームルール自体は Game と各専用コントローラーが管理する。
/// @note 現在の Game を使用する API は、特記がない限り Initialize() の成功後から Shutdown() の前までに呼び出す。
/// Game の存在を検査して代替値を返す窓口ではない。明示的な Game を受け取る生成処理と共有カメラの寿命は各 API の説明に従う。
class GameRuntime final
{
public:
    /// @brief 描画・入力・カメラとゲーム状態を初期化し、開始シーンを準備する。
    /// @retval true Game の初期化処理が最後まで完了した。
    /// @retval false 描画器の初期化に失敗した。エラーを通知し、描画器の終了処理を行って戻る。
    /// @pre アプリケーションのウィンドウなど、描画器の初期化に必要な外側の準備を済ませておく。
    /// @note 同じ実行期間に繰り返すための冪等な初期化ではない。設定・保存データの読み込みや各機能の初期化を伴う。
    /// 生成や初期化中の例外はこの窓口では捕捉しない。
    static bool Initialize();
    /// @brief 入力・シーン・ワールド・固定物理など、ゲームの1フレームを更新する。
    /// @param[in] elapsedSeconds 前回更新からの経過時間。単位は秒で、有限の0以上の値を渡す。
    /// @details Game の更新処理へそのまま渡す。この窓口では時間の検証・補正を行わない。
    /// @note 破棄要求済みのオブジェクトを更新処理内の所定の地点で除去する。状態による早期終了もある。
    static void Update(double elapsedSeconds);
    /// @brief 固定物理時計の未消化時間と直近フレームの物理計測値をリセットする。
    /// @details 次に固定物理のフレーム時間を受け付ける際は、渡された経過時間を固定更新1回分の秒数に置き換える。
    /// フレーム時間の集計全体や物理時計の累積破棄秒数を消去する操作ではない。
    /// @note Game が存在しない場合は何もしない。初期化前や終了後にも呼び出せる。
    static void ResetFrameTiming();
    /// @brief 1フレーム分の処理時間を照準中の統計と有効なフレーム時間計測へ記録する。
    /// @param[in] frameMilliseconds フレーム全体の所要時間。単位はミリ秒。有限値を渡し、負値は0として記録する。
    /// @param[in] updateMilliseconds 更新処理の所要時間。単位はミリ秒。有限値を渡し、負値は0として記録する。
    /// @param[in] drawMilliseconds 描画処理の所要時間。単位はミリ秒。有限値を渡し、負値は0として記録する。
    /// @param[in] presentMilliseconds 画面提示の所要時間。単位はミリ秒。有限値を渡し、負値は0として記録する。
    /// @details 最初に現在の戦闘状態に応じて照準計測の開始・継続・終了を更新する。設定が有効で未出力の照準結果があれば、ローカルログへの出力を試みる。
    /// 続いて、フレーム時間計測の設定が有効で実際に計測中の場合だけ、4種類の時間と直近の物理ステップ数を保存する。
    /// @note IsFrameTimingMeasurementActive() が false でも照準統計は更新する。移動中から停止へ変化した場合は、フレーム時間計測の集計を完了し得る。
    static void RecordFrameTiming(
        double frameMilliseconds,
        double updateMilliseconds,
        double drawMilliseconds,
        double presentMilliseconds);
    /// @brief 設定で有効なフレーム時間計測が現在進行中かを調べる。
    /// @retval true 計測設定が有効で、実行状態も計測中である。
    /// @retval false 設定が無効、または実行状態が計測中ではない。
    /// @note 照準中のプレビュー統計の有効状態とは別の判定である。
    static bool IsFrameTimingMeasurementActive();
    /// @brief 有効なフレーム時間計測へショット予測の所要時間を1件加える。
    /// @param[in] milliseconds ショット予測の所要時間。単位はミリ秒。有限値を渡し、負値は0として加算する。
    /// @note 計測設定が無効、または計測中ではない場合は何もしない。実際の予測処理を実行する API ではない。
    static void RecordShotPredictionTiming(double milliseconds);
	/// @brief 照準計測中の弾道プレビュー予測時間・呼び出し回数・球のコピー数を加算する。
	/// @param[in] milliseconds 予測処理の所要時間。単位はミリ秒。有限値を渡し、負値は0として加算する。
	/// @param[in] copiedBalls この呼び出しでコピーした球の個数。
	/// @note 照準計測中でなければ何もしない。フレーム時間計測の設定による判定は行わない。
	static void RecordTrajectoryPreviewPrediction(
		double milliseconds,
		std::size_t copiedBalls);
	/// @brief 照準計測中の弾道プレビュー盤面キー生成時間と呼び出し回数を加算する。
	/// @param[in] milliseconds 盤面キー生成の所要時間。単位はミリ秒。有限値を渡し、負値は0として加算する。
	/// @note 照準計測中でなければ何もしない。フレーム時間計測の設定による判定は行わない。
	static void RecordTrajectoryPreviewWorldKey(double milliseconds);
	/// @brief 照準計測中の弾道プレビューキャッシュ再利用フレーム数を1増やす。
	/// @note 照準計測中でなければ何もしない。同じフレームで複数回呼ぶと、その回数だけ増える。
	static void RecordTrajectoryPreviewCacheReuse();
	/// @brief 照準計測中の弾道プレビュー再計算回数を1増やす。
	/// @note 照準計測中でなければ何もしない。プレビューの再計算自体は行わない。
	static void RecordTrajectoryPreviewRefresh();
	/// @brief 照準計測中の最大威力プレビューキャッシュ再利用回数を1増やす。
	/// @note 照準計測中でなければ何もしない。キャッシュの検索や更新自体は行わない。
	static void RecordMaximumPowerPreviewCacheReuse();
    /// @brief 現在のワールド・シーンUIなど、ゲームの1フレームを描画する。
    /// @pre Initialize() が成功し、必要な描画環境が有効な期間に呼び出す。
    /// @note 画面提示はこの窓口では行わず、外側の描画ループが担当する。
    static void Draw();
    /// @brief 設定・プレイ記録の終了処理を行い、シーン・ワールド・実行時リソースと Game を破棄する。
    /// @details シーンを終了してからワールドのオブジェクトを消去し、入力・描画器も終了する。
    /// @note Game が存在しない場合は何もしない。World() の借用参照とゲームが所有するオブジェクト・コンポーネントへの借用ポインターは、終了後に使用できない。
    static void Shutdown();

    /// @brief ゲームから利用する共有カメラを取得する。
    /// @return 初回取得時に生成される共有 Camera への借用参照。呼び出し側へ所有権は移らない。
    /// @note この取得自体に Game の存在は必要ない。カメラは Game とは独立した静的インスタンスで、Shutdown() はカメラの終了処理を呼ぶが実体は破棄しない。
    /// 取得だけではカメラを初期設定しないため、描画に使用できる状態かは呼び出し側で確認する。
    static Camera& MainCamera();
    /// @brief 現在の Game が所有するワールドを取得する。
    /// @return 現在の Game の実行状態に属する GameWorld への変更可能な借用参照。
    /// @note 呼び出し側で破棄しない。Game の終了・破棄後は使用できない。ワールドが存続していても、中のオブジェクトはシーン切り替えなどで先に破棄され得る。
    static GameWorld& World();

    /// @brief 明示した Game のワールドへ新しいゲームオブジェクトを登録する。
    /// @param[in] game 登録先ワールドを保持する有効な Game。現在の共有 Game である必要はない。
    /// @param[in] name 新しいオブジェクトにコピーして保持する識別名。
    /// @return 指定した Game のワールドが所有する新規 GameObject への借用ポインター。正常に戻る場合は非 null。
    /// @note Scene の直接所有にはならない。呼び出し側で delete せず、ワールドによる削除・全消去・破棄後は使用しない。
    /// 生成や登録中の例外は捕捉しない。明示した Game とそのワールドは呼び出し中も有効でなければならない。
    static GameObject* CreateObject(
        Game& game,
        const std::string& name);
    /// @brief 現在の共有 Game のワールドへ新しいゲームオブジェクトを登録する。
    /// @param[in] name 新しいオブジェクトにコピーして保持する識別名。
    /// @return 現在の Game のワールドが所有する新規 GameObject への借用ポインター。正常に戻る場合は非 null。
    /// @note 明示的な Game を受け取る生成処理と同じ所有・借用条件を持つ。現在の Game が必要で、生成や登録中の例外は捕捉しない。
    static GameObject* CreateObject(const std::string& name);
    /// @brief 現在の Game のワールドに所属するオブジェクトへ遅延破棄を要求する。
    /// @param[in] object 対象の借用ポインター。null または現在のワールドに所属しないものは無視する。
    /// @details 所属している場合だけ破棄要求フラグを設定する。この呼び出しでは実体を削除せず、ワールドが破棄要求済みのオブジェクトを除去する際に破棄する。
    /// @note null を渡す場合も現在の Game は必要である。要求後も所有権はワールドにあり、呼び出し側で解放しない。実際の除去後は借用ポインターを使用できない。
    static void DestroyObject(GameObject* object);

    /// @brief 静的な実行窓口のインスタンス生成を禁止する。
    GameRuntime() = delete;

private:
    friend class SceneObjectFactory;
    // 実行中の共有 Game を借用する。存在確認は行わない。
    static Game& CurrentGame();
};

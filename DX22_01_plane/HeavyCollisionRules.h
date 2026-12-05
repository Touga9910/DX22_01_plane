/// @file
/// @brief 重量スタック、敵の移動距離、ショット間の倍率と消費計算を公開する。
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <unordered_map>
#include <unordered_set>

/// @brief 保有する重量スタックと、ショット内の敵ごとの記録を値として操作する。
/// @details ゲームオブジェクトやHPへ直接作用せず、付与・消費結果の利用は呼び出し側に委ねる。
/// 敵IDは不透明な比較用キーであり、ポインターとして参照せず、所有や生存確認も行わない。
/// @pre 公開Stateを直接変更する場合も、スタック・生成数の非負性、距離設定の有限な正値、整数演算の表現可能範囲を保つこと。
/// @note 個々の関数が明記する補正以外は自動実行しない。各区間の開始・終了は呼び出し側が通知する。
namespace HeavyCollisionRules
{
	static constexpr float DefaultDistancePerStack = 40.0f;///< @brief 距離設定が無効な場合の既定値。1スタック当たり40ワールド距離。
	static constexpr int DefaultGainLimitPerTurn = 10;///< @brief 既定の付与数上限。BeginShot()で始まる生成区間当たり10個。

	/// @brief 付与要求を、実付与と2種類の上限超過へ分けた結果。
	/// @note bool変換はgrantedだけを見るため、falseでも呼び出し元の記録が変わっている場合がある。
	struct GainResult
	{
		int requested = 0;///< @brief 0以上へ補正した要求付与数。上限による破棄分も含む。
		int granted = 0;///< @brief ターン用上限と保有上限を通した、実際の付与数。
		int discardedByTurnLimit = 0;///< @brief ターン用の残り付与枠に入らなかった要求数。
		int discardedByStorageLimit = 0;///< @brief ターン用上限を通過した後、保有上限に入らなかった数。
		int turnLimit = DefaultGainLimitPerTurn;///< @brief この結果の計算に使った非負の付与数上限。

		/// @brief 実際に1個以上付与されたかを取得する。
		/// @retval true grantedが正。
		/// @retval false grantedが0以下。要求や使用済み記録の有無は表さない。
		explicit operator bool() const
		{
			return granted > 0;
		}
	};

	/// @brief 持続する保有数、ショット内の記録、次回と現在の倍率を所有する。
	/// @note コンテナーも自身の値として所有する。公開フィールドへの代入では自動補正しない。
	struct State
	{
		int stackCount = 0;///< @brief 持続する保有数。通常は0～int最大値とし、消費しても付与済み数は減らさない。
		float distancePerStack = DefaultDistancePerStack;///< @brief 距離由来の1スタックに必要なワールド距離。有限かつ正の値を使う。
		int gainLimitPerTurn = DefaultGainLimitPerTurn;///< @brief BeginShot()で始まる区間の付与数上限。0は付与なし。
		int gainedThisTurn = 0;///< @brief 現区間で実際に付与した数。距離由来と個別付与で共用し、BeginShot()で0へ戻す。
		std::unordered_map<std::uintptr_t, float> distanceByEnemyThisShot;///< @brief 敵IDごとの累積ワールド距離。距離の水平化や敵種別の判定は呼び出し側で行う。
		std::unordered_set<std::uintptr_t> microGeneratedEnemiesThisShot;///< @brief 今回の個別付与機会を使用済みの敵ID。上限で付与0だった敵も記録される。
		float pendingEnemyCollisionMultiplier = 1.0f;///< @brief 次のBeginShot()へ渡す敵同士衝突ダメージ倍率（無次元）。予約は上書きする。
		float activeEnemyCollisionMultiplier = 1.0f;///< @brief 現区間の敵同士衝突ダメージ倍率（無次元）。EndShot()で1へ戻す。
	};

	/// @brief 距離設定と生成上限を補正して残し、その他の状態を既定値へ戻す。
	/// @param[in,out] state 保有数・距離/敵記録・現在/予約倍率を初期化する状態。
	/// @details 距離設定が非有限または0以下なら既定40、生成上限が負なら0とする。
	/// @note 付与済み数も0にし、両倍率を1へ戻す。外部のゲーム状態は変更しない。
	inline void Reset(State& state)
	{
		const float distancePerStack =
			std::isfinite(state.distancePerStack) && state.distancePerStack > 0.0f
			? state.distancePerStack
			: DefaultDistancePerStack;
		const int gainLimit = (std::max)(0, state.gainLimitPerTurn);
		state = {};
		state.distancePerStack = distancePerStack;
		state.gainLimitPerTurn = gainLimit;
	}

	/// @brief 1スタックに必要なワールド距離を設定する。
	/// @param[in,out] state 距離設定だけを書き換える状態。
	/// @param[in] distance 有限かつ正なら保持する距離。0以下・NaN・無限大なら既定40。
	/// @note 累積済みの距離や保有数は変更せず、0を無制限や付与停止の指定として扱わない。
	inline void SetDistancePerStack(State& state, float distance)
	{
		state.distancePerStack =
			std::isfinite(distance) && distance > 0.0f
			? distance
			: DefaultDistancePerStack;
	}

	/// @brief 付与数上限を0以上に設定し、現区間の付与済み数の超過分を切り詰める。
	/// @param[in,out] state 上限と付与済み数を変更する状態。
	/// @param[in] gainLimit 新しい上限。負値は0。0なら以降の付与枠はない。
	/// @note 保有数は減らさない。付与済み数はmin(現在値, 新上限)だけで、負値を0へ補正する処理はない。
	inline void SetGainLimitPerTurn(State& state, int gainLimit)
	{
		state.gainLimitPerTurn = (std::max)(0, gainLimit);
		state.gainedThisTurn = (std::min)(
			state.gainedThisTurn,
			state.gainLimitPerTurn);
	}

	/// @brief 生成区間と敵の記録を初期化し、予約倍率を現在の倍率へ移す。
	/// @param[in,out] state 付与済み数、距離/使用済み敵記録、両倍率を更新する状態。
	/// @details gainedThisTurnを0へ戻し、両コンテナーを空にする。現在倍率へmax(1, 予約倍率)を設定して予約倍率を1へ戻す。
	/// @note 保有数と距離・上限の設定は維持する。区間開始の自動検出や倍率の有限性検査は行わない。
	inline void BeginShot(State& state)
	{
		state.gainedThisTurn = 0;
		state.distanceByEnemyThisShot.clear();
		state.microGeneratedEnemiesThisShot.clear();
		state.activeEnemyCollisionMultiplier =
			(std::max)(1.0f, state.pendingEnemyCollisionMultiplier);
		state.pendingEnemyCollisionMultiplier = 1.0f;
	}

	/// @brief 指定した敵IDへ、今回の移動距離を加算する。
	/// @param[in,out] state 敵ごとの距離を所有する状態。
	/// @param[in] enemyId 比較用の敵ID。0なら何もしない。
	/// @param[in] distance 今回加えるワールド距離。0以下なら何もしない。
	/// @param[in] generatesDistanceStacks falseなら何もしない。
	/// @pre 記録する距離と加算後の距離が有限であること。
	/// @note 水平距離への変換や敵の生存確認は行わない。NaNや正の無限大も明示的には除外しない。
	/// ここでは距離を記録するだけで、スタックを付与しない。
	inline void RecordEnemyMovement(
		State& state,
		std::uintptr_t enemyId,
		float distance,
		bool generatesDistanceStacks)
	{
		if (!generatesDistanceStacks || enemyId == 0 || distance <= 0.0f) return;
		state.distanceByEnemyThisShot[enemyId] += distance;
	}

	/// @brief 残り付与枠とint最大値の保有上限まで、スタックを加える。
	/// @param[in,out] state 保有数と現区間の付与済み数を実付与分だけ増やす状態。
	/// @param[in] amount 要求付与数。負値は0として扱う。
	/// @return 要求数、実付与数、ターン用上限と保有上限の各超過数を持つ結果。
	/// @pre 保有数と付与済み数が非負で、各整数演算をintで表せること。
	/// @note すべての要求を受け入れる保証はない。消費で保有枠が空いても、付与済み数の枠は戻らない。
	inline GainResult ApplyGain(State& state, int amount)
	{
		GainResult result;
		result.requested = (std::max)(0, amount);
		result.turnLimit = (std::max)(0, state.gainLimitPerTurn);
		const int remainingThisTurn = (std::max)(
			0,
			result.turnLimit - state.gainedThisTurn);
		const int permitted = (std::min)(
			result.requested,
			remainingThisTurn);
		result.discardedByTurnLimit = result.requested - permitted;
		const int storageRemaining =
			(std::numeric_limits<int>::max)() -
			(std::max)(0, state.stackCount);
		result.granted = (std::min)(permitted, storageRemaining);
		result.discardedByStorageLimit = permitted - result.granted;
		state.stackCount += result.granted;
		state.gainedThisTurn += result.granted;
		return result;
	}

	/// @brief 敵ごとの距離から付与要求を計算し、付与後に今回の記録を消す。
	/// @param[in,out] state 距離記録を読み、保有数・付与済み数・記録・現在倍率を更新する状態。
	/// @param[in] generationBonus 基本要求が正の場合だけ、合計へ1度加えるボーナス。負値は0。
	/// @return ApplyGain()による実付与と超過数。bool変換は実付与が正かだけを表す。
	/// @pre 距離設定は有限かつ正、各距離は有限かつ非負で、floor(距離/設定値)をintで表せること。
	/// @details 敵ごとに距離/設定値を切り捨ててから合計し、要求合計をint最大値までに制限する。
	/// @note 付与0でも距離記録・使用済み敵記録を消し、現在倍率を1へ戻す。距離の端数は次回へ持ち越さない。
	/// 予約倍率、距離設定、生成上限は維持する。付与済み数は実付与分を加算した値を残し、0へ戻さない。
	inline GainResult EndShot(State& state, int generationBonus = 0)
	{
		long long requested = 0;
		for (const auto& [enemyId, distance] : state.distanceByEnemyThisShot)
		{
			(void)enemyId;
			requested += (std::max)(0, static_cast<int>(
				std::floor(distance / state.distancePerStack)));
			requested = (std::min)(
				requested,
				static_cast<long long>((std::numeric_limits<int>::max)()));
		}
		if (requested > 0)
		{
			requested = (std::min)(
				requested + (std::max)(0, generationBonus),
				static_cast<long long>((std::numeric_limits<int>::max)()));
		}
		const GainResult result = ApplyGain(
			state,
			static_cast<int>(requested));
		state.distanceByEnemyThisShot.clear();
		state.microGeneratedEnemiesThisShot.clear();
		state.activeEnemyCollisionMultiplier = 1.0f;
		return result;
	}

	/// @brief まだ使用していない敵IDの付与機会を記録し、ApplyGain()を試みる。
	/// @param[in,out] state 使用済み敵ID、保有数、現区間の付与済み数を更新する状態。
	/// @param[in] enemyId 比較用の敵ID。0なら付与機会を記録しない。
	/// @param[in] amount 要求付与数。0以下なら付与機会を記録しない。
	/// @return 実付与と超過数。ID0・非正要求・重複IDなら要求数0の結果。
	/// @note 新IDは上限を調べる前に使用済みにするため、実付与0/falseでも集合が変わり得る。
	/// その場合も同じ区間では再試行できない。敵の生存確認は行わない。
	inline GainResult GenerateOncePerEnemy(
		State& state,
		std::uintptr_t enemyId,
		int amount = 1)
	{
		GainResult result;
		result.turnLimit = (std::max)(0, state.gainLimitPerTurn);
		if (enemyId == 0 || amount <= 0 ||
			!state.microGeneratedEnemiesThisShot.insert(enemyId).second)
		{
			return result;
		}
		return ApplyGain(state, amount);
	}

	/// @brief 非負の要求数と保有数の小さい方だけ消費する。
	/// @param[in,out] state 保有数だけを減らす状態。
	/// @param[in] amount 要求消費数。0以下は消費なしで、全消費の指定ではない。
	/// @return 実際の消費数。正常な状態では0から処理前の保有数まで。
	/// @pre 保有数が非負であること。公開値の負値を正規化する関数ではない。
	/// @note 消費しても付与済み数や敵の記録、倍率は変更しない。
	inline int Consume(State& state, int amount)
	{
		const int requested = (std::max)(0, amount);
		const int consumed = (std::min)(state.stackCount, requested);
		state.stackCount -= consumed;
		return consumed;
	}

	/// @brief 次のBeginShot()へ渡す敵同士の衝突ダメージ倍率を上書き予約する。
	/// @param[in,out] state 予約倍率だけを書き換える状態。
	/// @param[in] multiplier 無次元の倍率。max(1.0f, multiplier)を保持する。
	/// @note 現在倍率は変更しない。0も倍率1になり、無効化指定ではない。有限性は検査せず正の無限大も残る。
	inline void ArmNextEnemyCollisionMultiplier(State& state, float multiplier)
	{
		state.pendingEnemyCollisionMultiplier = (std::max)(1.0f, multiplier);
	}

	/// @brief 現在倍率を掛けてlroundで丸め、0以上の整数ダメージを返す。
	/// @param[in] state 読み取る現在倍率を持つ状態。
	/// @param[in] damage 補正前の整数ダメージ。
	/// @return max(0, int(lround(float(damage) * 現在倍率)))の計算値。
	/// @pre 積と丸め結果が有限で、intの範囲で表せること。
	/// @note 状態やHPを変更せず、相手の種類の確認や入力の範囲・有限性の補正も行わない。
	inline int ScaleEnemyCollisionDamage(const State& state, int damage)
	{
		return (std::max)(0, static_cast<int>(std::lround(
			static_cast<float>(damage) * state.activeEnemyCollisionMultiplier)));
	}

	/// @brief 重量フィニッシャーの参照数・消費数・追加ダメージを表す値。
	/// @note PreviewFinisher()は計算だけを行い、実消費にはConsumeForFinisher()を使う。
	struct FinisherResult
	{
		int referenced = 0;///< @brief 計算時点で参照した非負の保有数。消費後の残数ではない。
		int consumed = 0;///< @brief PreviewFinisher()では予定消費数、ConsumeForFinisher()では実際の消費数。
		int bonusDamage = 0;///< @brief 消費数と単価から算出した非負の整数追加ダメージ。HPには適用しない。
	};

	/// @brief 消費数と追加ダメージが両方正かを判定する。
	/// @param[in] result 読み取る計算結果。
	/// @retval true consumedとbonusDamageが両方正。
	/// @retval false どちらかが0以下。
	/// @note referencedとの大小関係や、実際に消費・命中したかは検証しない。
	inline bool IsEffectiveFinisher(const FinisherResult& result)
	{
		return result.consumed > 0 && result.bonusDamage > 0;
	}

	/// @brief 計算結果から連鎖攻撃の対象数上限を求める。
	/// @param[in] result 有効性と消費数を読む結果。
	/// @return 有効な結果で消費数が5以上なら3、それ以外は2。有効でなくても0は返さない。
	/// @note 対象の収集や切り詰めは呼び出し側が行う。
	inline std::size_t FinisherTargetLimit(const FinisherResult& result)
	{
		return IsEffectiveFinisher(result) && result.consumed >= 5 ? 3u : 2u;
	}

	/// @brief 保有数を変えずに、フィニッシャーの予定消費数と追加ダメージを計算する。
	/// @param[in] state 保有数を読む状態。
	/// @param[in] damagePerStack 1消費当たりの追加ダメージ。
	/// @param[in] consumeAmount 消費上限。0以下は消費なしであり、全消費指定ではない。
	/// @return 非負の参照数、予定消費数、非負の追加ダメージを持つ値。
	/// @pre 単価と積が有限で、積に0.5を加えた値をintで表せること。
	/// @details 非負の保有数と非負の消費上限の小さい方を予定数とし、単価との積に0.5を足して整数化する。
	/// 消費数と追加ダメージの両方が正にならなければ、予定消費数を0へ戻す。
	/// @note HPや実保有数は変更しない。ScaleEnemyCollisionDamage()のlroundとは丸め方が異なる。
	inline FinisherResult PreviewFinisher(const State& state, float damagePerStack, int consumeAmount)
	{
		FinisherResult result;
		result.referenced = (std::max)(0, state.stackCount);
		result.consumed = (std::min)(result.referenced, (std::max)(0, consumeAmount));
		result.bonusDamage = (std::max)(0, static_cast<int>(
			damagePerStack * static_cast<float>(result.consumed) + 0.5f));
		if (!IsEffectiveFinisher(result)) result.consumed = 0;
		return result;
	}

	/// @brief PreviewFinisher()の計算後に、予定数を実際の保有数から消費する。
	/// @param[in,out] state 保有数だけを実消費分減らす状態。
	/// @param[in] damagePerStack 1消費当たりの追加ダメージ。PreviewFinisher()と同じ計算条件を満たすこと。
	/// @param[in] consumeAmount 消費上限。0以下は消費なし。
	/// @return 処理前の参照数、実際の消費数、追加ダメージを持つ結果。
	/// @note HPへの適用、命中確認、範囲攻撃の実行、付与済み枠の回復は行わない。
	inline FinisherResult ConsumeForFinisher(
		State& state,
		float damagePerStack,
		int consumeAmount)
	{
		FinisherResult result = PreviewFinisher(state, damagePerStack, consumeAmount);
		result.consumed = Consume(state, result.consumed);
		return result;
	}
}

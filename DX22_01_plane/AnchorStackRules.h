#pragma once

#include "SimpleMath.h"

#include <algorithm>
#include <cmath>

/// @brief 自錨・敵錨の追加、共有、5:1変換と復帰位置を値だけで扱うルール。
/// @details 球やワールドを参照せず、渡された状態・整数・座標を更新または計算する。衝突の成立、敵の生存判定、効果の実行時期は呼び出し側が担う。
/// @pre 整数の加減算・乗算がintの表現範囲に収まる値を渡すこと。状態全体を自動で正規化する処理ではない。
namespace AnchorStackRules
{
	/// @brief プレイヤー所有の自錨、敵錨からの変換進捗、復帰位置の保存値。
	/// @note 公開値への直接代入では範囲補正しない。球の所有権や寿命を管理する型ではない。
	struct State
	{
		int playerStacks = 0/**< @brief 自錨の保有数。加算・消費で更新し、上限は各呼び出しで指定する。 */;
		int conversionProgress = 0; /**< @brief 敵錨5個を自錨1個へ変換するときの共有余り。通常は0から4で、ConsumeEnemyStacksが更新する。 */
		bool returnPositionPending = false/**< @brief 未使用の復帰先が保存されているか。保存でtrue、取り出し成功でfalseにする。 */;
		DirectX::SimpleMath::Vector3 returnPosition = DirectX::SimpleMath::Vector3::Zero/**< @brief 保存済み復帰先の座標のコピー。取り出し成功後はZeroへ戻す。 */;
		int nextAnchorGrantBonus = 0/**< @brief ゲーム側が次の敵錨付与へ渡す追加値の保持欄。この名前空間の関数は自動で消費・更新しない。 */;
	};

	static constexpr int EnemyStacksPerPlayerStack = 5/**< @brief 自錨1個へ変換するために必要な敵錨数（5個）。 */;

	/// @brief 非負扱いの加算量を足し、0から非負扱いの上限までへ補正する。
	/// @param[in] value 補正前の値。加算前に0へ補正することはない。
	/// @param[in] amount 加算量。負なら0として扱う。
	/// @param[in] maximum 上限。負なら0として扱う。
	/// @return clamp(value + max(0, amount), 0, max(0, maximum))の値。
	/// @pre 加算がintの表現範囲に収まること。
	inline int AddClamped(int value, int amount, int maximum)
	{
		return std::clamp(value + (std::max)(0, amount), 0, (std::max)(0, maximum));
	}

	/// @brief 自錨へ加算し、上限補正後と補正前の差を返す。
	/// @param[in,out] state playerStacksを更新する状態。他の値は変更しない。
	/// @param[in] amount 加算要求数。負なら0として扱う。
	/// @param[in] maximum 自錨の上限。負なら0として扱う。
	/// @return 更新後のplayerStacksから元の値を引いた差。元の値が上限を超えていれば負にもなる。
	/// @pre 加算と差分がintの表現範囲に収まること。
	inline int AddPlayerStacks(State& state, int amount, int maximum)
	{
		const int before = state.playerStacks;
		state.playerStacks = AddClamped(state.playerStacks, amount, maximum);
		return state.playerStacks - before;
	}

	/// @brief 敵錨へ加算し、上限補正後と補正前の差を返す。
	/// @param[in,out] enemyStacks 更新する敵錨。更新後は0から非負の上限まで。
	/// @param[in] amount 加算要求数。負なら0として扱う。
	/// @param[in] maximum 敵錨の上限。負なら0として扱う。
	/// @return 更新後から元の値を引いた差。元の値が上限を超えていれば負にもなる。
	/// @pre 加算と差分がintの表現範囲に収まること。
	inline int AddEnemyStacks(int& enemyStacks, int amount, int maximum)
	{
		const int before = enemyStacks;
		enemyStacks = AddClamped(enemyStacks, amount, maximum);
		return enemyStacks - before;
	}

	inline int CalculateEnemyGrant(
		int baseAmount,
		int playerStacks,
		int playerStacksPerBonus,
		int oneShotBonus);

	/// @brief 敵錨の付与要求、実更新量と付与前後の値。
	struct EnemyGrantResult
	{
		int requested = 0/**< @brief 基本値・自錨による加算・追加値から求めた敵錨の付与要求数。 */;
		int granted = 0/**< @brief 実際に保存した値から補正前の値を引いた差。元の値が上限外なら負になる場合がある。 */;
		int before = 0/**< @brief 付与前の敵錨の入力値。範囲補正前の値をそのまま記録する。 */;
		int after = 0/**< @brief 付与と上限補正を行った後の敵錨の値。 */;
	};

	/// @brief 敵錨の衝突時付与量を計算し、上限補正して記録する。
	/// @param[in,out] enemyStacks 付与対象の敵錨。
	/// @param[in] baseAmount 基本付与数。負なら0。
	/// @param[in] playerStacks 追加付与の計算に使う自錨数。負なら0。
	/// @param[in] playerStacksPerBonus 追加1個を得る自錨数。0以下なら自錨による加算なし。
	/// @param[in] oneShotBonus 今回の追加付与数。負なら0。
	/// @param[in] maximum 敵錨の上限。負なら0。
	/// @return 要求量、未補正の付与前値、補正後の値とその差分。
	/// @note 衝突や生存状態を判定せず、渡された値だけで確定する。oneShotBonusの消費管理は呼び出し側が担う。
	inline EnemyGrantResult GrantEnemyStacksOnCollision(
		int& enemyStacks,
		int baseAmount,
		int playerStacks,
		int playerStacksPerBonus,
		int oneShotBonus,
		int maximum)
	{
		EnemyGrantResult result;
		result.before = enemyStacks;
		result.requested = CalculateEnemyGrant(
			baseAmount,
			playerStacks,
			playerStacksPerBonus,
			oneShotBonus);
		result.granted = AddEnemyStacks(
			enemyStacks, result.requested, maximum);
		result.after = enemyStacks;
		return result;
	}

	/// @brief 2体の敵錨を上限内の大きい方へ揃えた値と差分。
	/// @note before値は入力そのものではなく、0から非負の上限までに補正した値。
	struct EnemyShareResult
	{
		int firstBefore = 0/**< @brief 最初の敵の入力を0から非負の上限までへ補正した値。 */;
		int secondBefore = 0/**< @brief 次の敵の入力を0から非負の上限までへ補正した値。 */;
		int shared = 0/**< @brief 補正した2値の大きい方。両方の敵錨へ保存する。 */;
		int firstGained = 0/**< @brief sharedからfirstBeforeを引いた非負の差。未補正の入力との差ではない。 */;
		int secondGained = 0/**< @brief sharedからsecondBeforeを引いた非負の差。未補正の入力との差ではない。 */;
	};

	/// @brief 2体の敵錨を上限内に補正し、その大きい方を両方へ保存する。
	/// @param[in,out] firstStacks 最初の敵錨。
	/// @param[in,out] secondStacks 次の敵錨。
	/// @param[in] maximum 共通の上限。負なら0。
	/// @return 補正済みの元の2値、共有値、各補正値からの増加分。
	/// @note 2値を加算しない。敵の生存や共有の可否は呼び出し側が判定する。
	inline EnemyShareResult ShareEnemyStacks(
		int& firstStacks,
		int& secondStacks,
		int maximum)
	{
		EnemyShareResult result;
		const int cap = (std::max)(0, maximum);
		result.firstBefore = std::clamp(firstStacks, 0, cap);
		result.secondBefore = std::clamp(secondStacks, 0, cap);
		result.shared = (std::max)(result.firstBefore, result.secondBefore);
		firstStacks = result.shared;
		secondStacks = result.shared;
		result.firstGained = result.shared - result.firstBefore;
		result.secondGained = result.shared - result.secondBefore;
		return result;
	}

	/// @brief 自錨を指定数まで、指定数が0以下なら全量消費する。
	/// @param[in,out] state playerStacksから消費数を差し引く状態。
	/// @param[in] amount 正なら消費上限、0以下なら非負の保有分すべて。
	/// @return 呼び出し前のmax(0, playerStacks)から実際に消費した数。
	/// @note 元のplayerStacksが負なら消費は0で、負の保存値自体は補正しない。
	inline int ConsumePlayerStacks(State& state, int amount)
	{
		const int available = (std::max)(0, state.playerStacks);
		const int consumed = amount <= 0 ? available : (std::min)(available, amount);
		state.playerStacks -= consumed;
		return consumed;
	}

	/// @brief 敵錨の消費量と、5:1変換後に実更新した自錨の差分。
	struct EnemyConsumeResult
	{
		int consumed = 0/**< @brief 敵錨から実際に差し引いた非負の数。 */;
		int playerStacksGenerated = 0/**< @brief 変換後の自錨から変換前の自錨を引いた実更新量。上限により生成分を失うことがあり、元の自錨が上限外なら負にもなり得る。 */;
	};

	/// @brief 敵錨を消費し、共有進捗で5個につき自錨1個へ変換する。
	/// @param[in,out] enemyStacks 消費数を差し引く敵錨。元が負なら消費0で、その値は補正しない。
	/// @param[in,out] state 変換進捗とplayerStacksを更新する状態。
	/// @param[in] amount 正なら消費上限、0以下なら非負の敵錨すべて。
	/// @param[in] playerStackMaximum 生成後の自錨の上限。負なら0。
	/// @return 敵錨の実消費数と、自錨へ上限補正して保存した際の実差分。
	/// @pre conversionProgressは0から4とし、進捗の加算・自錨の加算と差分がintの表現範囲に収まること。
	/// @note 消費数と既存進捗を合算した5での余りを保持する。上限で自錨へ加えられなかった生成分は進捗へ戻さない。
	inline EnemyConsumeResult ConsumeEnemyStacks(
		int& enemyStacks,
		State& state,
		int amount,
		int playerStackMaximum)
	{
		const int available = (std::max)(0, enemyStacks);
		const int consumed = amount <= 0
			? available
			: (std::min)(available, amount);
		enemyStacks -= consumed;

		const int totalProgress = state.conversionProgress + consumed;
		const int generated = totalProgress / EnemyStacksPerPlayerStack;
		state.conversionProgress = totalProgress % EnemyStacksPerPlayerStack;
		const int actuallyAdded = AddPlayerStacks(
			state, generated, playerStackMaximum);
		return { consumed, actuallyAdded };
	}

	/// @brief 基本付与数に、自錨による段階加算と今回の追加値を足す。
	/// @param[in] baseAmount 基本付与数。負なら0。
	/// @param[in] playerStacks 段階加算に使う自錨数。負なら0。
	/// @param[in] playerStacksPerBonus 追加1個に必要な自錨数。0以下なら段階加算なし。
	/// @param[in] oneShotBonus 今回の追加値。負なら0。
	/// @return 非負の基本値と追加値、および非負の自錨数を正の必要数で割った商の合計。
	/// @pre 合計がintの表現範囲に収まること。
	/// @note 付与や追加値の消費は行わず、付与先の上限も適用しない。
	inline int CalculateEnemyGrant(
		int baseAmount,
		int playerStacks,
		int playerStacksPerBonus,
		int oneShotBonus)
	{
		const int growth = playerStacksPerBonus > 0
			? (std::max)(0, playerStacks) / playerStacksPerBonus
			: 0;
		return (std::max)(0, baseAmount) + growth +
			(std::max)(0, oneShotBonus);
	}

	/// @brief 敵錨の消費数を0から5へ補正してシールド量を計算する。
	/// @param[in] consumedEnemyStacks 今回消費した敵錨数。0からEnemyStacksPerPlayerStackへ補正する。
	/// @param[in] shieldPerStack 1個当たりのシールド量。負なら0。
	/// @return 補正済み消費数と非負の1個当たり量の積。
	/// @pre 積がintの表現範囲に収まること。
	/// @note シールド状態の更新や付与上限の適用は行わない。
	inline int CalculateShield(int consumedEnemyStacks, int shieldPerStack)
	{
		const int consumed = std::clamp(
			consumedEnemyStacks, 0, EnemyStacksPerPlayerStack);
		return consumed * (std::max)(0, shieldPerStack);
	}

	/// @brief 消費前の自錨数から、敵錨1個当たりのフィニッシャーダメージを求める。
	/// @param[in] playerStacksBeforeConsume 消費前の自錨数。負なら0。
	/// @return 2 + min(2, max(0, playerStacksBeforeConsume) / 5)。結果は2から4。
	/// @note ダメージの適用やスタック消費は行わない。
	inline int FinisherDamagePerEnemyStack(int playerStacksBeforeConsume)
	{
		return 2 + (std::min)(
			2,
			(std::max)(0, playerStacksBeforeConsume) / 5);
	}

	/// @brief 撃破時消費用として、非負の敵錨数の半分を切り捨てて求める。
	/// @param[in] enemyStacks 敵錨数。負なら0。
	/// @return max(0, enemyStacks) / 2の値。
	/// @note 撃破判定や実際の消費は行わない。
	inline int DefeatAutoConsumeAmount(int enemyStacks)
	{
		return (std::max)(0, enemyStacks) / 2;
	}

	/// @brief 復帰位置を値でコピーし、未使用の保存位置として記録する。
	/// @param[in,out] state returnPositionとreturnPositionPendingを更新する状態。
	/// @param[in] position 保存する座標値。参照先は保持せずコピーする。
	/// @note 既存の保存位置を上書きする。座標の有限性や復帰可能性は検証しない。
	inline void SaveReturnPosition(
		State& state,
		const DirectX::SimpleMath::Vector3& position)
	{
		state.returnPosition = position;
		state.returnPositionPending = true;
	}

	/// @brief 未使用の復帰位置を取り出し、保存を消費する。
	/// @param[in,out] state 成功時にpendingをfalse、保存座標をZeroへ戻す状態。
	/// @param[out] position 成功時に保存位置を代入する出力。false時は変更しない。
	/// @retval true 未使用の保存位置があり、出力へコピーした。
	/// @retval false pendingがfalseで、状態と出力を変更しなかった。
	/// @note 球の移動や復帰処理そのものは行わない。
	inline bool ConsumeReturnPosition(
		State& state,
		DirectX::SimpleMath::Vector3& position)
	{
		if (!state.returnPositionPending) return false;
		position = state.returnPosition;
		state.returnPositionPending = false;
		state.returnPosition = DirectX::SimpleMath::Vector3::Zero;
		return true;
	}
}

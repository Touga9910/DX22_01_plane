#pragma once

#include "SimpleMath.h"

#include <algorithm>
#include <cstdint>
#include <unordered_set>

/// @brief 有効反射によるスタック生成・消費と、強化命中・跳弾のショット状態を扱う共有ルール。
/// @details 実行時と予測内のコピーから使い、渡された State と速度だけを更新する。接触検出や反射方向の計算は呼び出し側が済ませる。
/// @note IDは球を区別する比較用の値で、所有権や実体の生存を管理しない。状態の整数値への直接代入は検査しない。
/// 回数・スタックは通常0以上で使い、加算・減算は int で表せる範囲に保つこと。
namespace CushionChargeRules
{
	using DirectX::SimpleMath::Vector3;

	/// @brief 保持スタック、次ショットの予約と、現在ショットの反射・命中・跳弾状態を持つ値。
	/// @details BeginPlayerShot() でショット用の値を初期化する。EndPlayerShot() は保持スタック・予約・反射等の集計を残して効果を解除する。
	/// @note 自動でショットの開始・終了を検出する型ではない。所有するゲーム側または予測側が区切りを通知する。
	struct State
	{
		/// @brief 保持する反射スタック数。通常生成・予約加算には、このルール内の保管上限はない。
		int stackCount = 0;
		/// @brief 次の BeginPlayerShot() で activeSetupBonus へ移す予約スタック数。
		int pendingSetupBonus = 0;
		/// @brief 現在ショットの最初の有効反射で追加する予約分。加算後は0に戻す。
		int activeSetupBonus = 0;
		/// @brief 現在ショットで予約ボーナスの加算を実行済みか。通常生成回数とは独立する。
		bool setupTriggeredThisShot = false;
		/// @brief ApplyValidReflection() の呼び出し回数。生成・消費がなくても増える。
		int validReflectionsThisShot = 0;
		/// @brief 通常生成を実行したイベント数。生成スタック数ではなく、生成量0のイベントも数える。
		int generatedThisShot = 0;
		/// @brief 反射によるスタック消費回数。1回に1を消費し、ActivatePinball() の支払いは含めない。
		int consumedThisShot = 0;
		/// @brief 反射消費で得た、未使用の強化命中回数。
		int empoweredHitsRemaining = 0;
		/// @brief 現在ショットで強化命中を消費した相手IDの集合。同じ相手への再消費を防ぐ。
		std::unordered_set<std::uintptr_t> empoweredEnemyIds;
		/// @brief 登録中の跳弾対象ID。0は未登録を表し、実体を所有・参照解除しない。
		std::uintptr_t pinballTargetId = 0;
		/// @brief 登録中の対象について RegisterPinballCollision() が受け付けた累積衝突回数。
		int pinballCollisionCount = 0;
		/// @brief 跳弾の段階1つに必要な衝突回数。登録時は最低1に補正する。
		int pinballCollisionsPerStage = 0;
		/// @brief 衝突前の速さに対する跳弾時の下限保持率（無次元）。登録時は0～1へ補正する。
		float pinballSpeedRetention = 0.9f;
	};

	/// @brief 有効反射1回に適用する通常生成・反射消費の設定値。
	/// @note 通常生成と消費は別の回数制限を使う。予約ボーナスの加算はこの設定の制限外で行う。
	struct ReflectionConfig
	{
		/// @brief 通常生成イベントを実行するか。
		bool generatesStacks = false;
		/// @brief 現在ショットで通常生成を実行できるイベント数。負値は0相当で扱う。
		int generationLimit = 0;
		/// @brief 通常生成イベント1回のスタック加算量。負値は0相当だが、イベント数は1増える。
		int stacksPerReflection = 0;
		/// @brief 反射前から保持していたスタックを1消費し、速度・強化命中を得るか。
		bool consumesStacks = false;
		/// @brief 現在ショットで反射消費できる回数。負値は0相当で扱う。
		int consumptionLimit = 0;
		/// @brief 反射消費が成立した場合だけ速度へ掛ける倍率（無次元）。最低1として使う。
		float reflectedSpeedMultiplier = 1.0f;
	};

	/// @brief 有効反射1回で実際に加算・消費した量と、予約加算の成否。
	struct ReflectionResult
	{
		/// @brief 通常生成と予約ボーナスを合計したスタック加算量。通常生成イベント数とは異なる。
		int generated = 0;
		/// @brief この反射で消費したスタック数。0または1で、跳弾登録分は含まない。
		int consumed = 0;
		/// @brief この反射で現在ショットの予約ボーナスを加算したか。
		bool setupTriggered = false;
	};

	/// @brief 次ショットの予約を引き継ぎ、現在ショットの反射・強化命中・跳弾状態を初期化する。
	/// @param[in,out] state 開始するショットの状態。
	/// @details pendingSetupBonus を activeSetupBonus へ移して予約を0にし、予約発動フラグと反射・通常生成・反射消費の回数を0に戻す。
	/// 強化命中の残数・相手ID集合と跳弾の対象・回数・段階設定を消去し、速度保持率は0.9へ戻す。
	/// @note stackCount は維持する。呼び出しは冪等ではなく、同じショットで再実行すると引き継いだ予約や途中状態を失う。
	inline void BeginPlayerShot(State& state)
	{
		state.activeSetupBonus = state.pendingSetupBonus;
		state.pendingSetupBonus = 0;
		state.setupTriggeredThisShot = false;
		state.validReflectionsThisShot = 0;
		state.generatedThisShot = 0;
		state.consumedThisShot = 0;
		state.empoweredHitsRemaining = 0;
		state.empoweredEnemyIds.clear();
		state.pinballTargetId = 0;
		state.pinballCollisionCount = 0;
		state.pinballCollisionsPerStage = 0;
		state.pinballSpeedRetention = 0.9f;
	}

	/// @brief 現在ショットの使い残した予約効果・強化命中・跳弾状態を解除する。
	/// @param[in,out] state 終了するショットの状態。
	/// @details activeSetupBonus と予約発動フラグ、強化命中の残数・相手ID集合、跳弾の対象・回数・段階設定を消去し、速度保持率を0.9へ戻す。
	/// @note stackCount と pendingSetupBonus、validReflectionsThisShot・generatedThisShot・consumedThisShot は維持する。次ショットの予約を消費・生成する処理ではない。
	inline void EndPlayerShot(State& state)
	{
		state.activeSetupBonus = 0;
		state.setupTriggeredThisShot = false;
		state.empoweredHitsRemaining = 0;
		state.empoweredEnemyIds.clear();
		state.pinballTargetId = 0;
		state.pinballCollisionCount = 0;
		state.pinballCollisionsPerStage = 0;
		state.pinballSpeedRetention = 0.9f;
	}

	/// @brief 呼び出し側が有効と判定した反射を1回記録し、消費・通常生成・予約加算の順に適用する。
	/// @param[in,out] state 保持スタックと、このショットの反射・生成・消費・強化命中状態。
	/// @param[in] config 通常生成と反射消費の設定。
	/// @param[in,out] reflectedVelocity 反射方向の計算を済ませた速度（ワールド距離/tick）。反射消費時だけ倍率を掛ける。
	/// @return この呼び出しで加算したスタック数、反射消費数0または1、予約加算を行ったかを持つ結果。
	/// @pre 状態の回数・保持数は通常0以上で、整数加算が int の範囲に収まること。速度と速度倍率は有限であること。
	/// @details validReflectionsThisShot は常に1増やす。消費を許可し、保持数が正で消費回数が制限未満なら先に1消費し、強化命中を1増やして速度へ最低1の倍率を掛ける。
	/// 次に、通常生成を許可し生成イベント数が制限未満なら、非負にした生成量を加え、量が0でも generatedThisShot を1増やす。
	/// 最後に、未発動で activeSetupBonus が正なら予約分を加え、その値を0にして発動済みにする。
	/// @note 予約加算は通常生成の許可・回数制限とは独立し、generatedThisShot を増やさない。この呼び出しで生成した分は、先に実行した反射消費には使わない。
	/// 幾何学的な反射の成立や法線は検査せず、スタックの保管上限も設けない。
	inline ReflectionResult ApplyValidReflection(
		State& state,
		const ReflectionConfig& config,
		Vector3& reflectedVelocity)
	{
		ReflectionResult result;
		++state.validReflectionsThisShot;
		if (config.consumesStacks && state.stackCount > 0 &&
			state.consumedThisShot < (std::max)(0, config.consumptionLimit))
		{
			--state.stackCount;
			++state.consumedThisShot;
			++state.empoweredHitsRemaining;
			reflectedVelocity *= (std::max)(1.0f, config.reflectedSpeedMultiplier);
			result.consumed = 1;
		}
		if (config.generatesStacks &&
			state.generatedThisShot < (std::max)(0, config.generationLimit))
		{
			result.generated = (std::max)(0, config.stacksPerReflection);
			state.stackCount += result.generated;
			++state.generatedThisShot;
		}
		if (!state.setupTriggeredThisShot && state.activeSetupBonus > 0)
		{
			state.stackCount += state.activeSetupBonus;
			result.generated += state.activeSetupBonus;
			result.setupTriggered = true;
			state.setupTriggeredThisShot = true;
			state.activeSetupBonus = 0;
		}
		return result;
	}

	/// @brief 未使用の強化命中を、同じ相手につき現在ショットで1回だけ消費する。
	/// @param[in,out] state 残数と消費済み相手IDの集合を更新する状態。
	/// @param[in] enemyId 呼び出し側が敵を識別する非0の値。実体や敵種別は検査しない。
	/// @retval true 相手IDを登録し、強化命中の残数を1減らした。
	/// @retval false IDが0、残数が0以下、または同じ相手に消費済みで、状態を変更しなかった。
	/// @note ダメージの計算・適用は行わない。ID集合の挿入に伴う例外は捕捉しない。
	inline bool ConsumeEmpoweredHit(State& state, std::uintptr_t enemyId)
	{
		if (enemyId == 0 || state.empoweredHitsRemaining <= 0 ||
			state.empoweredEnemyIds.contains(enemyId)) return false;
		state.empoweredEnemyIds.insert(enemyId);
		--state.empoweredHitsRemaining;
		return true;
	}

	/// @brief 次ショットの最初の有効反射へ加えるスタック数を予約する。
	/// @param[in,out] state pendingSetupBonus を設定する状態。
	/// @param[in] amount 新しい予約量。0未満は0にする。
	/// @note 既存の予約へ加算せず置き換える。現在の activeSetupBonus や保持スタックは変更しない。
	inline void ArmSetupForNextShot(State& state, int amount)
	{
		state.pendingSetupBonus = (std::max)(0, amount);
	}

	/// @brief 必要スタックを支払い、1つの跳弾対象と衝突条件を登録する。
	/// @param[in,out] state 保持スタック・跳弾対象と設定を更新する状態。
	/// @param[in] targetId 対象を区別する非0のID。実体の存在や種別は検査しない。
	/// @param[in] stackCost 支払う正のスタック数。
	/// @param[in] collisionsPerStage 段階1つに必要な衝突回数。最低1に補正する。
	/// @param[in] speedRetention 衝突前速度に対する下限保持率（無次元）。0～1に補正する。
	/// @retval true 支払いと対象登録を済ませ、対象の衝突回数を0へ戻した。
	/// @retval false IDが0、登録中の対象あり、支払量が0以下、または保持スタック不足で、状態を変更しなかった。
	/// @pre speedRetention は有限値であること。有限性を検査する処理はない。
	/// @note 支払いは consumedThisShot に加算せず、empoweredHitsRemaining も増やさない。登録済み対象の上書きは行わない。
	inline bool ActivatePinball(
		State& state,
		std::uintptr_t targetId,
		int stackCost,
		int collisionsPerStage,
		float speedRetention)
	{
		if (targetId == 0 || state.pinballTargetId != 0 ||
			stackCost <= 0 || state.stackCount < stackCost)
		{
			return false;
		}
		state.stackCount -= stackCost;
		state.pinballTargetId = targetId;
		state.pinballCollisionCount = 0;
		state.pinballCollisionsPerStage = (std::max)(1, collisionsPerStage);
		state.pinballSpeedRetention = std::clamp(speedRetention, 0.0f, 1.0f);
		return true;
	}

	/// @brief 指定IDが登録中の跳弾対象かを判定する。
	/// @param[in] state 登録中の対象IDを読む状態。
	/// @param[in] targetId 照合するID。0は一致として扱わない。
	/// @return targetId が非0で pinballTargetId と等しければ true、それ以外は false。
	/// @note 状態や対象の実体は変更せず、IDの生存・所有関係も確認しない。
	inline bool IsPinballTarget(const State& state, std::uintptr_t targetId)
	{
		return targetId != 0 && state.pinballTargetId == targetId;
	}

	/// @brief 登録中の跳弾対象の衝突回数を1増やし、累積の段階数を返す。
	/// @param[in,out] state 対象の衝突回数を更新する状態。
	/// @param[in] targetId 接触した対象を区別するID。
	/// @return 対象が一致すれば、加算後の衝突回数を最低1の pinballCollisionsPerStage で整数除算した累積段階。不一致なら0。
	/// @pre 対象の累積回数は0以上で、1の加算が int の範囲に収まること。
	/// @note 新たに進んだ段階の差分ではない。同じ段階値を複数回返す場合がある。不一致なら状態を変更しない。
	inline int RegisterPinballCollision(State& state, std::uintptr_t targetId)
	{
		if (!IsPinballTarget(state, targetId)) return 0;
		++state.pinballCollisionCount;
		return state.pinballCollisionCount /
			(std::max)(1, state.pinballCollisionsPerStage);
	}

	/// @brief 跳弾対象の衝突後の速さを、衝突前の速さと保持率から補正する。
	/// @param[in] state 対象IDと速度保持率を読む状態。
	/// @param[in] targetId 速度を補正する対象のID。
	/// @param[in] velocityBefore 衝突前の速度（ワールド距離/tick）。3成分の長さを使う。
	/// @param[in,out] velocityAfter 衝突後の速度（ワールド距離/tick）。方向を保ち、必要なら長さだけを変更する。
	/// @pre 速度の成分・長さは有限、pinballSpeedRetention は有限の0～1であること。直接書き換えた状態はここでは正規化しない。
	/// @details 対象が一致し、前後の速さがともに0.000001を超える場合、衝突後の速さを「衝突前の速さ×保持率」から「衝突前の速さ」の範囲へ収める。
	/// @note 対象不一致、または前後いずれかの速さがしきい値以下なら変更しない。速度0を再発射せず、衝突前の方向へ戻す処理でもない。
	inline void PreservePinballSpeed(
		const State& state,
		std::uintptr_t targetId,
		const Vector3& velocityBefore,
		Vector3& velocityAfter)
	{
		if (!IsPinballTarget(state, targetId)) return;
		const float beforeSpeed = velocityBefore.Length();
		const float afterSpeed = velocityAfter.Length();
		if (beforeSpeed <= 0.000001f || afterSpeed <= 0.000001f) return;
		const float correctedSpeed = std::clamp(
			afterSpeed,
			beforeSpeed * state.pinballSpeedRetention,
			beforeSpeed);
		velocityAfter *= correctedSpeed / afterSpeed;
	}

	/// @brief 正の保持スタックがあるかを0または1で返す。
	/// @param[in] state stackCount を読む状態。
	/// @return stackCount が正なら1、それ以外は0。スタック数そのものではない。
	/// @note 状態を補正・変更しない。
	inline int ActiveCount(const State& state)
	{
		return state.stackCount > 0 ? 1 : 0;
	}

	/// @brief 正の次ショット予約があるかを0または1で返す。
	/// @param[in] state pendingSetupBonus を読む状態。
	/// @return pendingSetupBonus が正なら1、それ以外は0。予約量そのものではない。
	/// @note 現在ショットの activeSetupBonus は判定しない。状態を変更しない。
	inline int PendingNextShotCount(const State& state)
	{
		return state.pendingSetupBonus > 0 ? 1 : 0;
	}

	/// @brief 保持スタック数を非負の表示値として返す。
	/// @param[in] state stackCount を読む状態。
	/// @return stackCount と0の大きい方。
	/// @note 状態を変更せず、負の保持値を実際に0へ直す処理ではない。
	inline int TotalStacks(const State& state)
	{
		return (std::max)(0, state.stackCount);
	}
}

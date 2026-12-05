/// @file
/// @brief 貫通スタックと痕の保持、およびミニオンの発射条件計算を公開する。
#pragma once

#include "SimpleMath.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <unordered_set>
#include <vector>

/// @brief 貫通の比較用ID記録と、持続するスタック・痕・ミニオン発射値を操作する。
/// @details ゲーム実体の生成やダメージ処理は行わない。敵IDは比較用の不透明な非0キーで、所有・参照・生存確認はしない。
/// @pre 公開状態の直接変更時も非負のスタック数・表現可能な整数演算・有限な座標計算を保つこと。
/// 通常の痕一覧は古い順でMaxTraceCount以下とし、方向は有限で水平な単位ベクトルを使う。
/// @note 各関数は明記した検査だけを行い、状態全体の正規化や期間管理を自動実行しない。
namespace PierceTraceRules
{
	using DirectX::SimpleMath::Vector3;

	static constexpr std::size_t MaxTraceCount = 3;///< @brief 通常保持する痕と、通常ミニオンの個数の上限3。追加分岐の個数は別。
	static constexpr int MaxStackCount = 15;///< @brief 貫通スタック付与と有効消費数計算で使う保有上限15。
	static constexpr int FirstOverchargeStack = 10;///< @brief フィニッシャーの最初の追加攻撃力が成立する消費数10。
	static constexpr float MinionLaunchSpeed = 5.0f;///< @brief 呼び出し側が発射速度へ使う値。1/60秒の固定tick当たり5ワールド距離。
	static constexpr int MinionBaseAttack = 1;///< @brief 発射値の既定攻撃力1。追加分岐もこの値で始まる。
	static constexpr float MinionKnockbackUpgrade = 1.5f;///< @brief 通常の3消費目の強化で掛ける押し戻し倍率（無次元）。
	static constexpr float MinionOverchargeKnockbackUpgrade = 1.25f;///< @brief フィニッシャー追加強化で掛ける押し戻し倍率（無次元）。

	/// @brief 発射と表示に使う、開始点・終了点・水平な方向・痕IDの保存値。
	/// @note 端点のYを0へそろえる処理や、耐久値・利用時間の管理は行わない。
	struct Trace
	{
		Vector3 start = Vector3::Zero;///< @brief 痕の開始ワールド座標。発射開始点にも使い、Y成分も保存する。
		Vector3 end = Vector3::Zero;///< @brief 痕の終了ワールド座標。主に線の描画に使い、発射方向はdirectionを読む。
		Vector3 direction = Vector3::UnitZ;///< @brief 痕の水平な単位方向。AddTrace()が端点差から計算する。
		std::uint64_t id = 0;///< @brief 痕の値として保持する連番。敵IDや永続IDではなく、0の禁止や桁あふれ検査もない。
	};

	/// @brief 痕の一覧、持続スタック、ショット内の受理済み敵IDと累積カウンターを所有する。
	/// @note 公開値への直接代入では自動補正しない。全初期化が必要なら呼び出し側で既定値へ戻す。
	struct State
	{
		std::vector<Trace> traces;///< @brief 自身で所有する、古いものから新しいものへ並ぶ痕の一覧。
		int stackCount = 0;///< @brief 持続する保有スタック数。正常な運用では0～15。
		std::unordered_set<std::uintptr_t> piercedEnemiesThisShot;///< @brief 現ショットで受理済みの敵ID。保有上限で付与0だった敵も記録される。
		std::uint64_t nextId = 1;///< @brief 次にAddTrace()で痕へ割り当てる連番。初期値1で、ショット開始では戻さない。
		int generatedCount = 0;///< @brief AddTrace()成功回数の累積値。BeginShot()では初期化しない。
		int overwrittenCount = 0;///< @brief AddTrace()が先頭の痕を取り除いた回数の累積値。
	};

	/// @brief 呼び出し側が実体生成に使う、発射位置・方向・攻撃力・倍率の値。
	/// @note この値自体はミニオンやGPU資源を所有しない。
	struct MinionLaunch
	{
		Vector3 start = Vector3::Zero;///< @brief ミニオンの発射開始ワールド座標。Yの盤面高さへの調整は生成側が行う。
		Vector3 direction = Vector3::UnitZ;///< @brief 発射方向。通常分は痕の保存値をそのままコピーし、追加分岐は水平化して計算する。
		int attack = MinionBaseAttack;///< @brief ミニオンへ設定する整数攻撃力。HPへの直接ダメージではない。
		float knockbackMultiplier = 1.0f;///< @brief ミニオンの押し戻し伝達へ使う倍率（無次元）。
		float radiusScale = 1.0f;///< @brief 呼び出し側が基準半径へ掛ける倍率。追加分岐だけ0.6となる。
	};

	/// @brief 現ショットで受理済みの敵ID集合だけを空にする。
	/// @param[in,out] state 敵ID集合を初期化する状態。
	/// @note 痕、保有数、nextId、生成・上書きの累積回数は維持する。
	inline void BeginShot(State& state)
	{
		state.piercedEnemiesThisShot.clear();
	}

	/// @brief 新しい敵IDを受理し、保有上限15までスタックを加える。
	/// @param[in,out] state 敵ID集合と保有数を更新する状態。
	/// @param[in] enemyId 比較用の敵ID。0は受理しない。
	/// @param[in] amount 要求加算数。0以下でも最低1として計算する。
	/// @retval true 新しい非0の敵IDを受理した。保有上限で実付与0でもtrue。
	/// @retval false IDが0または受理済みで、状態を変更しなかった。
	/// @pre 保有数とmax(1, amount)の加算をintで表せること。
	/// @note 痕は生成しない。呼び出し側はこの戻り値とは別にAddTrace()を呼ぶことができる。
	inline bool RecordPierce(
		State& state,
		std::uintptr_t enemyId,
		int amount = 1)
	{
		if (enemyId == 0 ||
			!state.piercedEnemiesThisShot.insert(enemyId).second)
		{
			return false;
		}
		state.stackCount = (std::min)(
			MaxStackCount,
			state.stackCount + (std::max)(1, amount));
		return true;
	}

	/// @brief 指定上限、または利用可能な全スタックを消費する。
	/// @param[in,out] state 保有数だけを減らす状態。
	/// @param[in] amount 正なら消費上限、0以下なら非負の利用可能分を全消費する指定。
	/// @return 実際の非負の消費数。
	/// @note 痕や受理済み敵、累積カウンターは変更しない。負の保有数を0へ直す処理も行わない。
	/// CalculateEffectiveMinionStackConsume()が0を返した場合は、消費なしを意図してこの関数へ0を渡してはならない。
	inline int ConsumeStacks(State& state, int amount)
	{
		const int available = (std::max)(0, state.stackCount);
		const int consumed = amount <= 0
			? available
			: (std::min)(available, amount);
		state.stackCount -= consumed;
		return consumed;
	}

	// ミニオンに実際に寄与できるスタック数だけを返す.
	// フィニッシャーの10～15スタックの過充填しきい値は意図的に維持する.
	// 重要：ConsumeStacks(state, 0)は全消費を意味するため、呼び出し側は
	// この関数が0を返した場合に消費処理を省く必要がある.
	/// @brief 発射や追加強化へ実際に寄与する、予定消費数を求める。
	/// @param[in] state 読み取る保有数と痕一覧。参照は呼び出し中だけ借用する。
	/// @param[in] consumeLimit 消費上限。0以下なら全消費ではなく結果0。
	/// @param[in] finisher trueなら10～15消費の追加強化しきい値も考慮する。
	/// @return 有効な予定消費数。上限0以下、保有0以下、または痕がなければ0。状態は変更しない。
	/// @pre 痕の個数をintで表せること。
	/// @details 通常は痕1本につき最大3個で、保有数・指定上限・15の最小値までを使う。
	/// フィニッシャーでは痕順に攻撃強化10/12/14個、押し戻し強化11/13/15個の到達分まで予定数を増やす。
	/// @note 戻り値0は消費関数を呼ばない指定。ConsumeStacks(state, 0)の全消費とは意味が異なる。
	/// 痕の幾何条件や発射先の安全性、実際のミニオン生成成功は検査しない。
	inline int CalculateEffectiveMinionStackConsume(
		const State& state,
		int consumeLimit,
		bool finisher)
	{
		if (consumeLimit <= 0 || state.stackCount <= 0) return 0;
		const int traceCount = (std::min)(
			static_cast<int>(state.traces.size()),
			static_cast<int>(MaxTraceCount));
		if (traceCount <= 0) return 0;

		const int available = (std::min)({
			state.stackCount, consumeLimit, MaxStackCount });
		int useful = (std::min)(available, traceCount * 3);

		if (finisher)
		{
			// BuildMinionLaunchesの強化しきい値に厳密に従う.
			// 軌跡が1本ならしきい値10と11、.
			// 2本なら12と13、3本なら14と15の恩恵を受けられる.
			for (int index = 0; index < traceCount; ++index)
			{
				const int attackThreshold = FirstOverchargeStack + index * 2;
				const int knockbackThreshold = attackThreshold + 1;
				if (available >= attackThreshold) useful = attackThreshold;
				if (available >= knockbackThreshold) useful = knockbackThreshold;
			}
		}
		return useful;
	}

    /// @brief 消費数から通常ミニオンの発射数を求める。
    /// @param[in] state 読み取る痕の一覧。
    /// @param[in] consumedStacks 消費済みとして扱う数。負値は0として計算する。
    /// @return 痕数、3、ceil(max(0, consumedStacks)/3)の最小値。通常は0～3。
    /// @note フィニッシャーの追加2分岐は数えないため、BuildMinionLaunches()の返却vectorの個数と異なる場合がある。
    /// 保有数との照合、痕の幾何条件検査、状態の変更は行わない。
    inline std::size_t MinionLaunchCount(const State& state, int consumedStacks)
    {
        const auto stacks = static_cast<std::size_t>((std::max)(0, consumedStacks));
        return (std::min)({state.traces.size(), MaxTraceCount, (stacks + 2) / 3});
    }

	/// @brief 新しい痕から順に、ミニオンの発射位置・方向と強化値の一覧を作る。
	/// @param[in] state 読み取る痕一覧。内部参照は呼び出し中だけ借用する。
	/// @param[in] consumedStacks 消費済みとして扱う数。実保有数と照合せず、上限15への補正もしない。
	/// @param[in] finisher trueなら追加強化と、最大消費時の追加分岐を計算する。
	/// @param[in] launchRadius 追加分岐の横ずらしにだけ使う基準半径（ワールド距離）。その経路で非有限または0以下なら2.4を使う。
	/// @return 発射値を所有する新しいvector。通常分0～3体に、条件成立時だけ2体を加える。
	/// @details 通常分は痕の末尾から開始点と方向をそのままコピーする。各3個の消費は1個目で生成、2個目で攻撃力+1、3個目で押し戻し倍率1.5となる。
	/// フィニッシャーは消費10/12/14個で対応する通常分の攻撃力+1、11/13/15個で押し戻し倍率へ1.25を掛ける。
	/// 消費数がちょうど15、痕が3本以上、最新方向の水平長二乗が0.000001より大きければ、半径倍率0.6の追加分岐を2体作る。
	/// 追加分岐は最新痕の始点を横へずらし、水平化・正規化した方向から固定の左右約12度へ向ける。敵へ吸着する処理ではない。
	/// @note 通常分の方向は再正規化せず、追加分岐の攻撃力・押し戻し倍率は既定値のまま。消費15以外では追加2体を作らない。
	/// スタック消費、痕の削除、実体の生成やHP処理は行わない。vectorのメモリー確保は発生し得る。
	inline std::vector<MinionLaunch> BuildMinionLaunches(
		const State& state,
		int consumedStacks,
		bool finisher,
		float launchRadius = 2.4f)
	{
		std::vector<MinionLaunch> launches;
		const int launchCount = static_cast<int>(MinionLaunchCount(state, consumedStacks));
		for (int minionIndex = 0; minionIndex < launchCount; ++minionIndex)
		{
			const int creationStack = minionIndex * 3 + 1;

			const Trace& trace = state.traces[
				state.traces.size() - 1 - static_cast<std::size_t>(minionIndex)];
			MinionLaunch launch;
			launch.start = trace.start;
			launch.direction = trace.direction;
			if (consumedStacks >= creationStack + 1) ++launch.attack;
			if (consumedStacks >= creationStack + 2)
				launch.knockbackMultiplier *= MinionKnockbackUpgrade;

			if (finisher && consumedStacks >= FirstOverchargeStack + minionIndex * 2)
				++launch.attack;
			if (finisher && consumedStacks >= FirstOverchargeStack + 1 + minionIndex * 2)
				launch.knockbackMultiplier *= MinionOverchargeKnockbackUpgrade;
			launches.push_back(launch);
		}
		if (finisher && consumedStacks == MaxStackCount &&
			state.traces.size() >= MaxTraceCount)
		{
			const Trace& newest = state.traces.back();
			Vector3 forward = newest.direction;
			forward.y = 0.0f;
			if (forward.LengthSquared() > 0.000001f)
			{
				forward.Normalize();
				const Vector3 side(forward.z, 0.0f, -forward.x);
				const float radius = std::isfinite(launchRadius) && launchRadius > 0.0f
					? launchRadius : 2.4f;
				for (float sign : {-1.0f, 1.0f})
				{
					MinionLaunch branch;
					branch.radiusScale = 0.6f;
					branch.start = newest.start + side *
						(sign * (radius * (1.0f + branch.radiusScale) + 0.1f));
					// 敵の位置によらず、固定の±12度に分岐する.
					branch.direction = forward * 0.9781476f + side * (sign * 0.2079117f);
					launches.push_back(branch);
				}
			}
		}
		return launches;
	}

	/// @brief 端点から水平な方向を求め、新しい痕を末尾へ追加する。
	/// @param[in,out] state 痕一覧、nextId、生成・上書き回数を更新する状態。
	/// @param[in] start 保存する開始ワールド座標。Yもそのまま保持する。
	/// @param[in] end 保存する終了ワールド座標。Yもそのまま保持する。
	/// @retval true 痕を追加し、生成回数を1増やした。
	/// @retval false 端点差のXZ長二乗が0.01以下で、状態は変更しなかった。
	/// @pre 端点差・長さ・正規化の演算が有限であること。痕数は通常の上限3以下、累積回数の加算はintで表せること。
	/// @details 方向だけY=0へそろえて正規化する。痕数が3以上なら先頭を1件だけ消し、上書き回数を1増やしてから追加する。
	/// 追加IDにはnextIdの現在値を使ってその後1増やす。IDの0禁止や桁あふれ・重複の検査は行わない。
	/// @note 耐久値や痕利用の角度・幅の調整項目は参照せず、有限性の明示検査も行わない。
	/// 保有スタック、受理済み敵ID、既存の痕の期間や利用回数は変更しない。
	inline bool AddTrace(
		State& state,
		const Vector3& start,
		const Vector3& end)
	{
		Vector3 direction = end - start;
		direction.y = 0.0f;
		if (direction.LengthSquared() <= 0.01f) return false;
		direction.Normalize();
		if (state.traces.size() >= MaxTraceCount)
		{
			state.traces.erase(state.traces.begin());
			++state.overwrittenCount;
		}
		state.traces.push_back({ start, end, direction, state.nextId++ });
		++state.generatedCount;
		return true;
	}
}

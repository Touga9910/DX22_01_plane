/// @file
/// @brief 敵盤面能力の種別と保存キー変換、および段階・発動条件・軽減量の値計算を公開する。
#pragma once

#include <algorithm>
#include <array>
#include <string_view>

/// @brief 敵の盤面能力を選ぶ設定上の種別。
/// @note 能力の実行状態や効果量は持たない。Noneは能力なしと解析のフォールバックを表す。
enum class EnemyBoardAbilityType
{
	None,///< @brief 盤面能力を指定しない。未知の設定キーや列挙値も変換時にはこの扱いとなる。
	SwarmAmplifier,///< @brief 周辺の生存味方数による群体強化を選ぶ種別。
	ImpactBrittle,///< @brief 壁への衝突速度を条件とする衝撃脆化を選ぶ種別。
	ProtectionResonator,///< @brief 周辺の味方へのダメージ軽減を行う防護共鳴を選ぶ種別。
};

/// @brief EnemyBoardAbilityTypeの値を、設定・ログ用の識別文字列へ変換する。
/// @param[in] ability 変換する盤面能力の種別。
/// @return SwarmAmplifierはswarm_amplifier、ImpactBrittleはimpact_brittle、ProtectionResonatorはprotection_resonator。
/// Noneと未定義の列挙値はnoneを返す。
/// @note 戻り値は静的な文字列リテラルへの借用ポインター。コピーや動的確保は行わず、呼び出し側で変更・解放しない。
inline const char* ToString(EnemyBoardAbilityType ability)
{
	switch (ability)
	{
	case EnemyBoardAbilityType::SwarmAmplifier: return "swarm_amplifier";
	case EnemyBoardAbilityType::ImpactBrittle: return "impact_brittle";
	case EnemyBoardAbilityType::ProtectionResonator: return "protection_resonator";
	default: return "none";
	}
}

/// @brief 保存用キーに完全一致する盤面能力の種別を返す。
/// @param[in] value 呼び出し中だけ参照する文字列ビュー。参照先を保持・所有しない。
/// @return swarm_amplifier、impact_brittle、protection_resonatorなら、それぞれ対応する種別。
/// none、空文字列、その他の未知の値はNoneを返す。
/// @note 大文字小文字を区別し、前後の空白除去や文字コード変換は行わない。
/// 解析失敗と明示的な能力なしを戻り値で区別せず、エラー通知や設定値の変更も行わない。
inline EnemyBoardAbilityType EnemyBoardAbilityTypeFromString(
	std::string_view value)
{
	if (value == "swarm_amplifier")
		return EnemyBoardAbilityType::SwarmAmplifier;
	if (value == "impact_brittle")
		return EnemyBoardAbilityType::ImpactBrittle;
	if (value == "protection_resonator")
		return EnemyBoardAbilityType::ProtectionResonator;
	return EnemyBoardAbilityType::None;
}

/// @brief 敵の盤面能力に使う段階・攻撃値・速度条件・軽減後ダメージを計算する。
/// @details 入力値だけを読み、ワールドの検索や敵の生存判定、能力種別の確認、状態・HPへの反映は行わない。
/// 周辺の人数、実際の壁接触、防護源の有効性などは呼び出し側で判定してから渡す。
namespace EnemyBoardAbilityRules
{
	/// @brief 指定された周辺味方数から、群体強化の段階を求める。
	/// @param[in] nearbyLivingAllies 呼び出し側が数えた周辺の生存味方数。負値も段階0になる。
	/// @return 4体以上なら2、2～3体なら1、それ以外は0。
	/// @note 距離や生存状態、自身を人数へ含めるかはここでは調べない。入力や外部状態は変更しない。
	inline int SwarmStage(int nearbyLivingAllies)
	{
		if (nearbyLivingAllies >= 4) return 2;
		if (nearbyLivingAllies >= 2) return 1;
		return 0;
	}

	/// @brief 周辺味方数に対応する攻撃値を表から選び、非負の上限までに収める。
	/// @param[in] nearbyLivingAllies 呼び出し側が数えた周辺の生存味方数。負値は0として段階を求める。
	/// @param[in] attackByStage 段階0・1・2の順に並ぶ3件の攻撃値。呼び出し中だけ読み取る借用参照。
	/// @param[in] maximumAttack 攻撃値の上限。負値なら上限0として扱う。
	/// @return 選んだ値を0～max(0, maximumAttack)へ制限した整数攻撃値のコピー。
	/// @note 表や入力を変更せず、状態効果の加算、敵の攻撃値の設定、攻撃やHP処理は行わない。
	inline int SwarmAttack(
		int nearbyLivingAllies,
		const std::array<int, 3>& attackByStage,
		int maximumAttack)
	{
		const int stage = SwarmStage((std::max)(0, nearbyLivingAllies));
		return std::clamp(
			attackByStage[static_cast<std::size_t>(stage)],
			0,
			(std::max)(0, maximumAttack));
	}

	/// @brief 衝突速度が非負に補正したしきい値以上かを比較する。
	/// @param[in] collisionSpeed 比較する速さ。実行時の基準はワールド距離/tickで、1tickは1/60秒。
	/// @param[in] threshold 同じ単位のしきい値。std::max(0.0f, threshold)と比較する。
	/// @retval true collisionSpeedが補正後のしきい値以上。両方0でもtrue。
	/// @retval false 上記の比較が成立しない。collisionSpeedがNaNの場合もfalse。
	/// @note 負のしきい値と、この比較順でのNaNしきい値は0になるが、有限性検査ではない。
	/// 正の無限大はしきい値に残り、速さが正の無限大なら比較が成立し得る。
	/// 実際の壁接触や能力種別は調べず、脆化状態や行動回数も更新しない。
	inline bool QualifiesForBrittle(float collisionSpeed, float threshold)
	{
		return collisionSpeed >= (std::max)(0.0f, threshold);
	}

	/// @brief 非負にした軽減量をダメージから引き、結果を0以上にする。
	/// @param[in] damageAfterDefense 呼び出し側で防御計算を済ませた整数ダメージ。
	/// @param[in] reduction 軽減量。負値は0として扱う。
	/// @return max(0, damageAfterDefense - max(0, reduction))の値。最低1の保証はなく、0になり得る。
	/// @pre 減算結果をintの範囲で表せること。
	/// @note 防御値の計算、複数の防護源の選別・重複処理、HPへの適用は行わない。
	inline int ApplyProtectionReduction(
		int damageAfterDefense,
		int reduction)
	{
		return (std::max)(
			0,
			damageAfterDefense - (std::max)(0, reduction));
	}
}

/// @file
/// @brief 状態効果の種別、保存用キー変換と、4種の効果量の保持・集計を公開する。
#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <string_view>

/// @brief 攻撃力・防御力へ加減算する状態効果の種別。
/// @note 有効な効果は4種で、Countは終端用の値として扱う。
enum class StatusEffectType
{
	AttackUp,		///< @brief 攻撃力へ加算する効果。
	AttackDown,		///< @brief 攻撃力から減算する効果。
	DefenseUp,		///< @brief 防御力へ加算する効果。
	DefenseDown,	///< @brief 防御力から減算する効果。
	Count,			///< @brief 有効な効果4種の個数を表す終端値。この値自体は保存・適用する効果ではない。
};

/// @brief 有効な4種を攻撃上昇・攻撃低下・防御上昇・防御低下の順に列挙する定数配列。
/// @note Countは含まない。保存キーの解析や列挙に使う値であり、効果を自動適用しない。
inline constexpr std::array<StatusEffectType, 4> AllStatusEffectTypes = {
	StatusEffectType::AttackUp,
	StatusEffectType::AttackDown,
	StatusEffectType::DefenseUp,
	StatusEffectType::DefenseDown,
};

// StatusEffectTypeを保存・JSON用の文字列へ変換
// 未定義の値が渡された場合は"unknown"を返す
/// @brief 状態効果種別を保存用キーの文字列へ変換する。
/// @param[in] type 変換する種別。
/// @return 有効値に対応するattack_up、attack_down、defense_up、defense_down。Countや未定義値ならunknown。
/// @note 静的な文字列リテラルへの借用ポインターを返す。呼び出し側で解放・変更しない。
inline constexpr const char* ToString(StatusEffectType type)
{
	switch (type)
	{
	case StatusEffectType::AttackUp: return "attack_up";
	case StatusEffectType::AttackDown: return "attack_down";
	case StatusEffectType::DefenseUp: return "defense_up";
	case StatusEffectType::DefenseDown: return "defense_down";
	default: return "unknown";
	}
}

// 文字列からStatusEffectTypeを復元
// 対応する文字列を取得できた場合はresultへ設定してtrueを返し、未対応の場合はfalseを返す
/// @brief 保存用キーが4種の状態効果に完全一致するかを調べる。
/// @param[in] value 大文字小文字も区別して比較するキー。
/// @param[out] result trueの場合だけ対応種別を代入し、falseなら変更しない。
/// @retval true 有効種別の保存用キーと一致した。
/// @retval false 未対応キー。unknownやCountを表す文字列は受理しない。
inline bool TryParseStatusEffectType(std::string_view value, StatusEffectType& result)
{
	for (const StatusEffectType type : AllStatusEffectTypes)
	{
		if (value == ToString(type))
		{
			result = type;
			return true;
		}
	}
	return false;
}

// 攻撃力へ影響する状態効果の場合はtrueを返す
/// @brief 攻撃力を増減する2種のいずれかを判定する。
/// @param[in] type 調べる種別。
/// @return AttackUpまたはAttackDownならtrue。防御用、Count、未定義値ならfalse。
inline constexpr bool IsAttackStatusEffect(StatusEffectType type)
{
	return type == StatusEffectType::AttackUp || type == StatusEffectType::AttackDown;
}

// 能力値を上昇させる状態効果の場合はtrueを返す
/// @brief 能力値を増やす2種のいずれかを判定する。
/// @param[in] type 調べる種別。
/// @return AttackUpまたはDefenseUpならtrue。低下用、Count、未定義値ならfalse。
inline constexpr bool IsPositiveStatusEffect(StatusEffectType type)
{
	return type == StatusEffectType::AttackUp || type == StatusEffectType::DefenseUp;
}

/// @brief 状態効果4種の非負の効果量を保持し、攻撃・防御の加減算値を集計する。
/// @details 初期状態は全効果量が0。各量は0～MaxMagnitudeで、0はその効果がない状態。
/// @note 期間管理、自動消費、能力値やHPへの適用、イベント通知は行わない。
/// Countや未定義の種別は、変更では無視し、取得では効果量0として扱う。
class StatusEffectCollection
{
public:
	static constexpr int MaxMagnitude = 999;	///< @brief 各種別が保持できる効果量の上限。

	// -------------------------
	// 状態効果の変更
	// -------------------------

	// 指定した状態効果の効果量を0～MaxMagnitudeの範囲で設定
	// typeが配列範囲外の場合は何も変更しない
	/// @brief 指定種別の効果量を0～MaxMagnitudeへ制限して置き換える。
	/// @param[in] type 設定する種別。Countや配列範囲外の値なら何もしない。
	/// @param[in] magnitude 保持する効果量。0はその効果がない状態。
	/// @note 反対方向の効果量は変更しない。期間やターン経過、戦闘イベントは処理しない。
	void Set(StatusEffectType type, int magnitude)
	{
		const std::size_t index = static_cast<std::size_t>(type);
		if (index >= m_Magnitudes.size()) return;
		m_Magnitudes[index] = std::clamp(magnitude, 0, MaxMagnitude);
	}

	/// @brief 指定種別の効果量を0にする。
	/// @param[in] type 解除する種別。Countや配列範囲外の値なら何もしない。
	void Remove(StatusEffectType type) { Set(type, 0); }	// 指定した状態効果を解除
	/// @brief 全4種の効果量を0にする。
	void Clear() { m_Magnitudes.fill(0); }					// すべての状態効果を解除

	// -------------------------
	// 状態効果の取得
	// -------------------------

	// 指定した状態効果の効果量を返す
	// typeが配列範囲外の場合は0を返す
	/// @brief 指定種別の保存効果量を取得する。
	/// @param[in] type 調べる種別。
	/// @return 有効種別なら0～MaxMagnitudeの量。Countや配列範囲外の値なら0。
	int GetMagnitude(StatusEffectType type) const
	{
		const std::size_t index = static_cast<std::size_t>(type);
		return index < m_Magnitudes.size() ? m_Magnitudes[index] : 0;
	}

	/// @brief 指定種別の効果量が正かを判定する。
	/// @param[in] type 調べる種別。
	/// @return 効果量が1以上ならtrue。0、Count、未定義値ならfalse。
	bool Has(StatusEffectType type) const { return GetMagnitude(type) > 0; }	// 指定した状態効果が有効ならtrueを返す

	// AttackUpからAttackDownを差し引いた攻撃力補正値を返す
	/// @brief 攻撃力上昇量から低下量を引いた補正を求める。
	/// @return AttackUp - AttackDownの値。範囲は-MaxMagnitude～MaxMagnitude。
	/// @note 両効果を消費・相殺して保存し直す処理は行わない。実際の攻撃力への加算は呼び出し側が行う。
	int GetAttackModifier() const
	{
		return GetMagnitude(StatusEffectType::AttackUp) -
			GetMagnitude(StatusEffectType::AttackDown);
	}

	// DefenseUpからDefenseDownを差し引いた防御力補正値を返す
	/// @brief 防御力上昇量から低下量を引いた補正を求める。
	/// @return DefenseUp - DefenseDownの値。範囲は-MaxMagnitude～MaxMagnitude。
	/// @note 両効果を消費・相殺して保存し直す処理は行わない。実際の防御力への加算は呼び出し側が行う。
	int GetDefenseModifier() const
	{
		return GetMagnitude(StatusEffectType::DefenseUp) -
			GetMagnitude(StatusEffectType::DefenseDown);
	}

	// 効果量が1以上の状態効果が何種類あるか返す
	/// @brief 効果量が正の種別数を取得する。
	/// @return 0～4の種類数。同じ能力値の上昇と低下も別々に数える。
	int GetActiveCount() const
	{
		return static_cast<int>(std::count_if(
			m_Magnitudes.begin(), m_Magnitudes.end(),
			[](int magnitude) { return magnitude > 0; }));
	}

	/// @brief 効果量が正の種別が1つもないかを判定する。
	/// @retval true 全4種の効果量が0。
	/// @retval false 少なくとも1種の効果量が正。
	bool Empty() const { return GetActiveCount() == 0; }	// 有効な状態効果が1つもなければtrueを返す

private:
	// -------------------------
	// メンバー変数
	// -------------------------

	std::array<int, static_cast<std::size_t>(StatusEffectType::Count)> m_Magnitudes{};	// 状態効果種別ごとの現在効果量
};

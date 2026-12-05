#pragma once

#include <algorithm>

#include "BallStatus.h"
#include "Component.h"

/// @brief 球の調整値と、独立した実行時HP・戦闘補正・撃破フラグを保持する。
/// @details 初期状態は最大HPが1、現在HPが0、戦闘補正が0、撃破フラグがfalse。
/// BallStatus の変更から最大HPを求める処理はなく、HP上限は別途設定する。
/// @note HPと撃破フラグは別に扱い、致死判定を返すダメージ関数もフラグを自動設定しない。
/// 基本攻撃力・防御力は正規化でも補正しないため、補正との加算が int の範囲で表せる値を使う。
class BallStatusComponent final : public Component
{
public:
    /// @brief 調整値を正規化して保持し、現在HPを既存の最大HPまで回復して撃破フラグを解除する。
    /// @param[in] status コピーして正規化する調整値。
    /// @note 最大HPと戦闘補正は変更しない。HP上限を変える場合は SetMaxHp() を別途使う。
    void SetStatus(const BallStatus& status)
    {
        ApplyStatusValuesOnly(status);
        m_CurrentHp = m_MaxHp;
        m_IsDefeated = false;
    }

    /// @brief 調整値を正規化して置き換え、現在HPを0から既存の最大HPまでへ制限する。
    /// @param[in] status コピーして正規化する調整値。
    /// @note 全回復や撃破フラグの解除は行わない。最大HPと戦闘補正も維持する。
    void ApplyStatusValuesOnly(const BallStatus& status)
    {
        m_Status = NormalizeBallStatus(status);
        m_CurrentHp = std::clamp(m_CurrentHp, 0, m_MaxHp);
    }

    /// @brief 調整値、現在HP、撃破フラグを指定値から反映する。
    /// @param[in] status コピーして正規化する調整値。
    /// @param[in] currentHp 0から既存の最大HPまでへ制限して保持する現在HP。
    /// @param[in] defeated そのまま保持する撃破フラグ。
    /// @note 最大HPと戦闘補正は変更しない。HPとフラグの整合性は強制せず、HPが正でも撃破済み、HPが0でも未撃破に設定できる。
    void Synchronize(const BallStatus& status, int currentHp, bool defeated)
    {
        m_Status = NormalizeBallStatus(status);
        m_CurrentHp = std::clamp(currentHp, 0, m_MaxHp);
        m_IsDefeated = defeated;
    }

    /// @brief 保持する調整値を取得する。
    /// @return 自身が所有する BallStatus への読み取り専用の借用参照。
    /// @note 所有権は移らず、自身の破棄後は使用できない。設定関数による置き換えは同じ参照からも観測される。
    const BallStatus& GetStatus() const { return m_Status; }
    /// @brief 現在HPを取得する。
    /// @return 0以上、保持する最大HP以下の値。撃破フラグとは別の状態。
    int GetCurrentHp() const { return m_CurrentHp; }
    /// @brief 保持する最大HPを取得する。
    /// @return 1以上のHP上限。BallStatus には含まれない独立した値。
    int GetMaxHp() const { return m_MaxHp; }
    /// @brief 基本攻撃力と戦闘補正の和を取得する。
    /// @return BallStatus の attack に非負の攻撃補正を加えた値。結果を0以上へ補正する処理はない。
    int GetAttack() const { return m_Status.attack + m_AttackModifier; }
    /// @brief 基本防御力と戦闘補正の和を取得する。
    /// @return BallStatus の defense に非負の防御補正を加えた値。結果を0以上へ補正する処理はない。
    int GetDefense() const { return m_Status.defense + m_DefenseModifier; }
    /// @brief 保持する撃破フラグを取得する。
    /// @retval true 撃破フラグが設定されている。
    /// @retval false 撃破フラグが解除されている。
    /// @note 現在HPから計算する値ではないため、HPが0でも false になり得る。
    bool IsDefeated() const { return m_IsDefeated; }

    /// @brief 攻撃と防御の戦闘補正を、それぞれ0以上へ制限して設定する。
    /// @param[in] attackModifier 基本攻撃力へ加える補正。負値は0とする。
    /// @param[in] defenseModifier 基本防御力へ加える補正。負値は0とする。
    /// @note BallStatus 内の基本値、HP、撃破フラグは変更しない。
    void SetCombatModifiers(int attackModifier, int defenseModifier)
    {
        m_AttackModifier = (std::max)(0, attackModifier);
        m_DefenseModifier = (std::max)(0, defenseModifier);
    }

    /// @brief 現在HPを0から保持する最大HPまでへ制限して設定する。
    /// @param[in] hp 設定する現在HP。
    /// @note HPが0でも撃破フラグを設定せず、回復させてもフラグを解除しない。
    void SetCurrentHp(int hp)
    {
        m_CurrentHp = std::clamp(hp, 0, m_MaxHp);
    }

    /// @brief 最大HPを1以上に設定し、現在HPの超過分だけを切り詰める。
    /// @param[in] maxHp 設定するHP上限。1未満なら1とする。
    /// @note 上限を増やしても現在HPは回復しない。撃破フラグと調整値は変更しない。
    void SetMaxHp(int maxHp)
    {
        m_MaxHp = (std::max)(1, maxHp);
        m_CurrentHp = (std::min)(m_CurrentHp, m_MaxHp);
    }

    /// @brief 撃破フラグだけを解除する。
    /// @note 現在HPは回復しないため、HPが0の未撃破状態にもなり得る。
    void ResetDefeated() { m_IsDefeated = false; }
    /// @brief 撃破フラグを設定し、現在HPを0にする。
    /// @note 所有元の破棄や有効状態の変更、戦闘イベントの通知は行わない。
    void MarkDefeated()
    {
        m_IsDefeated = true;
        m_CurrentHp = 0;
    }

    /// @brief 入力ダメージから現在の防御力を引き、最低1の被ダメージを計算する。
    /// @param[in] damage 防御計算前の整数ダメージ。0や負値でも最低1の計算対象となる。
    /// @return max(1, damage - GetDefense()) の値。HPや撃破フラグは変更しない。
    /// @pre 防御力の加算と、この関数の減算結果が int の範囲で表せること。
    /// @note シールドによる吸収計算は行わない。
    int CalculateDamageTaken(int damage) const
    {
        return (std::max)(1, damage - GetDefense());
    }

    /// @brief 未撃破なら防御計算済みのダメージをHPから引き、適用後にHPが尽きたかを返す。
    /// @param[in] damage 防御計算前の整数ダメージ。0や負値でも最低1を与える。
    /// @retval true 未撃破状態で適用した後のHPが0以下となり、0へ補正した。
    /// @retval false すでに撃破フラグが設定されている、または適用後のHPが正。
    /// @pre 防御計算とHPの減算結果が int の範囲で表せること。
    /// @note true を返しても撃破フラグは設定しない。必要な撃破処理は呼び出し側が行う。
    /// HPがすでに0でも未撃破なら計算し、再び true を返し得る。
    bool ApplyDamage(int damage)
    {
        if (m_IsDefeated) return false;
        const int finalDamage = CalculateDamageTaken(damage);
        m_CurrentHp -= finalDamage;
        if (m_CurrentHp <= 0)
        {
            m_CurrentHp = 0;
            return true;
        }
        return false;
    }

	// 防御と一時シールドのルールを適用済みのダメージを与える。
	/// @brief 防御・シールド計算後の正のダメージを、未撃破のHPから直接引く。
	/// @param[in] damage 適用する最終ダメージ。0以下なら何もしない。
	/// @retval true 未撃破状態で正のダメージを適用した後のHPが0以下となり、0へ補正した。
	/// @retval false 撃破済み、damage が0以下、または適用後のHPが正。
	/// @pre HPの減算結果が int の範囲で表せること。
	/// @note 防御計算や最低1への補正は行わず、true を返しても撃破フラグを設定しない。
	bool ApplyFinalDamage(int damage)
	{
		if (m_IsDefeated || damage <= 0) return false;
		m_CurrentHp -= damage;
		if (m_CurrentHp <= 0)
		{
			m_CurrentHp = 0;
			return true;
		}
		return false;
	}

private:
    BallStatus m_Status{};
    int m_AttackModifier = 0;
    int m_DefenseModifier = 0;
    int m_MaxHp = 1; // ラン情報または敵データから設定される実行時HP上限
    int m_CurrentHp = 0;
    bool m_IsDefeated = false;
};

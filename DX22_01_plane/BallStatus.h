/// @file
/// @brief 球の能力・戦闘と物理の調整値、および値の正規化を公開する。
#pragma once

#include <algorithm>
#include <cmath>

/// @brief 球の基本特殊能力の有無を値として保持する。
/// @note フラグを保持するだけで、能力の実行や所有元の状態管理は行わない。
struct BallAbilities
{
	bool split = false;                 ///< @brief 分裂能力の有無。true なら能力を持つ。
	bool pierce = false;                ///< @brief 敵を貫通する能力の有無。true なら能力を持つ。
	bool anchor = false;                ///< @brief アンカー特性の有無。true なら特性を持つ。
	bool refractAfterPierce = false;    ///< @brief 貫通後に進行方向を変える能力の有無。
	bool heavyDistanceStacks = false;   ///< @brief 敵の移動距離から重量スタックを生成する特性の有無。
	bool lightweight = false;           ///< @brief 敵の次のノックバック1回を強化する軽量特性の有無。
	bool reflectionSetup = false;       ///< @brief 次球の最初の有効反射へスタックを追加する能力の有無。
	bool returnToShotStart = false;      ///< @brief 次ターン開始時にショット始点へ戻る能力の有無。
};

/// @brief 1球分の戦闘・物理性能とカテゴリ固有シナジーの調整値を保持する。
/// @details HPや最大HPは持たず、実行時のHPやラン・敵データとは別に扱う。
/// 各フィールドに記す範囲は NormalizeBallStatus() を適用した後の範囲であり、直接代入では補正しない。
/// @note 速度の基準は1/60秒の固定tick当たりのワールド座標の移動量。倍率・割合は無次元。
/// 値を保持するだけで、能力の発動やスタック・シールドの実際の増減を行う型ではない。
struct BallStatus
{
	int impactAttack = 1;               ///< @brief このショットの敵同士の衝突で両対象へ使う基礎ダメージ。正規化後は0～100000。
	int shotShield = 0;                 ///< @brief 発射時に付与するシールド量。正規化後は0～1000で、0は追加なし。
	int enemyCollisionShield = 0;       ///< @brief 生存中の敵同士の有効衝突1回当たりのシールド量。正規化後は0～1000。
	int attack = 1;                     ///< @brief 基本攻撃力。NormalizeBallStatus() では値を補正しない。
	// 敵データ互換用の防御力。プレイヤーデータの読み込み・保存では常に0として扱う
	int defense = 0;///< @brief 基本防御力。NormalizeBallStatus() では値を補正しない。
	float mass = 1.0f;                  ///< @brief 衝突計算のゲーム内相対質量。正規化後は0.0001以上で、上限は設けない。
	float radius = 0.0f;                ///< @brief 衝突半径（ワールド単位）。正規化後は0以上で、0も許容する。
	float restitution = 0.8f;           ///< @brief 衝突・壁反射の反発係数（無次元）。正規化後は0～1。
	float friction = 0.02f;             ///< @brief 1固定tickで減らす速さの基準値（速度差）。正規化後は0以上で、0はこの値による減速なし。
	// -------------------------
	// 基本カテゴリ固有性能
	// -------------------------

	float knockbackTransfer = 1.0f;     ///< @brief 衝突時に相手側へ伝える速度変化の倍率（無次元）。正規化後は0～3。
	int pierceMaxUses = 1;              ///< @brief 1ショットの基本貫通回数。正規化後は0～16。チャージ等の加算前の値。
	float pierceSpeedRetention = 0.75f; ///< @brief 貫通後の速度保持率（無次元）。正規化後は0～1。
	float anchorBrakeMultiplier = 1.0f; ///< @brief アンカー特性時の摩擦による減速倍率（無次元）。正規化後は1～5。
	float anchorStopSpeedSquared = 0.03f; ///< @brief アンカー停止判定の速さの二乗しきい値（ワールド単位/tickの二乗）。正規化後は0.03～1。
	bool anchorKnockbackImmune = false; ///< @brief 停止中などに外部からの押し戻しを抑える分類値。正規化では変更しない。
	// -------------------------
	// カテゴリ内シナジー調整値
	// -------------------------

	// クッション強利用用の速度倍率の調整項目。現行の反射計算では参照しない。
	// 1.0は値として増速なしを表す。
	float cushionChargeSpeedMultiplier = 1.0f;///< @brief クッション強利用時の速度倍率の調整項目（無次元）。正規化後は1～3。現在の反射計算では参照しない。

	// 既存5カテゴリ内の派生効果。0の意味は各フィールドの説明に従う。
	int stopShieldPerStack = 0;         ///< @brief 消費した敵錨1個当たりのシールド量。正規化後は0～100で、0はシールド加算なし。
	int stopShieldCapacity = 0;         ///< @brief 停止シールド効果で保持するシールド上限。正規化後は0～1000。
	float chainImpactRadius = 0.0f;     ///< @brief 連鎖衝撃の効果半径（ワールド単位）。正規化後は0～100で、0では範囲効果を行わない。

	// 重量カテゴリ
	// 追加ダメージ・消費・準備などの設定値を個別に保持する。
	float heavyFinisherDamagePerCollision = 0.0f; ///< @brief 消費重量スタック1個当たりの追加ダメージ。正規化後は0～100で、0は追加なし。
	int heavyCollisionConsumeAmount = 0;       ///< @brief 重量フィニッシャーの消費上限。正規化後は0～9999。現在の計算では0は消費なしであり、全消費指定ではない。
	int heavySetupStackConsume = 0;///< @brief 次の敵同士の衝突強化を準備する重量消費数。正規化後は0～9999で、0では準備を行わない。
	float heavyEnemyCollisionMultiplier = 1.0f;///< @brief 重量消費によって準備する敵同士の衝突ダメージ倍率（無次元）。正規化後は1～10。
	float lightweightKnockbackMultiplier = 1.0f;///< @brief 軽量効果で敵の次のノックバックへ使う倍率（無次元）。正規化後は1～10。
	float lightweightSpeedLossReduction = 0.0f;///< @brief 軽量特性時に敵との接触による速度損失を軽減する割合。正規化後は0～1で、0は軽減なし。
	int eventStackGenerationBonus = 0; ///< @brief 距離・貫通・初回接触の生成機会1回当たりの追加スタック数。正規化後は0～2。

	// 貫通カテゴリ
	int traceDurability = 0;						///< @brief 貫通痕の耐久値の調整項目。正規化後は0～99。現在の痕生成・利用処理では参照しない。
	float traceUseAngleTolerance = 12.0f;			///< @brief 痕利用時の角度差（度）の調整項目。正規化後は1～89。現在の痕生成・利用計算では参照しない。
	float traceUseDistance = 8.0f;					///< @brief 生成する貫通痕の線分長（ワールド単位）。正規化後は0.1～200。現在は利用成立までの累積移動距離としては使わない。
	float traceWidth = 2.0f;						///< @brief 痕の線からの許容距離（ワールド単位）の調整項目。正規化後は0.1～50。現在の痕生成・利用計算では参照しない。
	float tracePierceSpeedMultiplier = 1.1f;		///< @brief 貫通カテゴリ用の痕利用速度倍率の調整項目（無次元）。正規化後は1～3。現在の痕生成・利用計算では参照しない。
	int tracePierceAttackBonus = 1;					///< @brief 貫通カテゴリ用の痕利用追加攻撃力の調整項目。正規化後は0～1000。現在の痕生成・利用計算では参照しない。
	int tracePierceMaxUsesBonus = 0;				///< @brief 痕利用による追加貫通回数の調整項目。正規化後は0～16。現在の痕生成・利用計算では参照しない。
	float tracePierceSpeedRetentionBonus = 0.0f;	///< @brief 痕利用による貫通後速度保持率の加算値の調整項目。正規化後は0～1。現在の痕生成・利用計算では参照しない。
	float traceNonPierceSpeedMultiplier = 1.0f;		///< @brief 非貫通カテゴリ用の痕利用速度倍率の調整項目（無次元）。正規化後は1～1.25。現在の痕生成・利用計算では参照しない。
	int pierceFinisherBaseBonus = 0;				///< @brief このショットで敵を1体以上貫通済みの場合の、貫通フィニッシャー基本追加ダメージ。正規化後は0～1000。痕の利用成立は条件にしない。
	int pierceFinisherMultiTargetBonus = 0;			///< @brief 2体目以降の敵の貫通1体当たりの追加ダメージ。正規化後は0～1000。

	// 反発カテゴリ
	int cushionStackGenerateAmount = 0;				///< @brief 対象となる有効反射1回のスタック生成数。正規化後は0～99。反発カテゴリには別途最低1個の補正がある。
	int cushionMaxStack = 3;						///< @brief クッションスタック保持上限の調整項目。正規化後は1～99。現在の生成・消費計算では参照しない。
	int cushionStackConsumeAmount = 1;				///< @brief クッション強利用1回の消費数の調整項目。正規化後は1～99。現在の生成・消費計算では参照しない。
	int cushionBounceAttackBonus = 0;				///< @brief 反発カテゴリがスタックを強利用した際の追加ダメージの調整値。正規化後は0～1000。
	float cushionNonBounceSpeedMultiplier = 1.0f;	///< @brief 非反発カテゴリ用のスタック利用速度倍率の調整項目（無次元）。正規化後は1～1.25。現在の反射計算では参照しない。
	int cushionReflectionLimit = 0;///< @brief スタック生成の対象となる有効反射回数の上限。正規化後は0～99。反発カテゴリには別途最低1回の補正がある。
	int cushionConsumptionLimit = 0;///< @brief 1ショットで反射時に消費できるスタック数の上限。正規化後は0～99で、0では消費しない。
	float cushionReflectionSpeedMultiplier = 1.0f;///< @brief 反射時のスタック消費で速度へ掛ける倍率（無次元）。正規化後は1～3。
	int reflectionSetupAmount = 0;///< @brief 次球の最初の有効反射に追加するスタック数。正規化後は0～99で、0は追加なし。
	int ricochetStackConsume = 0;///< @brief 跳弾状態を登録するときのスタック消費数。正規化後は0～99で、0では跳弾状態を登録できない。
	int pinballCollisionsPerStage = 0;///< @brief 跳弾ダメージの段階を進める衝突回数。正規化後は0～99。跳弾状態への登録時は1以上へ補正される。
	float pinballSpeedRetention = 1.0f;///< @brief 跳弾対象の衝突後速度を補正する際の、衝突前の速さに対する下限割合。正規化後は0～1。

	// アンカーカテゴリ
	int anchorPlayerStackGenerate = 0;				///< @brief プレイヤー側への錨スタック生成数の調整項目。正規化後は0～99。現在の錨生成計算では参照しない。
	int anchorEnemyStackGenerate = 0;				///< @brief 敵側への錨スタック生成数の基準値。正規化後は0～99。カテゴリや自錨数等による加算は別処理。
	float anchorStackRadius = 0.0f;					///< @brief 錨スタックの生成・効果判定範囲（ワールド単位）の調整項目。正規化後は0～100。現在の錨計算では参照しない。
	int anchorStackMax = 99;						///< @brief 錨スタックの保持上限。正規化後は1～9999。
	int anchorFinisherStackConsume = 0;				///< @brief アンカーフィニッシャーで消費する敵錨数の上限。正規化後は0～9999で、0は利用可能な敵錨を全消費する指定。
	int anchorFinisherDamagePerStack = 0;			///< @brief 錨1個当たりの追加ダメージの調整値。正規化後は0～1000。現在の衝突処理は自錨数から追加ダメージを別途計算する。
	int anchorFinisherAoeThreshold = 0;				///< @brief 範囲攻撃に必要な敵錨の消費数。正規化後は0～9999。0でも実消費・範囲・ダメージが正である条件は残る。
	float anchorFinisherAoeRadius = 0.0f;			///< @brief アンカーフィニッシャーの範囲攻撃半径（ワールド単位）。正規化後は0～100で、0は範囲攻撃なし。
	int anchorPlayerStacksPerBonus = 0;///< @brief 敵錨付与数を1増やすための自錨数。正規化後は0～99で、0では自錨数による加算を行わない。
	int anchorEnemyConsumeLimit = 0;///< @brief 停止シールド効果などで消費する敵錨数の上限。正規化後は0～9999で、0は利用可能分を全消費する指定。
	int nextAnchorGrantBonus = 0;///< @brief 次のアンカー球へ持ち越す敵錨付与数の追加値。正規化後は0～99で、0は追加なし。

	BallAbilities abilities;						///< @brief この球が持つ基本特殊能力の値。NormalizeBallStatus() は各フラグを変更しない。
};

/// @brief 球の物理・シナジー調整値を項目ごとの範囲へ補正したコピーを返す。
/// @param[in] status 補正する値。値渡しで受け取り、呼び出し元の実体を直接変更しない。
/// @return 補正後の BallStatus。各範囲はフィールドの説明に従う。
/// @details 浮動小数点の非有限値は対応する既定構築値へ置き換え、その後で下限や上下限を適用する。
/// @note attack、defense、anchorKnockbackImmune と abilities の各フラグは変更しない。
/// 半径0も許容するため、結果がすべての物理処理の有効条件を満たすと保証する関数ではない。
inline BallStatus NormalizeBallStatus(BallStatus status)
{
	const BallStatus defaults;
	const auto finite = [](float value, float fallback)
	{
		return std::isfinite(value) ? value : fallback;
	};
	status.impactAttack = std::clamp(status.impactAttack, 0, 100000);
	status.shotShield = std::clamp(status.shotShield, 0, 1000);
	status.enemyCollisionShield = std::clamp(status.enemyCollisionShield, 0, 1000);
	status.mass = (std::max)(0.0001f, finite(status.mass, defaults.mass));
	status.radius = (std::max)(0.0f, finite(status.radius, defaults.radius));
	status.restitution = std::clamp(finite(status.restitution, defaults.restitution), 0.0f, 1.0f);
	status.friction = (std::max)(0.0f, finite(status.friction, defaults.friction));
	status.knockbackTransfer = std::clamp(finite(status.knockbackTransfer, defaults.knockbackTransfer), 0.0f, 3.0f);
	status.pierceMaxUses = std::clamp(status.pierceMaxUses, 0, 16);
	status.pierceSpeedRetention = std::clamp(finite(status.pierceSpeedRetention, defaults.pierceSpeedRetention), 0.0f, 1.0f);
	status.anchorBrakeMultiplier = std::clamp(finite(status.anchorBrakeMultiplier, defaults.anchorBrakeMultiplier), 1.0f, 5.0f);
	status.anchorStopSpeedSquared = std::clamp(finite(status.anchorStopSpeedSquared, defaults.anchorStopSpeedSquared), 0.03f, 1.0f);
	status.cushionChargeSpeedMultiplier =
		std::clamp(finite(status.cushionChargeSpeedMultiplier, defaults.cushionChargeSpeedMultiplier), 1.0f, 3.0f);
	status.stopShieldPerStack = std::clamp(status.stopShieldPerStack, 0, 100);
	status.stopShieldCapacity = std::clamp(status.stopShieldCapacity, 0, 1000);
	status.chainImpactRadius = std::clamp(finite(status.chainImpactRadius, defaults.chainImpactRadius), 0.0f, 100.0f);
	status.heavyFinisherDamagePerCollision = std::clamp(
		finite(status.heavyFinisherDamagePerCollision, defaults.heavyFinisherDamagePerCollision), 0.0f, 100.0f);
	status.heavyCollisionConsumeAmount = std::clamp(status.heavyCollisionConsumeAmount, 0, 9999);
	status.heavySetupStackConsume = std::clamp(status.heavySetupStackConsume, 0, 9999);
	status.heavyEnemyCollisionMultiplier = std::clamp(finite(status.heavyEnemyCollisionMultiplier, defaults.heavyEnemyCollisionMultiplier), 1.0f, 10.0f);
	status.lightweightKnockbackMultiplier = std::clamp(finite(status.lightweightKnockbackMultiplier, defaults.lightweightKnockbackMultiplier), 1.0f, 10.0f);
	status.lightweightSpeedLossReduction = std::clamp(finite(status.lightweightSpeedLossReduction, defaults.lightweightSpeedLossReduction), 0.0f, 1.0f);
	status.eventStackGenerationBonus = std::clamp(status.eventStackGenerationBonus, 0, 2);
	status.traceDurability = std::clamp(status.traceDurability, 0, 99);
	status.traceUseAngleTolerance = std::clamp(finite(status.traceUseAngleTolerance, defaults.traceUseAngleTolerance), 1.0f, 89.0f);
	status.traceUseDistance = std::clamp(finite(status.traceUseDistance, defaults.traceUseDistance), 0.1f, 200.0f);
	status.traceWidth = std::clamp(finite(status.traceWidth, defaults.traceWidth), 0.1f, 50.0f);
	status.tracePierceSpeedMultiplier = std::clamp(
		finite(status.tracePierceSpeedMultiplier, defaults.tracePierceSpeedMultiplier), 1.0f, 3.0f);
	status.tracePierceAttackBonus = std::clamp(status.tracePierceAttackBonus, 0, 1000);
	status.tracePierceMaxUsesBonus = std::clamp(status.tracePierceMaxUsesBonus, 0, 16);
	status.tracePierceSpeedRetentionBonus = std::clamp(
		finite(status.tracePierceSpeedRetentionBonus, defaults.tracePierceSpeedRetentionBonus), 0.0f, 1.0f);
	status.traceNonPierceSpeedMultiplier = std::clamp(
		finite(status.traceNonPierceSpeedMultiplier, defaults.traceNonPierceSpeedMultiplier), 1.0f, 1.25f);
	status.pierceFinisherBaseBonus = std::clamp(status.pierceFinisherBaseBonus, 0, 1000);
	status.pierceFinisherMultiTargetBonus = std::clamp(
		status.pierceFinisherMultiTargetBonus, 0, 1000);
	status.cushionStackGenerateAmount = std::clamp(status.cushionStackGenerateAmount, 0, 99);
	status.cushionMaxStack = std::clamp(status.cushionMaxStack, 1, 99);
	status.cushionStackConsumeAmount = std::clamp(status.cushionStackConsumeAmount, 1, 99);
	status.cushionBounceAttackBonus = std::clamp(status.cushionBounceAttackBonus, 0, 1000);
	status.cushionNonBounceSpeedMultiplier = std::clamp(
		finite(status.cushionNonBounceSpeedMultiplier, defaults.cushionNonBounceSpeedMultiplier), 1.0f, 1.25f);
	status.cushionReflectionLimit = std::clamp(status.cushionReflectionLimit, 0, 99);
	status.cushionConsumptionLimit = std::clamp(status.cushionConsumptionLimit, 0, 99);
	status.cushionReflectionSpeedMultiplier = std::clamp(finite(status.cushionReflectionSpeedMultiplier, defaults.cushionReflectionSpeedMultiplier), 1.0f, 3.0f);
	status.reflectionSetupAmount = std::clamp(status.reflectionSetupAmount, 0, 99);
	status.ricochetStackConsume = std::clamp(status.ricochetStackConsume, 0, 99);
	status.pinballCollisionsPerStage = std::clamp(status.pinballCollisionsPerStage, 0, 99);
	status.pinballSpeedRetention = std::clamp(finite(status.pinballSpeedRetention, defaults.pinballSpeedRetention), 0.0f, 1.0f);
	status.anchorPlayerStackGenerate = std::clamp(status.anchorPlayerStackGenerate, 0, 99);
	status.anchorEnemyStackGenerate = std::clamp(status.anchorEnemyStackGenerate, 0, 99);
	status.anchorStackRadius = std::clamp(finite(status.anchorStackRadius, defaults.anchorStackRadius), 0.0f, 100.0f);
	status.anchorStackMax = std::clamp(status.anchorStackMax, 1, 9999);
	status.anchorFinisherStackConsume = std::clamp(status.anchorFinisherStackConsume, 0, 9999);
	status.anchorFinisherDamagePerStack = std::clamp(status.anchorFinisherDamagePerStack, 0, 1000);
	status.anchorFinisherAoeThreshold = std::clamp(status.anchorFinisherAoeThreshold, 0, 9999);
	status.anchorFinisherAoeRadius = std::clamp(finite(status.anchorFinisherAoeRadius, defaults.anchorFinisherAoeRadius), 0.0f, 100.0f);
	status.anchorPlayerStacksPerBonus = std::clamp(status.anchorPlayerStacksPerBonus, 0, 99);
	status.anchorEnemyConsumeLimit = std::clamp(status.anchorEnemyConsumeLimit, 0, 9999);
	status.nextAnchorGrantBonus = std::clamp(status.nextAnchorGrantBonus, 0, 99);
	return status;
}

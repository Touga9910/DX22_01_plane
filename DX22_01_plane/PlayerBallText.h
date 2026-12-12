#pragma once

#include "PlayerBallData.h"

#include <array>
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>
#include <utility>

namespace PlayerBallText
{
    /// <summary>
    /// UTF-8の文字列を既存の表示APIへ渡せるcharポインターとして扱う。
    /// </summary>
    inline const char* Utf8(const char8_t* text) noexcept
    {
        return reinterpret_cast<const char*>(text);
    }

    /// <summary>
    /// 球の定義IDに対応する表示色を返す。
    /// </summary>
    inline std::array<float, 3> GetColor(const std::string& id)
    {
        if (id == "player_heavy" || id == "player_collision_boost" || id == "player_lightweight") return { 0.85f, 0.45f, 0.16f };
        if (id == "player_pierce" || id == "player_refractive_pierce" || id == "player_pierce_finisher" || id == "player_minion_finisher") return { 0.64f, 0.38f, 0.96f };
        if (id == "player_bounce" || id == "player_cushion_charge" || id == "player_ricochet_finisher" || id == "player_reflection_setup") return { 0.98f, 0.81f, 0.18f };
        if (id == "player_anchor" || id == "player_stop_shield" || id == "player_anchor_finisher" || id == "player_origin_anchor") return { 0.20f, 0.78f, 0.64f };
        return { 0.25f, 0.63f, 1.0f };
    }

    /// <summary>
    /// 球カテゴリに対応する表示色を返し、基本球は定義IDの色を使う。
    /// </summary>
    inline std::array<float, 3> GetColor(const PlayerBallData& ball)
    {
        switch (ball.category)
        {
        case BallCategory::Heavy: return { 0.85f, 0.45f, 0.16f };
        case BallCategory::Pierce: return { 0.64f, 0.38f, 0.96f };
        case BallCategory::Bounce: return { 0.98f, 0.81f, 0.18f };
        case BallCategory::Anchor: return { 0.20f, 0.78f, 0.64f };
        default: return { 0.25f, 0.63f, 1.0f };
        }
    }

    /// <summary>
    /// 球の定義IDに対応する日本語の表示名を返す。
    /// </summary>
    inline const char* GetName(const std::string& id)
    {
        if (id == "player_guard") return Utf8(u8"防御球");
        if (id == "player_healing") return Utf8(u8"治癒球");
        if (id == "player_vampire") return Utf8(u8"吸血球");
        if (id == "player_ultimate_standard") return Utf8(u8"究極のスタンダード球");
        if (id == "player_ultimate_guard") return Utf8(u8"究極の防御球");

        if (id == "player_standard") return Utf8(u8"スタンダード球");
        if (id == "player_heavy") return Utf8(u8"ヘビー球");
        if (id == "player_pierce") return Utf8(u8"貫通球");
        if (id == "player_bounce") return Utf8(u8"バウンド球");
        if (id == "player_anchor") return Utf8(u8"アンカー球");
        if (id == "player_cushion_charge") return Utf8(u8"クッション蓄積球");
        if (id == "player_chain_impact") return Utf8(u8"連鎖衝撃球");
        if (id == "player_refractive_pierce") return Utf8(u8"屈折貫通球");
        if (id == "player_stop_shield") return Utf8(u8"停止時シールド球");
        if (id == "player_pierce_finisher") return Utf8(u8"貫通決着球");
        if (id == "player_ricochet_finisher") return Utf8(u8"連続跳弾球");
        if (id == "player_anchor_finisher") return Utf8(u8"錨回収球");
        if (id == "player_collision_boost") return Utf8(u8"衝突強化球");
        if (id == "player_lightweight") return Utf8(u8"軽量化球");
        if (id == "player_minion_finisher") return Utf8(u8"ミニオン展開球");
        if (id == "player_reflection_setup") return Utf8(u8"反射セットアップ球");
        if (id == "player_origin_anchor") return Utf8(u8"始点固定球");
        return Utf8(u8"名称未設定のボール");
    }

    // 表示名だけに強化段階を付ける。定義IDと個体IDは変更しない。
    inline std::string GetDisplayName(const PlayerBallData& ball)
    {
        std::string name = GetName(ball.definitionId);
        if (ball.upgradeLevel > 0) name += " +" + std::to_string(ball.upgradeLevel);
        return name;
    }

    // 詳細ウィンドウやマウスオーバーで表示する説明。改修済みの実効果を反映。
    /// <summary>
    /// 球の効果と強化内容を説明する日本語の詳細文を返す。
    /// </summary>
    inline const char* GetDescription(const std::string& id)
    {
        if (id == "player_healing") return Utf8(u8"1戦闘に1ショットだけ使用可能。敵への直撃と敵同士の有効衝突はダメージの代わりにHPを回復する。");
        if (id == "player_vampire") return Utf8(u8"生存中の敵への有効な直撃ごとにダメージを与えながらHPを1回復する。+2ではHPを2回復する。");
        if (id == "player_ultimate_standard") return Utf8(u8"攻撃力4→5→6、衝突力2。");
        if (id == "player_ultimate_guard") return Utf8(u8"ショット時にシールド5→6→7を得る。敵同士の有効衝突ごとにシールドを1得る。");
        if (id == "player_guard") return Utf8(u8"ショット時にシールド3（+1で4、+2で5）を得る。追突力は0→1→1。+2では敵同士の有効衝突ごとにシールド1を得る。シールドはそのターン終了で消える。");

        if (id == "player_standard") return Utf8(u8"特殊効果を持たない基本球。強化ごとに攻撃力が上昇する。");
        if (id == "player_heavy") return Utf8(u8"敵を強く吹き飛ばす重量球。敵の移動距離から重量スタックを生成する。+1/+2では生成成功時にさらに1/2個を加え、質量と押し出し性能も上がる。");
        if (id == "player_pierce") return Utf8(u8"敵を貫通してスタックと貫通痕を作る。強化で攻撃力と貫通後の速度維持率が上がる。");
        if (id == "player_bounce") return Utf8(u8"有効な壁反射時に反射スタックを消費して加速し、その後の敵への攻撃を強化する。強化で基本攻撃力と追加ダメージ・利用回数が増える。");
        if (id == "player_anchor") return Utf8(u8"最初に接触した敵に敵錨スタックを付与し、自球は停止する。強化で付与量が2→3→4個に増える。自錨スタックが多いほど追加付与する。");
        if (id == "player_cushion_charge") return Utf8(u8"有効な壁反射で共有の反射スタックを生成する。強化で生成可能回数や1回あたりの生成量が増える。");
        if (id == "player_chain_impact") return Utf8(u8"重量スタックを最大5個消費。命中した敵の周囲2体に衝撃波。5個の有効消費で3体へ広がり、実ダメージを与えた敵を外向きに押し出す。消費1個でダメージ+1。有効な対象がなければ温存する。");
        if (id == "player_refractive_pierce") return Utf8(u8"貫通時、その敵の中心に向けて進行方向を変える。貫通痕とスタックも生成し、強化で攻撃力と速度維持率が上がる。");
        if (id == "player_stop_shield") return Utf8(u8"接触ごとに敵錨スタックを最大5個消費し、1個につきシールドを1→2→3得る（保持上限15）。消費した敵錨スタック5個ごとに自錨スタックも1個得る。自球は接触で停止せず、シールドはターン終了で消える。反射軸の球がデッキにあれば、変換成功時に反射スタック1も生成する。");
        if (id == "player_pierce_finisher") return Utf8(u8"同じショットで貫通した異なる敵の数に応じ、接触ダメージに追加ボーナスを得る。今回の接触で貫通した敵も数に含む。強化で追加ダメージ・速度維持率が上昇する。");
        if (id == "player_ricochet_finisher") return Utf8(u8"反射スタック6個を消費して、接触した敵1体をピンボール状態にし、自球は停止する。このショット中、最初の命中・壁・生存敵との衝突を数え、3回ごと（+1/+2は2回ごと）に敵同士の衝突時ダメージが双方へ+1ずつ増える。壁だけではHPダメージは発生しない。衝突前の速度を最低90%（+2は98%）維持する。");
        if (id == "player_anchor_finisher") return Utf8(u8"最初に接触した敵錨スタック保有敵の敵錨スタックを全消費し、1個につき2ダメージ（自錨スタック5個で3、10個以上で4）を追加する。一定数以上の消費で周囲に追加分の半分のダメージを与える。強化で攻撃力・範囲・発動条件が改善する。");
        if (id == "player_collision_boost") return Utf8(u8"重量スタック3個で次ショットの敵同士衝突を強化し、不足時も1.10倍を準備する。消費成功時に反射軸がデッキにあれば反射スタック1も生成する。");
        if (id == "player_lightweight") return Utf8(u8"接触した敵の次の吹き飛ばしを強化し、異なる敵ごとに重量スタックを1→2→3生成する。この獲得成功時、デッキに貫通軸の球があれば貫通スタック1も得る。");
        if (id == "player_minion_finisher") return Utf8(u8"ショット開始時、貫通スタック1/4/7個で貫通痕から1/2/3体を射出する（痕の本数まで）。10～15個の有効消費で強化。痕3本と15個の消費で最新痕から左右の小型弾を追加し最大5体を射出する。自身も敵を貫通できる。");
        if (id == "player_reflection_setup") return Utf8(u8"次のショットの最初の有効反射で反射スタックを追加する。重量軸がデッキにあれば、発動成功時に重量スタック1も生成する。");
        if (id == "player_origin_anchor") return Utf8(u8"敵を吹き飛ばさず、最初の敵に敵錨スタックを付与し、次ターンに始点へ戻る。強化で今回の付与が1→2→3個に増え、次のアンカー軸の球の付与量にも0→1→2を予約する。貫通軸がデッキにあれば復帰成功時に貫通スタック1も生成する。");
        return Utf8(u8"ボールの説明は未登録です。");
    }

    /// <summary>
    /// 球のカテゴリや能力に応じた特性ラベルを返す。
    /// </summary>
    inline const char* GetTrait(const PlayerBallData& ball)
    {
        switch (ball.category)
        {
        case BallCategory::Heavy: return Utf8(u8"重量");
        case BallCategory::Pierce: return Utf8(u8"貫通");
        case BallCategory::Bounce: return Utf8(u8"反発");
        case BallCategory::Anchor: return Utf8(u8"アンカー");
        default: return Utf8(u8"汎用");
        }
    }

    /// <summary>
    /// 球の定義IDに対応する役割ラベルを返す。
    /// </summary>
    inline const char* GetRoles(const std::string& id)
    {
        if (id == "player_guard") return Utf8(u8"[防御]");

        if (id == "player_heavy" || id == "player_pierce" || id == "player_refractive_pierce" || id == "player_cushion_charge" || id == "player_anchor") return Utf8(u8"[生成]");
        if (id == "player_stop_shield") return Utf8(u8"[利用] [防御補助]");
        if (id == "player_pierce_finisher") return Utf8(u8"[生成] [多体貫通]");
        if (id == "player_chain_impact" || id == "player_ricochet_finisher" || id == "player_anchor_finisher") return Utf8(u8"[利用] [決着]");
        if (id == "player_bounce") return Utf8(u8"[利用]");
        if (id == "player_collision_boost") return Utf8(u8"[利用] [準備]");
        if (id == "player_lightweight" || id == "player_origin_anchor" || id == "player_reflection_setup") return Utf8(u8"[生成] [準備]");
        if (id == "player_minion_finisher") return Utf8(u8"[利用] [決着]");
        return Utf8(u8"[汎用]");
    }

    /// <summary>
    /// カテゴリごとに共通するスタックの獲得条件を表示する文を返す。
    /// </summary>
    inline std::string GetCommonStackRule(const PlayerBallData& ball)
    {
        switch (ball.category)
        {
        case BallCategory::Heavy: return Utf8(u8"共通：敵移動距離で重量生成。");
        case BallCategory::Pierce: return std::string(Utf8(u8"共通：貫通1体で貫通+")) +
            std::to_string(1 + ball.status.eventStackGenerationBonus) + Utf8(u8"。");
        case BallCategory::Bounce: return Utf8(u8"自球の壁反射で反射スタックを得る。");
        case BallCategory::Anchor: return Utf8(u8"最初の敵接触で敵錨スタックを付ける。");
        default: return "";
        }
    }

    // 獲得パネルでは、名前と価格の間に短い説明を2行表示する。
    // これらの役割は、一時的な準備完了状態ではなく資源の流れを説明する。
    inline const char* GetOfferRoles(const std::string& id)
    {
        return GetRoles(id);
    }

    inline std::string GetCardRole(const std::string& id)
    {
        const std::string_view roles = GetRoles(id);
        if (roles.find(Utf8(u8"[決着]")) != std::string_view::npos) return Utf8(u8"決着");
        return std::string(roles.substr(1, roles.find(']') - 1));
    }

    inline std::string GetOfferCondition(const PlayerBallData& ball)
    {
        const auto& id=ball.definitionId;
        if(id=="player_healing") return std::string(Utf8(u8"直撃でHP+"))+std::to_string(ball.status.attack)+Utf8(u8"・1戦闘1ショット");
        if(id=="player_vampire") return std::string(Utf8(u8"生存敵への直撃でHP+"))+std::to_string(EventBallCollisionHealing(id,ball.status.attack,ball.status.impactAttack,true));
        if(id=="player_ultimate_standard") return Utf8(u8"高い攻撃力と追突力");
        if(id=="player_ultimate_guard") return std::string(Utf8(u8"ショット時に盾+"))+std::to_string(ball.status.shotShield)+Utf8(u8"・敵同士衝突でも盾獲得");
        if(id=="player_guard") return std::string(Utf8(u8"ショット時に盾+"))+std::to_string(ball.status.shotShield);
        if(id=="player_heavy") return Utf8(u8"敵の移動で重量を生成");
        if(id=="player_pierce") return Utf8(u8"敵を貫通し痕と蓄積を生成");
        if(id=="player_refractive_pierce") return Utf8(u8"貫通後に進む向きを変える");
        if(id=="player_anchor") return Utf8(u8"接触した敵へ敵錨スタックを付与");
        if(id=="player_cushion_charge") return Utf8(u8"壁反射で反射を生成");
        if(id=="player_chain_impact") return Utf8(u8"重量で強化・周囲敵が必要");
        if(id=="player_stop_shield") return Utf8(u8"敵の敵錨スタックを盾へ変換");
        if(id=="player_pierce_finisher") return Utf8(u8"異なる敵を貫通して強化");
        if(id=="player_minion_finisher") return Utf8(u8"貫通痕+蓄積で射出");
        if(id=="player_ricochet_finisher") return std::string(Utf8(u8"反射"))+std::to_string(ball.status.ricochetStackConsume)+Utf8(u8"で敵を跳弾化");
        if(id=="player_anchor_finisher") return std::string(Utf8(u8"敵錨スタック1+追撃/"))+std::to_string(ball.status.anchorFinisherAoeThreshold)+Utf8(u8"+範囲");
        if(id=="player_bounce") return Utf8(u8"反射蓄積で次の命中を強化");
        if(id=="player_collision_boost") return std::string(Utf8(u8"重量"))+std::to_string(ball.status.heavySetupStackConsume)+Utf8(u8"で次球を強化");
        if(id=="player_lightweight") return Utf8(u8"敵接触で重量と吹飛ばし補助");
        if(id=="player_reflection_setup") return Utf8(u8"次球の最初の壁反射で生成");
        if(id=="player_origin_anchor") return Utf8(u8"敵錨スタック付与・次ターン始点へ");
        return Utf8(u8"特殊効果なし・基本球");
    }

    // カード本文を画像と文字の要素に分ける。文字専用画面は同じ情報を日本語へ変換する。
    enum class CardResource { None, Heavy, Pierce, Reflection, EnemyAnchor, PlayerAnchor };
    enum class CardTerm { None, Shockwave, PierceTrace, Pinball, ValidReflection };
    inline const char* TermName(CardTerm term)
    {
        switch (term)
        {
        case CardTerm::Shockwave: return Utf8(u8"衝撃波");
        case CardTerm::PierceTrace: return Utf8(u8"貫通痕");
        case CardTerm::Pinball: return Utf8(u8"跳弾化");
        case CardTerm::ValidReflection: return Utf8(u8"有効な壁反射");
        default: return "";
        }
    }

    inline std::string TermHelp(CardTerm term, const BallStatus& status)
    {
        switch (term)
        {
        case CardTerm::Shockwave:
            return Utf8(u8"命中した敵へのダメージを基に、範囲内の近い敵にダメージを与える。重量スタックが0でも最大2体に発生する。有効な対象がなければ消費しない。重量の消費は1ショットに1回だけで、5個消費すると最大3体に増える。実ダメージを受けた敵を外向きに押し出す。");
        case CardTerm::PierceTrace:
            return Utf8(u8"敵を貫通したときの位置と方向を最大3本記録する。ミニオン展開球は新しい痕から順に攻撃球を射出する。");
        case CardTerm::Pinball:
            return std::string(Utf8(u8"このショット中、跳弾化した敵への自球の命中（発動時を含む）、壁反射、生存敵との衝突を数える。")) +
                std::to_string(status.pinballCollisionsPerStage) +
                Utf8(u8"回ごとに敵同士の衝突時ダメージが双方へ+1ずつ増える。壁反射ではHPダメージは発生しない。衝突前速度の最低") +
                std::to_string(std::lround(status.pinballSpeedRetention * 100.0f)) + Utf8(u8"%を維持する。");
        case CardTerm::ValidReflection:
            return Utf8(u8"自球が壁に当たり、進行方向が変わる反射。蓄積・強化反射・反射セットアップの発動に使う。");
        default: return "";
        }
    }

    struct CardTextSpan
    {
        CardResource resource = CardResource::None;
        std::string text; // 通常文、またはアイコンと一体で表示する数値・消費表記
        CardTerm term = CardTerm::None;
    };
    using CardTextSpans = std::vector<CardTextSpan>;
    struct CardText
    {
        CardTextSpans effect;
        CardTextSpans common;
    };

    inline const char* ResourceName(CardResource resource)
    {
        switch (resource)
        {
        case CardResource::Heavy: return Utf8(u8"重量スタック");
        case CardResource::Pierce: return Utf8(u8"貫通スタック");
        case CardResource::Reflection: return Utf8(u8"反射スタック");
        case CardResource::EnemyAnchor: return Utf8(u8"敵錨スタック");
        case CardResource::PlayerAnchor: return Utf8(u8"自錨スタック");
        default: return "";
        }
    }

    inline const char* ResourceHelp(CardResource resource)
    {
        switch (resource)
        {
        case CardResource::Heavy: return Utf8(u8"重量軸の球で敵を動かすと、敵ごとの水平移動距離を設定距離で割り、切り捨てて合計し、ショット終了時に獲得する共有資源。標準設定は距離40につき1個、軽量化球などからの付与と合わせて1ショット10個まで。連鎖衝撃球や衝突強化球で消費する。");
        case CardResource::Pierce: return Utf8(u8"同じショット中に異なる敵を貫通すると獲得する共有資源。上限15。貫通痕（上限3本）から攻撃球を射出するときに消費する。");
        case CardResource::Reflection: return Utf8(u8"自球の有効な壁反射などで獲得する共有資源。バウンド球の強化反射や連続跳弾球の発動に使う。");
        case CardResource::EnemyAnchor: return Utf8(u8"アンカー軸の球が最初に命中した敵に付与する。敵ごとに保持し、標準の上限は99個。生存敵同士の衝突で多い方に揃う。能力で消費した数、または撃破時に半分（切り捨て）を回収した数を累積し、5個ごとに自錨スタック1個に変換する。");
        case CardResource::PlayerAnchor: return Utf8(u8"回収・消費した敵錨スタック5個につき1個得る。余りは次の変換に持ち越す。標準の上限は99個。アンカー軸の敵錨スタック付与量を増やし、錨回収球は5個で1個当たり3ダメージ、10個以上で4ダメージになる。");
        default: return "";
        }
    }

    inline CardText GetCardText(const PlayerBallData& ball)
    {
        using R = CardResource;
        const auto& s = ball.status;
        const auto& id = ball.definitionId;
        CardText result;
        CardTextSpans* out = &result.effect;
        const auto t = [&](const char8_t* value) { out->push_back({R::None, Utf8(value)}); };
        const auto term = [&](CardTerm value) { out->push_back({R::None, TermName(value), value}); };
        const auto n = [&](int value) { out->push_back({R::None, std::to_string(value)}); };
        const auto pct = [&](float value) { n(static_cast<int>(std::lround(value * 100.0f))); t(u8"%"); };
        const auto ratio = [&](float value) {
            std::ostringstream stream; stream << std::fixed << std::setprecision(2) << value;
            out->push_back({R::None, stream.str()});
        };
        const auto r = [&](R kind, std::string value = {}) { out->push_back({kind, std::move(value)}); };
        const auto plus = [&](R kind, int value) { r(kind, "+" + std::to_string(value)); };
        const auto cost = [&](R kind, int value) { r(kind, std::to_string(value) + Utf8(u8"消費")); };
        const auto line = [&]() { t(u8"。\n"); };
        const auto support = [&](const char8_t* condition, R kind) { t(condition); plus(kind, 1); };
        const auto pierce = [&]() {
            t(u8"貫通"); n(s.pierceMaxUses); t(u8"回・速度維持"); pct(s.pierceSpeedRetention); line();
        };

        if (id == "player_standard")
            t(u8"特殊効果なし。");
        else if (id == "player_healing")
        {
            t(u8"直撃でHP+"); n(s.attack);
            t(u8"、生存敵同士の衝突でHP+"); n(s.impactAttack);
            line();
            t(u8"攻撃ダメージを回復に変換"); line();
            t(u8"1戦闘1ショット。");
        }
        else if (id == "player_vampire")
        {
            t(u8"生存敵への直撃時、HP+");
            n(EventBallCollisionHealing(id, s.attack, s.impactAttack, true)); t(u8"。");
        }
        else if (id == "player_ultimate_standard")
            t(u8"高い攻撃力と追突力。");
        else if (id == "player_guard" || id == "player_ultimate_guard")
        {
            t(u8"ショット時、シールド+"); n(s.shotShield); t(u8"（ターン終了まで）");
            if (s.enemyCollisionShield > 0) { line(); t(u8"生存敵同士の有効衝突でシールド+"); n(s.enemyCollisionShield); }
            t(u8"。");
        }
        else if (id == "player_heavy")
        {
            t(u8"敵を強く吹き飛ばす。");
            if (s.eventStackGenerationBonus > 0)
            { t(u8"\n距離生成成功時、さらに"); plus(R::Heavy,s.eventStackGenerationBonus); t(u8"。"); }
        }
        else if (id == "player_chain_impact")
        {
            t(u8"命中時、周囲最大2体へ"); term(CardTerm::Shockwave); line();
            t(u8"最大"); cost(R::Heavy,s.heavyCollisionConsumeAmount);
            t(u8"、1個につきダメージ+"); n(static_cast<int>(std::lround(s.heavyFinisherDamagePerCollision))); line();
            cost(R::Heavy,5); t(u8"で最大3体へ拡大"); line();
            t(u8"有効時のみ1ショット1回消費。");
        }
        else if (id == "player_collision_boost")
        {
            cost(R::Heavy,s.heavySetupStackConsume); t(u8"で次ショットの敵同士衝突ダメージ×"); ratio(s.heavyEnemyCollisionMultiplier); line();
            t(u8"不足時×1.10"); line();
            support(u8"消費成功＋デッキに反射軸で",R::Reflection); t(u8"。");
        }
        else if (id == "player_lightweight")
        {
            t(u8"命中敵の次の吹き飛ばし×"); ratio(s.lightweightKnockbackMultiplier); line();
            t(u8"異なる敵への命中時、"); plus(R::Heavy,1+s.eventStackGenerationBonus); line();
            support(u8"重量獲得＋デッキに貫通軸で",R::Pierce);
            if (s.lightweightSpeedLossReduction > 0.0f)
            { line(); t(u8"命中時の減速"); pct(s.lightweightSpeedLossReduction); t(u8"軽減"); }
            t(u8"。");
        }
        else if (id == "player_pierce")
        {
            pierce();
        }
        else if (id == "player_refractive_pierce")
        {
            pierce();
            t(u8"貫通時、敵の中心へ向きを変える。");
        }
        else if (id == "player_pierce_finisher")
        {
            pierce();
            t(u8"異なる敵1/2/3体の貫通でダメージ+"); n(s.pierceFinisherBaseBonus);
            t(u8"/+"); n(s.pierceFinisherBaseBonus+s.pierceFinisherMultiTargetBonus);
            t(u8"/+"); n(s.pierceFinisherBaseBonus+2*s.pierceFinisherMultiTargetBonus);
            t(u8"（今回の敵も含む）。");
        }
        else if (id == "player_minion_finisher")
        {
            t(u8"ショット時、"); term(CardTerm::PierceTrace); t(u8"から射出"); line();
            r(R::Pierce,Utf8(u8"1/4/7消費")); t(u8"で1/2/3体（痕数まで）"); line();
            cost(R::Pierce,15); t(u8"＋痕3本で最大5体"); line();
            t(u8"自球も貫通"); n(s.pierceMaxUses); t(u8"回・速度維持"); pct(s.pierceSpeedRetention); t(u8"。");
        }
        else if (id == "player_bounce")
        {
            term(CardTerm::ValidReflection); t(u8"で"); cost(R::Reflection,1); t(u8"、速度×"); ratio(s.cushionReflectionSpeedMultiplier); line();
            t(u8"次の異なる敵への命中ダメージ+"); n(s.cushionBounceAttackBonus); line();
            t(u8"1ショット最大"); n(s.cushionConsumptionLimit); t(u8"回消費。");
        }
        else if (id == "player_cushion_charge")
        {
            term(CardTerm::ValidReflection); t(u8"ごとに"); plus(R::Reflection,AxisStackGeneration::ReflectionAmount(ball.category,s)); line();
            t(u8"1ショット最大"); n(AxisStackGeneration::ReflectionLimit(ball.category,s)); t(u8"回。");
        }
        else if (id == "player_ricochet_finisher")
        {
            cost(R::Reflection,s.ricochetStackConsume); t(u8"で敵1体を"); term(CardTerm::Pinball); t(u8"、自球停止"); line();
            t(u8"命中・壁・敵との衝突"); n(s.pinballCollisionsPerStage); t(u8"回ごとに衝突時ダメージ+1"); line();
            t(u8"敵同士の双方に加算・速度維持"); pct(s.pinballSpeedRetention); t(u8"（このショット中）。");
        }
        else if (id == "player_reflection_setup")
        {
            t(u8"次ショットの初"); term(CardTerm::ValidReflection); t(u8"で"); plus(R::Reflection,s.reflectionSetupAmount); line();
            support(u8"追加成功＋デッキに重量軸で",R::Heavy); t(u8"。");
        }
        else if (id == "player_anchor")
        {
            t(u8"最初の敵に"); plus(R::EnemyAnchor,AxisStackGeneration::AnchorAmount(ball.category,s)); t(u8"、自球停止"); line();
            r(R::PlayerAnchor,std::to_string(s.anchorPlayerStacksPerBonus) + Utf8(u8"個ごとに")); plus(R::EnemyAnchor,1); t(u8"。");
        }
        else if (id == "player_stop_shield")
        {
            t(u8"命中時、敵から最大"); cost(R::EnemyAnchor,s.anchorEnemyConsumeLimit); line();
            t(u8"1個につきシールド+"); n(s.stopShieldPerStack); t(u8"（上限"); n(s.stopShieldCapacity); t(u8"・ターン終了まで）"); line();
            support(u8"変換成功＋デッキに反射軸で",R::Reflection); t(u8"。");
        }
        else if (id == "player_anchor_finisher")
        {
            r(R::EnemyAnchor,Utf8(u8"を持つ")); t(u8"最初の敵から全消費"); line();
            t(u8"1個につきダメージ+2/3/4（"); r(R::PlayerAnchor,Utf8(u8"0/5/10個以上")); t(u8"）"); line();
            r(R::EnemyAnchor,std::to_string(s.anchorFinisherAoeThreshold)+Utf8(u8"以上消費")); t(u8"で周囲へ追加ダメージの半分。");
        }
        else if (id == "player_origin_anchor")
        {
            t(u8"吹き飛ばしなし・最初の敵に"); plus(R::EnemyAnchor,AxisStackGeneration::AnchorAmount(ball.category,s)); line();
            t(u8"次ターン始点へ戻る"); line();
            support(u8"復帰成功＋デッキに貫通軸で",R::Pierce);
            if (s.nextAnchorGrantBonus > 0)
            { line(); t(u8"次のアンカー軸の付与"); plus(R::EnemyAnchor,s.nextAnchorGrantBonus); }
            t(u8"。");
        }
        else
            t(u8"ボール効果の説明は未登録。");

        // 固有能力と軸共通の生成を別の行へ描画する。
        out = &result.common;
        if (ball.category == BallCategory::Heavy)
        {
            t(u8"ショット終了時、各敵の移動距離で"); r(R::Heavy,Utf8(u8"獲得")); t(u8"。");
        }
        else if (ball.category == BallCategory::Pierce)
        {
            t(u8"貫通時、"); term(CardTerm::PierceTrace); t(u8"生成"); line();
            t(u8"異なる敵ごとに"); plus(R::Pierce,1+s.eventStackGenerationBonus); t(u8"。");
        }
        else if (ball.category == BallCategory::Bounce && id != "player_cushion_charge")
        {
            term(CardTerm::ValidReflection); t(u8"で"); plus(R::Reflection,AxisStackGeneration::ReflectionAmount(ball.category,s));
            t(u8"（最大"); n(AxisStackGeneration::ReflectionLimit(ball.category,s)); t(u8"回）。");
        }
        else if (ball.category == BallCategory::Anchor && id != "player_anchor" && id != "player_origin_anchor")
        {
            t(u8"最初の敵に"); plus(R::EnemyAnchor,AxisStackGeneration::AnchorAmount(ball.category,s));
            if (s.anchorPlayerStacksPerBonus > 0)
            {
                t(u8"。\n");
                r(R::PlayerAnchor,std::to_string(s.anchorPlayerStacksPerBonus) + Utf8(u8"個ごとに"));
                plus(R::EnemyAnchor,1); t(u8"追加");
            }
            t(u8"。");
        }
        if (!result.effect.empty() && result.effect.back().resource == R::None)
        {
            auto& last = result.effect.back().text;
            if (!last.empty() && last.back() == '\n') last.pop_back();
        }
        return result;
    }

    inline std::string CardSpansToText(const CardTextSpans& spans)
    {
        std::string value;
        for (const auto& span : spans)
        {
            if (span.resource != CardResource::None) value += ResourceName(span.resource);
            value += span.text;
        }
        return value;
    }

    inline std::string GetShortDescription(const PlayerBallData& ball)
    {
        const auto card = GetCardText(ball);
        std::string result = CardSpansToText(card.effect);
        if (!card.common.empty()) result += "\n" + CardSpansToText(card.common);
        return result;
    }

    inline std::string GetCardDescription(const PlayerBallData& ball)
    {
        return GetShortDescription(ball);
    }

    // 強化プレビューでは段階ごとの実数値を表示する。
    /// <summary>
    /// 指定の強化段階で使う球の攻撃力や能力値を表示用の文字列に整える。
    /// </summary>
    inline std::string GetStats(const PlayerBallData& ball, const BallStatus& s)
    {
        std::ostringstream text;
        const std::string& id = ball.definitionId;
        if (id == "player_healing")
            text << Utf8(u8"直撃回復+") << s.attack << Utf8(u8" / 衝突回復+") << s.impactAttack;
        else
            text << Utf8(u8"攻撃") << s.attack << Utf8(u8" / 追突") << s.impactAttack;
        if (id == "player_vampire")
            text << Utf8(u8" / 直撃回復+") << EventBallCollisionHealing(id, s.attack, s.impactAttack, true);
        else if (id == "player_guard" || id == "player_ultimate_guard")
            text << Utf8(u8" / ショット盾+") << s.shotShield
                 << Utf8(u8" / 敵同士衝突の盾+") << s.enemyCollisionShield;
        else if (id == "player_heavy")
            text << Utf8(u8" / 質量") << std::fixed << std::setprecision(1) << s.mass
				 << Utf8(u8" / 伝達×") << std::setprecision(2) << s.knockbackTransfer
				 << Utf8(u8" / 生成成功時の追加+") << s.eventStackGenerationBonus;
        else if (id == "player_pierce" || id == "player_refractive_pierce" || id == "player_minion_finisher")
			text << Utf8(u8" / 貫通後速度") << std::lround(s.pierceSpeedRetention * 100.0f) << "%"
				 << Utf8(u8" / 生成+") << 1 + s.eventStackGenerationBonus;
        else if (id == "player_bounce")
            text << Utf8(u8" / 追加+") << s.cushionBounceAttackBonus
                 << Utf8(u8" / 使用上限") << s.cushionConsumptionLimit;
        else if (id == "player_anchor")
            text << Utf8(u8" / 敵錨スタック付与") << s.anchorEnemyStackGenerate
                 << Utf8(u8" / 自錨スタック") << s.anchorPlayerStacksPerBonus << Utf8(u8"個で+1");
        else if (id == "player_cushion_charge")
            text << Utf8(u8" / 壁反射") << s.cushionReflectionLimit
                 << Utf8(u8"回 / 1回+") << s.cushionStackGenerateAmount;
        else if (id == "player_chain_impact")
            text << Utf8(u8" / 範囲") << s.chainImpactRadius;
        else if (id == "player_stop_shield")
            text << Utf8(u8" / 敵錨スタック1個+") << s.stopShieldPerStack
                 << Utf8(u8" / 保持上限") << s.stopShieldCapacity;
        else if (id == "player_pierce_finisher")
            text << Utf8(u8" / 追加+") << s.pierceFinisherBaseBonus
				 << Utf8(u8" / 複数補正+") << s.pierceFinisherMultiTargetBonus
				 << Utf8(u8" / 生成+") << 1 + s.eventStackGenerationBonus;
        else if (id == "player_ricochet_finisher")
            text << Utf8(u8" / 衝突") << s.pinballCollisionsPerStage << Utf8(u8"回で衝突時ダメージ+1")
                 << Utf8(u8" / 速度維持") << std::lround(s.pinballSpeedRetention * 100.0f) << "%";
        else if (id == "player_anchor_finisher")
            text << Utf8(u8" / 範囲") << s.anchorFinisherAoeRadius
                 << Utf8(u8" / 閾値") << s.anchorFinisherAoeThreshold;
        else if (id == "player_collision_boost")
            text << Utf8(u8" / 重量消費") << s.heavySetupStackConsume
                 << Utf8(u8" / 衝突×") << std::fixed << std::setprecision(2) << s.heavyEnemyCollisionMultiplier;
        else if (id == "player_lightweight")
            text << Utf8(u8" / 吹飛×") << std::fixed << std::setprecision(2) << s.lightweightKnockbackMultiplier
				 << Utf8(u8" / 減速軽減") << std::lround(s.lightweightSpeedLossReduction * 100.0f) << "%"
				 << Utf8(u8" / 生成+") << 1 + s.eventStackGenerationBonus;
        else if (id == "player_reflection_setup")
            text << Utf8(u8" / 次球反射+") << s.reflectionSetupAmount;
        else if (id == "player_origin_anchor")
            text << Utf8(u8" / 敵錨スタック+") << s.anchorEnemyStackGenerate
                 << Utf8(u8" / 次回付与+") << s.nextAnchorGrantBonus;
        return text.str();
    }

    /// <summary>
    /// 現在と次の強化段階の能力値を比較する表示文を返す。
    /// </summary>
    inline std::string GetUpgradePreview(const PlayerBallData& ball)
    {
        if (!ball.CanUpgrade()) return Utf8(u8"最大強化");
        return std::string(Utf8(u8"現在：")) + GetStats(ball, ball.status) + "\n" +
            Utf8(u8"強化後：") + GetStats(ball, ball.upgradeTable[ball.upgradeLevel]);
    }
}

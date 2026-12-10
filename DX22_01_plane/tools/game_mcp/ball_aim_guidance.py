"""実装済みの球種ごとの狙い方と、現在利用できる連鎖資源を公開する。"""

from __future__ import annotations

from typing import Any
from axis_ability_rules import effective_minion_consume, heavy_finisher_preview, minion_launches


# 記載対象は現在のランタイム実装だけとし、未実装の旧仕様は含めない。
# 座標、命中可否、成功率の判定はショット予測側に任せる。
BALL_AIM_GUIDANCE: dict[str, dict[str, str]] = {
    "player_standard": {
        "role": "汎用の直接攻撃",
        "activation": "固有能力の発動条件はない。",
        "effect": "基礎攻撃力による安定した直接ダメージ。",
        "target_pattern": "確実に命中、撃破、またはポケットへ押し込める敵。",
        "shot_path": "障害物の少ない直射と必要最小限のパワーを優先する。",
        "follow_up": "専用資源を使う球に明確な利益がない場面の安定手とする。",
        "avoid": "別の球でフィニッシャーや資源生成が成立する場面で、攻撃力だけで選ばない。",
    },
    "player_guard": {
        "role": "このターンの被害を抑える防御補助",
        "activation": "命中を条件にせずショット開始時に発動する。+2では、ショット中の生存敵同士の有効衝突ごとにシールド1を追加する。",
        "effect": "ショット時シールドは+0/+1/+2で3/4/5。残りシールドは被ダメージを吸収し、ターン終了時に消える。攻撃力は全段階1、追突力は0/1/1。",
        "target_pattern": "敵の攻撃を受ける見込みがある盤面。+2では生存敵同士の衝突を作れる配置。",
        "shot_path": "直接攻撃力1を踏まえて確実な命中を狙い、+2では敵同士を当てる角度を選ぶ。",
        "follow_up": "残った敵の反撃にシールドを使い、次ターンは新しい盤面に合う球を選ぶ。",
        "avoid": "自球と敵の接触や壁反射だけで+2の追加シールドを期待すること、残量の次ターンへの持ち越し。",
    },
    "player_healing": {
        "role": "1戦闘1ショットの接触回復",
        "activation": "1戦闘に1ショットだけ使用できる。生存敵への有効な直撃と敵同士の有効衝突で発動する。",
        "effect": "直撃は攻撃力、敵同士衝突は衝突力に相当するHPを回復し、ダメージを与えない。最大HPを超えた分は回復しない。",
        "target_pattern": "HPが減っており、複数回の有効接触や敵同士の衝突を作れる配置。",
        "shot_path": "通常戦闘のevaluate_shotsで回復量を主に比較し、直撃から別の生存敵へ押し込む経路を狙う。",
        "follow_up": "回復後に残る敵の反撃と次ショットの攻撃手段を確認する。",
        "avoid": "使用済みの治癒球、満HP、ダメージや撃破を目的とした選択。",
    },
    "player_vampire": {
        "role": "直接攻撃と自己回復",
        "activation": "生存敵への有効な直撃ごとに発動する。",
        "effect": "直接ダメージとともにHPを1回復する。+2ではHPを2回復する。敵同士の衝突では吸血しない。",
        "target_pattern": "ダメージと回復を両立できる生存敵、複数回の直撃を作れる配置。",
        "shot_path": "evaluate_shotsのダメージと回復量の両方を比較し、直接接触を増やす。",
        "follow_up": "回復したHPと残敵の反撃を見て、続けて攻撃するか安全な位置へ戻るか判断する。",
        "avoid": "敵同士の衝突だけで回復を期待すること、満HP時の回復を利益として数えること。",
    },
    "player_ultimate_standard": {
        "role": "高い基礎攻撃力による直接攻撃",
        "activation": "固有能力の発動条件はない。",
        "effect": "攻撃力は+0/+1/+2で4/5/6、衝突力は2。",
        "target_pattern": "直撃による撃破、または敵同士の衝突で追加被害を作れる配置。",
        "shot_path": "確実な直接命中と、その先の二次衝突を比較する。",
        "follow_up": "残った敵へ次の球で攻撃できる位置を確保する。",
        "avoid": "基礎攻撃力だけで選び、他の球の資源生成や回復が必要な場面を見落とすこと。",
    },
    "player_ultimate_guard": {
        "role": "ショット開始時と敵同士衝突による防御",
        "activation": "ショット開始時にシールドを得る。さらに生存敵同士の有効衝突ごとにシールド1を追加する。",
        "effect": "ショット時シールドは+0/+1/+2で5/6/7。追加シールドは全強化段階で発動する。",
        "target_pattern": "反撃が見込まれ、敵同士の衝突を起こせる配置。",
        "shot_path": "攻撃力だけでなく、敵を別の生存敵へ押し込む角度と防げる被害を比較する。",
        "follow_up": "その手番の反撃をシールドで受け、次の盤面に合う球へ切り替える。",
        "avoid": "自球と敵の接触だけで追加シールドを期待すること、残量を次ターンへ持ち越す想定。",
    },
    "player_heavy": {
        "role": "重量スタック生成と押し出し",
        "activation": "生存中に動いた敵ごとの移動距離からショット終了時に生成する。既定は距離40ごとに1、1ショット最大10。+1/+2は生成成功時に合計へさらに1/2を加える。",
        "effect": "重量スタックを蓄積する。距離条件と上限はball_synergiesの現在値を参照する。Charging中の敵を、敵直径×enemy_action_rulesの現在倍率以上移動させるとChargeを妨害する。",
        "target_pattern": "移動方向に空間がある敵、後方に別の敵がいる敵、Charging中の敵。",
        "shot_path": "長距離移動する角度、または別の敵へ押し込むオフセンターを狙う。",
        "follow_up": "生成した重量スタックを連鎖衝撃球や衝突強化球で使う。",
        "avoid": "すぐ壁に遮られ、移動距離が40に届かない向き。",
    },
    "player_chain_impact": {
        "role": "重量スタック消費・範囲決着",
        "activation": "ショット最初の連鎖衝撃で重量スタックを最大5消費する。",
        "effect": "消費1ごとに追加ダメージ1。有効消費量に応じて近くの敵へ範囲攻撃（5消費なら最大3体）。重量カテゴリ共通で、敵の移動距離による重量生成も行う。",
        "target_pattern": "能力半径内に価値の高い敵が1～2体、重量5の有効消費時は最大3体いる中心敵。",
        "shot_path": "最初の直接命中を密集地点へ置く。",
        "follow_up": "重量カテゴリ共通の移動距離生成も行う。重量5の有効消費で最大3体へ広げる。有効な範囲命中は外向きに押し出し二次衝突へつなぐ。対象不在や全件実損害0なら資源は残る。",
        "avoid": "重量スタックがあるときの孤立敵への最初の接触。",
    },
    "player_collision_boost": {
        "role": "次ショットの敵同士衝突強化",
        "activation": "ショット開始時に重量スタック3以上があると3を消費し、次ショットへ予約する。3未満なら消費せず1.10倍を予約する。",
        "effect": "消費成功時は次ショットの敵同士衝突ダメージを1.25/1.5/1.75倍にする。現在ショットには予約分を適用しない。反射軸の球を所持し支援生成上限に余裕があれば、成功時に反射1も生成。重量カテゴリ共通の移動距離生成も行う。",
        "target_pattern": "次の手番で敵同士衝突を作れる盤面。",
        "shot_path": "現在の安全な命中を確保しつつ、主目的を次ショットの準備に置く。",
        "follow_up": "次の球で敵を別の敵へ押し込む。",
        "avoid": "重量3未満で強化段階の倍率を期待すること、または次に敵同士衝突を起こせない状況。",
    },
    "player_lightweight": {
        "role": "重量微量生成と次回ノックバック準備",
        "activation": "ショット中に接触した異なる敵ごとに1回発動する。",
        "effect": "異なる敵ごとに重量スタックを1/2/3生成し、その敵の次ショット最初の物理衝突の押し出しを強化する。+1以降は自球の速度損失も軽減。貫通軸所持なら支援上限内で貫通1も生成する。重量カテゴリ共通の移動距離生成も行う。",
        "target_pattern": "複数接触できる敵列、または次ショットで強く押したい敵。",
        "shot_path": "同じ敵の再接触より、異なる敵への連続接触を狙う。",
        "follow_up": "次ショットで準備済みの敵を別の敵や壁へ押す。",
        "avoid": "準備した敵をそのショットで撃破し、次回効果を失う狙い。",
    },
    "player_pierce": {
        "role": "貫通スタックと射線記録の生成",
        "activation": "1ショットで異なる敵を貫通するたびに、+0/+1/+2で貫通スタック1/2/3と射線記録を生成する。",
        "effect": "貫通スタックは最大15、射線記録は新しい3本を保持し、後続のミニオン発射地点になる。",
        "target_pattern": "一直線上に複数の敵が並ぶ配置。",
        "shot_path": "手前の敵の中心を通し、速度を残して奥の敵へ続ける。",
        "follow_up": "スタックと射線記録をミニオン展開球で使う。",
        "avoid": "敵1体だけの射線、または貫通後の残速で次の敵に届かない強さ。",
    },
    "player_refractive_pierce": {
        "role": "貫通生成・接触中心線屈折",
        "activation": "敵を貫通するたびに進行方向をその接触の中心線方向へ変える。",
        "effect": "方向変化後も貫通スタックと射線記録を生成する。異なる敵ごとの生成量は+0/+1/+2で1/2/3。",
        "target_pattern": "最初の敵を屈折点とし、中心線の先に次の敵がいる配置。",
        "shot_path": "各接触後に再度進行方向が変わることを見越す。",
        "follow_up": "屈折した射線記録もミニオン発射に使われる。",
        "avoid": "最初の中心線が壁や空白へ向かう接触。",
    },
    "player_pierce_finisher": {
        "role": "複数対象貫通決着",
        "activation": "同じショットで貫通した異なる敵が1体以上あれば発動する。貫通記録はダメージ計算より先なので、今回の接触で貫通した敵自身も数に含む。",
        "effect": "基本追加ダメージに、2体目以降のユニーク貫通数に応じた追加ダメージを得る。射線記録は消費しない。異なる敵の貫通でスタック1/2/3と射線記録も生成する。",
        "target_pattern": "異なる敵を複数体、同一ショットで貫通できる列。",
        "shot_path": "手前から奥へ安定して敵中心を通す。",
        "follow_up": "ユニーク敵数を増やし、後半の命中の追加ダメージを上げる。",
        "avoid": "単体敵、または速度不足で二体目に届かない射線。",
    },
    "player_minion_finisher": {
        "role": "貫通スタック有効消費・ミニオン決着",
        "activation": "ショット開始時、現在の射線記録とミニオン強化に有効な分だけ、最大15の貫通スタックを消費する。射線記録がなければ消費しない。",
        "effect": "1/4/7スタックで1/2/3体を射線記録の本数まで発射。10～15の段階で各ミニオンを追加強化し、効果のない余剰は残す。15消費・射線3本では最新痕から左右12度の小分岐2体を加え最大5体。分岐は攻撃1で敵を追尾しない。発射後の自球も貫通し、異なる敵ごとにスタック1/2/3と射線記録を生成する。",
        "target_pattern": "最大3本の有効な射線記録と高い貫通スタックがある盤面。",
        "shot_path": "射線記録からのミニオンと、自球の貫通列を別の敵に通す。",
        "follow_up": "自球の貫通で次のスタックと射線記録を再生成する。",
        "avoid": "射線記録不足、低スタック、またはミニオン射線に敵がいない状況。",
    },
    "player_cushion_charge": {
        "role": "共有反射スタック生成",
        "activation": "有効な壁反射ごとに、強化段階の生成量を上限回数まで生成する。",
        "effect": "壁区画別ではない、盤面全体共有の反射スタックを増やす。",
        "target_pattern": "1回以上反射しながら最終的に敵へ届く経路。",
        "shot_path": "有効な反射回数を増やしつつ、最終接触を失わない。",
        "follow_up": "共有スタックをバウンド球または連続跳弾球で使う。",
        "avoid": "壁に当たらない直射。特定壁区画へスタックを保存する機能は未実装。",
    },
    "player_bounce": {
        "role": "共有反射スタック消費",
        "activation": "共有スタックがあるとき、壁反射で1を消費し強化命中を1回予約する。消費上限は+0/+1/+2で1/2/3回。反射カテゴリ共通で最初の有効な壁反射時に1も生成する。",
        "effect": "消費した反射では速度を倍率で維持し、予約数だけ異なる敵へ追加ダメージを与える。消費判定はその反射の生成より先に行う。",
        "target_pattern": "壁反射後に一体以上の敵へ届く経路。",
        "shot_path": "スタックを消費する反射を先に行い、その後で敵に命中させる。",
        "follow_up": "強化回数を同じ敵の再接触ではなく別の敵に配分する。",
        "avoid": "スタック0の最初の壁反射だけで強化を期待すること、または反射後に敵へ届かない経路。",
    },
    "player_ricochet_finisher": {
        "role": "共有反射スタック一括消費・ピンボール決着",
        "activation": "共有スタック6以上で敵へ接触すると、1ショット1回だけ6を消費する。反射カテゴリ共通で最初の有効な壁反射時に1も生成する。",
        "effect": "接触敵をピンボール対象にして自球は停止する。+0は3衝突、+1/+2は2衝突ごとに追加ダメージ段階が上がり、+2は速度98%を維持する。",
        "target_pattern": "押し出し後に壁や複数敵へ繰り返し衝突できる敵。",
        "shot_path": "最初の敵を密集地帯または壁方向へ押し出す接触角を狙う。",
        "follow_up": "ピンボール対象の衝突数を増やす。",
        "avoid": "スタック6未満と孤立敵。先に複数壁でスタックを消費する能力ではない。",
    },
    "player_reflection_setup": {
        "role": "次ショットの反射スタック準備",
        "activation": "この球のショット終了時に準備量1/2/3を次ショットへ予約する。",
        "effect": "次ショットの最初の有効な壁反射時に共有反射スタックを追加生成する。重量軸所持なら発動成功時に支援上限内で重量1も生成。現在ショットも反射カテゴリ共通で最初の有効な壁反射時に反射1を生成する。",
        "target_pattern": "次に壁反射を行う球を使える見込みがある盤面。",
        "shot_path": "現在は通常の最善経路を狙い、能力は終了時に予約する。",
        "follow_up": "次ショットで壁に当て、予約を共有スタックへ変換する。",
        "avoid": "次に反射経路を作れない、または即時に危険敵を処理すべき状況。",
    },
    "player_anchor": {
        "role": "敵錨スタック生成と接触停止",
        "activation": "敵またはブレイク球の接触時に停止する。錨はショット終了を待たず、最初の有効な敵接触でその場で付与する。ブレイク球には付与しない。",
        "effect": "基礎の敵錨付与量は+0/+1/+2で2/3/4。プレイヤー錨4/3/2個ごとに付与量+1し、次回付与予約があれば加える。敵同士の衝突では多い側の錨数がもう一方へ伝播する。",
        "target_pattern": "一度の接触で倒れず、後続の回収球が当てやすい敵。",
        "shot_path": "到達できる最小限のパワーで直接接触し、接触後の即停止を利用する。",
        "follow_up": "錨回収球または停止時シールド球で同じ敵の錨を回収する。",
        "avoid": "接触で対象を撃破し、付与した錨を後続ショットの回収につなげられない狙い。",
    },
    "player_stop_shield": {
        "role": "敵錨回収・防御",
        "activation": "錨スタックを持つ敵へ接触すると、その敵から最大5を消費する。",
        "effect": "消費錨1個ごとに強化段階に応じ1/2/3シールドを得る（保持上限15、ターン終了で消滅）。合計5消費ごとにプレイヤー錨も1生成。反射軸所持なら変換成功時に支援上限内で反射1も生成。最初の敵接触では変換後にカテゴリ共通の敵錨1も付与する。",
        "target_pattern": "錨を多く持つ敵、特に次の敵攻撃ダメージが大きい場面。",
        "shot_path": "既に錨を持つ対象へ確実に接触する。この球は接触で停止しない。最初の接触で新規付与する錨を、その接触の回収量には含めない。",
        "follow_up": "5:1変換で生成したプレイヤー錨をアンカー球や錨回収球の強化に使う。",
        "avoid": "錨を持たない敵への接触で直ちにシールドを得られると期待すること、またはシールド上限後の不要な追加消費。",
    },
    "player_anchor_finisher": {
        "role": "敵錨全回収・範囲決着",
        "activation": "ショット中の最初の錨付き敵への接触で、その敵の錨をすべて消費する。",
        "effect": "消費1ごとにプレイヤー錨数で2～4の追加ダメージ。+0/+1は5、+2は4以上消費で周囲へ直接ボーナスの半分の範囲ダメージ。最初の敵接触ではカテゴリ共通の敵錨1も付与する。",
        "target_pattern": "錨が多く、能力半径内に他の敵が密集した対象。",
        "shot_path": "別の錨付き敵に先に触れず、目的対象へ直接命中させる。",
        "follow_up": "単独でもカテゴリ共通の1印付与と単体回収は可能。ただし回収後の1印を次も回収するだけでは同じ敵に範囲閾値分を貯めにくい。独立した付与役や印の伝播で準備し、回収の5:1変換で得たプレイヤー錨を次の付与と決着倍率に使う。",
        "avoid": "錨が少ない孤立敵、または目的外の錨付き敵が経路を遮るショット。",
    },
    "player_origin_anchor": {
        "role": "始点復帰・敵錨準備",
        "activation": "ショット開始位置を保存し、次球準備時にその位置へ戻る。最初の有効な敵接触時に、+0/+1/+2で錨1/2/3を付与する。",
        "effect": "ノックバック伝達0で敵を押さず、始点復帰する。+1/+2は次のAnchorカテゴリ球の敵錨付与量に1/2を予約する。貫通軸所持なら復帰成功時に支援上限内で貫通1も生成する。",
        "target_pattern": "最初の接触後も生存する敵と、安全に保ちたいショット始点。",
        "shot_path": "押し出し0を考慮し、直接接触を確実にする。",
        "follow_up": "+1/+2の予約は次のAnchorカテゴリ球の最初の敵錨付与へ加わる。停止時シールド球や錨回収球のカテゴリ共通付与にも使われる。",
        "avoid": "接触で撃破する敵への錨付与や、次のAnchorカテゴリ球で敵へ接触せず付与予約を失うショット。",
    },
}


def _nonnegative_int(value: Any) -> int:
    try:
        return max(0, int(value))
    except (TypeError, ValueError):
        return 0


def _resource_observation(
    definition_id: str,
    state: dict[str, Any],
    ball: dict[str, Any] | None = None,
) -> dict[str, Any] | None:
    synergies = state.get("ball_synergies", {})
    synergies = synergies if isinstance(synergies, dict) else {}
    table = state.get("table", {})
    table = table if isinstance(table, dict) else {}
    status = (ball or {}).get("status", {})
    status = status if isinstance(status, dict) else {}

    if definition_id in {
        "player_heavy", "player_chain_impact", "player_collision_boost",
        "player_lightweight",
    }:
        count = _nonnegative_int(
            synergies.get("heavy_stacks", synergies.get("heavy_collision_count"))
        )
        next_effects = synergies.get("next_shot_effects", {})
        next_effects = next_effects if isinstance(next_effects, dict) else {}
        return {
            "kind": "heavy_stacks",
            "count": count,
            "available": count > 0,
            "requires_resource": definition_id in {"player_chain_impact", "player_collision_boost"},
            "resource_requirement_met": (
                heavy_finisher_preview(count, _nonnegative_int(status.get("heavyCollisionConsumeAmount", 5)),
                    float(status.get("heavyFinisherDamagePerCollision", 1)))[0] > 0
                if definition_id == "player_chain_impact" else
                count >= _nonnegative_int(status.get("heavySetupStackConsume", 3))
                if definition_id == "player_collision_boost" else None),
            "current_enemy_collision_multiplier": float(
                synergies.get("heavy_active_enemy_collision_multiplier", 1.0)
            ),
            "next_enemy_collision_multiplier": float(
                next_effects.get("heavy_enemy_collision_multiplier", 1.0)
            ),
        }

    if definition_id in {
        "player_pierce", "player_refractive_pierce",
        "player_pierce_finisher", "player_minion_finisher",
    }:
        traces = synergies.get("pierce_traces", [])
        trace_count = len(traces) if isinstance(traces, list) else 0
        count = _nonnegative_int(synergies.get("pierce_stacks", trace_count))
        consumed = effective_minion_consume(count, trace_count) if definition_id == "player_minion_finisher" else 0
        return {
            "kind": "pierce_stacks", "count": count,
            "trace_count": trace_count, "available": count > 0,
            "requires_resource": definition_id == "player_minion_finisher",
            "resource_requirement_met": consumed > 0 if definition_id == "player_minion_finisher" else None,
            "effective_consumption": consumed,
            "launch_count": len(minion_launches(traces, consumed, True,
                float(status.get("radius", 2.4)))) if consumed else 0,
        }

    if definition_id in {
        "player_cushion_charge", "player_bounce",
        "player_ricochet_finisher", "player_reflection_setup",
    }:
        reflection = synergies.get("reflection", {})
        reflection = reflection if isinstance(reflection, dict) else {}
        if "shared_stack_count" in reflection:
            count = _nonnegative_int(reflection.get("shared_stack_count"))
        elif "reflection_stacks" in table:
            count = _nonnegative_int(table.get("reflection_stacks"))
        else:
            cushions = table.get("cushions", [])
            count = sum(
                _nonnegative_int(cushion.get("stack_count"))
                for cushion in cushions if isinstance(cushion, dict)
            ) if isinstance(cushions, list) else 0
        return {
            "kind": "shared_reflection_stacks", "count": count,
            "available": count > 0,
            "requires_resource": definition_id in {"player_bounce", "player_ricochet_finisher"},
            "resource_requirement_met": (
                count >= _nonnegative_int(status.get("ricochetStackConsume", 6))
                if definition_id == "player_ricochet_finisher" else count > 0
                if definition_id == "player_bounce" else None),
            "setup_pending": _nonnegative_int(reflection.get(
                "pending_setup_bonus", table.get("reflection_setup_pending")
            )),
            "setup_active": _nonnegative_int(reflection.get(
                "active_setup_bonus"
            )),
            "pinball_target_id": reflection.get("pinball_target_id"),
        }

    if definition_id in {
        "player_anchor", "player_stop_shield", "player_anchor_finisher",
        "player_origin_anchor",
    }:
        player_count = _nonnegative_int(synergies.get("player_anchor_stacks"))
        enemy_stacks = synergies.get("enemy_anchor_stacks", [])
        targets = [
            {
                "target_id": str(enemy.get("target_id", "")),
                "enemy_id": str(enemy.get("enemy_id", "")),
                "stacks": _nonnegative_int(enemy.get("stacks")),
            }
            for enemy in enemy_stacks
            if isinstance(enemy, dict) and _nonnegative_int(enemy.get("stacks")) > 0
        ] if isinstance(enemy_stacks, list) else []
        enemy_count = sum(target["stacks"] for target in targets)
        area_threshold = _nonnegative_int(status.get("anchorFinisherAoeThreshold", 5))
        area_radius = float(status.get("anchorFinisherAoeRadius", 8))
        return {
            "kind": "anchor_stacks", "count": player_count + enemy_count,
            "player_count": player_count, "enemy_count": enemy_count,
            "enemy_targets": targets,
            "conversion_progress": _nonnegative_int(
                synergies.get("anchor_conversion_progress")
            ),
            "next_grant_bonus": _nonnegative_int(
                synergies.get("anchor_next_grant_bonus")
            ),
            "origin_return_pending": bool(
                synergies.get("origin_return_pending", False)
            ),
            "available": player_count + enemy_count > 0,
            "requires_resource": definition_id in {"player_stop_shield", "player_anchor_finisher"},
            "resource_requirement_met": enemy_count > 0 if definition_id in {
                "player_stop_shield", "player_anchor_finisher"} else None,
            "area_ready_target_ids": [target["target_id"] for target in targets
                if target["stacks"] >= area_threshold]
                if definition_id == "player_anchor_finisher" and area_threshold > 0 and area_radius > 0 else [],
        }
    return None


def attach_ball_aim_guidance(state: dict[str, Any]) -> None:
    """候補・デッキ・カタログの各球へ、状態を変えない狙いの指標を付ける。"""
    for collection_name in ("offered_balls", "deck_balls", "catalog_balls"):
        balls = state.get(collection_name, [])
        if not isinstance(balls, list):
            continue
        for ball in balls:
            if not isinstance(ball, dict):
                continue
            definition_id = str(ball.get("definition_id", ""))
            guidance = BALL_AIM_GUIDANCE.get(definition_id)
            if guidance is None:
                continue
            ball["aim_guidance"] = dict(guidance)
            resource = _resource_observation(definition_id, state, ball)
            if resource is not None:
                ball["aim_guidance"]["current_resource"] = resource

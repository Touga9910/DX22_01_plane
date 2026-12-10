# DX22 Game MCP

起動中のゲーム状態をChatGPT/Codexへ公開し、許可されたゲーム操作だけを
MCPツールとして実行します。ゲームとMCPサーバーは
`runtime/game_mcp` のJSONブリッジで接続されます。

## 通常戦闘の共通予測と回復球（2026年12月10日）

停止中の通常戦闘では `evaluate_shots` で実ゲームと同じCCD/TOI予測の候補を取得できます。
`get_game_state` の評価を含む応答にも `shot_choices` と推奨候補を公開します。
`candidate_id` と `state_key` を `fire_planned_shot` に渡すと、その球を選択して発射します。
この経路は予測との照合のため、照準・パワー誤差を加えない決定的な操作です。
プレイヤーレベル別の操作誤差は従来の `fire_shot` 経路で適用します。
候補の生成と評価は球・HP・デッキ・使用済み状態を書き換えません。古い盤面の候補は発射時に拒否します。

候補の `metrics.potential_healing` は球の有効接触によるHP上限適用前の回復量、`effective_healing`
（`healing` / `capped_healing`）は実際にHPへ加算された量、`lost_healing` は上限により失う量です。
通常MCPの `damage`（計測schema 3）は通常入球による残HP消滅を除くHPダメージです。
`pocket_removed_hp` が通常入球で消える残HP、`total_hp_reduction` が両者を含むHP減少です。
`direct_damage` / `player_enemy_damage`、`enemy_enemy_damage`、`other_enemy_damage` は予測中の効果元に基づく内訳です。
実ログの内訳は直近接触の文脈を使うため、複雑な範囲攻撃の分類まで同一とは限りません。
候補の評価合計は従来のHP減少寄与をダメージと入球分に分けて維持しています。
`phase_cleared` は現在の敵の全滅、`encounter_cleared` は残りフェーズもない場合です。
通常・ボスとも `end_of_shot_relic_healing` は緊急修理キットの終了時回復を独立して返します。
`source` / `resolved` / `triggered` と、HP上限の前後を区別する `potential_healing` / `effective_healing` / `lost_healing` を持ちます。
球の接触回復を表す既存3値へレリックの回復は加算しません。
`player_hp_before` / `player_hp_after` と正のHP差 `net_healing` は、
`player_hp_scope=after_shot_end_effects_before_enemy_turn` なら終了時効果まで反映した敵ターン前のHPです。
死亡・未解決では `physical_stop_before_shot_end_effects` / `resolved=false` とし、修理による復活を予測しません。
`net_healing` は被害との相殺後の差であり、個別の回復量とは区別します。
敵ターンの被害見積り `expected_enemy_turn_damage` は別項目です。
治癒球は回復を主目的に、吸血球は回復とダメージを評価します。ポケットと物理の既存ルールは共通予測を使います。
探索は球候補ごと最大128軌道で、将来の出現敵や次ショットは計算しません。
使用済み治癒球はMCPの `used_this_battle` と戦闘デッキ一覧の「使用済み（この戦闘）」で識別できます。

### 回復球の強化比較（2026年12月11日）

球JSONの `direct_contact_heal` / `enemy_contact_heal` は現在の有効接触1回あたりの回復量です。
`next_upgrade_recovery` は次段階の同じ2項目をnativeの共通回復ルールから返し、
強化できない球では `null` です。既存の `next_upgrade` は球ステータスの形式を維持します。

強化判断v9は `upgrade_effect.recovery_upgrade` に現在・次段階・増分を示します。
治癒球は `attack` / `impactAttack` を回復量として評価し、ダメージ増には加算しません。
吸血球は従来の攻撃性能に加え、+1→+2の直撃回復1→2を評価します。
+0→+1の吸血回復は1のままで、回復増分は0です。
`damage_stat_gains` はこの区別を示し、既存の `deltas` は生のステータス差分です。
`non_recovery_effect_value` には防御・反発など回復以外の性能も含みます。

回復増分の基礎係数は共通ショット評価の通常HP時と同じ治癒4・吸血2です。
有効接触1回あたりの比較値で、将来の接触回数や実回復量を保証しません。
永久強化の基礎価値は満HP・使用済みでも残し、HP欠損による追加は基礎値の50%以内です。
治癒球の `one_shot_per_battle=true` と使用済み状態を区別し、当戦闘で再使用できない場合は
現在HPの緊急加点だけを抑えます。戦闘報酬では次戦闘での復帰を見込みます。
現在・次段階の回復項目がない旧schemaは `available=false` / `legacy_score_fallback=true`
とし、強化段階から回復量を補間せず従来の数値評価を維持します。

### 究極球の所持要件と防御球の保持（2026年12月11日）

強化判断v10とイベント判断v2は、所持要件の判定に限って究極のスタンダード球を
スタンダード球相当、究極の防御球を防御球相当として扱います。進行表示・変換比較・
任意削除の役割保護が同じ判定を使います。`owned_requirement_aliases` は該当する場合だけ
実球種・個体IDと満たす要件を示します。通常球の個体を新たに所持したという意味ではありません。
実際の球数や役割の個数は各個体を一度だけ数え、鍛造炉の素材適格・球の実ID・物理は変えません。

HPが最大HPの60%以下なら、通常・究極を合わせた最後の防御球をショップの任意削除や
イベントの任意削除・売却から保護します。両方の防御球がある場合は一方を保持できます。
橋の強制処分は従来どおり実行可能で、所持要件の保護によって進行不能にはしません。

実装の責務、採用理由、代替技術との比較、既知の制約、方式を変更する判断基準は
[`ARCHITECTURE_AND_DECISIONS.md`](ARCHITECTURE_AND_DECISIONS.md) にまとめています。

## 残存予測と主力球の評価（v18）

`build_tactics_v18_confirmed_direct_and_area_outcomes` は重量・貫通・
屈折貫通・貫通フィニッシャー・ミニオンフィニッシャーを発射位置から評価します。
発射世界はfloat32の位置・速度、tickごとの空間順、環境優先、接触エピソード、
実際の重なりだけの位置補正を使い、接触後の人工的な押し離しを省きます。
重量球のばらつき評価は内部点を含む25条件で、最大威力以外も候補に残します。
特殊生成物は完全再現していないため、ミニオン生成時の予測撃破を確定の
攻撃阻止に使いません。予測入力はこれらの発射世界でも保存します。

追加点の上限には異なる敵の撃破数から最大4点の余地を設けます。
同じ敵への接触反復だけで上限は増えません。資源準備の候補も詳細評価へ残し、
採点後の確定撃破への強制差し替えを廃止しました。球種名による使用促進点はありません。
重量資源は生存中の各敵の移動距離を個別に切り捨て換算し、生成ボーナスを加えます。
有限条件のリスクは確率や最悪損失の保証ではありません。

発射世界でも、静止配置への直接貫通は、壁反射・通常衝突・敵同士接触の
前まで確実な命中として各ストレス条件で確認します。全条件の共通撃破だけを
確定とします。初回接触の範囲攻撃も、静止・重なりなし・盤面能力なし・
範囲境界から余裕のある条件で、実際の範囲与ダメージ分を確認済みに含めます。
移動敵や生成物、後続の不確実な連鎖は従来どおり推測として区別します。

各3ランなど明示された比較数には `collect_isolated_campaign.py
--valid-runs-per-build 3` を使えます。既定は各10ランです。
比較元は同じseed/buildだけの検証済み部分集合を渡し、元の全ログを保持します。

## 重量球の落下と攻撃成果の重複評価（旧v16）

`build_tactics_v16_combat_liveness_bounded_offense` は、通常重量球の連鎖を
発射位置から追跡します。摩擦は固定tick先頭に適用し、発射直後の
摩擦スキップと停止確認中の微小移動を含めます。他の球の近似、
同時接触・特殊反応などは実ゲームの完全なソルバーではありません。
停止確認は次tickの摩擦前に完了済みtickの状態で数えます。途中版v13の
停止境界1tick差は別の原ログとして保持し、正式比較へ混ぜません。
残骸には生存敵向けの押し出し倍率を適用せず、残骸の実効攻撃値を0に
します。予測途中の撃破でも直ちに0へ切り替えます。生存敵同士以外の衝突で
衝突レリックの回数を増やしません。再計算には撃破コールバックが必要です。
確定撃破を優先する後段の並べ替えも、期待損失・保守的損失・ストレス
条件中の最大損失が全て増えない場合に限定します。

サーバーは同じ盤面の共同評価を最大4件再利用します。通信・表示と
派生ビューだけをキーから除外し、盤面・球・HP・敵・資源・レリックと
設定を保持します。実入力6盤面・36比較で候補と点数の完全一致を確認。
これはゲーム状態のキャッシュではなく、操作前には従来どおり最新状態を読みます。

与ダメージとは別の撃破・攻撃阻止・連鎖接触などの追加点は合計で
与ダメージ点の半分、最大6点に制限します。`offense_overlap_adjustment`
が上限による減点、`offense_budget` が名目条件の元の追加点と上限を示します。
公開点数の内訳はストレス条件を含む加重平均で、名目条件の予測入力・
接触列・予算とは区別します。
HP損失の安全重みは最低4です。校正済み最適値や確率ではありません。
重量球の選択ショットには `prediction_input` を保存し、名目予測と
実発射速度による幾何再計算を区別して分析できます。

## 初回セットアップ

```bat
tools\game_mcp\setup_game_mcp.cmd
```

## ローカル起動

1. Debug版ゲームをプロジェクトディレクトリから起動します。
2. 別のターミナルでMCPサーバーを起動します。

```bat
tools\game_mcp\start_game_mcp.cmd
```

MCPエンドポイントは `http://127.0.0.1:8765/mcp` です。

### イベントの比較と操作

`get_game_state` の `run_event` は固定対象の個体ID・球データ、素材と生成先の
`comparison`、HP・最大HP・Money・デッキ枚数の見込み、選択段階を公開します。
評価を含めた取得では `run_event_decision` に候補の利得・費用・拒否理由と
`next_action` を返します。読み取り専用の `evaluate_run_event` でも同じ判断を取得できます。
これらは現在のデッキに対する見積りで、将来の勝率や未知の抽選結果ではありません。

`choose_run_event(choice_index, target_index)` は現在の `choices` / `targets` を指定します。
血の契約・鍛造炉のように `required_targets > 0` の場合は対象を1個ずつ選択し、
最新の `selected_instance_ids` と `comparison.can_confirm` を確認した上で
`target_index=-1` を送り一括確定します。`-2` は選択取消で、素材や資源は変更しません。
同じ対象の再指定は選択解除です。必要数が揃う前の確定は拒否されます。
応答の `event_action_status` と最新状態で選択変更・取消・効果適用を区別してください。

効果適用後は `result.pending` を確認して `continue_run_event` を送ります。
ロード後も保持する獲得通知は `run_event.result.ball_acquisition` を参照します。
ランタイム全体の `last_ball_acquisition` は再起動で初期化されます。
研磨結果を続ける場合だけ `repeat=true` を指定します。森の休息地の
`result.starts_battle=true` はマップへ戻る前に通常戦闘へ進みます。
全選択肢が無効なデバッグ指定では `evaluate_run_event` で理由を取得できますが、
無効な効果を適用することはできません。

### 戦闘報酬の順序

任意の球購入と追加報酬1つは、どちらを先に選んでも受け取れます。
`clear_reward_rule.bonus_chosen` / `new_ball_acquired` / `new_ball_available` を確認します。
追加報酬を先に受け取っても球が購入可能なら `choose_reward` が残り、
球を買わずに進む `continue_after_reward` も利用できます。購入後の
`ball_acquisition` に携帯研磨台の対象・強化段階・消費HPを返します。

### ツール定義を変更したとき

`server.py` の引数やツール定義はサーバー起動時に読み込まれます。
サーバーを起動したコマンドプロンプトで `Ctrl+C` を押し、
プロジェクトディレクトリから再起動してください。

```bat
tools\game_mcp\start_game_mcp.cmd
```

Secure MCP Tunnelは同じ `127.0.0.1:8765/mcp` を参照するため、接続が
維持されていれば再起動不要です。切断された場合のみ
`tools\game_mcp\start_secure_tunnel.cmd` を再起動します。

ChatGPT側は承認時のツール定義を固定スナップショットとして保持し、
サーバーの再起動だけでは更新しません。MCPサーバーの再起動後、
ChatGPTのPlugins設定でDX22 Game MCPの詳細またはAction controlを開き、
`Refresh` を実行して変更されたアクション定義を確認・有効化してください。
その後に新しいチャットでDX22 Game MCPを選択し、`start_new_run` の
公開引数が更新されたことを確認します。

## プレイヤーレベル

既定値は中級者です。起動時に次のいずれかを指定できます。

```bat
tools\game_mcp\start_game_mcp.cmd --player-level beginner
tools\game_mcp\start_game_mcp.cmd --player-level intermediate
tools\game_mcp\start_game_mcp.cmd --player-level advanced
```

環境変数を使う場合は、サーバーを起動するコマンドプロンプトで設定します。

```bat
set GAME_MCP_PLAYER_LEVEL=advanced
tools\game_mcp\start_game_mcp.cmd
```

接続中は、ユーザーが「初心者に変更して」などと指示すると
`set_player_level` ツールで切り替えられます。この変更は実行中の
MCPサーバーだけに適用され、再起動時は起動オプションまたは環境変数へ戻ります。

レベル別の具体的な行動指示は
`tools/game_mcp/player_profiles.json` の `levels` にあります。
指示文、壁反射の許可、推奨パワー範囲を調整する場合はこのファイルを編集し、
MCPサーバーを再起動してください。

## ビルド別収集方針

操作精度を表す`player_level`とは別に、取得・強化・射撃戦術を表す
`build_profile`を指定できます。用意されている方針は`standard`、
`heavy`、`pierce`、`bounce`、`anchor`です。

```bat
tools\game_mcp\start_game_mcp.cmd --player-level intermediate --build-profile pierce
```

接続後はタイトルまたはリザルト画面で`set_build_profile`を使って
切り替えられます。ラン途中の切り替えは比較条件が混ざるため拒否されます。
この操作は両画面の`get_game_state.available_actions`に公開されます。
`include_evaluation=false`の軽量読取でも確認でき、ラン途中の画面では公開されません。
優先する新規ボール・強化対象・報酬・レリック・反射・ポケット制御は
`tools/game_mcp/build_profiles.json`にあり、変更時はMCPサーバーを
再起動してください。設定内容はSHA-256とともにランログへ残ります。

`get_game_state` の `offered_balls`、`deck_balls`、`catalog_balls` には
各球の `aim_guidance` も含まれます。`role` は生成・利用・決着などの役割、
`target_pattern` は狙う敵配置、`shot_path` は通したい軌道、`follow_up` は
次の球へつなぐ意図です。連鎖資源を使う球の `current_resource` には
現在の重量カウント、貫通痕、クッションスタック、錨スタックの数を示します。
これは狙いを選ぶための指標で、命中やダメージの予測値ではありません。
実際の射撃候補は `build_shot_choices` と `shot_tactics` でも確認してください。

状態だけを確認する場合は `get_game_state(include_evaluation=false)` を使えます。
最新のHP・位置・資源・選択球・`available_actions`・公開時刻と、
`aim_guidance`・`mcp_control`を返し、`evaluation_included=false`を付けます。
`build_decision`・`shot_tactics`・`build_shot_choices`・`boss_shot_choices`・
`recommended_action`・`stage_choice`・`route_evaluation`は省略されます。
候補を使って射撃や選球を判断するときは、引数を省略するか`true`にして
従来の評価を取得してください。既にサーバー内で実行中の評価を中断する機能ではありません。

固定条件の自動収集は次のように実行します。

```bat
tools\game_mcp\.venv\Scripts\python.exe tools\game_mcp\collect_fixed_balance_runs.py --profile intermediate --build-profile pierce --runs 10
```

調整前後を同じ乱数条件で比較する場合は、`--run-seed` を繰り返し指定し、
`--validation-variant fixed` で固定難度の検証条件を指定します。

```bat
tools\game_mcp\.venv\Scripts\python.exe tools\game_mcp\collect_fixed_balance_runs.py --profile intermediate --build-profile standard --runs 2 --run-seed 20260807 --run-seed 20260817 --validation-variant fixed
```

シードは指定順に使われ、ラン数のほうが多い場合は循環します。
`start_new_run` からも任意の `run_seed` と `validation_variant` を渡せます。
ランの戦闘方式は `combat_mode` に `legacy` または `phase` を明示します。
省略時は後方互換のため `legacy` です。`validation_variant` とは独立した設定です。

```json
{
  "run_seed": 2026111401,
  "combat_mode": "phase",
  "phase_progression_mode": "encounter",
  "mcp_shot_policy": "tactical"
}
```

`phase_progression_mode` は `encounter` が通常戦の遭遇順を使う修正後、
`route` がショップ・休憩も含む全体進行度を使う修正前の比較条件です。
`mcp_shot_policy` は `standard` が旧来ロジック、`tactical` が予測物理・連鎖・
特殊効果を含む既存の合計スコアを強制的な球種補正なしで比較します。
どちらも省略時はそれぞれ `encounter` / `standard` です。

未知のモードはエラーになり、`phase` 指定時に `legacy` へのフォールバックは行いません。
固定シード時はステージ・経路・ポケット配置・山札シャッフルと、
MCPの人間的ショット誤差が再現されます。

5ビルドを共通20シード（1001～1020）で各20正常終了ラン、合計100ラン
比較する場合は比較スイートを使います。異常ランは集計せず同じseed/buildを
補充し、出力先を再指定すれば受理済みの組み合わせから再開します。

```bat
tools\game_mcp\.venv\Scripts\python.exe tools\game_mcp\collect_fixed_balance_runs.py --comparison-suite --output-directory logs\balance\comparison_1001_1020
```

出力は `all_runs.jsonl`、`build_summaries.json`、
`seed_build_comparison.csv`、`errors_and_exclusions.jsonl`、
`final_comparison_report.md` です。比較スイートは `intermediate`、DDA無効、
共通seed、設定フィンガープリント不変を各ログで監査します。

MCPの`run_build_comparison`から再開する場合は、初回と同じ引数に
`resume_output_directory`を追加します。保存済みの要求条件、ビルド設定
ハッシュ、各受理済みログの設定フィンガープリントが一致するときだけ、
不足しているseed/buildから再開します。一時的なHTTP/MCP切断は最大5回、
指数バックオフで新しいセッションへ再接続し、最新状態が同じseed/buildなら
実行中ランを続行します。再接続イベントと除外ランは
`errors_and_exclusions.jsonl`へ区別して記録されます。

収集AIはビルド方針に従って経路、報酬、新規ボール、強化、レリック、
射撃種別を選び、判断理由もログへ送ります。MCPサーバーと収集AIで設定
ハッシュが異なる場合は、比較不能なログを作らず開始前に停止します。

### MCP判断コードを同一バランスで比較する

`collect_isolated_campaign.py --policy-audit` は、5ビルドそれぞれを
独立した非表示ゲーム・セーブ・MCPブリッジで収集します。各軸10ラン、
seed 1001～1010、中級者、fixed、legacy/standardの条件です。
Pythonソースと設定JSONを出力先へコピーし、そのSHA-256も保存します。
検証用セーブだけ画面フェードを0秒にし、元のセーブは書き換えません。

```bat
tools\game_mcp\.venv\Scripts\python.exe tools\game_mcp\collect_isolated_campaign.py --policy-audit --output logs\balance\policy_before --exe ..\x64\Debug\DX22_01_plane.exe --version B0014 --first-port 8890
```

判断コードを修正してテストした後、修正前の収集完了を確認してから、
同じ実行ファイル・バランス・初期セーブで修正後を収集します。
`--baseline` は修正前と同じ50組が必要です。経路やデッキの変化は検証対象のため、
ボス配置だけを比較する従来モードの経路一致制約は適用しません。

```bat
tools\game_mcp\.venv\Scripts\python.exe tools\game_mcp\collect_isolated_campaign.py --policy-audit --baseline logs\balance\policy_before --output logs\balance\policy_after --exe ..\x64\Debug\DX22_01_plane.exe --version B0014 --first-port 8900
```

別々に取得済みの2収集を比較する場合は、次を実行します。

```bat
tools\game_mcp\.venv\Scripts\python.exe tools\game_mcp\compare_policy_campaigns.py logs\balance\policy_before logs\balance\policy_after
```

比較は同一seed/build、実行ファイル、初期セーブ、バランス版・設定を検査します。
勝敗、被ダメージ、手数に加え、戦闘数、経路変更、ビルド完成・対象球使用を出力します。
休憩所の訪問・強化は生ログの `rest_site` / `REST_SITE` 表記にも対応して再集計します。
途中終了した試行は残し、完了した収集だけを比較してください。

未使用seedの確認では、`--seed` を10回指定して、5型共通の10個を事前固定します。
重複・範囲外・10個以外は拒否します。`--baseline` は同seed比較用なので併用しません。
`--policy-source` で前回の `policy_snapshot/tools/game_mcp` を指定すると、
判断コード・回復参考値をそのまま固定して収集できます。未使用確認は収集前に記録します。

```bat
tools\game_mcp\.venv\Scripts\python.exe tools\game_mcp\analyze_holdout_campaign.py logs\balance\policy_holdout --reference logs\balance\policy_reference --seed-audit logs\balance\seed_audit.json --include-active
```

この検証器は、事前のseed監査、既存seedとの非重複、コード・実行ファイル・初期セーブ・
設定の一致を検査し、成績、戦闘数、予測誤差、敗北の経緯を保存します。
未使用結果で基準を再調整せず、既存seedと異なる条件での記述的な検証として扱います。
同seedの修正前後比較や、単独の変更による因果効果の検証とは区別してください。

### 自動操作の評価・実行・生存判断（2026年11月21日）

自動収集の `recommended_action` は `build_shot_choices.recommended` の球を
選び、選択後に最新状態を再取得してから標的・経路・威力を実行します。
推奨威力にも通常どおり人間的な誤差を加えます。
`fire_shot` を直接呼ぶ手動指定は、選択中の球と明示した条件を維持します。

フェーズ制の敵は照準時に行動表示がWaitになるため、射撃評価では
公開された攻撃タイマーとCharge状態からショット後の行動を見積もります。
ゲーム状態は進めません。ショットによる撃破・状態変化・衝突の結果には
幾何推定の誤差が残り、確定シミュレーションとは区別します。

回復の生存余裕は `recovery_risk_reference.json` の過去50ランの集計、
次の休憩・ボス準備地点までの各ノードの進行度・戦闘種別から見積もります。
各戦闘の平均損失に、区間内で最大の90パーセンタイル上振れと最大HPの12%の余裕を足し、
必要HPは最大HPの90%までに制限します。個別seed/buildの結果は参照しません。
この参考集計と同じseedで検証する場合、学習外の汎化性能の検証にはなりません。
休憩の理由・回復量・生存余裕は `rest_decision_history` に保存します。

経路の `health_projection` は6ノード先までHPを順番に更新します。
回復は休憩1回につき1行動とし、回復前の危険を後の回復で相殺しません。
休憩には `hp_after_action` と `post_action_reserve_shortfall` を記録します。
未来の球・レリックの入荷内容は既知として扱いません。

射撃評価と実行は球半径ぶん手前の壁反射点を共有します。
落下撃破は捕捉円と到達距離を調べ、撃破済みの残骸も物理障害物に含めます。
`expected_defeated_target_ids` と `speculative_defeated_target_ids` は確度を分けた推定です。
残骸に遮られた経路は `retained_body_blocker` を記録し、奥の敵の確定撃破を加点しません。
動く複数球の完全な物理シミュレーションではないため、実結果との照合は継続します。

レリック効果は `relic_rules.Relic` の名前付き定義で判定します。
値はゲームの `GameTypes.h` と同じ0始まりで、対応をテストします。
例えばBankShotは2、EmergencyRepairKitは3で、回復キットに攻撃倍化を与えません。

候補の絞り込み後、`coupled_chain` が移動中の複数球・残骸・壁・ポケットの
接触順を最大24接触・512反復、最大1tick刻みで近似します。`complete` はこの計算が停止まで
到達した意味で、実ゲームの全能力・CCDとの完全一致や撃破保証ではありません。
累積移動距離と最終位置の移動量を分け、重量資源には前者を使います。
追加の連鎖撃破は数値停止まで完了時0.8、打ち切り時0.35の採点重みで利益へ反映します。
`expected_incoming_damage` は連鎖の割引利益を含む見積もり、
`conservative_incoming_damage` は追加連鎖による攻撃阻止を当てにしない見積もりです。
後者を致死・最大損失の減点へ使い、確実な攻撃阻止とは分離します。
`predicted_kill_count` は確度の高い部分集合の件数で、採点用の割引連鎖利益は
`metrics.kills` に含みます。前者だけで連鎖への採点が低いとは判定しません。
照準と威力が同時にぶれる端点を含む最大9条件を名目60%・ストレス40%で採点します。
この重みは校正済みの確率ではありません。予測の保守化はMAEを増やす場合があるので、
過小・過大誤差、0予測の実被弾、実被害、手数を併記します。

ポケットに入った敵は生存・残骸とも除去し、衝突で倒れただけの残骸と区別します。
残骸に遮られた通常候補も、実際の発射位置から連鎖予測を行います。
奥の標的へ接触したと仮定したダメージを見込まず、残骸で曲がった先の落下も評価します。
落下あり/なしのシールド吸収を別々に求めてから集計し、落下後に得たシールドを
過去の落下へ使いません。シールド生成は接触時に双方が生存する敵同士のみです。
HP被害・落下被害・残シールドは同じストレス条件から算出します。
`enemy:N` は一覧の番号で、除去後に再利用され得ます。同じ番号が後の攻撃計画に
出現するだけでは、同じ個体の撃破失敗とは判定しません。

接触候補と壁の静的形状は評価中に再利用します。同じ状態で同じ性能の提示球も
評価を再利用しますが、実行対象のoffer_indexとinstance_idは個別に付け直します。
状態や性能の異なる評価をまたいだキャッシュは行いません。

同seedの修正前後と危険通過・対象個体の誤りは次で集計できます。

```powershell
tools\game_mcp\.venv\Scripts\python.exe tools\game_mcp\analyze_survival_campaign.py logs\balance\policy_after --baseline logs\balance\policy_before --include-active
```

実行中のコードを変えずに、評価と実行の一致、攻撃予測、敗因を点検できます。

```bat
tools\game_mcp\.venv\Scripts\python.exe tools\game_mcp\analyze_policy_behavior.py logs\balance\policy_after --baseline logs\balance\policy_before --include-active
```

`behavior_analysis.json` に結果を保存します。未終了の最後の敵ターンは
被ダメージ比較から除外します。終了後は `--include-active` を外して再集計します。

### 人間的なショット誤差

MCPが計算した理想照準に対し、`player_profiles.json`の
`human_error` を使って毎ショットに少量の誤差を加えます。

- `aim_radius_ratio`: 敵ボール半径に対する左右の照準誤差上限
- `power_ratio`: 自動計算またはmanual指定したパワーに対する誤差上限

誤差は0付近が出やすい三角分布で、設定した±上限内に収まります。
既定値の照準誤差は全レベルで半径の±2%、パワー誤差は
初心者±10%、中級者±5%、上級者±2%です。実際に適用された
照準点、パワー、誤差量は `fire_shot` 応答の
`shot_plan.human_error` に含まれます。

## 固定難度と進行度スケーリング

プレイ結果に応じて敵を簡易化する動的バランス調整は廃止しました。
`get_game_state.dynamic_balance`は旧セーブ／旧ログとの互換性のためだけに
残り、常に無効です。実行中に難度を変更するMCP操作も公開しません。

固定難度の中で、進行度10から敵HPを+1、以後5進行度ごとに
+1して最大+4、進行度20から敵攻撃力を+1、以後5進行度ごとに
+1して最大+8とする後半スケーリングがあります。これはプレイ成績では
変化せず、全プレイヤーに同じ条件で後半ビルドへ追従する固定曲線です。
`get_game_state.progression_scaling`で現在の補正値を確認できます。

## ステージ配置のバランス調整

`set_next_stage_layout`で、次の戦闘に限り敵の種類・数・配置を
上書きできます。現在の戦闘は途中で変更されません。

1. `get_game_state`の`stage_layout_control.allowed_enemy_ids`で
   使用可能な敵IDを確認します。
2. `enemies`へ`enemy_id`、`x`、`z`を持つ配置を1～12体指定します。
3. 通常どおり次の戦闘へ進むと、予約した構成が一度だけ使用されます。

盤面外、プレイヤー初期位置との重なり、敵同士の重なり、不明な敵IDは
ゲーム側で拒否されます。予約内容は
`stage_layout_control.queued_override`、適用中の内容は
`stage_layout_control.current_override`で確認できます。
予約を取り消す場合は`clear_next_stage_layout`を使用します。

## ショットの照準

`fire_shot` は任意の方向ではなく、必ず生存中の敵個体に付与された
`target_id`を受け取ります。`enemy_id`は敵の種類IDなので、
同じ種類の敵が複数いる場合は重複します。照準には必ず
`get_game_state`の`enemies[].target_id`を使用します。
旧接続のツール定義が`target_enemy_id`を要求する場合は、
その引数へ`enemy_id`ではなく同じ`target_id`の値を渡します。
サーバー側でプレイヤーと対象の
現在位置から方向を計算するため、何もない方向へのショットはできません。
旧ゲーム実行ファイルが`target_id`をまだ公開していない場合も、
MCPサーバーが敵の列挙順から同じ形式のIDを補完します。

パワーは`power_mode=auto`が既定です。現在のボールの摩擦、質量、貫通回数・減速、
敵配置、レリックを使って、レベル別の範囲内で複数パワーを比較します。
通常プレイでは`power`を省略します。ボール情報がない旧状態のみ距離方式へ戻ります。
固定パワーを検証するときだけ`power_mode=manual`と`power=1～8`を
同時に指定します。実際の選択理由と補正値は応答およびログの
`shot_plan.power_policy`で確認できます。

- `shot_type=auto`: 既定値。直射・連鎖接触・1回反射を評価して選びます。
- `shot_type=direct`: 直射に限定し、中心と特性に合った接触点を比較します。
- `shot_type=bank`: 壁で1回反射して対象を狙います。
- `wall_index=-1`: `table.walls` から有効な反射経路をビルド別スコアで比較します。
- `wall_index=0`以上: `get_game_state` の `table.walls` にある特定の壁を使います。

初心者は直射のみ、中級者と上級者は1回反射を使用できます。
壁反射は壁の端やポケット開口部を避けて計算されます。

### ポケット狙い

`get_game_state.table.pockets`に6個のポケット位置、
`pocket_rules`に現在の処理とフィニッシュしきい値が公開されます。

- 自ボールが入ると最大HPの4%ダメージ（切り上げ、防御無視）を受け、中央付近へランダム復帰
- 敵が通常戦30%、中ボス戦20%、ボス戦10%以下で入るとフィニッシュ
- しきい値よりHPが多い敵はそのターンの攻撃を行わず復帰キューへ入る
- 復帰キューの敵は敵攻撃フェーズ終了時に1体ずつ固定返却エリアへ戻る

`get_game_state.shot_tactics`に、各敵のdamage/pocket比較、
推奨対象、推奨ポケット、判断理由が公開されます。
判定にはフィニッシュ可否、防げる敵攻撃力、押し出し角度、
ポケットまでの距離、自ボールの接触後軌道と落下ダメージを使います。

`fire_shot`は`shot_goal=auto`が既定値です。実行直前の状態と
ボール特性を使って接触点とパワー、成立するポケット経路を再評価し、damageまたはpocketを
自動選択します。通常ランではautoを使います。

`shot_goal=damage` はダメージ狙いに限定した接触点の比較、
`shot_goal=pocket` は敵を指定ポケットへ押すための接触点を計算します。
`pocket_index=-1`で戦術スコアが最も高いポケットを自動選択します。
ポケット狙いの経路は直射のみです。`shot_type=auto`でも候補に含まれます。

### ビルド別ショット評価（2026-09-03）

`build_shot_evaluator.py`が、ボール・標的・接触点・パワーを組として評価します。
`build_profiles.json`の各`shot_evaluation`が重みです。ボールの種類そのものへの
固定加点ではなく、配置から推定した利益と被害に重みを掛けます。

| ビルド   | 重視する評価
|----------|
| standard | 撃破、攻撃を防ぐ量、安定した接触、精密照準器が有効なパワー 
| heavy    | 質量・押し出し倍率から届く敵同士の衝突と、そのダメージ 
| pierce   | 前方の敵への追加命中数、貫通回数と速度維持率による到達性 
| bounce   | 壁反射による実ダメージ増加、正面ガード回避、残りの接触見込み 
| anchor   | 防御適用後の残る敵攻撃、ポケット制御、接触位置での停止と落下リスク 

操作の流れ：

1. `get_game_state.recommended_action`を確認する。選択中の球で到達可能な敵がいれば
   `fire_shot`、なければ到達可能な別球への`select_ball`を返す。
2. `select_ball`後は必ず`get_game_state`を再取得する。同じ球が選択済みなら再選択しない。
3. `shot_tactics.recommendations`の`reachable`と推奨する標的・goal・direct/bank・
   壁・ポケットを確認して撃つ。`recommended_target_id`は選択中の球で到達可能な敵だけを示す。
4. `fire_shot`が`ok=false, retryable=true`を返したら最新状態を取得して別候補へ進む。
   全球で到達可能なショットがない場合は`reason=no_reachable_shot`を返す。
5. `shot_plan.build_evaluation`の評価内訳・予測命中・停止位置を実測ログと比較する。

`fire_shot`は指定した敵・goal・direct/bankが不成立なら、同じ球の別の敵、
同じ敵の別goal、許可されたbank、残りの敵を順に調べます。現在の球に候補が
なければ`next_action`で別の提示球を案内します。選ばれた実際の条件は
`shot_plan.fallback.used`で確認できます。manualのpower値は探索中も固定します。

自動収集も持ち替え後に再取得し、同じ評価と自動パワーで発射します。
物理シミュレーション中に操作候補が一時的に減っても、照準待ちへ戻るまで状態を確認します。
`GAME_MCP_SHOT_DEBUG=1`でサーバーと自動収集の候補探索・持ち替え・再計算ログを出せます。
HP不足ならビルド特性の加点より致死的な被害を強く避けます。
衝突ダメージは敵HPで上限を設け、防御しても最低1ダメージのルールを反映します。

これは厳密な物理シミュレーションではありません。敵の押し出し連鎖は1衝突、
残りの自球接触は1回までを概算し、後者は動く敵に対する不確実性を割り引きます。
発射前の反射は1回、停止位置の概算は接触後1回の反射までです。
敵の質量等が旧ゲームから届かない場合だけ、ローカルenemy_data.jsonから補完します。
新しいゲーム本体は敵の質量・摩擦・反発係数と選択中のボールを直接公開します。

新しい`shot_type=auto`が接続側に見えない場合はMCP接続のツール情報を更新してください。

## ローカル検証

MCP InspectorでStreamable HTTPを選び、上記URLへ接続します。

```bat
npx @modelcontextprotocol/inspector@latest
```

付属のスモークテストでも初期化とツール一覧を確認できます。

```bat
tools\game_mcp\.venv\Scripts\python.exe tools\game_mcp\smoke_test.py
```

ゲーム状態まで確認する場合は、ゲーム起動中に次を実行します。

```bat
tools\game_mcp\.venv\Scripts\python.exe tools\game_mcp\smoke_test.py --read-game-state
```

## ChatGPTへ接続

ChatGPTからlocalhostへ直接接続することはできないため、OpenAIの
Secure MCP Tunnelを利用します。これは受信ポートを公開せず、
ローカルのMCPサーバーへOpenAI側から安全に接続するための仕組みです。

1. OpenAI PlatformのTunnel settingsでトンネルを作成します。
2. `tunnel-client` とruntime API keyを取得します。
3. コマンドプロンプトでキーとトンネルIDを、その実行中だけ設定します。

```bat
set CONTROL_PLANE_API_KEY=取得したruntime API key
set GAME_MCP_TUNNEL_ID=tunnel_xxxxxxxxx
tools\game_mcp\init_secure_tunnel.cmd
```

ゲームとMCPサーバーを起動した状態で、トンネルを起動します。

```bat
tools\game_mcp\start_secure_tunnel.cmd
```

起動スクリプトは `tools\tunnel-client\tunnel-client.exe` を優先し、
見つからない場合はPATH上の `tunnel-client.exe` を使用します。
`run` が設定と認証参照を検証し、失敗するとその終了コードで停止します。
既存profileの認証参照を利用できるため、キーだけを入れた外部ファイルがある場合は、
共通CLI引数で次のように指定できます。説明文付きの文書全体は指定しないでください。

```bat
tools\game_mcp\start_secure_tunnel.cmd --control-plane.api-key "file:C:\private\tunnel-runtime-key.txt"
```

診断用の `tunnel-client doctor --profile dx22-game --explain` は個別に実行できます。
OAuthなしのこのサーバーでは、ローカルMCPへの接続が成功していても、
OAuthメタデータの404が `oauth_metadata FAIL` として返る場合があります。
接続の成否は、起動後のhealthとcontrol-plane poll、およびAppからの実呼び出しで確認してください。

ChatGPTのDeveloper modeを有効にし、Settings → Pluginsの追加画面で
ConnectionにTunnelを選択して、作成したトンネルを接続してください。
トンネル権限とChatGPT Developer modeの権限は別に必要です。

runtime API keyやトンネルIDはリポジトリへ保存しないでください。

## 公開ツール

- `get_game_state`
- `set_player_level`
- `set_build_profile`
- `run_build_comparison`
- `get_build_comparison_status`
- `get_build_comparison_result`
- `set_next_stage_layout`
- `clear_next_stage_layout`
- `start_new_run`
- `choose_destination`
- `select_ball`
- `fire_shot`
- `heal`
- `upgrade_ball`
- `remove_ball`
- `buy_relic`
- `choose_relic`
- `continue_to_battle`
- `choose_reward`
- `continue_after_reward`

ボール操作の条件は`get_game_state`で確認できます。

`run_build_comparison`は既存の`collect_fixed_balance_runs.py`を
バックグラウンドプロセスで起動し、開始要求へすぐ応答します。長時間の収集中は
`get_build_comparison_status`で進捗を確認し、完了後は
`get_build_comparison_result`でbuild別集計、seed別比較、除外一覧と保存パスを
取得します。同時に開始できる比較ジョブは1件です。

- `choose_destination`: `wanted_rewards`に`money`、`new_ball`、`ball_upgrade`、`hp_recovery`、`relic`を欲しい順で指定。省略時は既定順を使用し、一部だけ指定した場合は不足項目を自動補完。希望に合う`route_options`がなければ次順位へ自動フォールバック。マップがある場合は`route_index`で経路を明示するとその選択を実行（HP・報酬方針で変更しない）。省略時のみ上記の自動選択を使用
- `get_game_state.run_progress`: `phase`、`area_progress`、15エリアの`area_goal`、総戦闘数、中ボス戦績、最終ボス到達・撃破状態を公開
- 通常ルートの候補1枠は通常戦闘63.33%、中ボス12.67%、ショップ12%、休憩所12%（戦闘内の比率は5:1）。15エリア後は保証休憩を経て`final_boss`一択になり、撃破後は報酬選択を行わずResultへ移行
- MCP経路ポリシー: HP25以下で回復可能な休憩所があれば休憩へ補正。購入もボール削除もできないショップは、回復可能な休憩または戦闘へ補正し、理由を`route_policy`へ記録
- `heal`: 休憩所で最大HPの25%を回復（切り上げ、最大HP上限）。HPが減っていれば、訪れた各休憩所で回復可能
- `upgrade_ball`: 休憩所で`deck_balls[].can_upgrade`が`true`の任意のボールを1段階強化
- `remove_ball`: ショップで15 Moneyを支払い任意のボールを削除（デッキの最小数は5個）
- `buy_relic`: ショップ入店時に抽選された`relics[].shop_offered=true`の3候補から1つを購入。1回の入店で購入できるレリックは1つまで。購入直前のHPとデッキ平均attackを確認し、購入可能な候補内で低HP時は回復・防御系、攻撃不足時は攻撃系を優先
- `choose_relic`: 中ボス撃破後、`relics[].midboss_offered=true`の3候補から1つを無料獲得。この選択を終えてから通常の`choose_reward`を行う
- `choose_reward`の`new_ball`: 戦闘終了時に全カタログから重複を許して抽選された`clear_reward_ball_offers`の3枠だけが対象。`offer_index`で選択する（旧`catalog_index`は現在の3枠に含まれる場合のみ互換対応）

`relics[]`は`rarity`、`midboss_weight`、`shop_weight`、`price`を公開します。現在は全レリックが同価格・同ウェイトですが、後から抽選率とショップ価格を個別に調整できます。

`get_game_state.build_decision.relic_choices.recommended` は現在選択可能な候補に限ります。中ボス報酬では未所持の `midboss_offered=true`、ショップでは未所持で所持金内の `shop_offered=true` を対象にします。`offered_choices` は現在の候補、`global_evaluation` は未所持レリック全体のビルド評価です。

`player_profiles.json`の`relic_policy`で、低HP判定の
`low_hp_ratio`（既定0.5）、攻撃不足判定の
`minimum_average_attack`（既定2.0）、系統別の優先順位を調整できます。
`buy_relic`応答の`relic_policy`に、要求されたレリック、
実際に購入したレリック、判定値、補正理由が返ります。

`get_game_state` の`stage_choice`には、現在のHP比率、Money、
デッキ数、平均attack、強化可能ボール・購入可能レリックの有無、
各希望報酬に対応できる経路を公開します。
`route_index`を省略した`choose_destination`は受け取った希望順をそのまま固定せず、
`need_signals=true`の報酬を`hp_recovery` → `relic` → `ball_upgrade` →
`new_ball` → `money`の戦略順で先頭へ並べ直します。必要のない報酬は
要求時の相対順を維持します。実際に使用した順序は応答の
`effective_wanted_rewards`で確認できます。
`stage_choice_policy`の既定判定値はHP50%、Money 20未満、
デッキ8個未満、平均attack 2.0未満です。

`relic_effects`にはレリックの現在補正を公開します。
Impact Acceleratorは自ボール×敵ボールと敵ボール×敵ボールを対象とし、
敵に与えるダメージが衝突後に+1ずつ増加します。
`current_shot_player_enemy_collisions`と
`current_shot_enemy_enemy_collisions`でショット中の対象衝突数を確認できます。
Bank Shotはプレイヤーボールが壁で反射した後、そのショット中で最初に敵へ与える
直接衝突ダメージを2倍にします。`bank_shot_ready`で発動待ちか確認できます。
Emergency Repair Kitは1ショット中にプレイヤー×敵または敵×敵の接触が合計3回以上なら、
ショット終了時にHPを1回復します。合計は`current_shot_ball_collisions`で確認できます。
- `choose_reward`の`upgrade_ball`: `deck_balls[].can_upgrade`が`true`の任意のボールを強化
- `deck_rule`: 現在数、最小数、削除費用、現在削除可能かを公開

書き込みツールはゲーム側でもシーン、ID、HP、Money、方向、パワーを検証します。
任意ファイルの編集や任意コード実行は公開していません。


### 2026-11-27 収集クライアントの応答期限

現行の `collect_fixed_balance_runs.py` は、HTTP SSE readとMCP requestの応答期限を既定1800秒に設定します。`--mcp-response-timeout-seconds` で正の有限値へ変更できます。接続・書込・pool待機と終了時DELETEの各HTTP操作期限は30秒です。終了処理には複数の操作が加わり得るため、厳密な全体壁時計期限ではありません。

SDKの応答期限切れ（McpError 408）は操作が適用済みか不明なので、その場で収集を中断し、自動再送しません。ゲームや受理済みログは保ち、状態を確認してから明示的に再開してください。他の接続失敗の既存再試行規則は維持します。凍結済み比較コードと稼働中の旧clientへは遡って適用しません。

### 2026-09-03 ルートマップ

`get_game_state.run_map`はラン開始時に固定生成したマップです。`nodes`の`node_id`、`destination`、`next_node_ids`、`visited`、`active`、`reachable`で通った道と今後の経路を確認できます。`selectable=true`は今すぐ入れるノードだけです。操作には現在の`route_options`の`node_id`と照合した`route_index`を使用します。同じ通常戦闘でも接続先が違うため、別ノードへ置き換えません。

通常15エリア → ボス前休憩（自動入場）→ 最終ボス。4・8・12エリアの中央休憩所には直前のどのレーンからも進めます。MCPの明示経路はそのまま実行し、省略時の自動報酬選択は従来どおりです。戦闘の敵配置はノード入場時に従来のステージ選択処理で決まります。旧形式セーブは再開地点以降のマップを生成します。

保存の`run_map.version`が明示的に1の旧ランは、1～4球のデッキも補充せずそのまま読み込み・再保存できます。個体ID・性能・強化段階・乱数・生成済みマップと進行を維持し、獲得処理や携帯研磨台は発動しません。球の保存形式の版は現在版へ更新します。空デッキ、不正/重複ID、不正な次個体IDは拒否し、v2以降や生成版の欠落は従来の最低5球を要求します。イベントの売却・削除・鍛造に関する最低5球の制約は引き続き適用します。

### 2026-09-04 Armorボス戦の共通評価

Armorボス戦はC++自動操作と同じ `boss_shared_ccd_v1` を使います。通常戦・中ボス戦の幾何学的な評価は従来どおりです。

1. 停止・照準待ちに `get_game_state` の `boss_shot_choices`、または `evaluate_boss_shots()` を取得します。
2. `recommended` または `choices` から選びます。`offer_choices` は候補球ごとの最良案です。直接／固定ダメージ、Armor減少、Break開始、停止位置、採点内訳を比較できます。
3. 同じ応答の `candidate_id` と `state_key` を `fire_boss_shot` に渡します。球選択と発射が一度に実行され、照準誤差は加えません。

ボス候補の `target_id` は `boss_state.target_id` と同じ `enemy:N` 形式です。C++シミュレーションの内部IDは `simulation_target_id` に分離しました。位置取り候補は標的個体を持たないため `target_id=null`、`simulation_target_id=position` です。

盤面や候補球が変われば再取得してください。古いキーは拒否されます。中立球押しや位置取りも候補になるため、通常戦の「生存敵への接触経路が必須」という制約はArmorボス戦には適用しません。現在の1ショットは実物理と共通ですが、終了後の再配置・次ショット・敵ターン被害は完全な先読みではありません。

同じ状態の評価はキャッシュします。異なる性能の候補球ごとに最大128案を計算するため、Debug版では応答に時間がかかります。人間操作の毎フレームには評価しません。

専用の2ツールはMCPの `tools/list` に登録されています。クライアントが古いツール一覧を保持している場合は接続を更新してください。旧ツール一覧のクライアント向けに `fire_shot` も対応しています。ボスの `target_id` と `shot_type=auto` を指定すると、球の持ち替えも含む推奨候補の直射・壁反射をそのまま使います。旧スキーマで `auto` を指定できない場合は `shot_type` を省略してください。明示した条件に合う候補がない場合は例外ではなく `ok=false`、`reason=requested_boss_plan_unavailable`、`retryable`、`recommended_plan` を返します。推奨プランの `candidate_id` と `state_key` は専用ツールへ渡せます。

比較記録は `../runtime_tests/boss_ai/final_verification.json`、再現用は `../compare_boss_builds.py` です。固定配置・レリックなしの比較であり、通しランの勝率を示すものではありません。

### 2026-09-04 ステージエディターとAI配置提案

タイトルのデバッグモード → 「ステージエディター」で、敵の種類を選び、盤面へのクリックで追加・ドラッグで移動できます。複製・削除・元に戻す・やり直し・グリッド吸着・試遊に対応します。通常難易度は現在の抽選範囲である1～3です。

MCPサーバーとゲームを起動し直し、再接続すると以下のツールが公開されます。

1. `open_stage_editor()`：タイトル画面から編集画面を開く。
2. `get_stage_editor()`：draft、revision、敵カタログ、盤面・ポケット寸法、配置評価を取得する。
3. `validate_stage_layout(layout)`：候補をゲーム側の共通検証に通す。
4. `propose_stage_layout(layout, expected_revision)`：最新revisionを指定し、黄色い輪で案を表示する。

layoutは `{ "id":"custom_1", "stage_type":"normal", "difficulty":1, "par":4, "enemies":[{"enemy_id":"enemy_normal", "x":-30, "z":12}, {"enemy_id":"enemy_normal", "x":30, "z":12}] }` の形式です。敵は1～32体、ボス種別にはArmor球がちょうど1体必要です。盤面外・壁への接触・自球開始位置や敵同士の重なり・ポケットへの近接を拒否します。通常ランの途中でエディターを開くことはできません。

AI案は「AI案を採用」で下書きに取り込み、「この配置で試遊」または保存を選びます。提案だけでは下書きとファイルは変化しません。人が編集した後の古い提案は採用できないため、最新revisionで提案し直してください。`nearby_collision_pairs`（敵表面間が8単位以内）と`pierce_aligned_pairs`（開始位置から同方向に並ぶ敵ペア）は幾何的な目安で、勝率や実際の衝突を保証する評価ではありません。アンカーを含むビルドの有効性はデバッグデッキを使って試遊します。

保存先は `assets/data/stage_01.json`。同名なら上書き、別名なら追加し、直前のファイルを `.editor.bak` に残します。外部で元ファイルが変わった場合は保存を拒否します。エディター保存したステージには `preserveLayout:true` を付け、敵が4体以上でも自動整列しません。通常ランでは既存の難易度補正が引き続き適用され、試遊ではデバッグ条件を使用します。デバッグ専用のHP・個別性能・デッキはステージJSONには保存されません。

既存の `set_next_stage_layout` は次の1戦を予約する別機能です。ファイル保存やエディター案の採用は行いません。

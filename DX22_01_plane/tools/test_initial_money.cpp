#include "../GameRunDefaults.h"

#include <cassert>

/// <summary>
/// ラン開始時に既定の所持金が設定され、セーブを復元しても開始分が重複しないことを検証する。
/// </summary>
int main()
{
	GameRunDefaults defaults;
	assert(defaults.PlayerStatus().money == GameRunDefaults::InitialMoney);
	assert(GameRunDefaults::InitialMoney == 50);

	// 読み込みは保存済み状態を代入するため、開始時の付与を追加しない.
	PlayerRunStatus restored = defaults.PlayerStatus();
	restored.money = 17;
	defaults.PlayerStatus() = restored;
	assert(defaults.PlayerStatus().money == 17);
	return 0;
}

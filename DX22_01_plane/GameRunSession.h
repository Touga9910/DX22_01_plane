#pragma once

#include "RunResultSnapshot.h"

// 一回のランの生存期間の状態と、不変の完了結果を所有する。
// 遷移の時期は Game が決める。このクラスは関連する状態変更の整合性を保ち、
// RunResultSnapshot を Game.h から切り離す。
class GameRunSession final
{
public:
	bool IsActive() const;
	void Begin();
	void Activate();
	void Deactivate();
	void Complete(RunResultSnapshot result);
	const RunResultSnapshot& LastResult() const;

private:
	bool m_Active = false;
	RunResultSnapshot m_LastResult{};
};

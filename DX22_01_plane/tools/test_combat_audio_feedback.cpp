#include "../AudioFeedback.h"
#include "../GameEvent.h"
#include "../GameMcpAudioDiagnostics.h"
#include "../PlayerBallData.h"

#include <cassert>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <vector>
#include <objbase.h>

#pragma comment(lib, "ole32.lib")

namespace
{
	struct ScopedCom final
	{
		HRESULT result = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
		~ScopedCom() { if (SUCCEEDED(result)) CoUninitialize(); }
	};
	/// <summary>
	/// 符号なし16ビット整数をリトルエンディアンで書き込む。
	/// </summary>
	void WriteU16(std::ofstream& stream, std::uint16_t value)
	{
		const char bytes[2] = {
			static_cast<char>(value & 0xff),
			static_cast<char>((value >> 8) & 0xff),
		};
		stream.write(bytes, 2);
	}

	/// <summary>
	/// 符号なし32ビット整数をリトルエンディアンで書き込む。
	/// </summary>
	void WriteU32(std::ofstream& stream, std::uint32_t value)
	{
		const char bytes[4] = {
			static_cast<char>(value & 0xff),
			static_cast<char>((value >> 8) & 0xff),
			static_cast<char>((value >> 16) & 0xff),
			static_cast<char>((value >> 24) & 0xff),
		};
		stream.write(bytes, 4);
	}

	/// <summary>
	/// 音声処理のテスト用に、短い無音のWAVファイルを作成する。
	/// </summary>
	void WriteTestWav(const std::filesystem::path& path)
	{
		constexpr std::uint32_t SampleRate = 48000;
		constexpr std::uint16_t Channels = 1;
		constexpr std::uint16_t Bits = 16;
		const std::vector<std::int16_t> samples(SampleRate / 2, 0);
		const std::uint32_t dataBytes = static_cast<std::uint32_t>(
			samples.size() * sizeof(std::int16_t));
		std::ofstream stream(path, std::ios::binary | std::ios::trunc);
		stream.write("RIFF", 4);
		WriteU32(stream, 36 + dataBytes);
		stream.write("WAVEfmt ", 8);
		WriteU32(stream, 16);
		WriteU16(stream, 1);
		WriteU16(stream, Channels);
		WriteU32(stream, SampleRate);
		WriteU32(stream, SampleRate * Channels * Bits / 8);
		WriteU16(stream, Channels * Bits / 8);
		WriteU16(stream, Bits);
		stream.write("data", 4);
		WriteU32(stream, dataBytes);
		stream.write(
			reinterpret_cast<const char*>(samples.data()),
			dataBytes);
		assert(stream.good());
	}
}

/// <summary>
/// テスト音源を使い、戦闘効果音のカテゴリ別設定と再生制約を検証する。
/// </summary>
int main()
{
	// Match the normal application's sound initialization before XAudio2.
	ScopedCom com;
	assert(SUCCEEDED(com.result));
	int voiceTotal = 0;
	for (std::size_t index = 0;
		index < static_cast<std::size_t>(CombatSeCategory::Count);
		++index)
	{
		const CombatSeCategory category =
			static_cast<CombatSeCategory>(index);
		assert(CombatAudioRules::Get(category).maximumVoices > 0);
		assert(CombatAudioRules::Get(category).maximumVoices <=
			CombatAudioRules::MaximumVoices);
		voiceTotal += CombatAudioRules::Get(category).maximumVoices;
		for (const auto strength : {
			CollisionPresentationRules::Strength::Weak,
			CollisionPresentationRules::Strength::Medium,
			CollisionPresentationRules::Strength::Strong })
		{
			const float volume = CombatAudioRules::Volume(
				category, strength, 8.0f, 10);
			const float pitch = CombatAudioRules::Pitch(
				category, strength, 10);
			assert(std::isfinite(volume));
			assert(volume >= CombatAudioRules::Get(category).minimumVolume);
			assert(volume <= CombatAudioRules::Get(category).maximumVolume);
			assert(pitch >= CombatAudioRules::MinimumPitch);
			assert(pitch <= CombatAudioRules::MaximumPitch);
		}
	}
	// Category budgets share a global pool. Adding a category does not raise
	// the global simultaneous-voice limit.
	assert(voiceTotal >= CombatAudioRules::MaximumVoices);
	for (const auto category : {CombatSeCategory::DirectImpact, CombatSeCategory::EnemyImpact})
	{
		const float weakPitch = CombatAudioRules::Pitch(category, CollisionPresentationRules::Strength::Weak);
		const float strongPitch = CombatAudioRules::Pitch(category, CollisionPresentationRules::Strength::Strong);
		// Impact strength should change loudness while retaining the recorded material.
		assert(std::abs(weakPitch - strongPitch) <= 0.02001f);
		assert(CombatAudioRules::Volume(category, CollisionPresentationRules::Strength::Weak, 1.0f) <
			CombatAudioRules::Volume(category, CollisionPresentationRules::Strength::Medium, 4.0f));
		assert(CombatAudioRules::Volume(category, CollisionPresentationRules::Strength::Medium, 4.0f) <
			CombatAudioRules::Volume(category, CollisionPresentationRules::Strength::Strong, 7.0f));
	}
	assert(CombatAudioRules::SanitizeSpeed(
		std::numeric_limits<float>::quiet_NaN()) == 0.0f);
	assert(CombatAudioRules::SanitizeSpeed(-5.0f) == 0.0f);
	assert(CombatAudioRules::SanitizeSpeed(999.0f) ==
		CollisionPresentationRules::MaximumPresentationSpeed);
	assert(ShotPowerRules::Minimum == 1.0f && ShotPowerRules::Maximum == 8.0f);
	assert(CombatAudioRules::ShotStrengthRatio(ShotPowerRules::Minimum) == 0.0f);
	assert(CombatAudioRules::ShotStrengthRatio(ShotPowerRules::Maximum) == 1.0f);
	assert(CombatAudioRules::ShotStrength(1.0f) == CollisionPresentationRules::Strength::Weak);
	assert(CombatAudioRules::ShotStrength(3.2f) == CollisionPresentationRules::Strength::Medium);
	assert(CombatAudioRules::ShotStrength(8.0f) == CollisionPresentationRules::Strength::Strong);
	const auto shotVolume = [](float speed)
	{
		return CombatAudioRules::Volume(CombatSeCategory::CueShot,
			CombatAudioRules::ShotStrength(speed), speed);
	};
	assert(shotVolume(1.0f) < shotVolume(3.2f));
	assert(shotVolume(3.2f) < shotVolume(8.0f));
	assert(CombatAudioRules::Priority(
		CombatSeCategory::ChainMilestone,
		CollisionPresentationRules::Strength::Medium) >
		CombatAudioRules::Priority(
			CombatSeCategory::EnemyImpact,
			CollisionPresentationRules::Strength::Strong));

	// An actual launch requests a strike; legacy reset-only and invalid facts do not.
	AudioFeedback launchAudio;
	launchAudio.Update(.01, .8f);
	for (const float speed : {1.0f, 3.2f, 8.0f})
		launchAudio.OnShotFired({"fixture", 0}, speed);
	assert(launchAudio.Diagnostics().categoryRequests[
		CombatAudioRules::Index(CombatSeCategory::CueShot)] == 3);
	launchAudio.OnShotFired({"fixture", 0});
	launchAudio.OnShotFired({"fixture", 0}, -1.0f);
	launchAudio.OnShotFired({"fixture", 0}, std::numeric_limits<float>::quiet_NaN());
	assert(launchAudio.Diagnostics().requests == 3);

	// New pocket defeat and ordinary defeat share a key in either delivery order.
	AudioFeedback pocketAudio;
	pocketAudio.Update(.01, .8f);
	PocketFeedbackEvent pocket{};
	pocket.finisher = true;
	pocket.targetKey = 123;
	pocketAudio.OnPocketFeedback(pocket);
	EnemyDamageEvent pocketDefeat{};
	pocketDefeat.defeated = true;
	pocketDefeat.targetKey = pocket.targetKey;
	pocketAudio.OnEnemyDamage(pocketDefeat);
	pocketAudio.OnPocketFeedback(pocket);
	assert(pocketAudio.Diagnostics().requests == 1);
	pocketDefeat.targetKey = 124;
	pocketAudio.OnEnemyDamage(pocketDefeat);
	pocket.targetKey = 124;
	pocketAudio.OnPocketFeedback(pocket);
	assert(pocketAudio.Diagnostics().requests == 2);
	assert(pocketAudio.Diagnostics().duplicateDefeatsSuppressed == 3);
	pocketAudio.OnShotFired({"fixture", 0});
	pocket.targetKey = 123;
	pocketAudio.OnPocketFeedback(pocket);
	assert(pocketAudio.Diagnostics().requests == 3);
	// Scratch and HP-zero Control each get one physical fall per shot. Neither
	// re-submits the independent damage/block audio request.
	pocket.playerPocket = true;
	pocket.finisher = false;
	pocket.targetKey = 0;
	pocket.damage = 2;
	pocketAudio.OnPocketFeedback(pocket);
	pocket.damage = 0;
	pocketAudio.OnPocketFeedback(pocket);
	assert(pocketAudio.Diagnostics().requests == 4);
	pocketAudio.OnShotFired({"fixture", 0});
	pocketAudio.OnPocketFeedback(pocket);
	assert(pocketAudio.Diagnostics().requests == 5);
	assert(pocketAudio.Diagnostics().categoryRequests[
		CombatAudioRules::Index(CombatSeCategory::PlayerHurt)] == 0);
	assert(pocketAudio.Diagnostics().categoryRequests[
		CombatAudioRules::Index(CombatSeCategory::ShieldBlock)] == 0);
	pocketAudio.OnPlayerImpact(1, 0);
	pocketAudio.OnPlayerImpact(0, 1);
	assert(pocketAudio.Diagnostics().requests == 7);
	// An accepted boss pocket can change armor while HP damage is zero.
	pocket.playerPocket = false;
	pocket.targetKey = 125;
	pocketAudio.OnPocketFeedback(pocket);
	assert(pocketAudio.Diagnostics().requests == 8);
	AudioFeedback muted;
	muted.Update(.01, 0.0f);
	muted.OnShotFired({"fixture", 0}, 8.0f);
	muted.OnPocketFeedback(pocket);
	assert(muted.Diagnostics().mutedSkipped == 2 && muted.Diagnostics().played == 0);

	AudioFeedback audio;
	audio.Update(1.0 / 60.0, 0.8f);
	audio.OnShotFired(ShotFiredEvent{
		"player_heavy", static_cast<int>(BallCategory::Heavy) });
	CollisionImpactEvent enemyImpact{};
	enemyImpact.collisionKind = CombatCollisionKind::EnemyEnemy;
	enemyImpact.relativeApproachSpeed = 6.5f;
	enemyImpact.shotBallCategory = static_cast<int>(BallCategory::Heavy);
	for (int collision = 0; collision < 11; ++collision)
	{
		audio.OnCollisionImpact(enemyImpact, collision + 1);
	}

	CollisionImpactEvent directImpact{};
	directImpact.collisionKind = CombatCollisionKind::PlayerEnemy;
	directImpact.relativeApproachSpeed = 4.0f;
	audio.OnCollisionImpact(directImpact, 11);

	for (std::uintptr_t target = 1; target <= 3; ++target)
	{
		EnemyDamageEvent defeat{};
		defeat.defeated = true;
		defeat.targetKey = target;
		audio.OnEnemyDamage(defeat);
	}
	EnemyDamageEvent duplicateDefeat{};
	duplicateDefeat.defeated = true;
	duplicateDefeat.targetKey = 2;
	audio.OnEnemyDamage(duplicateDefeat);

	WallImpactEvent wall{};
	wall.relativeApproachSpeed = 3.0f;
	audio.OnWallImpact(wall);

	const AudioFeedbackDiagnostics& diagnostics = audio.Diagnostics();
	assert(diagnostics.categoryRequests[CombatAudioRules::Index(
		CombatSeCategory::EnemyImpact)] == 11);
	assert(diagnostics.categoryRequests[CombatAudioRules::Index(
		CombatSeCategory::ChainMilestone)] == 3);
	assert(diagnostics.categoryRequests[CombatAudioRules::Index(
		CombatSeCategory::DirectImpact)] == 1);
	assert(diagnostics.categoryRequests[CombatAudioRules::Index(
		CombatSeCategory::EnemyDefeat)] == 3);
	assert(diagnostics.categoryRequests[CombatAudioRules::Index(
		CombatSeCategory::WallImpact)] == 1);
	assert(diagnostics.duplicateDefeatsSuppressed == 1);
	assert(diagnostics.requests == 19);
	assert(diagnostics.played == 0);
	assert(diagnostics.deviceUnavailableSkipped == diagnostics.requests);

	AudioFeedback chain15;
	chain15.Update(1.0 / 60.0, 0.8f);
	chain15.OnShotFired(ShotFiredEvent{
		"player_heavy", static_cast<int>(BallCategory::Heavy) });
	for (int collision = 0; collision < 15; ++collision)
	{
		chain15.OnCollisionImpact(enemyImpact, collision + 1);
	}
	assert(chain15.Diagnostics().categoryRequests[CombatAudioRules::Index(
		CombatSeCategory::ChainMilestone)] == 4);
	for (const std::uint64_t requests :
		chain15.Diagnostics().chainStageRequests)
	{
		assert(requests == 1);
	}
	assert(chain15.Diagnostics().duplicateMilestonesSuppressed == 0);

	// Every axis uses the same accepted enemy-enemy collision milestones.
	for (const BallCategory ball : { BallCategory::Standard, BallCategory::Pierce,
		BallCategory::Bounce, BallCategory::Anchor })
	{
		AudioFeedback axisChain;
		axisChain.Update(.01, .8f);
		axisChain.OnShotFired(ShotFiredEvent{ "fixture", static_cast<int>(ball) });
		auto impact = enemyImpact;
		impact.shotBallCategory = static_cast<int>(ball);
		for (int count = 1; count <= 15; ++count)
		{
			impact.episodeId = count;
			axisChain.OnCollisionImpact(impact, count);
		}
		const auto requests = axisChain.Diagnostics().requests;
		axisChain.OnCollisionImpact(impact, 15);
		assert(axisChain.Diagnostics().requests == requests);
		assert(axisChain.Diagnostics().duplicateCollisionEpisodesSuppressed == 1);
		for (const auto stageRequests : axisChain.Diagnostics().chainStageRequests)
			assert(stageRequests == 1);
		axisChain.OnShotFired({ "fixture", static_cast<int>(ball) });
		impact.episodeId = 1;
		axisChain.OnCollisionImpact(impact, 3);
		assert(axisChain.Diagnostics().chainStageRequests[0] == 2);
	}

	constexpr std::array<CombatSeCategory, 4> finisherCategories = {{
		CombatSeCategory::HeavyFinisher, CombatSeCategory::PierceFinisher,
		CombatSeCategory::ReflectionFinisher, CombatSeCategory::AnchorFinisher,
	}};
	constexpr std::array<AxisAbilityAction, 4> finisherActions = {{
		AxisAbilityAction::HeavyFinisherImpact, AxisAbilityAction::PierceMinionLaunched,
		AxisAbilityAction::ReflectionPinballActivated, AxisAbilityAction::AnchorFinisherArea,
	}};
	AudioFeedback axisAudio;
	axisAudio.Update(.01, .8f);
	AxisAbilityResolvedEvent ability{};
	ability.enhanced = true;
	ability.action = AxisAbilityAction::HeavyFinisherImpact;
	ability.consumed = 3;
	axisAudio.OnAxisAbilityResolved(ability);
	assert(axisAudio.Diagnostics().requests == 0); // enhanced alone is not a finisher.
	ability.finisher = true;
	for (std::size_t axis = 0; axis < finisherCategories.size(); ++axis)
	{
		ability.axis = static_cast<AxisResourceKind>(axis);
		ability.action = finisherActions[axis];
		for (int minion = 0; minion < 5; ++minion)
			axisAudio.OnAxisAbilityResolved(ability);
		assert(axisAudio.Diagnostics().categoryRequests[
			CombatAudioRules::Index(finisherCategories[axis])] == 1);
	}
	assert(axisAudio.Diagnostics().duplicateAxisFinishersSuppressed == 16);
	ability.axis = AxisResourceKind::Count;
	axisAudio.OnAxisAbilityResolved(ability);
	assert(axisAudio.Diagnostics().requests == 4);
	ability.axis = AxisResourceKind::Anchor;
	ability.action = AxisAbilityAction::AnchorRecovered;
	axisAudio.OnAxisAbilityResolved(ability);
	assert(axisAudio.Diagnostics().requests == 4);
	ability.action = AxisAbilityAction::AnchorFinisherArea;
	ability.consumed = 0;
	axisAudio.OnAxisAbilityResolved(ability);
	assert(axisAudio.Diagnostics().requests == 4); // Empty activation has no decision sound.
	ability.consumed = 3;
	axisAudio.OnShotFired({ "fixture", 0 });
	for (std::size_t axis = 0; axis < finisherCategories.size(); ++axis)
	{
		ability.axis = static_cast<AxisResourceKind>(axis);
		ability.action = finisherActions[axis];
		axisAudio.OnAxisAbilityResolved(ability);
		assert(axisAudio.Diagnostics().categoryRequests[
			CombatAudioRules::Index(finisherCategories[axis])] == 2);
	}

	const std::filesystem::path originalWorkingDirectory =
		std::filesystem::current_path();
	const std::filesystem::path fixture =
		std::filesystem::temp_directory_path() /
		"caromino_combat_audio_fixture";
	const std::filesystem::path combatAssets =
		fixture / "assets" / "audio" / "combat";
	std::filesystem::create_directories(combatAssets);
	for (const char* filename : {
		"direct_impact.wav", "enemy_impact.wav", "enemy_defeat.wav",
		"chain_milestone.wav", "wall_impact.wav",
		"player_hurt.wav", "shield_block.wav", "axis_heavy_finisher.wav",
		"axis_pierce_finisher.wav", "axis_reflection_finisher.wav", "axis_anchor_finisher.wav",
		"cue_shot.wav", "pocket_drop.wav" })
	{
		WriteTestWav(combatAssets / filename);
	}
	std::filesystem::current_path(fixture);
	{
		AudioFeedback wavBackend;
		const bool deviceReady = wavBackend.Initialize(false);
		for (std::size_t index = 0;
			index < static_cast<std::size_t>(CombatSeCategory::Count);
			++index)
		{
			assert(wavBackend.HasLoadedAsset(
				static_cast<CombatSeCategory>(index)));
		}
		wavBackend.Update(1.0 / 60.0, 0.8f);
		wavBackend.OnCollisionImpact(directImpact, 0);
		wavBackend.OnShotFired(ShotFiredEvent{
			"player_heavy", static_cast<int>(BallCategory::Heavy) });
		for (int collision = 0; collision < 3; ++collision)
		{
			wavBackend.OnCollisionImpact(enemyImpact, collision + 1);
		}
		const AudioFeedbackDiagnostics& wavDiagnostics =
			wavBackend.Diagnostics();
		assert(wavDiagnostics.requests == 5);
		assert(wavDiagnostics.loadedAssetFiles == 13);
		assert(wavDiagnostics.missingAssetFiles == 4);
		assert(wavDiagnostics.chainStageRequests[0] == 1);
		if (deviceReady)
		{
			assert(wavDiagnostics.deviceInitialized);
			assert(wavDiagnostics.chainStagePlayed[0] == 1);
			const auto playedBefore = wavDiagnostics.played;
			const auto cooldownBefore = wavDiagnostics.cooldownSkipped;
			wavBackend.OnCollisionImpact(directImpact, 0);
			assert(wavDiagnostics.played == playedBefore);
			assert(wavDiagnostics.cooldownSkipped == cooldownBefore + 1);
			wavBackend.Update(0.03, 0.8f);
			wavBackend.OnCollisionImpact(directImpact, 0);
			assert(wavDiagnostics.played == playedBefore + 1);
			assert(wavDiagnostics.activeVoices <= CombatAudioRules::MaximumVoices);
		}
		else
		{
			assert(wavDiagnostics.deviceUnavailableSkipped == 5);
		}
	}
	{
		AudioFeedback stress;
		const bool ready = stress.Initialize(false);
		stress.Update(.1, .8f);
		for (int i = 0; i < 4; ++i)
		{
			stress.Update(.1, .8f); stress.OnCollisionImpact(directImpact, 0);
		}
		for (int i = 0; i < 3; ++i)
		{
			stress.Update(.1, .8f); stress.OnCollisionImpact(enemyImpact, 1);
			EnemyDamageEvent defeat{}; defeat.defeated = true; defeat.targetKey = i + 1;
			stress.OnEnemyDamage(defeat);
		}
		for (int i = 0; i < 2; ++i)
		{
			stress.Update(.1, .8f); stress.OnWallImpact(wall);
			stress.OnPlayerImpact(1, 0); stress.OnPlayerImpact(0, 1);
		}
		if (ready)
		{
			assert(stress.Diagnostics().activeVoices == CombatAudioRules::MaximumVoices);
			stress.Update(.1, .8f); stress.OnCollisionImpact(directImpact, 0);
			assert(stress.Diagnostics().voiceLimitSkipped == 1);
			stress.OnShotFired({"fixture", 0}, 3.2f);
			PocketFeedbackEvent fall{};
			fall.playerPocket = true;
			stress.OnPocketFeedback(fall);
			assert(stress.Diagnostics().voiceLimitSkipped == 3);
			assert(stress.Diagnostics().activeVoices == CombatAudioRules::MaximumVoices);
		}
		ability.finisher = true;
		for (std::size_t axis = 0; axis < finisherCategories.size(); ++axis)
		{
			ability.axis = static_cast<AxisResourceKind>(axis);
			ability.action = finisherActions[axis];
			stress.OnAxisAbilityResolved(ability);
			if (ready) assert(stress.Diagnostics().categoryPlayed[
				CombatAudioRules::Index(finisherCategories[axis])] == 1);
		}
		if (ready) assert(stress.Diagnostics().voicePreemptions == 4);
		stress.OnShotFired({ "fixture", 0 });
		ability.axis = AxisResourceKind::Heavy;
		ability.action = AxisAbilityAction::HeavyFinisherImpact;
		stress.OnAxisAbilityResolved(ability);
		if (ready) assert(stress.Diagnostics().categoryPlayed[
			CombatAudioRules::Index(CombatSeCategory::HeavyFinisher)] == 2);
		assert(stress.Diagnostics().maximumActiveVoices <= CombatAudioRules::MaximumVoices);
		std::cout << "voice stress: device=" << ready << " max_active="
			<< stress.Diagnostics().maximumActiveVoices << " preemptions="
			<< stress.Diagnostics().voicePreemptions << '\n';
	}
	std::filesystem::current_path(originalWorkingDirectory);
	{
		// Normal production loading must work without generated test tones.
		AudioFeedback formal;
		const bool ready = formal.Initialize(false);
		formal.Update(.01, .8f);
		assert(!formal.Diagnostics().testToneMode);
		assert(formal.Diagnostics().missingAssetFiles == 0);
		assert(formal.Diagnostics().loadedAssetFiles == 17);
		assert(formal.HasLoadedAsset(CombatSeCategory::CueShot));
		assert(formal.HasLoadedAsset(CombatSeCategory::PocketDrop));
		formal.OnShotFired({"fixture", 0}, 3.2f);
		PocketFeedbackEvent fall{};
		fall.playerPocket = true;
		formal.OnPocketFeedback(fall);
		if (ready)
		{
			assert(formal.Diagnostics().categoryPlayed[CombatAudioRules::Index(CombatSeCategory::CueShot)] == 1);
			assert(formal.Diagnostics().categoryPlayed[CombatAudioRules::Index(CombatSeCategory::PocketDrop)] == 1);
		}
		for (std::size_t axis = 0; axis < finisherCategories.size(); ++axis)
		{
			assert(formal.HasLoadedAsset(finisherCategories[axis]));
			ability.axis = static_cast<AxisResourceKind>(axis);
			ability.action = finisherActions[axis];
			formal.OnAxisAbilityResolved(ability);
			if (ready) assert(formal.Diagnostics().categoryPlayed[
				CombatAudioRules::Index(finisherCategories[axis])] == 1);
		}
		// Exercise the same category serialization used by the production MCP
		// exporter, including actual cue/drop requests and backend play counts.
		const auto categories = GameMcpAudioDiagnostics::Categories(formal.Diagnostics());
		assert(categories.size() == static_cast<std::size_t>(CombatSeCategory::Count));
		assert(!categories.contains("unknown"));
		assert(categories.at("cue_shot").at("requests") == 1);
		assert(categories.at("pocket_drop").at("requests") == 1);
		if (ready)
		{
			assert(categories.at("cue_shot").at("played") == 1);
			assert(categories.at("pocket_drop").at("played") == 1);
		}
		std::uint64_t categoryRequests = 0, categoryPlayed = 0;
		for (const auto& category : categories.items())
		{
			categoryRequests += category.value().at("requests").get<std::uint64_t>();
			categoryPlayed += category.value().at("played").get<std::uint64_t>();
		}
		assert(categoryRequests == formal.Diagnostics().requests);
		assert(categoryPlayed == formal.Diagnostics().played);
		std::cout << "MCP categories: count=" << categories.size()
			<< " requests=" << categoryRequests << " played=" << categoryPlayed
			<< " cue=" << categories.at("cue_shot").at("played")
			<< " drop=" << categories.at("pocket_drop").at("played") << '\n';
		std::cout << "formal assets: device=" << ready << " loaded="
			<< formal.Diagnostics().loadedAssetFiles << " missing="
			<< formal.Diagnostics().missingAssetFiles << " played="
			<< formal.Diagnostics().played << '\n';
	}

	std::cout << "combat audio feedback tests passed\n";
	return 0;
}

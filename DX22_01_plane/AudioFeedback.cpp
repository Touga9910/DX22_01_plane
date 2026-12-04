#include "AudioFeedback.h"

#include "GameEvent.h"
#include "AxisFinisherPresentation.h"
#include "PlayerBallData.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <fstream>
#include <limits>

#pragma comment(lib, "xaudio2.lib")

namespace
{
	constexpr std::array<const char*,
		static_cast<std::size_t>(CombatSeCategory::Count)> AssetPaths = {{
		"assets/audio/combat/direct_impact.wav",
		"assets/audio/combat/enemy_impact.wav",
		"assets/audio/combat/enemy_defeat.wav",
		"assets/audio/combat/chain_milestone.wav",
		"assets/audio/combat/wall_impact.wav",
        "assets/audio/combat/player_hurt.wav",
        "assets/audio/combat/shield_block.wav",
		"assets/audio/combat/axis_heavy_finisher.wav",
		"assets/audio/combat/axis_pierce_finisher.wav",
		"assets/audio/combat/axis_reflection_finisher.wav",
		"assets/audio/combat/axis_anchor_finisher.wav",
		"assets/audio/combat/cue_shot.wav",
		"assets/audio/combat/pocket_drop.wav",
	}};
	constexpr std::array<const char*, 4> ChainStageAssetPaths = {{
		"assets/audio/combat/chain_3.wav",
		"assets/audio/combat/chain_6.wav",
		"assets/audio/combat/chain_10.wav",
		"assets/audio/combat/chain_15.wav",
	}};

	/// <summary>
	/// 2つの4バイト識別子が一致するかを返す。
	/// </summary>
	bool FourCcEquals(const char* value, const char* expected)
	{
		return std::memcmp(value, expected, 4) == 0;
	}

	/// <summary>
	/// 先頭2バイトをリトルエンディアンの符号なし16ビット整数として読み取る。
	/// </summary>
	std::uint16_t ReadU16(const std::uint8_t* bytes)
	{
		return static_cast<std::uint16_t>(bytes[0]) |
			(static_cast<std::uint16_t>(bytes[1]) << 8);
	}

	/// <summary>
	/// 先頭4バイトをリトルエンディアンの符号なし32ビット整数として読み取る。
	/// </summary>
	std::uint32_t ReadU32(const std::uint8_t* bytes)
	{
		return static_cast<std::uint32_t>(bytes[0]) |
			(static_cast<std::uint32_t>(bytes[1]) << 8) |
			(static_cast<std::uint32_t>(bytes[2]) << 16) |
			(static_cast<std::uint32_t>(bytes[3]) << 24);
	}

	/// <summary>
	/// 指定された連鎖到達数が定義済みの節目に対応する場合、その配列位置を返す。
	/// </summary>
	int MilestoneIndex(int milestone)
	{
		for (int index = 0; index < 4; ++index)
		{
			if (CollisionPresentationRules::ChainMilestones[index] == milestone)
				return index;
		}
		return -1;
	}
}

/// <summary>
/// 戦闘効果音の再生を停止し、音声リソースを解放する。
/// </summary>
AudioFeedback::~AudioFeedback()
{
	Shutdown();
}

/// <summary>
/// 戦闘効果音を初期化し、音源と再生用ボイスの準備を行う。
/// </summary>
bool AudioFeedback::Initialize(bool allowGeneratedTestTones)
{
	Shutdown();
	m_Diagnostics = {};
	m_Diagnostics.voiceLimit = CombatAudioRules::MaximumVoices;
	m_LastPlayedSeconds.fill(-1000.0);
	m_LastPlayedPriority.fill(std::numeric_limits<int>::min());
	m_DefeatedTargets.clear();
	m_TriggeredMilestones.fill(false);
	m_TriggeredAxisFinishers.fill(false);
	m_LastCollisionEpisodeId = 0;
	m_NowSeconds = 0.0;
	m_MasterVolume = 0.0f;
	m_DefeatsThisShot = 0;
	m_PlayerPocketPlayed = false;

	for (std::size_t index = 0; index < m_Clips.size(); ++index)
	{
		const CombatSeCategory category =
			static_cast<CombatSeCategory>(index);
		if (!LoadClip(category, AssetPaths[index]) && allowGeneratedTestTones)
		{
			GenerateTestTone(category);
			m_Diagnostics.testToneMode = true;
		}
	}
	for (std::size_t index = 0; index < m_ChainStageClips.size(); ++index)
	{
		LoadClipFile(m_ChainStageClips[index], ChainStageAssetPaths[index]);
	}

	HRESULT result = XAudio2Create(&m_XAudio2, 0, XAUDIO2_DEFAULT_PROCESSOR);
	if (FAILED(result) || m_XAudio2 == nullptr)
	{
		m_XAudio2 = nullptr;
		return false;
	}
	result = m_XAudio2->CreateMasteringVoice(&m_MasteringVoice);
	if (FAILED(result) || m_MasteringVoice == nullptr)
	{
		m_XAudio2->Release();
		m_XAudio2 = nullptr;
		return false;
	}

	m_Diagnostics.deviceInitialized = true;
	m_Initialized = CreateVoices();
	return m_Initialized;
}

/// <summary>
/// 再生用ボイスとXAudio2のリソースを解放し、音声処理を終了する。
/// </summary>
void AudioFeedback::Shutdown()
{
	for (VoiceSlot& slot : m_Voices)
	{
		if (slot.voice != nullptr)
		{
			StopVoice(slot);
			slot.voice->DestroyVoice();
			slot.voice = nullptr;
		}
	}
	m_Voices.clear();
	if (m_MasteringVoice != nullptr)
	{
		m_MasteringVoice->DestroyVoice();
		m_MasteringVoice = nullptr;
	}
	if (m_XAudio2 != nullptr)
	{
		m_XAudio2->Release();
		m_XAudio2 = nullptr;
	}
	m_Initialized = false;
	m_Diagnostics.deviceInitialized = false;
	m_Diagnostics.enabled = false;
	m_Diagnostics.activeVoices = 0;
}

/// <summary>
/// 効果音管理の経過時間と音量を更新し、使用中のボイスの状態を確認する。
/// </summary>
void AudioFeedback::Update(double elapsedSeconds, float seVolume)
{
	const auto started = std::chrono::steady_clock::now();
	if (std::isfinite(elapsedSeconds) && elapsedSeconds > 0.0)
	{
		m_NowSeconds += (std::min)(elapsedSeconds, 0.25);
	}
	m_MasterVolume = std::isfinite(seVolume)
		? std::clamp(seVolume, 0.0f, 1.0f)
		: 0.0f;
	if (m_MasteringVoice != nullptr)
	{
		if (FAILED(m_MasteringVoice->SetVolume(m_MasterVolume)))
		{
			++m_Diagnostics.backendErrorSkipped;
		}
	}
	RefreshVoiceStates();
	m_Diagnostics.enabled = m_Diagnostics.deviceInitialized &&
		m_MasterVolume > 0.0f;
	const double milliseconds = std::chrono::duration<double, std::milli>(
		std::chrono::steady_clock::now() - started).count();
	m_Diagnostics.lastUpdateMilliseconds = milliseconds;
	m_Diagnostics.totalUpdateMilliseconds += milliseconds;
	m_Diagnostics.maximumUpdateMilliseconds = (std::max)(
		m_Diagnostics.maximumUpdateMilliseconds,
		milliseconds);
	++m_Diagnostics.updateCount;
}

/// <summary>
/// プレイヤーへの衝撃に応じて、被ダメージ音またはシールド防御音を要求する。
/// </summary>
void AudioFeedback::OnPlayerImpact(int hpDamage, int shieldAbsorbed)
{
    if (hpDamage <= 0 && shieldAbsorbed <= 0) return;
    Request({ hpDamage > 0 ? CombatSeCategory::PlayerHurt : CombatSeCategory::ShieldBlock,
        CollisionPresentationRules::Strength::Medium, 0.0f, 0, true });
}

/// <summary>
/// ショット内の記録をリセットし、実際の発射速度に応じたキューの打音を要求する。
/// </summary>
void AudioFeedback::OnShotFired(const ShotFiredEvent&, float launchSpeed)
{
	m_DefeatedTargets.clear();
	m_TriggeredMilestones.fill(false);
	m_TriggeredAxisFinishers.fill(false);
	m_LastCollisionEpisodeId = 0;
	m_DefeatsThisShot = 0;
	m_PlayerPocketPlayed = false;
	// Legacy reset-only callers have no launch fact. Do not invent a strike.
	const float speed = CombatAudioRules::SanitizeSpeed(launchSpeed);
	if (speed > 0.0f)
	{
		Request({ CombatSeCategory::CueShot,
			CombatAudioRules::ShotStrength(speed), speed, 0, false });
	}
}

/// <summary>
/// 有効な大技の確定通知から軸別の決着音を、一ショットにつき各軸一度だけ要求する。
/// </summary>
void AudioFeedback::OnAxisAbilityResolved(const AxisAbilityResolvedEvent& event)
{
	const int tier = AxisFinisherPresentation::Tier(event);
	if (tier <= 0) return;
	const std::size_t axis = static_cast<std::size_t>(event.axis);
	if (axis >= m_TriggeredAxisFinishers.size()) return;
	if (m_TriggeredAxisFinishers[axis])
	{
		++m_Diagnostics.duplicateAxisFinishersSuppressed;
		return;
	}
	m_TriggeredAxisFinishers[axis] = true;
	constexpr std::array<CombatSeCategory, 4> categories = {{
		CombatSeCategory::HeavyFinisher, CombatSeCategory::PierceFinisher,
		CombatSeCategory::ReflectionFinisher, CombatSeCategory::AnchorFinisher,
	}};
	Request({ categories[axis], CollisionPresentationRules::Strength::Strong,
		0.0f, 0, true, (std::max)(event.affectedCount, event.defeatCount), tier });
}

/// <summary>
/// 衝突の種類と接近速度に応じて、衝突や連鎖の効果音を要求する。
/// </summary>
void AudioFeedback::OnCollisionImpact(
	const CollisionImpactEvent& event,
	int existingHeavyChainCount)
{
	if (!CollisionPresentationRules::AcceptEpisode(event.episodeId, m_LastCollisionEpisodeId))
	{
		++m_Diagnostics.duplicateCollisionEpisodesSuppressed;
		return;
	}
	const CollisionPresentationRules::Strength strength =
		CollisionPresentationRules::Classify(event.relativeApproachSpeed);
	if (event.collisionKind == CombatCollisionKind::PlayerEnemy)
	{
		Request({ CombatSeCategory::DirectImpact, strength,
			event.relativeApproachSpeed, 0, false });
		return;
	}
	if (event.collisionKind != CombatCollisionKind::EnemyEnemy)
	{
		return;
	}

	Request({ CombatSeCategory::EnemyImpact, strength,
		event.relativeApproachSpeed, 0, false });
	if (!CollisionPresentationRules::IsChainMilestone(existingHeavyChainCount))
	{
		return;
	}
	const int milestoneIndex = MilestoneIndex(existingHeavyChainCount);
	if (milestoneIndex < 0 || m_TriggeredMilestones[milestoneIndex])
	{
		++m_Diagnostics.duplicateMilestonesSuppressed;
		return;
	}
	m_TriggeredMilestones[milestoneIndex] = true;
	Request({ CombatSeCategory::ChainMilestone, strength,
		event.relativeApproachSpeed, existingHeavyChainCount, true });
}

/// <summary>
/// 敵の撃破をショット内で重複なく記録し、撃破の効果音を要求する。
/// </summary>
void AudioFeedback::OnEnemyDamage(const EnemyDamageEvent& event)
{
	if (!event.defeated)
	{
		return;
	}
	if (event.targetKey != 0 &&
		!m_DefeatedTargets.insert(event.targetKey).second)
	{
		++m_Diagnostics.duplicateDefeatsSuppressed;
		return;
	}
	++m_DefeatsThisShot;
	Request({ CombatSeCategory::EnemyDefeat,
		CollisionPresentationRules::Strength::Strong, 0.0f, 0, false,
		m_DefeatsThisShot });
}

/// <summary>
/// 受理済みポケット結果を落下音にし、自球の重複通知と同じ敵撃破の重複音を抑える。
/// </summary>
void AudioFeedback::OnPocketFeedback(const PocketFeedbackEvent& event)
{
	if (event.playerPocket)
	{
		if (m_PlayerPocketPlayed) return;
		m_PlayerPocketPlayed = true;
	}
	else if (event.finisher)
	{
		if (event.targetKey != 0 &&
			!m_DefeatedTargets.insert(event.targetKey).second)
		{
			++m_Diagnostics.duplicateDefeatsSuppressed;
			return;
		}
		++m_DefeatsThisShot;
	}
	// Physical fall only. Do not request an additional hurt/block cue here.
	Request({ CombatSeCategory::PocketDrop,
		event.finisher ? CollisionPresentationRules::Strength::Strong
			: CollisionPresentationRules::Strength::Medium,
		0.0f, 0, false });
}

/// <summary>
/// 衝突時の接近速度に応じて壁の衝突音を要求する。
/// </summary>
void AudioFeedback::OnWallImpact(const WallImpactEvent& event)
{
	Request({ CombatSeCategory::WallImpact,
		CollisionPresentationRules::Classify(event.relativeApproachSpeed),
		event.relativeApproachSpeed, 0, false });
}

/// <summary>
/// 指定した分類の効果音ファイルが読み込み済みかを返す。
/// </summary>
bool AudioFeedback::HasLoadedAsset(CombatSeCategory category) const noexcept
{
	const std::size_t index = CombatAudioRules::Index(category);
	return index < m_Clips.size() && m_Clips[index].loaded;
}

/// <summary>
/// 指定した分類の効果音ファイルのパスを返す。
/// </summary>
const std::string& AudioFeedback::AssetPath(
	CombatSeCategory category) const noexcept
{
	static const std::string Empty;
	const std::size_t index = CombatAudioRules::Index(category);
	return index < m_Clips.size() ? m_Clips[index].path : Empty;
}

/// <summary>
/// 指定した分類の効果音にファイルを読み込む。
/// </summary>
bool AudioFeedback::LoadClip(
	CombatSeCategory category,
	const std::string& path)
{
	Clip& clip = m_Clips[CombatAudioRules::Index(category)];
	return LoadClipFile(clip, path);
}

/// <summary>
/// WAVファイルの形式とデータを検査し、対応する音声を再生用クリップへ読み込む。
/// </summary>
bool AudioFeedback::LoadClipFile(Clip& clip, const std::string& path)
{
	clip = {};
	clip.path = path;
	std::ifstream stream(path, std::ios::binary);
	if (!stream)
	{
		++m_Diagnostics.missingAssetFiles;
		return false;
	}
	stream.seekg(0, std::ios::end);
	const std::streamoff fileSize = stream.tellg();
	stream.seekg(0, std::ios::beg);
	if (fileSize < 44 || fileSize > 16 * 1024 * 1024)
	{
		++m_Diagnostics.missingAssetFiles;
		return false;
	}
	std::vector<std::uint8_t> file(static_cast<std::size_t>(fileSize));
	stream.read(reinterpret_cast<char*>(file.data()), fileSize);
	if (!stream || !FourCcEquals(reinterpret_cast<const char*>(file.data()), "RIFF") ||
		!FourCcEquals(reinterpret_cast<const char*>(file.data() + 8), "WAVE"))
	{
		++m_Diagnostics.missingAssetFiles;
		return false;
	}

	bool foundFormat = false;
	bool foundData = false;
	std::size_t offset = 12;
	while (offset + 8 <= file.size())
	{
		const char* chunkId = reinterpret_cast<const char*>(file.data() + offset);
		const std::uint32_t chunkSize = ReadU32(file.data() + offset + 4);
		offset += 8;
		if (chunkSize > file.size() - offset)
		{
			++m_Diagnostics.missingAssetFiles;
			return false;
		}
		if (FourCcEquals(chunkId, "fmt "))
		{
			if (chunkSize < 16)
			{
				++m_Diagnostics.missingAssetFiles;
				return false;
			}
			const std::uint8_t* format = file.data() + offset;
			clip.format.wFormatTag = ReadU16(format + 0);
			clip.format.nChannels = ReadU16(format + 2);
			clip.format.nSamplesPerSec = ReadU32(format + 4);
			clip.format.nAvgBytesPerSec = ReadU32(format + 8);
			clip.format.nBlockAlign = ReadU16(format + 12);
			clip.format.wBitsPerSample = ReadU16(format + 14);
			clip.format.cbSize = 0;
			foundFormat = true;
		}
		else if (FourCcEquals(chunkId, "data"))
		{
			clip.samples.assign(
				file.begin() + static_cast<std::ptrdiff_t>(offset),
				file.begin() + static_cast<std::ptrdiff_t>(offset + chunkSize));
			foundData = !clip.samples.empty();
		}
		offset += chunkSize + (chunkSize & 1u);
	}

	const bool formatSupported = foundFormat &&
		clip.format.wFormatTag == WAVE_FORMAT_PCM &&
		(clip.format.nChannels == 1 || clip.format.nChannels == 2) &&
		clip.format.wBitsPerSample == 16 &&
		(clip.format.nSamplesPerSec == 44100 ||
			clip.format.nSamplesPerSec == 48000) &&
		clip.format.nBlockAlign ==
			clip.format.nChannels * clip.format.wBitsPerSample / 8 &&
		clip.format.nAvgBytesPerSec ==
			clip.format.nSamplesPerSec * clip.format.nBlockAlign;
	clip.loaded = formatSupported && foundData &&
		clip.samples.size() % clip.format.nBlockAlign == 0;
	if (!clip.loaded)
	{
		clip.samples.clear();
		++m_Diagnostics.missingAssetFiles;
	}
	else
	{
		++m_Diagnostics.loadedAssetFiles;
		m_Diagnostics.loadedAudioBytes += clip.samples.size();
	}
	return clip.loaded;
}

/// <summary>
/// 連鎖の節目に対応する音源を選び、利用できない場合は分類の既定音源を返す。
/// </summary>
AudioFeedback::Clip& AudioFeedback::SelectClip(const PlayRequest& request)
{
	Clip& fallback = m_Clips[CombatAudioRules::Index(request.category)];
	if (request.category != CombatSeCategory::ChainMilestone)
	{
		return fallback;
	}
	const int index = MilestoneIndex(request.chainMilestone);
	if (index < 0 || !m_ChainStageClips[index].loaded)
	{
		return fallback;
	}
	const Clip& candidate = m_ChainStageClips[index];
	const bool sameFormat = candidate.format.wFormatTag == fallback.format.wFormatTag &&
		candidate.format.nChannels == fallback.format.nChannels &&
		candidate.format.nSamplesPerSec == fallback.format.nSamplesPerSec &&
		candidate.format.wBitsPerSample == fallback.format.wBitsPerSample &&
		candidate.format.nBlockAlign == fallback.format.nBlockAlign;
	return sameFormat ? m_ChainStageClips[index] : fallback;
}

/// <summary>
/// 指定した効果音分類に対応するテスト用PCM音源を合成する。
/// </summary>
void AudioFeedback::GenerateTestTone(CombatSeCategory category)
{
	Clip& clip = m_Clips[CombatAudioRules::Index(category)];
	clip.format = {};
	clip.format.wFormatTag = WAVE_FORMAT_PCM;
	clip.format.nChannels = 1;
	clip.format.nSamplesPerSec = 48000;
	clip.format.wBitsPerSample = 16;
	clip.format.nBlockAlign = 2;
	clip.format.nAvgBytesPerSec =
		clip.format.nSamplesPerSec * clip.format.nBlockAlign;

	const std::size_t index = CombatAudioRules::Index(category);
	const std::array<float, static_cast<std::size_t>(CombatSeCategory::Count)>
		frequencies = { 150.0f, 260.0f, 520.0f, 690.0f, 210.0f,
			110.0f, 880.0f, 90.0f, 760.0f, 1040.0f, 180.0f, 300.0f, 120.0f };
	const std::array<float, static_cast<std::size_t>(CombatSeCategory::Count)>
		durations = { 0.11f, 0.07f, 0.16f, 0.19f, 0.065f,
			0.12f, 0.10f, 0.22f, 0.18f, 0.24f, 0.22f, 0.08f, 0.22f };
	const int sampleCount = static_cast<int>(
		durations[index] * static_cast<float>(clip.format.nSamplesPerSec));
	clip.samples.resize(static_cast<std::size_t>(sampleCount) * 2);
	for (int sample = 0; sample < sampleCount; ++sample)
	{
		const float time = static_cast<float>(sample) /
			static_cast<float>(clip.format.nSamplesPerSec);
		const float normalized = static_cast<float>(sample) /
			static_cast<float>((std::max)(1, sampleCount - 1));
		const float attack = (std::min)(1.0f, normalized * 18.0f);
		const float envelope = attack * (1.0f - normalized) *
			(1.0f - normalized);
		const float overtone = std::sin(
			2.0f * 3.14159265358979323846f * frequencies[index] *
			2.01f * time) * 0.28f;
		const float wave = (std::sin(
			2.0f * 3.14159265358979323846f * frequencies[index] * time) +
			overtone) * envelope * 0.42f;
		const std::int16_t value = static_cast<std::int16_t>(
			std::clamp(wave, -1.0f, 1.0f) * 32767.0f);
		clip.samples[static_cast<std::size_t>(sample) * 2] =
			static_cast<std::uint8_t>(value & 0xff);
		clip.samples[static_cast<std::size_t>(sample) * 2 + 1] =
			static_cast<std::uint8_t>((value >> 8) & 0xff);
	}
	clip.loaded = true;
	clip.generatedTestTone = true;
}

/// <summary>
/// 読み込み済みの効果音に対して、音声形式と同時再生数に応じたボイスを作成する。
/// </summary>
bool AudioFeedback::CreateVoices()
{
	if (m_XAudio2 == nullptr)
	{
		return false;
	}
	for (std::size_t index = 0; index < m_Clips.size(); ++index)
	{
		Clip& clip = m_Clips[index];
		if (!clip.loaded)
		{
			continue;
		}
		const CombatSeCategory category =
			static_cast<CombatSeCategory>(index);
		const int voiceCount = CombatAudioRules::Get(category).maximumVoices;
		for (int voiceIndex = 0; voiceIndex < voiceCount; ++voiceIndex)
		{
			VoiceSlot slot{};
			slot.category = category;
			if (FAILED(m_XAudio2->CreateSourceVoice(
				&slot.voice,
				&clip.format,
				0,
				CombatAudioRules::MaximumPitch)))
			{
				++m_Diagnostics.backendErrorSkipped;
				continue;
			}
			m_Voices.push_back(slot);
		}
	}
	return true;
}

/// <summary>
/// 再生済みのボイスを空き状態に戻し、使用中のボイス数を更新する。
/// </summary>
void AudioFeedback::RefreshVoiceStates()
{
	int activeVoices = 0;
	for (VoiceSlot& slot : m_Voices)
	{
		if (slot.voice == nullptr || !slot.active)
		{
			continue;
		}
		XAUDIO2_VOICE_STATE state{};
		slot.voice->GetState(&state, XAUDIO2_VOICE_NOSAMPLESPLAYED);
		if (state.BuffersQueued == 0)
		{
			slot.active = false;
			slot.priority = 0;
		}
		else
		{
			++activeVoices;
		}
	}
	m_Diagnostics.activeVoices = activeVoices;
	m_Diagnostics.maximumActiveVoices = (std::max)(
		m_Diagnostics.maximumActiveVoices,
		activeVoices);
}

/// <summary>
/// 音量、再生間隔、優先度、空きボイスを確認し、条件を満たす効果音を再生する。
/// </summary>
void AudioFeedback::Request(const PlayRequest& request)
{
	const auto started = std::chrono::steady_clock::now();
	const std::size_t index = CombatAudioRules::Index(request.category);
	++m_Diagnostics.requests;
	++m_Diagnostics.categoryRequests[index];
	const int chainStageIndex = request.category == CombatSeCategory::ChainMilestone
		? MilestoneIndex(request.chainMilestone)
		: -1;
	if (chainStageIndex >= 0)
	{
		++m_Diagnostics.chainStageRequests[chainStageIndex];
	}
	const int priority = CombatAudioRules::Priority(
		request.category,
		request.strength);
	CombatSeSkipReason skipReason = CombatSeSkipReason::None;
	if (m_MasterVolume <= 0.0f)
	{
		skipReason = CombatSeSkipReason::Muted;
	}
	else if (!m_Diagnostics.deviceInitialized || !m_Initialized)
	{
		skipReason = CombatSeSkipReason::DeviceUnavailable;
	}
	else if (!m_Clips[index].loaded)
	{
		skipReason = CombatSeSkipReason::MissingAsset;
	}
	else if (IsCooldownActive(
		request.category,
		priority,
		request.preserveImportantEvent))
	{
		skipReason = CombatSeSkipReason::Cooldown;
	}

	VoiceSlot* slot = nullptr;
	if (skipReason == CombatSeSkipReason::None)
	{
		RefreshVoiceStates();
		slot = FindAvailableVoice(request.category);
		if (slot == nullptr && request.preserveImportantEvent)
		{
			// A new shot may resolve before the previous clip's tail ends.
			// Reuse only this category, without allocating another voice.
			for (VoiceSlot& candidate : m_Voices)
			{
				if (candidate.category == request.category && candidate.active &&
					candidate.priority <= priority &&
					(slot == nullptr || candidate.priority < slot->priority))
				{
					slot = &candidate;
				}
			}
			if (slot != nullptr)
			{
				StopVoice(*slot);
				++m_Diagnostics.voicePreemptions;
				RefreshVoiceStates();
			}
		}
		if (slot != nullptr && m_Diagnostics.activeVoices >=
			CombatAudioRules::MaximumVoices)
		{
			VoiceSlot* victim = nullptr;
			if (request.preserveImportantEvent)
			{
				for (VoiceSlot& candidate : m_Voices)
				{
					if (candidate.active && candidate.priority < priority &&
						(victim == nullptr || candidate.priority < victim->priority))
					{
						victim = &candidate;
					}
				}
			}
			if (victim != nullptr)
			{
				StopVoice(*victim);
				++m_Diagnostics.voicePreemptions;
				RefreshVoiceStates();
			}
			else
			{
				slot = nullptr;
				skipReason = CombatSeSkipReason::VoiceLimit;
			}
		}
		if (slot == nullptr && skipReason == CombatSeSkipReason::None)
		{
			skipReason = m_Diagnostics.activeVoices >=
				CombatAudioRules::MaximumVoices
				? CombatSeSkipReason::VoiceLimit
				: CombatSeSkipReason::CategoryLimit;
		}
	}

	if (skipReason == CombatSeSkipReason::None && slot != nullptr)
	{
		Clip& clip = SelectClip(request);
		XAUDIO2_BUFFER buffer{};
		buffer.AudioBytes = static_cast<UINT32>(clip.samples.size());
		buffer.pAudioData = clip.samples.data();
		buffer.Flags = XAUDIO2_END_OF_STREAM;
		float volume = CombatAudioRules::Volume(
			request.category,
			request.strength,
			request.speed,
			request.chainMilestone);
		float pitch = CombatAudioRules::Pitch(
			request.category,
			request.strength,
			request.chainMilestone);
		if (request.finisherTier > 0)
		{
			const float stage = static_cast<float>(std::clamp(request.finisherTier, 1, 3) - 1);
			volume = (std::min)(CombatAudioRules::Get(request.category).maximumVolume,
				volume * (1.0f + .035f * stage));
			pitch = std::clamp(pitch + .018f * stage,
				CombatAudioRules::MinimumPitch, CombatAudioRules::MaximumPitch);
		}
		if (request.category == CombatSeCategory::EnemyDefeat &&
			request.outcomeCount > 1)
		{
			const float countBoost = static_cast<float>((std::min)(
				request.outcomeCount - 1, 2));
			volume = (std::min)(
				CombatAudioRules::Get(request.category).maximumVolume,
				volume * (1.0f + 0.06f * countBoost));
			pitch = std::clamp(
				pitch + 0.01f * countBoost,
				CombatAudioRules::MinimumPitch,
				CombatAudioRules::MaximumPitch);
		}
		HRESULT result = slot->voice->SetVolume(volume);
		if (SUCCEEDED(result)) result = slot->voice->SetFrequencyRatio(pitch);
		if (SUCCEEDED(result)) result = slot->voice->SubmitSourceBuffer(&buffer);
		if (SUCCEEDED(result)) result = slot->voice->Start(0);
		if (FAILED(result))
		{
			slot->voice->FlushSourceBuffers();
			skipReason = CombatSeSkipReason::BackendError;
		}
		else
		{
			slot->active = true;
			slot->priority = priority;
			m_LastPlayedSeconds[index] = m_NowSeconds;
			m_LastPlayedPriority[index] = priority;
			++m_Diagnostics.played;
			++m_Diagnostics.categoryPlayed[index];
			if (chainStageIndex >= 0)
			{
				++m_Diagnostics.chainStagePlayed[chainStageIndex];
			}
			RefreshVoiceStates();
		}
	}
	if (skipReason != CombatSeSkipReason::None)
	{
		RecordSkip(skipReason);
	}
	const double milliseconds = std::chrono::duration<double, std::milli>(
		std::chrono::steady_clock::now() - started).count();
	m_Diagnostics.totalRequestMilliseconds += milliseconds;
	m_Diagnostics.maximumRequestMilliseconds = (std::max)(
		m_Diagnostics.maximumRequestMilliseconds,
		milliseconds);
}

/// <summary>
/// 指定した分類の再生用ボイスを探し、再利用できるものを返す。
/// </summary>
AudioFeedback::VoiceSlot* AudioFeedback::FindAvailableVoice(
	CombatSeCategory category)
{
	for (VoiceSlot& slot : m_Voices)
	{
		if (slot.category != category || slot.voice == nullptr)
		{
			continue;
		}
		if (slot.active)
		{
			XAUDIO2_VOICE_STATE state{};
			slot.voice->GetState(&state, XAUDIO2_VOICE_NOSAMPLESPLAYED);
			if (state.BuffersQueued == 0)
			{
				slot.active = false;
				slot.priority = 0;
			}
		}
		if (!slot.active)
		{
			return &slot;
		}
	}
	return nullptr;
}

/// <summary>
/// 重要な通知音の例外と優先度を考慮し、同分類の再生間隔の制限が有効かを判定する。
/// </summary>
bool AudioFeedback::IsCooldownActive(
	CombatSeCategory category,
	int priority,
	bool preserveImportantEvent) const
{
	if (preserveImportantEvent)
	{
		return false;
	}
	const std::size_t index = CombatAudioRules::Index(category);
	const double elapsed = m_NowSeconds - m_LastPlayedSeconds[index];
	return elapsed < CombatAudioRules::Get(category).cooldownSeconds &&
		priority <= m_LastPlayedPriority[index];
}

/// <summary>
/// 効果音の再生を見送った理由に対応する診断カウンターを更新する。
/// </summary>
void AudioFeedback::RecordSkip(CombatSeSkipReason reason)
{
	switch (reason)
	{
	case CombatSeSkipReason::Muted:
		++m_Diagnostics.mutedSkipped;
		break;
	case CombatSeSkipReason::DeviceUnavailable:
		++m_Diagnostics.deviceUnavailableSkipped;
		break;
	case CombatSeSkipReason::MissingAsset:
		++m_Diagnostics.missingAssetSkipped;
		break;
	case CombatSeSkipReason::Cooldown:
		++m_Diagnostics.cooldownSkipped;
		break;
	case CombatSeSkipReason::CategoryLimit:
		++m_Diagnostics.categoryLimitSkipped;
		break;
	case CombatSeSkipReason::VoiceLimit:
		++m_Diagnostics.voiceLimitSkipped;
		break;
	case CombatSeSkipReason::BackendError:
		++m_Diagnostics.backendErrorSkipped;
		break;
	default:
		break;
	}
}

/// <summary>
/// ボイスの再生と待機中の音声を取り消し、再利用できる状態にする。
/// </summary>
void AudioFeedback::StopVoice(VoiceSlot& slot)
{
	if (slot.voice == nullptr)
	{
		return;
	}
	slot.voice->Stop(0);
	slot.voice->FlushSourceBuffers();
	slot.active = false;
	slot.priority = 0;
}

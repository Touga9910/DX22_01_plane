#include "GameMcpBridge.h"
#include "GameMcpJson.h"
#include "GameMcpCommandValidation.h"
#include "StageDataLoader.h"
#include "json/json.hpp"

#include <algorithm>
#include <chrono>
#include <fstream>
#include <iostream>
#include <system_error>
#include <thread>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#endif

using namespace GameMcpJson;

namespace
{
	/// <summary>
	/// ファイルからJSONを読み込み、読み込みと解析に成功したかを返す。
	/// </summary>
	bool ReadJson(
		const std::filesystem::path& path,
		nlohmann::json& output)
	{
		return GameMcpCommandValidation::ReadJsonFile(path, output) ==
			GameMcpCommandValidation::FileReadStatus::Ready;
	}

	enum class AtomicWriteResult
	{
		Published,
		Deferred,
		Failed
	};

	/// <summary>
	/// JSONを原子的に置き換える。共有競合の待機は終了時だけ許可する。
	/// </summary>
	AtomicWriteResult WriteJsonAtomically(
		const std::filesystem::path& path,
		const nlohmann::json& value,
		bool waitForReaders = false)
	{
		std::error_code error;
		std::filesystem::create_directories(
			path.parent_path(),
			error);
		if (error)
		{
			return AtomicWriteResult::Failed;
		}

		const std::filesystem::path temporaryPath =
			path.string() + ".tmp";
		{
			std::ofstream file(
				temporaryPath,
				std::ios::trunc);
			if (!file)
			{
				return AtomicWriteResult::Failed;
			}
			file << value.dump(2);
			file.flush();
			if (!file)
			{
				return AtomicWriteResult::Failed;
			}
		}

#if defined(_WIN32)
		constexpr DWORD replaceFlags =
			MOVEFILE_REPLACE_EXISTING |
			MOVEFILE_WRITE_THROUGH;
		const int attempts = waitForReaders ? 8 : 1;
		bool deferred = false;
		for (int attempt = 0; attempt < attempts; attempt++)
		{
			if (MoveFileExW(
				temporaryPath.c_str(),
				path.c_str(),
				replaceFlags))
			{
				return AtomicWriteResult::Published;
			}

			const DWORD replaceError = GetLastError();
			if (replaceError != ERROR_ACCESS_DENIED &&
				replaceError != ERROR_SHARING_VIOLATION &&
				replaceError != ERROR_LOCK_VIOLATION)
			{
				deferred = false;
				break;
			}
			deferred = true;
			// Live updates must not sleep on the game thread. The next publish
			// or cached acknowledgement can try again after the reader closes.
			if (attempt + 1 < attempts)
			{
				std::this_thread::sleep_for(
					std::chrono::milliseconds((std::min)(16, 1 << attempt)));
			}
		}
#else
		std::filesystem::rename(
			temporaryPath,
			path,
			error);
		if (!error)
		{
			return AtomicWriteResult::Published;
		}
#endif

		std::filesystem::remove(temporaryPath, error);
#if defined(_WIN32)
		return deferred ? AtomicWriteResult::Deferred : AtomicWriteResult::Failed;
#else
		return AtomicWriteResult::Failed;
#endif
	}
}

/// <summary>
/// 設定を読み込んでMCPブリッジの入出力先、操作権限、更新周期を初期化する。
/// </summary>
bool GameMcpBridge::Initialize(
	Game& game,
	const std::string& configPath)
{
	nlohmann::json config;
	if (!ReadJson(configPath, config))
	{
		std::cout
			<< "[GameMcpBridge] Config not found or invalid: "
			<< configPath << std::endl;
		return false;
	}

	try
	{
		m_Enabled = config.value("enabled", false);
		m_AllowWriteActions =
			config.value("allow_write_actions", true);
		m_PublishIntervalFrames =
			(std::max)(
				1,
				config.value(
					"state_publish_interval_frames",
					60));
		m_CommandPollIntervalFrames =
			(std::max)(
				1,
				config.value(
					"command_poll_interval_frames",
					6));
		m_BridgeDirectory =
			config.value(
				"bridge_directory",
				std::string("runtime/game_mcp"));
	}
	catch (const nlohmann::json::exception& error)
	{
		std::cerr
			<< "[GameMcpBridge] Invalid config: "
			<< error.what() << std::endl;
		m_Enabled = false;
		return false;
	}

	if (!m_Enabled)
	{
		std::cout << "[GameMcpBridge] Disabled" << std::endl;
		return false;
	}

	m_StageEnemyIds.clear();
	for (const EnemyData& enemy :
		StageDataLoader::LoadEnemyDefinitions(
			"assets/data/enemy_data.json"))
	{
		m_StageEnemyIds.push_back(enemy.id);
	}

	std::error_code error;
	std::filesystem::create_directories(
		m_BridgeDirectory,
		error);
	if (error)
	{
		std::cerr
			<< "[GameMcpBridge] Cannot create bridge directory: "
			<< error.message() << std::endl;
		m_Enabled = false;
		return false;
	}

	std::filesystem::remove(GetCommandPath(), error);
	m_FramesUntilPublish = 0;
	m_FramesUntilCommandPoll = 0;
	PublishState(game, true);
	m_FramesUntilPublish = m_PublishIntervalFrames;

	std::cout
		<< "[GameMcpBridge] Enabled at "
		<< m_BridgeDirectory.string()
		<< std::endl;
	return true;
}

/// <summary>
/// 設定したフレーム間隔で保留中のコマンドを処理し、ゲーム状態を公開する。
/// </summary>
void GameMcpBridge::Update(Game& game)
{
	if (!m_Enabled)
	{
		return;
	}

	m_FramesUntilCommandPoll--;
	if (m_FramesUntilCommandPoll <= 0)
	{
		ProcessPendingCommand(game);
		m_FramesUntilCommandPoll = m_CommandPollIntervalFrames;
	}

	m_FramesUntilPublish--;
	if (m_FramesUntilPublish <= 0)
	{
		PublishState(game, true);
		m_FramesUntilPublish = m_PublishIntervalFrames;
	}
}

/// <summary>
/// ゲームの停止状態を公開し、MCPブリッジを無効化する。
/// </summary>
void GameMcpBridge::Shutdown(Game& game)
{
	if (!m_Enabled)
	{
		return;
	}

	PublishState(game, false);
	m_Enabled = false;
}

/// <summary>
/// ゲーム状態を公開するJSONファイルのパスを返す。
/// </summary>
std::filesystem::path GameMcpBridge::GetStatePath() const
{
	return m_BridgeDirectory / "game_state.json";
}

/// <summary>
/// 保留中のコマンドを読み込むJSONファイルのパスを返す。
/// </summary>
std::filesystem::path GameMcpBridge::GetCommandPath() const
{
	return m_BridgeDirectory / "pending_command.json";
}

/// <summary>
/// 最後に実行したコマンドの結果を記録するJSONファイルのパスを返す。
/// </summary>
std::filesystem::path GameMcpBridge::GetResultPath() const
{
	return m_BridgeDirectory / "last_result.json";
}
/// <summary>
/// 連番を進めて最新のゲーム状態をJSONファイルに書き込む。
/// </summary>
void GameMcpBridge::PublishState(
	Game& game,
	bool running)
{
	m_StateSequence++;
	const auto written = WriteJsonAtomically(
		GetStatePath(),
		BuildState(game, running),
		!running);
	if (written == AtomicWriteResult::Failed ||
		(!running && written == AtomicWriteResult::Deferred))
	{
		std::cerr
			<< "[GameMcpBridge] Failed to publish game state"
			<< std::endl;
	}
}
/// <summary>
/// 保留中のコマンドを読み込み、実行結果を公開して処理済みファイルを削除する。
/// </summary>
void GameMcpBridge::ProcessPendingCommand(Game& game)
{
	const std::filesystem::path commandPath =
		GetCommandPath();
	std::error_code pathError;
	if (!std::filesystem::exists(commandPath, pathError))
	{
		return;
	}

	nlohmann::json command;
	if (GameMcpCommandValidation::ReadPendingCommand(commandPath, command) !=
		GameMcpCommandValidation::FileReadStatus::Ready)
	{
		return;
	}

	const auto envelope = GameMcpCommandValidation::Validate(command);
	const std::string& commandId = envelope.commandId;
	if (commandId.empty() || commandId == m_LastCommandId)
	{
		// An action may already be applied while its result is still blocked
		// by a reader. Retry its acknowledgement without applying it again.
		if (commandId == m_LastCommandId && !m_LastCommandResult.empty() &&
			WriteJsonAtomically(GetResultPath(),
				nlohmann::json::parse(m_LastCommandResult)) != AtomicWriteResult::Published)
		{
			return;
		}
		std::error_code error;
		std::filesystem::remove(commandPath, error);
		return;
	}
	m_LastCommandId = commandId;

	nlohmann::json result;
	try
	{
		result = envelope.IsValid()
			? ExecuteCommand(game, command)
			: CommandResult(false, envelope.error);
	}
	catch (const nlohmann::json::exception& error)
	{
		result = CommandResult(
			false,
			std::string("Invalid command arguments: ") +
				error.what());
	}

	PublishState(game, true);
	m_FramesUntilPublish = m_PublishIntervalFrames;
	result["schema_version"] = 1;
	result["command_id"] = commandId;
	result["action"] = envelope.action;
	result["completed_at_unix_ms"] =
		UnixTimeMilliseconds();
	result["state_sequence"] = m_StateSequence;
	m_LastCommandResult = result.dump();

	const auto written = WriteJsonAtomically(GetResultPath(), result);
	if (written != AtomicWriteResult::Published)
	{
		if (written == AtomicWriteResult::Failed)
		{
			std::cerr
				<< "[GameMcpBridge] Failed to publish command result"
				<< std::endl;
		}
		return;
	}

	std::error_code error;
	std::filesystem::remove(commandPath, error);
}

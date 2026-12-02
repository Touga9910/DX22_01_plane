#include "Game.h"
#include "GameRuntime.h"
#include "GameRuntimeState.h"
#include "GameObject.h"
#include "GameWorld.h"
#include "GameBattleState.h"
#include "PlayerDeck.h"
#include "RunController.h"
#include "BalanceLogger.h"
#include "BallCollisionComponent.h"
#include "BallComponent.h"
#include "BallFactory.h"
#include "PlayerBall.h"
#include "EnemyBall.h"
#include "PierceMinion.h"
#include "json/json.hpp"

#include <algorithm>

namespace
{
    /// <summary>
    /// 敵の一覧から撃破済みの敵の数を数える。
    /// </summary>
    int CountDefeatedEnemies(const std::vector<EnemyBall*>& enemies)
    {
        return static_cast<int>(std::count_if(
            enemies.begin(), enemies.end(),
            [](const EnemyBall* enemy)
            {
                return enemy != nullptr && enemy->IsDefeated();
            }));
    }

    /// <summary>
    /// 敵の一覧から生存している敵の数を数える。
    /// </summary>
    int CountAliveEnemies(const std::vector<EnemyBall*>& enemies)
    {
        return static_cast<int>(std::count_if(
            enemies.begin(), enemies.end(),
            [](const EnemyBall* enemy)
            {
                return enemy != nullptr && !enemy->IsDefeated();
            }));
    }
}
/// <summary>
/// ショット用の戦闘状態をリセットし、プレイヤー球にレリック補正を適用する。
/// </summary>
void Game::ResetShotRelicState(PlayerBall* player)
{
	m_BattleState->controller.ResetShotState(MakePredictionShotRules(0.0f));
	if (player != nullptr)
	{
		ApplyRelicModifiersTo(player);
	}
}

// End Of Shot Relic Effectsを適用する。

/// <summary>
/// ショットした球を確定し、計測、スタック、球固有効果などのショット開始処理を行う。
/// </summary>
void Game::OnPlayerShotFired(PlayerBall* player)
{
	ResetFrameTiming();
	ResetShotRelicState(player);
    // A new shot starts a new damage episode even for touching enemy pairs.
    for (auto* ball : GameRuntime::World().GetComponents<BallComponent>()) ball->ResetShotAbilityState();
	for (auto* enemy : GameRuntime::World().GetComponents<EnemyBall>())
	{
		enemy->BeginBossShot();
		enemy->BeginLightweightWindow();
	}

	// 選択確定で候補が捨て札へ移る前に、実際の提示内容を記録する。
	nlohmann::json offers = nlohmann::json::array();
	for (int index = 0;
		index < m_RunController->Deck().GetOfferCount();
		index++)
	{
		const PlayerBallData* offer =
			m_RunController->Deck().GetOffer(index);
		if (offer == nullptr)
		{
			continue;
		}
		offers.push_back(
			{
				{ "offer_index", index },
				{ "instance_id", offer->instanceId },
				{ "id", offer->definitionId },
				{ "upgrade_level", offer->upgradeLevel },
				{ "held", m_RunController->Deck().WasHeldOffer(index) },
			});
	}

	// 選択内容はショットした瞬間に確定する。
	if (!m_RunController->Deck().HasCurrent())
	{
		if (!m_RunController->Deck().SelectOffer(
			GetSelectedBallOfferIndex(),
			GetHeldBallOfferIndex()))
		{
			return;
		}
	}
	if (player != nullptr && player->GetGameObject() != nullptr)
	{
		if (auto* collision = player->GetGameObject()->GetComponent<BallCollisionComponent>())
			collision->BeginPlayerShotMomentum();
	}
	if (IsFrameTimeMeasurementEnabled())
	{
		m_RuntimeState->BeginFrameTimingMeasurement();
	}

	CushionChargeRules::BeginPlayerShot(m_BattleState->cushionCharges);
	HeavyCollisionRules::BeginShot(m_BattleState->heavyCollisions);
	PierceTraceRules::BeginShot(m_BattleState->pierceTraces);
	m_BattleState->cushionBoostConsumedThisShot = false;
	m_BattleState->cushionStrongUsesThisShot = 0;
	m_BattleState->synergyDamageBonusThisShot = 0;
	m_BattleState->piercedEnemiesThisShot.clear();
	m_BattleState->heavyFinisherConsumedThisShot = false;
	m_BattleState->pierceFinisherPresentedThisShot = false;
	m_BattleState->anchorFinisherTriggeredThisShot = false;
	m_BattleState->anchorContactTarget = nullptr;
	m_BattleState->playerShield = 0;
	m_BattleState->crossAxisSupportGeneratedThisTurn = 0;
	m_BattleState->presentationHitCount = 0;
	m_BattleState->presentationDamage = 0;
	m_BattleState->presentationDefeatCount = 0;
	m_BattleState->presentationChargeInterruptions = 0;
	m_BattleState->presentationResourceGained.fill(0);
	m_BattleState->presentationResourceConsumed.fill(0);
	m_BattleState->presentationAbilityHits.fill(0);
	m_BattleState->presentationAbilityDefeats.fill(0);
	m_BattleState->presentationAbilityDamage.fill(0);
	m_BattleState->presentationAbilityConsumed.fill(0);
	m_BattleState->presentationMinionsLaunched = 0;
	m_BattleState->presentationCollisionEpisodeId = 0;
	m_BattleState->presentationFinisherMask = 0;

	if (player != nullptr)
	{
		CapturePlayerStatusFrom(player);
	}

	const PlayerBallData* currentBall =
		m_RunController->Deck().GetCurrent();
	if (currentBall != nullptr)
		GrantPlayerShield(currentBall->status.shotShield, currentBall->definitionId.c_str());
	const int heavyStacksAtShotStart =
		m_BattleState->heavyCollisions.stackCount;
	const int pierceStacksAtShotStart =
		m_BattleState->pierceTraces.stackCount;
	const int reflectionStacksAtShotStart =
		m_BattleState->cushionCharges.stackCount;
	const int pierceTraceCountAtShotStart = static_cast<int>(
		m_BattleState->pierceTraces.traces.size());
	int heavyStacksConsumedOnStart = 0;
	int pierceStacksConsumedOnStart = 0;
	int reflectionStacksGeneratedOnStart = 0;
	bool pierceMinionActivationAttempted = false;
	bool pierceMinionFinisher = false;
	std::vector<PierceTraceRules::MinionLaunch> pierceMinionLaunches;
	if (currentBall != nullptr &&
		currentBall->definitionId == "player_collision_boost" &&
		currentBall->status.heavySetupStackConsume > 0)
	{
		heavyStacksConsumedOnStart = AxisSupportRules::PrepareEnemyCollisionBoost(
			m_BattleState->heavyCollisions, currentBall->status);
		if (heavyStacksConsumedOnStart > 0)
		{
			RecordBalanceEvent("heavy_collision_boost_armed", {
				{ "consumed", heavyStacksConsumedOnStart },
				{ "remaining", m_BattleState->heavyCollisions.stackCount },
				{ "multiplier", currentBall->status.heavyEnemyCollisionMultiplier },
			});
			// A successful heavy setup bridges to reflection only when that axis is
			// actually represented in the deck. Dedicated reflection generators
			// remain much faster than this once-per-condition grant.
			const auto deckHasReflection = [&]()
			{
				for (int index = 0;
					index < m_RunController->Deck().GetRewardTargetCount(); ++index)
				{
					const PlayerBallData* ball =
						m_RunController->Deck().GetRewardTarget(index);
					if (ball != nullptr && ball->category == BallCategory::Bounce)
						return true;
				}
				return false;
			};
			if (AxisSupportRules::GenerateReflection(
				m_BattleState->cushionCharges,
				m_BattleState->crossAxisSupportGeneratedThisTurn, deckHasReflection()))
			{
				++reflectionStacksGeneratedOnStart;
				RecordBalanceEvent("support_cross_axis_generated", {
					{ "source", currentBall->definitionId },
					{ "target_axis", "reflection" }, { "amount", 1 },
				});
			}
		}
		else
		{
			// Weaker baseline effect when this support ball has no stacks.
			// Like the original boost, it is applied to the next shot.
			RecordBalanceEvent("heavy_collision_boost_baseline_armed", {
				{ "consumed", 0 },
				{ "remaining", m_BattleState->heavyCollisions.stackCount },
				{ "multiplier", AxisSupportRules::BaselineEnemyCollisionMultiplier },
			});
		}
	}
	if (currentBall != nullptr &&
		currentBall->definitionId == "player_minion_finisher")
	{
		pierceMinionActivationAttempted = true;
		pierceMinionFinisher = true;
		const int consumeLimit = PierceTraceRules::MaxStackCount;
		const int effectiveConsume =
			PierceTraceRules::CalculateEffectiveMinionStackConsume(
				m_BattleState->pierceTraces,
				consumeLimit,
				pierceMinionFinisher);
		// ConsumeStacks(state, 0) consumes all stacks in the existing API.
		// Never call it if no trace/upgrade can use the resource.
		if (effectiveConsume > 0)
		{
			pierceStacksConsumedOnStart = PierceTraceRules::ConsumeStacks(
				m_BattleState->pierceTraces,
				effectiveConsume);
		}
		pierceMinionLaunches = PierceTraceRules::BuildMinionLaunches(
			m_BattleState->pierceTraces,
			pierceStacksConsumedOnStart,
			pierceMinionFinisher, currentBall->status.radius);
	}
	if (player != nullptr && currentBall != nullptr)
	{
		if (currentBall->status.abilities.returnToShotStart)
		{
			AnchorStackRules::SaveReturnPosition(
				m_BattleState->anchorStacks,
				player->GetPosition());
			RecordBalanceEvent("origin_anchor_return_armed", {
				{ "position_xz", {
					player->GetPosition().x,
					player->GetPosition().z } },
			});
			m_BattleState->originAnchorCrossAxisBridgePending = false;
			for (int index = 0;
				index < m_RunController->Deck().GetRewardTargetCount(); ++index)
			{
				const PlayerBallData* deckBall =
					m_RunController->Deck().GetRewardTarget(index);
				if (deckBall != nullptr && deckBall->category == BallCategory::Pierce)
				{
					m_BattleState->originAnchorCrossAxisBridgePending = true;
					break;
				}
			}
		}
		auto shotRules = m_BattleState->controller.GetShotRelicRules();
		shotRules.launchPower = player->GetVelocity().Length();
		m_BattleState->controller.SetShotRelicRules(shotRules);
		PublishGameEvent(ShotFiredEvent{
			currentBall->definitionId,
			static_cast<int>(currentBall->category),
		});

		const DirectX::SimpleMath::Vector3 position =
			player->GetPosition();
		if (heavyStacksConsumedOnStart > 0)
		{
			NotifyAxisResourceChanged(
				AxisResourceKind::Heavy,
				AxisResourceOwner::Player,
				heavyStacksAtShotStart,
				m_BattleState->heavyCollisions.stackCount,
				AxisResourceChangeReason::AbilityCost,
				currentBall->definitionId,
				false,
				position);
		}
		if (pierceStacksConsumedOnStart > 0 ||
			(pierceMinionFinisher && !pierceMinionLaunches.empty()))
		{
			NotifyAxisResourceChanged(
				AxisResourceKind::Pierce,
				AxisResourceOwner::Player,
				pierceStacksAtShotStart,
				m_BattleState->pierceTraces.stackCount,
				pierceMinionFinisher
					? AxisResourceChangeReason::Finisher
					: AxisResourceChangeReason::AbilityCost,
				currentBall->definitionId,
				pierceMinionFinisher && !pierceMinionLaunches.empty(),
				position);
		}
		const DirectX::SimpleMath::Vector3 velocity =
			player->GetVelocity();
		const std::vector<EnemyBall*> enemies =
			GameRuntime::World().GetComponents<EnemyBall>();
		nlohmann::json shotContext =
		{
			{ "selected_offer_index", GetSelectedBallOfferIndex() },
			{ "held_offer_index", GetHeldBallOfferIndex() },
			{ "selected_instance_id", currentBall->instanceId },
			{ "ball_category", BallCategoryId(currentBall->category) },
			{ "effective_attack", player->GetAttack() },
			{ "heavy_stacks_before", heavyStacksAtShotStart },
			{ "heavy_stacks_consumed_on_start",
				heavyStacksConsumedOnStart },
			{ "heavy_stack_gain_limit_per_turn",
				m_BattleState->heavyCollisions.gainLimitPerTurn },
			{ "heavy_stack_distance_per_stack",
				m_BattleState->heavyCollisions.distancePerStack },
			{ "pierce_stacks_before", pierceStacksAtShotStart },
			{ "pierce_stacks_consumed_on_start",
				pierceStacksConsumedOnStart },
			{ "pierce_stack_max", PierceTraceRules::MaxStackCount },
			{ "pierce_trace_count_before", pierceTraceCountAtShotStart },
			{ "pierce_minion_activation_attempted",
				pierceMinionActivationAttempted },
			{ "pierce_minions_planned",
				static_cast<int>(pierceMinionLaunches.size()) },
			{ "pierce_minion_finisher", pierceMinionFinisher },
			{ "reflection_stacks_before", reflectionStacksAtShotStart },
			{ "reflection_stacks_generated_on_start",
				reflectionStacksGeneratedOnStart },
			{ "offers", std::move(offers) },
			{ "mcp_telemetry", *m_PendingShotTelemetry },
		};
		std::vector<BalanceShotEnemySnapshot> shotEnemies;
		shotEnemies.reserve(enemies.size());
		for (std::size_t index = 0; index < enemies.size(); ++index)
		{
			EnemyBall* enemy = enemies[index];
			if (enemy == nullptr || enemy->IsDefeated())
			{
				continue;
			}
			const DirectX::SimpleMath::Vector3 enemyPosition =
				enemy->GetPosition();
			shotEnemies.push_back({
				reinterpret_cast<std::uintptr_t>(enemy),
				index,
				enemy->GetEnemyId(),
				enemy->GetHP(),
				enemy->GetMaxHP(),
				enemyPosition.x,
				enemyPosition.z,
			});
		}

		BalanceLogger::GetInstance().BeginShot(
			currentBall->definitionId,
			currentBall->upgradeLevel,
			velocity.Length(),
			position.x,
			position.y,
			position.z,
			velocity.x,
			velocity.y,
			velocity.z,
			player->GetHP(),
			CountAliveEnemies(enemies),
			m_BattleState->controller.GetDefeatedEnemyCount(),
			shotEnemies,
			shotContext);
		if (pierceMinionActivationAttempted)
		{
			for (std::size_t launchIndex = 0;
				launchIndex < pierceMinionLaunches.size();
				++launchIndex)
			{
				const auto& launch = pierceMinionLaunches[launchIndex];
				BallStatus minionStatus = currentBall->status;
				minionStatus.abilities = {};
				minionStatus.attack = launch.attack;
				minionStatus.radius *= launch.radiusScale;
				minionStatus.knockbackTransfer = launch.knockbackMultiplier;
				BallFactory::CreatePierceMinion(
					*this,
					minionStatus,
					launch.start,
					launch.direction,
					PierceTraceRules::MinionLaunchSpeed);
				const bool overcharged = launch.attack >
					PierceTraceRules::MinionBaseAttack ||
					launch.knockbackMultiplier > 1.0f;
				PublishGameEvent(AxisAbilityResolvedEvent{
					AxisResourceKind::Pierce,
					AxisAbilityAction::PierceMinionLaunched,
					launch.start,
					launch.start + launch.direction * 8.0f,
					launch.attack,
					static_cast<int>(launchIndex) + 1,
					0.0f,
					overcharged,
					pierceMinionFinisher,
					0,
					0,
					currentBall->definitionId,
					static_cast<int>(pierceMinionLaunches.size()), 0,
					pierceStacksConsumedOnStart, 0,
				});
			}
			RecordBalanceEvent("pierce_minions_launched", {
				{ "consumed", pierceStacksConsumedOnStart },
				{ "remaining", m_BattleState->pierceTraces.stackCount },
				{ "minion_count", static_cast<int>(pierceMinionLaunches.size()) },
				{ "finisher", pierceMinionFinisher },
			});
		}
		*m_PendingShotTelemetry = nlohmann::json::object();
	}

	m_RunController->Deck().MarkCurrentUsed();
	m_BattleState->controller.NotifyShotFired(
		currentBall != nullptr &&
		currentBall->category == BallCategory::Heavy);
}

import asyncio
from contextlib import asynccontextmanager
from datetime import timedelta
from types import SimpleNamespace
import unittest
from unittest.mock import AsyncMock, patch

from mcp.shared.exceptions import McpError
from mcp.types import ErrorData

import collect_fixed_balance_runs as collector
import mcp_client_session as connections


def response_timeout():
    return McpError(ErrorData(code=408, message="response deadline"))


class McpClientSessionTests(unittest.TestCase):
    def test_timeout_must_be_positive_finite_and_representable(self):
        for value in (0, -1, float("nan"), float("inf"), 1e100):
            with self.subTest(value=value), self.assertRaises(ValueError):
                connections.validate_response_timeout(value)
        self.assertEqual(connections.validate_response_timeout(0.25), 0.25)
        self.assertEqual(connections.DEFAULT_RESPONSE_TIMEOUT_SECONDS, 1800)

    def test_response_timeout_recognizes_wrapped_408_only(self):
        error = response_timeout()
        self.assertTrue(connections.is_mcp_response_timeout(error))
        self.assertTrue(connections.is_mcp_response_timeout(
            ExceptionGroup("transport", [ValueError("also preserved"), error])))
        self.assertFalse(connections.is_mcp_response_timeout(
            McpError(ErrorData(code=400, message="invalid action"))))
        self.assertFalse(connections.is_mcp_response_timeout(TimeoutError("socket")))

    def exercise_context(self, *, initialization_error=None, body_error=None):
        observations = {}
        client = SimpleNamespace(timeout=None)
        session = SimpleNamespace(initialize=AsyncMock(side_effect=initialization_error))

        @asynccontextmanager
        async def http_client(**kwargs):
            observations["http_options"] = kwargs
            client.timeout = kwargs["timeout"]
            try:
                yield client
            finally:
                observations["http_closed"] = True

        @asynccontextmanager
        async def transport(url, *, http_client):
            self.assertIs(http_client, client)
            observations["url"] = url
            try:
                yield ("read", "write", None)
            finally:
                # This is the point where the SDK transport sends DELETE.
                observations["delete_timeout"] = client.timeout

        @asynccontextmanager
        async def sdk_session(read, write, *, read_timeout_seconds):
            observations["streams"] = (read, write)
            observations["sdk_deadline"] = read_timeout_seconds
            try:
                yield session
            finally:
                observations["sdk_closed"] = True

        async def run():
            async with connections.open_mcp_session("http://localhost/mcp", 2.5) as active:
                self.assertIs(active, session)
                if body_error:
                    raise body_error

        with patch.object(connections.httpx, "AsyncClient", http_client), \
             patch.object(connections, "streamable_http_client", transport), \
             patch.object(connections, "ClientSession", sdk_session):
            try:
                asyncio.run(run())
            except BaseException as error:
                observations["error"] = error
        session.initialize.assert_awaited_once()
        self.assertEqual(observations["streams"], ("read", "write"))
        self.assertEqual(observations["sdk_deadline"], timedelta(seconds=2.5))
        timeout = observations["http_options"]["timeout"]
        self.assertEqual((timeout.connect, timeout.write, timeout.pool, timeout.read), (30, 30, 30, 2.5))
        self.assertTrue(observations["http_options"]["follow_redirects"])
        self.assertEqual(observations["delete_timeout"].read, 30)
        self.assertTrue(observations["sdk_closed"])
        self.assertTrue(observations["http_closed"])
        return observations

    def test_success_keeps_deadlines_and_closes_transport(self):
        self.assertNotIn("error", self.exercise_context())

    def test_body_failure_preserves_error_and_shortens_delete_timeout(self):
        error = response_timeout()
        self.assertIs(self.exercise_context(body_error=error)["error"], error)

    def test_initialize_failure_still_shortens_delete_timeout(self):
        error = response_timeout()
        self.assertIs(self.exercise_context(initialization_error=error)["error"], error)

    def test_write_response_timeout_does_not_send_confirmation_or_replay(self):
        session = SimpleNamespace(call_tool=AsyncMock(side_effect=response_timeout()))
        with self.assertRaises(McpError):
            asyncio.run(collector.call(session, "fire_shot", {"power": 8}))
        session.call_tool.assert_awaited_once_with("fire_shot", {"power": 8})

    def test_confirmation_response_timeout_is_not_swallowed(self):
        error = response_timeout()
        session = SimpleNamespace(call_tool=AsyncMock(side_effect=[ValueError("tool failed"), error]))
        with self.assertRaises(McpError) as raised:
            asyncio.run(collector.call(session, "choose_reward", {}))
        self.assertIs(raised.exception, error)
        self.assertEqual(session.call_tool.await_count, 2)

    def test_wrapped_response_timeout_aborts_existing_retry_loop(self):
        error = ExceptionGroup("transport exit", [response_timeout()])
        retry_events = []
        with patch.object(collector, "_run_mcp_session_operation", AsyncMock(side_effect=error)) as operation, \
             patch.object(collector.asyncio, "sleep", AsyncMock()) as sleep:
            with self.assertRaises(ExceptionGroup) as raised:
                asyncio.run(collector.run_mcp_operation_with_retries(
                    "http://localhost/mcp", "play_current_run", AsyncMock(),
                    max_attempts=5, on_retry=retry_events.append,
                    response_timeout_seconds=1.25,
                ))
        self.assertIs(raised.exception, error)
        operation.assert_awaited_once()
        self.assertEqual(operation.await_args.args[2], 1.25)
        sleep.assert_not_awaited()
        self.assertEqual(retry_events, [])


if __name__ == "__main__":
    unittest.main()

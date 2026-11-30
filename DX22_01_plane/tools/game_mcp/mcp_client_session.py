"""Finite response waits for collection clients, without changing SDK globals."""
from contextlib import asynccontextmanager
from datetime import timedelta
import math

import httpx
from mcp import ClientSession
from mcp.client.streamable_http import streamable_http_client
from mcp.shared.exceptions import McpError


DEFAULT_RESPONSE_TIMEOUT_SECONDS = 1800.0
HTTP_OPERATION_TIMEOUT_SECONDS = 30.0


def validate_response_timeout(seconds: float) -> float:
    seconds = float(seconds)
    if not math.isfinite(seconds) or seconds <= 0:
        raise ValueError("MCP response timeout must be positive and finite")
    try:
        timedelta(seconds=seconds)
    except OverflowError as error:
        raise ValueError("MCP response timeout exceeds timedelta range") from error
    return seconds


def is_mcp_response_timeout(error: BaseException) -> bool:
    """Include task-group wrappers without discarding any sibling exception."""
    if isinstance(error, McpError) and error.error.code == httpx.codes.REQUEST_TIMEOUT:
        return True
    nested = getattr(error, "exceptions", ())
    return isinstance(nested, tuple) and any(
        is_mcp_response_timeout(child) for child in nested
        if isinstance(child, BaseException)
    )


@asynccontextmanager
async def open_mcp_session(
    url: str,
    response_timeout_seconds: float = DEFAULT_RESPONSE_TIMEOUT_SECONDS,
):
    seconds = validate_response_timeout(response_timeout_seconds)
    timeout = httpx.Timeout(HTTP_OPERATION_TIMEOUT_SECONDS, read=seconds)
    async with httpx.AsyncClient(timeout=timeout, follow_redirects=True) as client:
        async with streamable_http_client(url, http_client=client) as streams:
            read_stream, write_stream, _ = streams
            try:
                async with ClientSession(
                    read_stream, write_stream,
                    read_timeout_seconds=timedelta(seconds=seconds),
                ) as session:
                    await session.initialize()
                    yield session
            finally:
                # The transport sends DELETE after leaving this body. It must
                # not inherit the long tool-response wait during shutdown.
                client.timeout = httpx.Timeout(HTTP_OPERATION_TIMEOUT_SECONDS)

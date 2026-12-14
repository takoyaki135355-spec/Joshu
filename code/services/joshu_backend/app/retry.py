"""Bounded retry helper for idempotent backend operations."""

from __future__ import annotations

import asyncio
import random
from dataclasses import dataclass
from typing import Awaitable, Callable, TypeVar

T = TypeVar("T")


@dataclass
class RetryPolicy:
    attempts: int = 3
    base_delay: float = 0.25
    max_delay: float = 2.0
    jitter: float = 0.2

    def delay_for(self, attempt: int) -> float:
        delay = min(self.max_delay, self.base_delay * (2 ** attempt))
        return delay + random.uniform(0, self.jitter)


class NotRetryable(RuntimeError):
    """Raised when an operation must not be retried (e.g. device command)."""


async def retry_idempotent(
    operation: Callable[[], Awaitable[T]], policy: RetryPolicy | None = None
) -> T:
    policy = policy or RetryPolicy()
    last_error: Exception | None = None
    for attempt in range(policy.attempts):
        try:
            return await operation()
        except NotRetryable:
            raise
        except Exception as exc:  # pragma: no cover - depends on provider
            last_error = exc
            if attempt + 1 >= policy.attempts:
                break
            await asyncio.sleep(policy.delay_for(attempt))
    assert last_error is not None
    raise last_error

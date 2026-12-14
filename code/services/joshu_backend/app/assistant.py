"""Session-only assistant context.

The firmware and backend never persist conversation text. Context lives for
the lifetime of one voice session and is cleared on end-of-session, errors and
server shutdown.
"""

from __future__ import annotations

from dataclasses import dataclass, field


@dataclass
class AssistantSession:
    request_id: str
    context: list[str] = field(default_factory=list)
    max_turns: int = 12

    def add_turn(self, text: str, max_chars: int = 2000) -> None:
        if not text:
            return
        self.context.append(text[:max_chars])
        # Keep only the most recent turns; the model needs minimal context.
        del self.context[: max(0, len(self.context) - self.max_turns)]

    def clear(self) -> None:
        self.context.clear()

    def __enter__(self) -> "AssistantSession":
        return self

    def __exit__(self, *exc_info: object) -> None:
        self.clear()

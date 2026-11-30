"""Per-language voices with fallback (used only when TTS_PROVIDER_AR / TTS_FALLBACK_* are set).

    English: TTS_PROVIDER            [-> TTS_FALLBACK_EN]
    Arabic : TTS_PROVIDER_AR or TTS_PROVIDER  [-> TTS_FALLBACK_AR]

Each answer is spoken by the first voice in its language's chain that produces the FIRST piece of
audio; if that voice refuses (terms not accepted, quota used up, key refused, timeout...), the next
one is tried. Every voice's audio is converted to one sample rate (24 kHz), which the robot is told
before the audio exists (serverless tickets). No voice is ever switched to a paid plan here: the
chain contains only what the owner configured.
"""
from __future__ import annotations

import logging
from typing import Iterator

from ..audio import resample
from .base import ProviderError, Speech, TextToSpeech

log = logging.getLogger("gateway.provider")


def chunks_of(tts: TextToSpeech, text: str, lang: str, voice: str | None = None) -> Iterator[Speech]:
    chunked = getattr(tts, "synthesize_chunks", None)
    if chunked is not None:
        yield from chunked(text, lang, voice)
    else:
        yield tts.synthesize(text, lang, voice)


def describe(tts: TextToSpeech, lang: str, voice: str | None = None) -> str:
    d = getattr(tts, "describe", None)
    if d is not None:
        return d(lang, voice)
    models = getattr(tts, "models", None)
    if isinstance(models, dict) and lang in models:
        voices = getattr(tts, "voices", {}) or {}
        return f"{models[lang]} voice={voices.get(lang, '-')}"
    return str(getattr(tts, "model", "") or "")


class MultilingualTTS:
    name = "multi"

    def __init__(self, chains: dict[str, list[TextToSpeech]], rate: int = 24000) -> None:
        if not chains.get("en") or not chains.get("ar"):
            raise ProviderError("tts chain needs English and Arabic voices", retryable=False)
        self.chains, self.rate = chains, rate

    @property
    def model(self) -> str:  # /healthz: provider names only, never keys
        return "; ".join(f"{lang}: " + " -> ".join(t.name for t in chain) for lang, chain in self.chains.items())

    def chain(self, language: str) -> list[TextToSpeech]:
        return self.chains["ar" if language == "ar" else "en"]

    def _fit(self, sp: Speech) -> Speech:
        return sp if sp.sample_rate == self.rate else Speech(resample(sp.pcm, sp.sample_rate, self.rate), self.rate)

    def synthesize_chunks(self, text: str, language: str, voice: str | None = None) -> Iterator[Speech]:
        lang = "ar" if language == "ar" else "en"
        last: ProviderError | None = None
        for i, tts in enumerate(self.chain(lang)):
            pieces = chunks_of(tts, text, lang, voice)
            try:
                first = next(pieces, None)
            except ProviderError as exc:
                last = exc
                log.warning("tts voice %d (%s) for %s failed: %s%s", i + 1, tts.name, lang, exc.code,
                            " - trying the next one" if i + 1 < len(self.chain(lang)) else "")
                continue
            if first is None:
                return
            yield self._fit(first)
            for sp in pieces:  # a later piece failing just ends the answer early (inside the provider)
                yield self._fit(sp)
            return
        raise last or ProviderError("tts_no_voice", retryable=False)

    def synthesize(self, text: str, language: str, voice: str | None = None) -> Speech:
        return Speech(b"".join(s.pcm for s in self.synthesize_chunks(text, language, voice)), self.rate)

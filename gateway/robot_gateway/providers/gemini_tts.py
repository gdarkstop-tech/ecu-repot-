"""Optional Arabic (and English) voice with the Gemini API text-to-speech (opt-in, uses GEMINI_API_KEY).

Why: Groq's Orpheus Arabic voice speaks the SAUDI dialect and needs its own terms acceptance in
the Groq console; Gemini TTS lists Egyptian Arabic. Enable it only for Arabic, as the primary
(TTS_PROVIDER_AR=gemini) or as a fallback (TTS_FALLBACK_AR=gemini).

    POST https://generativelanguage.googleapis.com/v1beta/interactions   (header x-goog-api-key)
    {"model": "gemini-3.8-flash-tts",
     "input": [{"type": "user_input", "content": [{"type": "text", "text": "..."}]}],
     "response_format": {"type": "audio", "mime_type": "audio/l16", "sample_rate": 24000},
     "generation_config": {"speech_config": [{"voice": "Kore", "language": "ar-EG"}]}}
    -> base64 audio in steps[].content[].data (raw 16-bit mono PCM at 24 kHz; WAV also accepted)

Request shape taken from Google's Gemini TTS documentation (Nov 2026); NOT yet verified against
the live service from this project. Free-tier availability and limits are set by Google and
change: check them in Google AI Studio. Note that on the free tier Google may use the text sent
for improving its products — the text here is the robot's reply, not the child's audio.
Errors map to the same codes as Groq (tts_auth_failed, tts_rate_limited...); nothing paid is
ever switched on automatically.
"""
from __future__ import annotations

import base64
import binascii
import logging
from typing import Any, Iterator

import httpx

from ..audio import decode_wav, limit_peak, resample, silence
from .base import ProviderError, Speech
from .groq_tts import speakable, split_for_speech
from .openai_compat import _check, _send

log = logging.getLogger("gateway.provider")

GEMINI_BASE_URL = "https://generativelanguage.googleapis.com/v1beta"
MAX_PIECE_CHARS = 300
MAX_AUDIO_B64 = 12_000_000
GAP_SECONDS = 0.12


def _find_audio(obj: Any, depth: int = 0) -> str | None:
    """The first base64 audio payload in the response (steps[].content[].data, or any nested
    object with type/mime_type 'audio...' and a 'data' string)."""
    if depth > 8:
        return None
    if isinstance(obj, dict):
        data = obj.get("data")
        kind = str(obj.get("type", "")) + " " + str(obj.get("mime_type", obj.get("mimeType", "")))
        if isinstance(data, str) and "audio" in kind:
            return data
        for key in ("steps", "content", "output_audio", "outputs", "parts", "inlineData", "inline_data"):
            if key in obj:
                hit = _find_audio(obj[key], depth + 1)
                if hit:
                    return hit
        for v in obj.values():
            if isinstance(v, (dict, list)):
                hit = _find_audio(v, depth + 1)
                if hit:
                    return hit
    elif isinstance(obj, list):
        for v in obj:
            hit = _find_audio(v, depth + 1)
            if hit:
                return hit
    return None


class GeminiTTS:
    name = "gemini"
    rate = 24000

    def __init__(self, api_key: str, *, model: str = "gemini-3.8-flash-tts",
                 voices: dict[str, str] | None = None, languages: dict[str, str] | None = None,
                 max_chunks: int = 2, base_url: str = GEMINI_BASE_URL,
                 transport: httpx.BaseTransport | None = None, timeout: float = 15.0) -> None:
        if not api_key:
            raise ProviderError("GEMINI_API_KEY missing for text-to-speech", retryable=False)
        self.key, self.model = api_key, model
        self.voices = {"en": "Kore", "ar": "Kore", **{k: v for k, v in (voices or {}).items() if v}}
        self.languages = {"en": "en-US", "ar": "ar-EG", **(languages or {})}
        self.max_chunks = max(1, min(int(max_chunks), 5))
        self.base_url, self.transport, self.timeout = base_url.rstrip("/"), transport, timeout

    def pieces(self, text: str, lang: str = "en") -> list[str]:
        return split_for_speech(speakable(text, lang), MAX_PIECE_CHARS)[: self.max_chunks]

    def _body(self, piece: str, lang: str, name: str | None = None) -> dict:
        voice: dict = {"voice": name or self.voices[lang]}
        if self.languages.get(lang):
            voice["language"] = self.languages[lang]
        return {"model": self.model,
                "input": [{"type": "user_input", "content": [{"type": "text", "text": piece}]}],
                "response_format": {"type": "audio", "mime_type": "audio/l16", "sample_rate": self.rate},
                "generation_config": {"speech_config": [voice]}}

    def _one(self, client: httpx.Client, piece: str, lang: str, name: str | None = None) -> bytes:
        r = _send(lambda: client.post("/interactions", json=self._body(piece, lang, name)), "tts", self.name, self.model)
        _check(r, "tts", self.name, self.model)
        try:
            b64 = _find_audio(r.json())
        except ValueError:
            b64 = None
        if not b64 or len(b64) > MAX_AUDIO_B64:
            log.warning("provider bad audio: provider=gemini what=tts model=%s (no audio in response)", self.model)
            raise ProviderError("tts_bad_audio", retryable=False)
        try:
            raw = base64.b64decode(b64, validate=False)
        except (binascii.Error, ValueError) as exc:
            raise ProviderError("tts_bad_audio", retryable=False) from exc
        if raw[:4] == b"RIFF":
            try:
                pcm, rate = decode_wav(raw)
            except ValueError as exc:
                raise ProviderError("tts_bad_audio", retryable=False) from exc
        else:
            pcm, rate = raw[: len(raw) - len(raw) % 2], self.rate  # raw 16-bit PCM at the rate we asked for
        if not pcm:
            raise ProviderError("tts_bad_audio", retryable=False)
        return limit_peak(resample(pcm, rate, self.rate))

    def voice_for(self, lang: str, pref: str | None) -> str:
        p = (pref or "").strip().lower()
        if p == "male":
            return "Charon"
        if p == "female":
            return "Kore"
        return self.voices[lang]

    def synthesize_chunks(self, text: str, language: str, voice: str | None = None) -> Iterator[Speech]:
        lang = "ar" if language == "ar" else "en"
        chosen = self.voice_for(lang, voice)
        pieces = self.pieces(text, lang)
        with httpx.Client(base_url=self.base_url, headers={"x-goog-api-key": self.key},
                          timeout=self.timeout, transport=self.transport) as client:
            for i, piece in enumerate(pieces):
                try:
                    pcm = self._one(client, piece, lang, chosen)
                except ProviderError:
                    if i == 0:
                        raise
                    log.warning("tts stopped after %d of %d pieces", i, len(pieces))
                    return
                yield Speech((silence(GAP_SECONDS, self.rate) if i else b"") + pcm, self.rate)

    def synthesize(self, text: str, language: str, voice: str | None = None) -> Speech:
        return Speech(b"".join(s.pcm for s in self.synthesize_chunks(text, language, voice)), self.rate)

    def describe(self, lang: str, voice: str | None = None) -> str:
        return f"{self.model} voice={self.voice_for('ar' if lang == 'ar' else 'en', voice)} " \
               f"lang={self.languages.get('ar' if lang == 'ar' else 'en') or '-'}"

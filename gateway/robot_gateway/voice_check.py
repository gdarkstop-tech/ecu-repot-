"""Voice check: why does (or doesn't) the robot speak a language? (POST /v1/diag/speech)

Tries each configured voice for one language with a short fixed sentence and reports, per voice:
the provider, model and voice names, whether audio came back, its length, and on failure the
provider's error CODE with a plain-language fix. Nothing secret is returned or logged (no key,
no provider message text). Each check costs one speech request of the provider's free quota, so
the endpoint is device-authenticated and rate-limited like a turn.

Typical results for Arabic on Groq Orpheus:
  tts_terms_required  -> accept the Arabic model's terms in the Groq console
  tts_rate_limited    -> the free daily speech quota is used up (try tomorrow / add a fallback)
  tts_auth_failed     -> GROQ_API_KEY refused
"""
from __future__ import annotations

import base64
import time

from .providers.base import ProviderError, TextToSpeech
from .providers.multilingual import chunks_of, describe

PHRASES = {"en": "Hello! I am BMO. Can you hear me?", "ar": "مرحبا! أنا بيمو. هل تسمعني؟"}

HINTS = {
    "tts_terms_required": "This model needs its terms accepted once: open console.groq.com, Playground, choose the "
                          "model named above and accept its terms (an org admin must do it). Then run this check again.",
    "tts_auth_failed": "The provider refused the API key: check the key in your Vercel environment variables "
                       "(GROQ_API_KEY / GEMINI_API_KEY) and redeploy.",
    "tts_rate_limited": "The free speech quota is used up for now (Groq Orpheus allows about 100 requests a day). "
                        "Try again later, or configure TTS_FALLBACK_AR / TTS_FALLBACK_EN.",
    "tts_model_not_found": "The model name is wrong or not available to this account: check GROQ_TTS_MODEL_AR / "
                           "GROQ_TTS_MODEL_EN / GEMINI_TTS_MODEL.",
    "tts_http_400": "The provider rejected the request (often a voice name that does not exist for this model, "
                    "or an unsupported language setting).",
    "tts_timeout": "The voice service did not answer in time; try again.",
    "tts_unreachable": "The voice service could not be reached from the gateway.",
    "tts_bad_audio": "The provider answered without usable audio.",
    "tts_no_speech": "This voice returned no audio (the mock voice is silent on purpose).",
}


def _chain(tts: TextToSpeech, lang: str) -> list[TextToSpeech]:
    chain = getattr(tts, "chain", None)
    return chain(lang) if callable(chain) else [tts]


def check_voices(tts: TextToSpeech, lang: str, include_audio: bool, voice: str | None = None) -> dict:
    lang = "ar" if lang == "ar" else "en"
    results = []
    audio_b64, audio_rate = None, 0
    for i, provider in enumerate(_chain(tts, lang)):
        item: dict = {"order": i + 1, "provider": provider.name, "model": describe(provider, lang, voice)}
        t0 = time.monotonic()
        try:
            first = next(chunks_of(provider, PHRASES[lang], lang, voice), None)
            if first is None or not first.pcm:
                raise ProviderError("tts_no_speech", retryable=False)
            item.update(ok=True, sample_rate=first.sample_rate,
                        duration_ms=int(len(first.pcm) / 2 / first.sample_rate * 1000))
            if include_audio and audio_b64 is None:
                audio_b64, audio_rate = base64.b64encode(first.pcm).decode("ascii"), first.sample_rate
        except ProviderError as exc:
            code = exc.code if exc.code.startswith("tts_") else "tts_config_error"
            item.update(ok=False, error=code, hint=HINTS.get(code, "See the gateway log for this error code."))
        item["ms"] = int((time.monotonic() - t0) * 1000)
        results.append(item)
    body: dict = {"lang": lang, "speaks": any(r["ok"] for r in results), "voices": results,
                  "note": "Audio heard here proves the gateway's voice works; the robot's speaker must still be "
                          "checked by listening to the robot."}
    if audio_b64:
        body["audio"] = {"format": "pcm_s16le", "sample_rate": audio_rate, "data": audio_b64}
    return body

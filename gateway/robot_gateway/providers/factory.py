"""Builds the configured providers. Switching provider is a configuration change only."""
from __future__ import annotations

from ..config import Settings
from .base import LanguageModel, ProviderError, SpeechToText, TextToSpeech
from .mock import MockLLM, MockSTT, MockTTS


def build_stt(s: Settings) -> SpeechToText:
    if s.stt_provider == "mock":
        return MockSTT()
    if s.stt_provider in ("groq", "openai", "openai_compatible"):
        import os

        from .openai_compat import STT_PRESETS, OpenAICompatibleSTT
        base, model, key_var, fmt = STT_PRESETS.get(s.stt_provider, ("", "", "", "json"))
        if s.stt_provider == "openai":
            base = s.openai_base_url or base
            model = s.stt_model or s.openai_stt_model
        else:
            model = s.stt_model or model
        return OpenAICompatibleSTT(
            base_url=s.stt_base_url or base,
            model=model,
            api_key=os.environ.get("STT_API_KEY") or (os.environ.get(key_var, "") if key_var else ""),
            response_format=s.stt_response_format or fmt,
            name=s.stt_provider,
        )
    raise ProviderError(f"unknown STT_PROVIDER {s.stt_provider!r}", retryable=False)


def build_llm(s: Settings) -> LanguageModel:
    if s.llm_provider == "mock":
        return MockLLM()
    if s.llm_provider == "groq":
        import os

        from .openai_compat import GROQ_BASE_URL, OpenAICompatibleLLM
        return OpenAICompatibleLLM(
            GROQ_BASE_URL, s.groq_llm_model, os.environ.get("GROQ_API_KEY", ""), "groq",
            params={"max_completion_tokens": s.llm_max_tokens, "temperature": s.llm_temperature},
            reasoning_effort=s.groq_reasoning_effort if s.groq_reasoning_effort in ("low", "medium", "high") else "",
        )
    if s.llm_provider == "anthropic":
        from .anthropic_llm import AnthropicLLM
        return AnthropicLLM(s.anthropic_model, s.anthropic_effort, s.anthropic_fallbacks,
                            max_tokens=s.anthropic_max_tokens)
    if s.llm_provider == "openai":
        from .openai_compat import OpenAILLM
        return OpenAILLM(s.openai_base_url, s.openai_llm_model)
    raise ProviderError(f"unknown LLM_PROVIDER {s.llm_provider!r}", retryable=False)


def build_tts(s: Settings) -> TextToSpeech:
    """One voice for both languages (TTS_PROVIDER), or per-language chains with fallback when
    TTS_PROVIDER_AR / TTS_FALLBACK_EN / TTS_FALLBACK_AR are set."""
    if not (s.tts_provider_ar or s.tts_fallback_en or s.tts_fallback_ar):
        return _build_one_tts(s.tts_provider, s)  # unchanged single-voice behaviour
    from .multilingual import MultilingualTTS
    made: dict[str, TextToSpeech] = {}

    def get(name: str) -> TextToSpeech:
        if name not in made:
            made[name] = _build_one_tts(name, s)
        return made[name]

    en = [get(s.tts_provider)] + ([get(s.tts_fallback_en)] if s.tts_fallback_en else [])
    ar = [get(s.tts_provider_ar or s.tts_provider)] + ([get(s.tts_fallback_ar)] if s.tts_fallback_ar else [])
    return MultilingualTTS({"en": _dedupe(en), "ar": _dedupe(ar)})


def _dedupe(chain: list[TextToSpeech]) -> list[TextToSpeech]:
    out: list[TextToSpeech] = []
    for t in chain:
        if all(t is not o for o in out):
            out.append(t)
    return out


def _build_one_tts(name: str, s: Settings) -> TextToSpeech:
    if name == "mock":
        return MockTTS()
    if name == "gemini":
        import os

        from .gemini_tts import GeminiTTS
        return GeminiTTS(os.environ.get("GEMINI_API_KEY", ""), model=s.gemini_tts_model,
                         voices={"en": s.gemini_tts_voice_en, "ar": s.gemini_tts_voice_ar},
                         languages={"ar": s.gemini_tts_language_ar}, max_chunks=s.groq_tts_max_chunks)
    if name == "groq":
        import os

        from .groq_tts import GroqOrpheusTTS
        return GroqOrpheusTTS(
            os.environ.get("GROQ_API_KEY", ""),
            models={"en": s.groq_tts_model_en, "ar": s.groq_tts_model_ar},
            voices={"en": s.groq_tts_voice_en, "ar": s.groq_tts_voice_ar},
            max_chunks=s.groq_tts_max_chunks,
        )
    if name == "espeak":
        from .espeak import EspeakTTS
        return EspeakTTS()
    if name == "openai":
        from .openai_compat import OpenAITTS
        return OpenAITTS(s.openai_base_url, s.openai_tts_model, s.openai_tts_voice)
    raise ProviderError(f"unknown text-to-speech provider {name!r}", retryable=False)

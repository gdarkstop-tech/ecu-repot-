"""Multilingual voices: per-language chains with fallback, the optional Gemini voice (MOCKED API),
and the /v1/diag/speech voice check. No real provider is called and no real key is used."""
import base64
import io
import json
import logging
import math
import struct
import wave

import httpx
from fastapi.testclient import TestClient

from conftest import AUTH, TOKEN
from test_llm_pipeline import FakeLLM
from robot_gateway.app import create_app
from robot_gateway.config import Settings
from robot_gateway.devices import DeviceRegistry, hash_token
from robot_gateway.providers.base import ProviderError, Speech
from robot_gateway.providers.factory import build_tts
from robot_gateway.providers.gemini_tts import GeminiTTS
from robot_gateway.providers.groq_tts import GroqOrpheusTTS
from robot_gateway.providers.mock import MockLLM, MockSTT
from robot_gateway.providers.multilingual import MultilingualTTS
from robot_gateway.speech import TicketSpeech
from robot_gateway.sealing import Sealer

FAKE_KEY = "gsk_FAKE_TEST_KEY_never_valid"


def tone_pcm(seconds=0.3, rate=24000, amp=6000) -> bytes:
    return b"".join(struct.pack("<h", int(amp * math.sin(2 * math.pi * 300 * i / rate)))
                    for i in range(int(seconds * rate)))


def wav_of(pcm: bytes, rate: int) -> bytes:
    buf = io.BytesIO()
    with wave.open(buf, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(rate)
        w.writeframes(pcm)
    return buf.getvalue()


class Voice:
    """A scripted voice: returns audio at `rate`, or raises the given provider error."""

    def __init__(self, name, rate=24000, error=None):
        self.name, self.rate, self.error, self.calls = name, rate, error, []

    def synthesize(self, text, language, voice=None):
        self.calls.append(language)
        self.voices_asked = getattr(self, "voices_asked", []) + [voice]
        if self.error:
            raise ProviderError(self.error, retryable=False)
        return Speech(tone_pcm(0.2, self.rate), self.rate)


# ------------------------------------------------------------------ router
def test_arabic_falls_back_when_the_first_voice_refuses_and_english_is_untouched():
    groq_ar = Voice("groq", error="tts_terms_required")
    gemini = Voice("gemini", rate=24000)
    groq_en = Voice("groq_en")
    tts = MultilingualTTS({"en": [groq_en], "ar": [groq_ar, gemini]})
    sp = tts.synthesize("مرحبا", "ar")
    assert sp.pcm and sp.sample_rate == 24000
    assert groq_ar.calls == ["ar"] and gemini.calls == ["ar"]
    tts.synthesize("hello", "en")
    assert groq_en.calls == ["en"] and gemini.calls == ["ar"]  # English never touches the Arabic chain


def test_every_voice_is_converted_to_one_rate_and_errors_surface_when_all_fail():
    tts = MultilingualTTS({"en": [Voice("a", rate=16000)], "ar": [Voice("b", error="tts_rate_limited"),
                                                                     Voice("c", error="tts_auth_failed")]})
    sp = tts.synthesize("hi", "en")
    assert sp.sample_rate == 24000 and abs(len(sp.pcm) / 2 / 24000 - 0.2) < 0.01  # 16 kHz -> 24 kHz
    try:
        tts.synthesize("مرحبا", "ar")
        raise AssertionError("expected an error")
    except ProviderError as exc:
        assert exc.code == "tts_auth_failed"
    assert "en: a" in tts.model and "ar: b -> c" in tts.model


def test_default_configuration_keeps_the_single_voice(monkeypatch):
    monkeypatch.setenv("GROQ_API_KEY", FAKE_KEY)
    assert isinstance(build_tts(Settings(tts_provider="groq")), GroqOrpheusTTS)  # unchanged behaviour
    monkeypatch.setenv("GEMINI_API_KEY", "fake-gemini")
    multi = build_tts(Settings(tts_provider="groq", tts_provider_ar="gemini", tts_fallback_ar="groq"))
    assert isinstance(multi, MultilingualTTS)
    assert [t.name for t in multi.chain("ar")] == ["gemini", "groq"]
    assert [t.name for t in multi.chain("en")] == ["groq"]
    assert multi.chain("en")[0] is multi.chain("ar")[1]  # one Groq client, not two


def test_serverless_tickets_use_the_router_rate():
    tts = MultilingualTTS({"en": [Voice("a")], "ar": [Voice("b", rate=22050)]})
    ts = TicketSpeech(tts, Sealer(b"k" * 32, "audio"), 120)
    info = ts.deliver("robot-1", "مرحبا بك يا صديقي", "ar")
    assert info["sample_rate"] == 24000
    pcm, rate = ts.fetch(info["path"].split("/")[3], "robot-1")
    assert rate == 24000 and isinstance(pcm, bytes) and len(pcm) > 0  # one body, never a stream


# ------------------------------------------------------------------ Gemini (mocked API)
class FakeGemini:
    def __init__(self, mode="l16"):
        self.mode, self.requests = mode, []

    def __call__(self, req: httpx.Request) -> httpx.Response:
        self.requests.append(req)
        if self.mode == "429":
            return httpx.Response(429, json={"error": {"code": 429, "status": "RESOURCE_EXHAUSTED",
                                                       "message": "quota for project 123456 exceeded"}})
        if self.mode == "401":
            return httpx.Response(403, json={"error": {"status": "PERMISSION_DENIED", "message": "bad key"}})
        if self.mode == "empty":
            return httpx.Response(200, json={"id": "x", "steps": []})
        pcm = tone_pcm(0.25)
        data = wav_of(pcm, 24000) if self.mode == "wav" else pcm
        return httpx.Response(200, json={"id": "int_1", "steps": [{"type": "model_output", "content": [
            {"type": "audio", "mime_type": "audio/l16", "data": base64.b64encode(data).decode()}]}]})


def gemini(fake, **kw):
    return GeminiTTS("fake-gemini-key", transport=httpx.MockTransport(fake), **kw)


def test_gemini_request_shape_egyptian_arabic_and_pcm_parsing():
    fake = FakeGemini()
    sp = gemini(fake).synthesize("أهلا يا صاحبي، عامل إيه؟", "ar")
    assert sp.sample_rate == 24000 and abs(len(sp.pcm) / 2 / 24000 - 0.25) < 0.01
    req = fake.requests[0]
    assert req.url.path.endswith("/v1beta/interactions")
    assert req.headers["x-goog-api-key"] == "fake-gemini-key" and "authorization" not in req.headers
    body = json.loads(req.content)
    assert body["model"] == "gemini-3.8-flash-tts"
    assert body["input"][0]["content"][0]["text"] == "أهلا يا صاحبي، عامل إيه؟"
    assert body["response_format"] == {"type": "audio", "mime_type": "audio/l16", "sample_rate": 24000}
    assert body["generation_config"]["speech_config"] == [{"voice": "Kore", "language": "ar-EG"}]


def test_gemini_wav_answers_and_errors_map_to_codes(caplog):
    assert gemini(FakeGemini("wav")).synthesize("hello", "en").pcm
    caplog.set_level(logging.INFO)
    for mode, code in (("429", "tts_rate_limited"), ("401", "tts_auth_failed"), ("empty", "tts_bad_audio")):
        try:
            gemini(FakeGemini(mode)).synthesize("hello", "en")
            raise AssertionError("expected an error")
        except ProviderError as exc:
            assert exc.code == code
    assert "fake-gemini-key" not in caplog.text and "123456" not in caplog.text  # no key, no provider text


def test_gemini_language_can_be_omitted():
    fake = FakeGemini()
    gemini(fake, languages={"ar": ""}).synthesize("مرحبا", "ar")
    assert json.loads(fake.requests[0].content)["generation_config"]["speech_config"] == [{"voice": "Kore"}]


# ------------------------------------------------------------------ the voice check endpoint
def client_with(tts) -> TestClient:
    reg = DeviceRegistry(None, f"robot-1:{hash_token(TOKEN)}")
    return TestClient(create_app(Settings(), stt=MockSTT(), llm=MockLLM(), tts=tts, registry=reg,
                                 stateless=True, context_secret=b"s" * 32))


def test_voice_check_names_the_reason_and_the_fix(caplog):
    caplog.set_level(logging.INFO)
    tts = MultilingualTTS({"en": [Voice("groq")], "ar": [Voice("groq", error="tts_terms_required"), Voice("gemini")]})
    c = client_with(tts)
    b = c.post("/v1/diag/speech", headers=AUTH, json={"lang": "ar", "audio": True}).json()
    assert b["lang"] == "ar" and b["speaks"] is True
    first, second = b["voices"]
    assert first["ok"] is False and first["error"] == "tts_terms_required" and "accept" in first["hint"]
    assert second["ok"] is True and second["provider"] == "gemini" and second["duration_ms"] > 100
    assert b["audio"]["sample_rate"] == 24000 and base64.b64decode(b["audio"]["data"])
    assert "robot's speaker must still be checked" in b["note"]
    assert TOKEN not in caplog.text


def test_voice_check_with_real_groq_client_and_mocked_api_terms_error():
    def fake(req: httpx.Request) -> httpx.Response:
        body = json.loads(req.content)
        if body["model"] == "canopylabs/orpheus-arabic-saudi":
            return httpx.Response(400, json={"error": {"message": "The model requires terms acceptance",
                                                       "type": "invalid_request_error",
                                                       "code": "model_terms_required"}})
        return httpx.Response(200, content=wav_of(tone_pcm(0.2), 24000), headers={"content-type": "audio/wav"})

    groq = GroqOrpheusTTS(FAKE_KEY, transport=httpx.MockTransport(fake))
    c = client_with(groq)
    ar = c.post("/v1/diag/speech", headers=AUTH, json={"lang": "ar"}).json()
    assert ar["speaks"] is False and ar["voices"][0]["error"] == "tts_terms_required"
    assert "orpheus-arabic-saudi" in ar["voices"][0]["model"] and "fahad" in ar["voices"][0]["model"]
    en = c.post("/v1/diag/speech", headers=AUTH, json={"lang": "en"}).json()
    assert en["speaks"] is True and "audio" not in en  # audio only when asked for
    assert FAKE_KEY not in json.dumps(ar) + json.dumps(en)


def test_voice_check_needs_a_device_token_and_a_valid_language():
    c = client_with(Voice("x"))
    assert c.post("/v1/diag/speech", json={"lang": "ar"}).status_code == 401
    assert c.post("/v1/diag/speech", headers=AUTH, json={"lang": "fr"}).status_code == 400
    assert c.post("/v1/diag/speech", headers=AUTH, content=b"not json").status_code == 400


# ------------------------------------------------------------------ Arabic text the voice can say
def test_arabic_laugh_runs_and_stretched_letters_are_made_speakable():
    from robot_gateway.providers.groq_tts import speakable
    cases = {
        "ها ها ها! هذا وجهي الضاحك!": "هذا وجهي الضاحك!",
        "هه هه هه... هذا وجهي الشقي!": "هذا وجهي الشقي!",
        "هي هي هي! توقف، هذا يدغدغني!": "توقف، هذا يدغدغني!",
        "هههههه جميل": "جميل",
        "واااه! هذا وجهي الباكي!": "واه! هذا وجهي الباكي!",
        "آآه... هذا وجهي النعسان.": "آه... هذا وجهي النعسان.",
    }
    for src, want in cases.items():
        assert speakable(src, "ar") == want, src
    for keep in ("أنا بخير، شكراً لك. كيف كان يومك اليوم؟", "ممل جدا", "هيا نلعب", "هو ولد شاطر", "هاه؟ محتار"):
        assert speakable(keep, "ar") == keep  # ordinary words are never touched
    assert speakable("Ha ha ha! This is my laughing face!", "en") == "Ha ha ha! This is my laughing face!"


def test_groq_arabic_request_never_contains_a_laugh_run():
    seen = []

    def fake(req: httpx.Request) -> httpx.Response:
        seen.append(json.loads(req.content)["input"])
        return httpx.Response(200, content=wav_of(tone_pcm(0.2), 24000), headers={"content-type": "audio/wav"})

    tts = GroqOrpheusTTS(FAKE_KEY, transport=httpx.MockTransport(fake))
    tts.synthesize("ها ها ها! هذا وجهي الضاحك!", "ar")
    tts.synthesize("Ha ha ha! This is my laughing face!", "en")
    assert seen == ["هذا وجهي الضاحك!", "Ha ha ha! This is my laughing face!"]


# ------------------------------------------------------------------ male / female voice choice + preview
def test_groq_voice_choice_by_gender_or_name():
    seen = []

    def fake(req: httpx.Request) -> httpx.Response:
        seen.append(json.loads(req.content)["voice"])
        return httpx.Response(200, content=wav_of(tone_pcm(0.2), 24000), headers={"content-type": "audio/wav"})

    tts = GroqOrpheusTTS(FAKE_KEY, transport=httpx.MockTransport(fake))
    for lang, pref in (("ar", None), ("ar", "male"), ("ar", "female"), ("ar", "sultan"), ("ar", "troy"),
                       ("en", None), ("en", "female"), ("en", "daniel"), ("en", "<script>")):
        tts.synthesize("hello" if lang == "en" else "مرحبا", lang, pref)
    # default male; gender picks that gender; a name of THIS language is used; anything else = default
    assert seen == ["fahad", "fahad", "lulwa", "sultan", "fahad", "troy", "hannah", "daniel", "troy"]
    configured_female = GroqOrpheusTTS(FAKE_KEY, voices={"ar": "noura"})
    assert configured_female.voice_for("ar", "female") == "noura" and configured_female.voice_for("ar", "male") == "fahad"


def test_robot_voice_reaches_the_speech_and_survives_the_serverless_ticket():
    v = Voice("v")
    c = client_with(v)
    b = c.post("/v1/turns/text", headers={**AUTH, "X-Robot-Voice": "Female"}, json={"text": "make a laughing face"}).json()
    rel = b["audio"]["path"]
    assert c.get(rel, headers=AUTH).status_code == 200
    assert v.voices_asked[-1] == "female"  # header -> ticket -> synthesis on the audio GET
    c.post("/v1/turns/text", headers={**AUTH, "X-Robot-Voice": "rm -rf /"}, json={"text": "make a sad face"})
    path = c.post("/v1/turns/text", headers=AUTH, json={"text": "make a sad face"}).json()["audio"]["path"]
    c.get(path, headers=AUTH)
    assert v.voices_asked[-1] is None  # nothing / junk -> the gateway's default voice


def test_voice_preview_speaks_a_fixed_greeting_without_the_model():
    llm = FakeLLM("never")
    reg = DeviceRegistry(None, f"robot-1:{hash_token(TOKEN)}")
    v = Voice("v")
    c = TestClient(create_app(Settings(), stt=MockSTT(), llm=llm, tts=v, registry=reg, stateless=True,
                              context_secret=b"s" * 32))
    b = c.post("/v1/turns/text", headers=AUTH, json={"text": "", "preview": True, "lang": "ar", "voice": "sultan"}).json()
    assert b["source"] == "preview" and b["lang"] == "ar" and "بيمو" in b["reply_text"] and b["display"]["rtl"]
    c.get(b["audio"]["path"], headers=AUTH)
    assert v.voices_asked[-1] == "sultan" and llm.calls == []
    en = c.post("/v1/turns/text", headers=AUTH, json={"text": "", "preview": True, "lang": "en"}).json()
    assert en["reply_text"].startswith("Hi! I'm BMO")


def test_voice_check_can_try_a_specific_voice():
    def fake(req: httpx.Request) -> httpx.Response:
        return httpx.Response(200, content=wav_of(tone_pcm(0.2), 24000), headers={"content-type": "audio/wav"})

    c = client_with(GroqOrpheusTTS(FAKE_KEY, transport=httpx.MockTransport(fake)))
    for voice in ("abdullah", "fahad", "sultan", "lulwa", "noura", "aisha"):
        b = c.post("/v1/diag/speech", headers=AUTH, json={"lang": "ar", "voice": voice}).json()
        assert b["speaks"] and f"voice={voice}" in b["voices"][0]["model"]

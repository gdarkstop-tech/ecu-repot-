"""The model starts its answer with "[mood]": the robot's face, never spoken or shown as text."""
from robot_gateway.pipeline import SYSTEM_PROMPT, split_mood


def test_mood_tag_becomes_the_emotion_and_is_removed():
    assert split_mood("[sad] I'm sorry your dog is sick.") == ("sad", "I'm sorry your dog is sick.")
    assert split_mood("  [ Surprised ] Wow!") == ("surprised", "Wow!")
    assert split_mood("[curious]Volcanoes are openings.") == ("curious", "Volcanoes are openings.")


def test_missing_or_unknown_tag_is_happy():
    assert split_mood("Canberra is the capital of Australia.") == ("happy", "Canberra is the capital of Australia.")
    assert split_mood("[banana] hi") == ("happy", "hi")
    assert split_mood("") == ("happy", "")


def test_prompt_asks_for_facts_and_a_mood():
    p = SYSTEM_PROMPT.format(name="BMO", language="English", age=10)
    assert "real facts" in p and "[curious]" in p and "10-year-old" in p

"""
E2E tests for the JUCE assertion guard (conftest._fail_on_juce_assertions).

What bugs these tests catch:
- Failed jasserts in plugin or harness code only reaching the harness log, so
  a test passes while the plugin violates its own preconditions
- The harness built without JUCE_LOG_ASSERTIONS (assertions never counted)
"""

import pytest
from multiscoper_test_utils import MultiScoperTestClient


@pytest.mark.expects_juce_assertion
def test_a_failed_assertion_reaches_the_suite(client: MultiScoperTestClient):
    before = client.get_juce_assertions()
    assert before is not None

    assert client.trigger_juce_assertion()

    after = client.get_juce_assertions(after=before["count"])
    assert after["count"] == before["count"] + 1
    assert [a["sequence"] for a in after["assertions"]] == [before["count"] + 1]
    assert after["assertions"][0]["message"].startswith("JUCE Assertion failure in TestHttpServerDiagnostic.cpp:")


def test_only_assertions_after_the_given_number_are_listed(client: MultiScoperTestClient):
    count = client.get_juce_assertions()["count"]
    assert client.get_juce_assertions(after=count)["assertions"] == []
    assert client.get_juce_assertions()["assertions"] == [], "no list without after="

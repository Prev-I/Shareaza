import base64
import contextlib
import hashlib
import io
import os
import tempfile
import time
import unittest

import query_scenario as s
from peer import Peer
from tests.fake_client import FakeClient, hit

UTF8 = s.TEXT.encode("utf-8")
ANSI_NAME = s.FILE_NAME.encode("cp1252")


class CheckTest(unittest.TestCase):
    def check(self, answers, delay=0, start_limit=1, name=ANSI_NAME, other=None, **kw):
        """answers: the SHA-1 the fake client returns for each query text it knows, as bytes; other: the
        one it returns for any other text."""
        def answer(guid, text):
            time.sleep(delay)
            sha1 = answers.get(text, other)
            return [hit(guid, sha1, name)] if sha1 else []

        peer = Peer(0)
        self.client = FakeClient(peer.port, answer, **kw)
        self.addCleanup(self.client.join)
        self.addCleanup(peer.close)     # runs before join
        return s.check(peer, start_limit, 0.4)

    def test_the_names_words_are_what_the_scenario_needs(self):
        self.assertTrue(s.CONTROL.isascii())
        self.assertFalse(s.TEXT.isascii())
        self.assertFalse(s.OTHER.isascii())
        self.assertNotIn(s.OTHER, s.FILE_NAME)
        self.assertIn(s.CONTROL, s.FILE_NAME)
        self.assertIn(s.TEXT, s.FILE_NAME)

    def test_passes_when_both_queries_find_the_file(self):
        self.assertEqual(self.check({s.CONTROL.encode(): s.SHA1, UTF8: s.SHA1}), [])

    def test_asks_for_the_ascii_word_until_it_is_found(self):
        answers = {}
        original = s._finds

        def finds(peer, text, deadline):
            if len(self.client.queries) == 2:
                answers.update({s.CONTROL.encode(): s.SHA1, UTF8: s.SHA1})
            return original(peer, text, deadline)

        s._finds = finds
        self.addCleanup(setattr, s, "_finds", original)
        self.assertEqual(self.check(answers, start_limit=3), [])
        self.assertEqual(self.client.queries, [s.CONTROL.encode()] * 3 + [s.OTHER.encode(), UTF8])

    def test_fails_when_the_utf8_query_finds_nothing(self):
        problems = self.check({s.CONTROL.encode(): s.SHA1})
        self.assertEqual(len(problems), 1)
        self.assertIn(s.TEXT, problems[0])

    def test_fails_when_the_utf8_query_finds_another_file(self):
        problems = self.check({s.CONTROL.encode(): s.SHA1, UTF8: "A" * 32})
        self.assertEqual(len(problems), 1)
        self.assertIn(s.TEXT, problems[0])

    def test_fails_when_any_query_finds_the_file(self):
        problems = self.check({}, other=s.SHA1)
        self.assertEqual(len(problems), 1)
        self.assertIn(s.OTHER, problems[0])

    def test_fails_when_the_absent_word_finds_another_file(self):
        problems = self.check({s.CONTROL.encode(): s.SHA1, UTF8: s.SHA1, s.OTHER.encode(): "A" * 32})
        self.assertEqual(len(problems), 1)
        self.assertIn(s.OTHER, problems[0])

    def test_fails_when_the_profile_cannot_show_the_difference(self):
        # The name comes back in UTF-8 when the setting is on or the ANSI code page is UTF-8.
        problems = self.check({s.CONTROL.encode(): s.SHA1, UTF8: s.SHA1}, name=s.FILE_NAME.encode("utf-8"))
        self.assertEqual(len(problems), 1)
        self.assertIn("QueryHitUTF8", problems[0])

    def test_says_that_the_file_was_not_shared_in_time(self):
        problems = self.check({})
        self.assertEqual(len(problems), 1)
        self.assertIn(s.CONTROL, problems[0])

    def test_an_answer_after_the_start_limit_does_not_count(self):
        problems = self.check({s.CONTROL.encode(): s.SHA1, UTF8: s.SHA1}, delay=0.3, start_limit=0.1)
        self.assertEqual(len(problems), 1)
        self.assertIn(s.CONTROL, problems[0])

    def test_reports_a_handshake_that_failed(self):
        problems = self.check({}, status="GNUTELLA/0.6 503 Need an Ultrapeer")
        self.assertEqual(len(problems), 1)
        self.assertIn("503 Need an Ultrapeer", problems[0])


class CommandTest(unittest.TestCase):
    def test_prepare_writes_the_file_the_check_looks_for(self):
        with tempfile.TemporaryDirectory() as d:
            self.assertEqual(s.main(["", "prepare", d]), 0)
            self.assertEqual(os.listdir(d), ["vetrolungo \u00fcbergr\u00f6\u00dfen.txt"])
            with open(os.path.join(d, s.FILE_NAME), "rb") as f:
                self.assertEqual(base64.b32encode(hashlib.sha1(f.read()).digest()).decode(), s.SHA1)

    def test_check_exits_with_1_when_something_is_wrong(self):
        busy = Peer(0)
        self.addCleanup(busy.close)
        out = io.TextIOWrapper(io.BytesIO(), "utf-8")
        with contextlib.redirect_stdout(out):
            self.assertEqual(s.main(["", "check", str(busy.port)]), 1)

    def test_a_wrong_command_exits_with_2(self):
        with contextlib.redirect_stderr(io.StringIO()):
            self.assertEqual(s.main(["", "run", "x"]), 2)


if __name__ == "__main__":
    unittest.main()

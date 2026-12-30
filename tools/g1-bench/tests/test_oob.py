import contextlib
import io
import json
import os
import signal
import struct
import tempfile
import unittest
from unittest import mock

import benchfmt
import gnutella as g
import oob
from tests.test_report import hit_payload, msg_raw, muid

T0 = 1_000_000
UP = "198.51.100.1"


def message(t, addr, raw, out=False, udp=False, port=6346):
    flags = (benchfmt.TO if out else 0) | (benchfmt.UDP if udp else benchfmt.TCP) | benchfmt.IPV4
    return benchfmt.Message(t, flags, addr, port, raw)


def query(t, text, n, asks=False, up=UP, firewalled=False):
    # The flags' first byte: the mark 0x80 and OOB 0x04 (docs/design/2026-12-30-g1-oob-design.md).
    # 0x40 says that the sender is firewalled (QUERY_F_FIREWALLED in gtk-gnutella's search.h).
    payload = bytes([(0x84 if asks else 0x80) | (0x40 if firewalled else 0), 0]) + text.encode() + b"\0"
    return message(t, up, msg_raw(g.QUERY, payload, muid(n)), out=True)


def offer(t, n, host, version=3, count=5):
    # LIME/12: vendor, selector and version little-endian, then the results and a flags byte.
    payload = b"LIME" + struct.pack("<HH", 12, version) + bytes([count, 1])
    return message(t, "192.0.2.%d" % host, msg_raw(g.VENDOR_STD, payload, muid(n)), udp=True)


def claim(t, n, host, want=5):
    payload = b"LIME" + struct.pack("<HH", 11, 3) + bytes([want]) + b"\xc3\x82SO\x44abcd"
    return message(t, "192.0.2.%d" % host, msg_raw(g.VENDOR_STD, payload, muid(n)), out=True, udp=True)


def hit(t, n, host, udp=False, push=False, results=1):
    payload = hit_payload([("f%d" % i, i, None) for i in range(results)], (192, 0, 2, host), push=push)
    payload = payload[:-16] + muid(100 + host)
    return message(t, "192.0.2.%d" % host if udp else UP, msg_raw(g.HIT, payload, muid(n)), udp=udp)


def slot(query_text="linux", state="on", start=T0, round_=0):
    return {"query": query_text, "round": round_, "state": state, "start_ms": start}


def run_of(*records, state="on"):
    return oob.measure_run(oob.decode(records), slot(state=state))


class PlanTest(unittest.TestCase):
    def test_every_query_runs_once_in_each_state_and_each_round_mixes_them_evenly(self):
        plan = oob.plan(["q%d" % i for i in range(24)])
        self.assertEqual(len(plan), 72)
        for i in range(24):
            self.assertEqual({s for _, s, q in plan if q == "q%d" % i}, {"on", "off", "control"})
        for r in range(3):
            states = [s for n, s, _ in plan if n == r]
            self.assertEqual([states.count(s) for s in ("on", "off", "control")], [8, 8, 8])

    def test_the_rounds_keep_the_order_of_the_queries(self):
        plan = oob.plan(["a", "b", "c"])
        self.assertEqual([q for _, _, q in plan], ["a", "b", "c"] * 3)

    def test_a_session_has_24_queries_and_rounds_of_30_minutes(self):
        self.assertIsNone(oob.plan_problem(24, 75))
        self.assertIn("30 minutes", oob.plan_problem(24, 74))
        self.assertIn("24 queries", oob.plan_problem(23, 80))


class RunTest(unittest.TestCase):
    def test_counts_a_host_that_answered_through_an_ultrapeer(self):
        run = run_of(query(T0, "linux", 1), hit(T0 + 1000, 1, 1), hit(T0 + 1500, 1, 1), hit(T0 + 2000, 1, 2),
                     state="off")
        self.assertEqual(run.hosts, 2)

    def test_counts_a_host_that_answered_a_claim_of_version_3(self):
        run = run_of(query(T0, "linux", 1, asks=True), offer(T0 + 500, 1, 1), claim(T0 + 510, 1, 1),
                     hit(T0 + 3000, 1, 1, udp=True))
        self.assertEqual((run.hosts, run.other), (1, 0))

    def test_a_host_whose_reply_number_was_not_claimed_or_came_after_the_hit_is_apart(self):
        run = run_of(query(T0, "linux", 1, asks=True), offer(T0 + 500, 1, 1), hit(T0 + 3000, 1, 1, udp=True),
                     hit(T0 + 3000, 1, 2, udp=True), offer(T0 + 30_000, 1, 2), claim(T0 + 30_010, 1, 2))
        self.assertEqual((run.hosts, run.other, run.unclaimed), (0, 2, 1))

    def test_a_host_with_an_older_reply_number_or_none_is_apart(self):
        run = run_of(query(T0, "linux", 1, asks=True), offer(T0 + 500, 1, 1, version=2), claim(T0 + 510, 1, 1),
                     hit(T0 + 3000, 1, 1, udp=True), hit(T0 + 3000, 1, 2, udp=True))
        self.assertEqual((run.hosts, run.other), (0, 2))

    def test_a_firewalled_host_counts_only_when_it_also_answered_through_an_ultrapeer(self):
        records = [query(T0, "linux", 1, asks=True), offer(T0 + 500, 1, 1), claim(T0 + 510, 1, 1),
                   hit(T0 + 3000, 1, 1, udp=True, push=True)]
        run = run_of(*records)
        self.assertEqual((run.hosts, run.firewalled), (0, 1))
        run = run_of(*records, hit(T0 + 4000, 1, 1, push=True))
        self.assertEqual((run.hosts, run.firewalled), (1, 0))

    def test_hits_of_another_query_or_after_the_window_do_not_count(self):
        run = run_of(query(T0, "linux", 1), hit(T0 + 1000, 2, 1), hit(T0 + 120_001, 1, 2), state="off")
        self.assertEqual((run.hosts, run.late), (0, 1))

    def test_a_run_whose_queries_do_not_carry_its_state_is_not_valid(self):
        self.assertTrue(run_of(query(T0, "linux", 1, asks=True)).valid)
        self.assertFalse(run_of(query(T0, "linux", 1)).valid)
        self.assertFalse(run_of(query(T0, "linux", 1, asks=True), state="off").valid)
        self.assertFalse(run_of(query(T0, "linux", 1, asks=True), query(T0 + 9, "linux", 1, up="198.51.100.2")).valid)
        self.assertFalse(run_of(query(T0, "other", 1, asks=True)).valid)

    def test_a_clock_corrected_by_a_second_does_not_lose_the_query(self):
        run = run_of(query(T0 - 900, "linux", 1), hit(T0 + 1000, 1, 1), state="off")
        self.assertEqual((run.valid, run.hosts), (True, 1))

    def test_counts_the_ultrapeers_the_query_went_to(self):
        run = run_of(query(T0, "linux", 1), query(T0 + 9, "linux", 1, up="198.51.100.2"), state="off")
        self.assertEqual(run.ultrapeers, 2)

    def test_a_run_whose_queries_say_that_the_sender_is_firewalled_is_not_valid(self):
        self.assertFalse(run_of(query(T0, "linux", 1, asks=True, firewalled=True)).valid)
        self.assertFalse(run_of(query(T0, "linux", 1, firewalled=True), state="off").valid)

    def test_a_run_is_not_valid_when_an_ultrapeer_had_the_same_words_less_than_1700_seconds_before(self):
        def valid(before, up, text="linux"):
            old = query(T0, text, 7, up=up)
            session = oob.decode([old, query(T0 + before, "linux", 1), hit(T0 + before + 1000, 1, 1)])
            return oob.measure_run(session, slot(state="off", start=T0 + before)).valid
        self.assertFalse(valid(1_699_000, UP))
        self.assertTrue(valid(1_700_000, UP))
        self.assertTrue(valid(1_699_000, "198.51.100.2"))
        self.assertTrue(valid(1_699_000, UP, "other"))

    def test_an_open_search_sent_to_a_new_ultrapeer_is_not_part_of_the_run(self):
        # Search 7 is from an earlier round. It reaches a new ultrapeer after the run's own query.
        later = T0 + 2_000_000
        session = oob.decode([query(T0, "linux", 7, asks=True), query(later, "linux", 1),
                              query(later + 10_000, "linux", 1, up="198.51.100.2"),
                              query(later + 20_000, "linux", 7, up="198.51.100.2"),
                              hit(later + 30_000, 1, 1), hit(later + 30_000, 7, 2)])
        run = oob.measure_run(session, slot(state="off", start=later))
        self.assertEqual((run.valid, run.hosts, run.ultrapeers), (True, 1, 2))

    def test_times_a_hit_from_the_claim_before_it(self):
        run = run_of(query(T0, "linux", 1, asks=True), offer(T0 + 500, 1, 1), claim(T0 + 1000, 1, 1),
                     hit(T0 + 1500, 1, 1, udp=True), claim(T0 + 5000, 1, 1), hit(T0 + 5700, 1, 1, udp=True))
        self.assertEqual((run.first_ms, run.gaps_ms), ([500, 700], []))

    def test_counts_the_offers_by_version_and_times_the_hits_of_a_claim(self):
        run = run_of(query(T0, "linux", 1, asks=True), offer(T0 + 500, 1, 1), offer(T0 + 600, 1, 2, version=2),
                     claim(T0 + 1000, 1, 1), hit(T0 + 3500, 1, 1, udp=True), hit(T0 + 7500, 1, 1, udp=True))
        self.assertEqual(run.offers, {3: 1, 2: 1})
        self.assertEqual((run.first_ms, run.gaps_ms), ([2500], [4000]))


def counts(on, off, control, ups=(3, 3, 3), valid=True):
    """The three runs of a query, with these hosts."""
    return {s: oob.Run(h, 0, 0, 0, 0, u, valid, {}, [], [])
            for s, h, u in zip(("on", "off", "control"), (on, off, control), ups)}


class JudgeTest(unittest.TestCase):
    def judge(self, *queries, **kw):
        return oob.judge({"q%d" % i: q for i, q in enumerate(queries)}, **kw)

    def test_passes_at_the_bar(self):
        # 20 to 23 hosts is +15%.
        j = self.judge(*[counts(23, 20, 20)] * 16)
        self.assertEqual((j.status, j.counted), ("passed", 16))
        self.assertAlmostEqual(j.gain, 0.15)

    def test_fails_below_the_bar(self):
        self.assertEqual(self.judge(*[counts(22, 20, 20)] * 16).status, "failed")

    def test_fails_when_two_equal_runs_differ_as_much(self):
        self.assertEqual(self.judge(*[counts(24, 20, 16)] * 16).status, "failed")
        self.assertEqual(self.judge(*[counts(24, 20, 17)] * 16).status, "passed")

    def test_fails_when_fewer_than_70_percent_of_the_queries_gain(self):
        gain, same = counts(30, 20, 20), counts(20, 20, 20)
        self.assertEqual(self.judge(*[gain] * 14, *[same] * 6).status, "passed")
        self.assertEqual(self.judge(*[gain] * 13, *[same] * 7).status, "failed")

    def test_a_query_with_fewer_than_3_hosts_off_does_not_count(self):
        j = self.judge(*[counts(30, 20, 20)] * 16, counts(9, 2, 2))
        self.assertEqual(j.counted, 16)

    def test_a_query_sent_to_a_different_number_of_ultrapeers_does_not_count(self):
        j = self.judge(*[counts(30, 20, 20)] * 16, counts(30, 20, 20, ups=(3, 2, 3)))
        self.assertEqual(j.counted, 16)

    def test_a_query_with_a_run_that_is_not_valid_does_not_count(self):
        j = self.judge(*[counts(30, 20, 20)] * 16, counts(30, 20, 20, valid=False))
        self.assertEqual(j.counted, 16)

    def test_is_inconclusive_with_fewer_than_16_queries(self):
        j = self.judge(*[counts(30, 20, 20)] * 15)
        self.assertEqual(j.status, "inconclusive")
        self.assertIn("15", j.reasons[0])

    def test_is_inconclusive_when_the_session_has_a_problem(self):
        j = self.judge(*[counts(30, 20, 20)] * 16, problems=["gtk-gnutella held back 2 claims"])
        self.assertEqual((j.status, j.reasons), ("inconclusive", ["gtk-gnutella held back 2 claims"]))


class VerdictTest(unittest.TestCase):
    def test_needs_two_sessions_that_pass(self):
        self.assertEqual(oob.verdict(["passed", "passed"]), "build")
        self.assertEqual(oob.verdict(["passed", "failed"]), "close")
        self.assertEqual(oob.verdict(["failed", "failed"]), "close")
        self.assertEqual(oob.verdict(["passed", "inconclusive"]), "inconclusive")
        self.assertEqual(oob.verdict(["failed", "inconclusive"]), "inconclusive")
        self.assertEqual(oob.verdict(["passed"]), "inconclusive")

    def test_needs_sessions_12_hours_apart_with_other_ultrapeers(self):
        a, b, c, d = "abcd"
        half_day = 12 * 3600 * 1000
        self.assertIsNone(oob.dependence([(T0, {a, b, c}), (T0 + half_day, {a, d})]))
        self.assertIn("ultrapeers", oob.dependence([(T0, {a, b, c}), (T0 + half_day, {a, b, d})]))
        self.assertIn("12 hours", oob.dependence([(T0, {a}), (T0 + half_day - 1, {b})]))


GOOD = {"enable_guess": "FALSE", "enable_g2": "FALSE", "search_reissue_timeout": "0",
        "search_max_results": "100000", "configured_peermode": "{ 0: leaf node }",
        "current_peermode": "{ 0: leaf node }", "is_firewalled": "FALSE", "is_udp_firewalled": "FALSE",
        "send_oob_queries": "TRUE"}


class Shell:
    """gtk-gnutella's shell: its properties, a counter of held back claims, and the commands it got."""

    def __init__(self, throttled=(4, 4), **props):
        self.props = dict(GOOD, **props)
        self.throttled = list(throttled)
        self.commands = []

    def __call__(self, command):
        self.commands.append(command)
        word, _, rest = command.partition(" ")
        if word == "print":
            return "Value: %s\n" % self.props[rest]
        if word == "stats":
            return "oob_hits_claimed 9\noob_hits_throttled %d\n" % self.throttled.pop(0)
        if word == "set":
            name, value = rest.split()
            self.props[name] = value
        return "100 OK\n"


class DriveTest(unittest.TestCase):
    def drive(self, plan, shell, spacing=75):
        clock = [T0]

        def sleep(seconds):
            clock[0] += int(seconds * 1000)
        session = {}
        oob.drive(plan, spacing, shell, lambda: clock[0], sleep, session)
        return session, clock[0]

    def test_sets_the_state_before_each_search_and_puts_the_setting_back(self):
        shell = Shell()
        self.drive([(0, "on", "a"), (0, "off", "b"), (0, "control", "c")], shell)
        done = [c for c in shell.commands if c.startswith(("set", "search"))]
        self.assertEqual(done, ["set send_oob_queries TRUE", 'search add "a"', "set send_oob_queries FALSE",
                                'search add "b"', "set send_oob_queries FALSE", 'search add "c"',
                                "set send_oob_queries TRUE"])

    def test_records_the_slots_at_the_spacing_and_waits_for_the_last_window(self):
        session, end = self.drive([(0, "on", "a"), (0, "off", "b")], Shell())
        self.assertEqual(session["slots"], [slot("a", "on", T0), slot("b", "off", T0 + 75_000)])
        self.assertGreaterEqual(end, T0 + 75_000 + 120_000)

    def test_records_the_claims_held_back_in_the_session(self):
        session, _ = self.drive([(0, "on", "a")], Shell(throttled=(4, 6)))
        self.assertEqual(session["throttled"], 2)

    def test_refuses_a_client_that_is_not_set_up(self):
        for name, value in (("enable_guess", "TRUE"), ("enable_g2", "TRUE"), ("search_reissue_timeout", "3600"),
                            ("search_max_results", "1000"), ("current_peermode", "{ 2: ultra node }"),
                            ("configured_peermode", "{ 2: automatic }"), ("is_firewalled", "TRUE"),
                            ("is_udp_firewalled", "TRUE")):
            shell = Shell(**{name: value})
            with self.assertRaisesRegex(oob.ShellError, name):
                self.drive([(0, "on", "a")], shell)
            self.assertFalse([c for c in shell.commands if c.startswith(("set", "search"))])

    def test_keeps_the_searches_made_and_puts_the_setting_back_when_a_command_fails(self):
        class Broken(Shell):
            def __call__(self, command):
                if command == 'search add "b"':
                    raise oob.ShellError("no")
                return super().__call__(command)
        shell, session = Broken(), {}
        with self.assertRaisesRegex(oob.ShellError, "no"):
            oob.drive([(0, "off", "a"), (0, "off", "b")], 0, shell, lambda: T0, None, session)
        self.assertEqual(shell.commands[-1], "set send_oob_queries TRUE")
        self.assertEqual(session, {"slots": [slot("a", "off")], "throttled": None})

    def test_a_setting_that_cannot_be_put_back_is_reported_and_the_session_kept(self):
        class Broken(Shell):
            def __call__(self, command):
                if command == "set send_oob_queries TRUE":
                    raise oob.ShellError("no")
                return super().__call__(command)
        err = io.StringIO()
        with contextlib.redirect_stderr(err):
            session, _ = self.drive([(0, "off", "a")], Broken())
        self.assertEqual((len(session["slots"]), session["throttled"]), (1, 0))
        self.assertIn("send_oob_queries TRUE", err.getvalue())


class ReportTest(unittest.TestCase):
    def trace(self, *records, damaged=0):
        return benchfmt.TraceRead(list(records), 0, damaged, 0)

    def ends(self, *between):
        """The annotations of a capture that covers the session."""
        end = T0 + 4_200_000
        return ([benchfmt.Annotation(T0 - 5000, "start\tgtk-gnutella\t1.3")] + list(between)
                + [benchfmt.Annotation(end, "stop\t0\t0")])

    def session(self, **kw):
        return dict({"throttled": 0, "slots": [slot(state=s, start=T0 + i * 2_000_000, round_=i)
                                               for i, s in enumerate(("on", "off", "control"))]}, **kw)

    def records(self):
        out = []
        for i, asks in enumerate((True, False, False)):
            t = T0 + i * 2_000_000
            out += [query(t, "linux", 1 + i, asks), hit(t + 1000, 1 + i, 1), hit(t + 1000, 1 + i, 2),
                    hit(t + 1000, 1 + i, 3)]
        return self.ends() + out + [offer(T0 + 500, 1, 9), claim(T0 + 510, 1, 9), hit(T0 + 3000, 1, 9, udp=True)]

    def test_shows_each_query_and_the_verdict_without_addresses(self):
        text, status = oob.build_report([(self.trace(*self.records()), self.session())])
        self.assertIn("| linux | 4 | 3 | 3 | +33.3% | 0.0% | yes |", text)
        self.assertEqual(status, "inconclusive")
        for secret in ("192.0.2.", "198.51.100."):
            self.assertNotIn(secret, text)

    def test_a_damaged_capture_or_guess_traffic_makes_the_session_inconclusive(self):
        text, _ = oob.build_report([(self.trace(*self.records(), damaged=1), self.session())])
        self.assertIn("the capture is incomplete", text)
        keyed = bytes([0x80, 0]) + b"linux\0" + b"\xc3\x82QK\x44abcd"
        guess = message(T0 + 5, "192.0.2.7", msg_raw(g.QUERY, keyed, muid(50)), out=True, udp=True)
        text, _ = oob.build_report([(self.trace(*self.records(), guess), self.session())])
        self.assertIn("GUESS", text)

    def test_a_capture_that_does_not_cover_the_session_makes_it_inconclusive(self):
        whole = self.records()
        start, stop, rest = whole[0], whole[1], whole[2:]
        lost = benchfmt.Annotation(T0 + 9000, "dump-disabled\tdump_rx")
        for records in ([stop] + rest, [start] + rest, [start, lost, stop] + rest,
                        [start, benchfmt.Annotation(stop.time_ms, "stop\t3\t99")] + rest):
            text, _ = oob.build_report([(self.trace(*records), self.session())])
            self.assertIn("the capture is incomplete", text)
        # What happens after the last run does not matter.
        late = benchfmt.Annotation(stop.time_ms - 1, "dump-disabled\tcapture-error")
        text, _ = oob.build_report([(self.trace(start, late, stop, *rest), self.session())])
        self.assertNotIn("the capture is incomplete", text)

    def test_a_session_that_did_not_follow_the_plan_is_inconclusive(self):
        text, _ = oob.build_report([(self.trace(*self.records()), self.session())])
        self.assertIn("did not follow the plan", text)
        data = {"throttled": 0, "slots": [slot("q%d" % i, s, T0 + n * 75_000, r)
                                          for n, (r, s, i) in enumerate(oob.plan(range(24)))]}
        text, _ = oob.build_report([(self.trace(*self.records()), data)])
        self.assertNotIn("did not follow the plan", text)
        data["slots"][30]["start_ms"] -= 1
        text, _ = oob.build_report([(self.trace(*self.records()), data)])
        self.assertIn("did not follow the plan", text)

    def test_a_session_that_was_stopped_is_inconclusive(self):
        text, _ = oob.build_report([(self.trace(*self.records()), self.session(throttled=None))])
        self.assertIn("the session did not end", text)

    def test_shows_how_many_runs_said_that_the_sender_is_firewalled(self):
        records = self.ends() + [query(T0, "linux", 1, asks=True, firewalled=True)]
        text, _ = oob.build_report([(self.trace(*records), self.session())])
        self.assertIn("| Runs in which gtk-gnutella said that it is firewalled | 1 | 0 | 0 |", text)

    def test_held_back_claims_make_the_session_inconclusive(self):
        text, _ = oob.build_report([(self.trace(*self.records()), self.session(throttled=2))])
        self.assertIn("gtk-gnutella held back 2 claims", text)


class PickTest(unittest.TestCase):
    def test_keeps_the_queries_with_at_least_3_hosts_in_the_order_of_the_list(self):
        records = [query(T0, "few", 1), hit(T0 + 1, 1, 1), hit(T0 + 1, 1, 2)]
        for i, text in enumerate(("some", "many")):
            t = T0 + (i + 1) * 75_000
            records += [query(t, text, 2 + i)] + [hit(t + 1, 2 + i, h) for h in range(1, 4 + i)]
        slots = [slot(text, "off", T0 + i * 75_000) for i, text in enumerate(("few", "some", "many"))]
        self.assertEqual(oob.pick(oob.decode(records), slots, 24), ["some", "many"])
        self.assertEqual(oob.pick(oob.decode(records), slots, 1), ["some"])

    def test_leaves_out_a_query_that_was_sent_with_oob_on(self):
        records = [query(T0, "many", 1, asks=True)] + [hit(T0 + 1, 1, h) for h in range(1, 6)]
        self.assertEqual(oob.pick(oob.decode(records), [slot("many", "off")], 24), [])


class CommandTest(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.path = lambda name: os.path.join(folder.name, name)
        with open(self.path("queries.txt"), "w", encoding="utf-8") as f:
            f.write("".join("query%d\n" % i for i in range(24)))

    def drive(self, command, shell, out):
        err = io.StringIO()
        with mock.patch.object(oob, "run_shell", lambda gtkg, config, text: shell(text)), \
                mock.patch.object(oob.time, "sleep", side_effect=KeyboardInterrupt), contextlib.redirect_stderr(err):
            code = oob.main([command, "--queries", self.path("queries.txt"), "--gtkg", "x", "--config-dir", "x",
                             "--out", out])
        return code, err.getvalue()

    def test_an_interrupted_session_is_written_and_the_setting_put_back(self):
        shell = Shell()
        code, _ = self.drive("run", shell, self.path("new/s.json"))
        self.assertEqual(code, 130)
        with open(self.path("new/s.json"), encoding="utf-8") as f:
            session = json.load(f)
        self.assertEqual(([s["query"] for s in session["slots"]], session["throttled"]), (["query0"], None))
        self.assertEqual(shell.commands[-1], "set send_oob_queries TRUE")

    def test_sigterm_ends_a_session_like_an_interrupt(self):
        before = signal.getsignal(signal.SIGTERM)
        self.addCleanup(signal.signal, signal.SIGTERM, before)
        shell = Shell()
        with mock.patch.object(oob, "run_shell", lambda gtkg, config, text: shell(text)), \
                mock.patch.object(oob.time, "sleep", side_effect=lambda s: os.kill(os.getpid(), signal.SIGTERM)), \
                contextlib.redirect_stderr(io.StringIO()):
            code = oob.main(["run", "--queries", self.path("queries.txt"), "--gtkg", "x", "--config-dir", "x",
                             "--out", self.path("s.json")])
        self.assertEqual((code, os.path.exists(self.path("s.json"))), (130, True))
        self.assertEqual(shell.commands[-1], "set send_oob_queries TRUE")

    def test_an_existing_file_stops_it_before_the_first_command(self):
        shell = Shell()
        code, err = self.drive("run", shell, self.path("queries.txt"))
        self.assertEqual((code, shell.commands), (1, []))
        self.assertIn("already exists", err)

    def pick(self, end=T0 + 999_999, records=b""):
        with open(self.path("c.g1b"), "wb") as f:
            f.write(benchfmt.MAGIC + benchfmt.encode_annotation(T0 - 5000, "start\tgtk-gnutella\t1.3")
                    + records + benchfmt.encode_annotation(end, "stop\t0\t0"))
        with open(self.path("s.json"), "w", encoding="utf-8") as f:
            json.dump({"slots": [slot(state="off")], "throttled": 0}, f)
        err = io.StringIO()
        with contextlib.redirect_stderr(err):
            code = oob.main(["pick", "--capture", self.path("c.g1b"), "--slots", self.path("s.json"),
                             "--out", self.path("picked.txt")])
        self.assertEqual((code, os.path.exists(self.path("picked.txt"))), (1, False))
        return err.getvalue()

    def test_pick_refuses_a_pilot_with_too_few_queries(self):
        self.assertIn("only 0 queries", self.pick())

    def test_pick_says_when_the_sender_was_firewalled(self):
        sent = msg_raw(g.QUERY, bytes([0xC0, 0]) + b"linux\0", muid(1))
        err = self.pick(records=benchfmt.encode_message(T0 + 5, True, False, UP, 6346, sent))
        self.assertIn("gtk-gnutella said in 1 runs that it is firewalled", err)

    def test_pick_refuses_an_incomplete_capture_or_one_with_guess_queries(self):
        self.assertIn("the capture is incomplete", self.pick(end=T0 + 1000))
        guess = msg_raw(g.QUERY, bytes([0x80, 0]) + b"linux\0" + b"\xc3\x82QK\x44abcd", muid(50))
        self.assertIn("GUESS", self.pick(records=benchfmt.encode_message(T0 + 5, True, True, "192.0.2.7", 6346, guess)))


if __name__ == "__main__":
    unittest.main()

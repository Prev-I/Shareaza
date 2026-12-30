import contextlib
import io
import os
import tempfile
import unittest

import hostcache as hc
import hostcache_scenario as s

# The order in which the client saves its lists: G1, G2, eD2k, G1 (GnucDNA), BitTorrent, Kademlia, DC.
SAVED = [1, 2, 3, 1, 6, 7, 8]


def saved_by_the_client(change=None):
    """What a correct client writes after it loads the prepared file; change edits it first. A record
    goes into the next list of its protocol, one with no list nowhere."""
    waiting = hc.read(s.prepare())
    lists = [waiting.pop([p for p, _ in waiting].index(protocol)) for protocol in SAVED]
    if change:
        change(lists, waiting)
    return hc.write(lists)


class PrepareTest(unittest.TestCase):
    def test_has_a_filled_record_for_each_list(self):
        records = hc.read(s.prepare())
        self.assertEqual(sorted(p for p, _ in records if p in SAVED), sorted(SAVED))
        self.assertTrue(all(hosts for _, hosts in records))

    def test_has_a_record_with_no_list_before_other_records(self):
        protocols = [p for p, _ in hc.read(s.prepare())]
        stray = [i for i, p in enumerate(protocols) if p not in SAVED]
        self.assertEqual(len(stray), 1)
        self.assertLess(stray[0], len(protocols) - 1)

    def test_no_host_is_there_twice_or_can_be_reached(self):
        addresses = [h.address for _, hosts in hc.read(s.prepare()) for h in hosts]
        self.assertEqual(len(addresses), len(set(addresses)))
        self.assertTrue(all(a.startswith("192.0.2.") for a in addresses))


class CheckTest(unittest.TestCase):
    def test_accepts_what_a_correct_client_saves(self):
        self.assertEqual(s.check(saved_by_the_client()), [])

    def test_the_order_of_the_hosts_in_a_list_does_not_matter(self):
        self.assertEqual(s.check(saved_by_the_client(lambda l, _: [h.reverse() for _, h in l])), [])

    def test_reports_a_file_the_client_did_not_write(self):
        self.assertTrue(s.check(s.prepare()))

    def test_reports_two_lists_loaded_into_one(self):
        def change(lists, _):
            lists[0][1].extend(lists[3][1])
            lists[3][1].clear()
        self.assertTrue(s.check(saved_by_the_client(change)))

    def test_reports_two_lists_swapped(self):
        def change(lists, _):
            lists[0], lists[3] = lists[3], lists[0]
        self.assertTrue(s.check(saved_by_the_client(change)))

    def test_reports_a_kept_host_of_the_record_with_no_list(self):
        self.assertTrue(s.check(saved_by_the_client(lambda l, stray: l[1][1].extend(stray[0][1]))))

    def test_reports_records_loaded_by_their_place_in_the_file(self):
        def change(lists, _):
            known = [hosts for p, hosts in hc.read(s.prepare()) if p in SAVED]
            lists[:] = zip(SAVED, known)
        self.assertTrue(s.check(saved_by_the_client(change)))

    def test_reports_a_lost_and_an_added_host(self):
        self.assertTrue(s.check(saved_by_the_client(lambda l, _: l[6][1].pop())))
        self.assertTrue(s.check(saved_by_the_client(lambda l, _: l[2][1].append(hc.Host("198.51.100.1", 1)))))

    def test_reports_a_damaged_file(self):
        self.assertTrue(s.check(b"\x15\0\0\0"))


class CommandTest(unittest.TestCase):
    def test_check_exits_with_1_for_a_wrong_file_and_0_for_a_right_one(self):
        with tempfile.TemporaryDirectory() as d, contextlib.redirect_stdout(io.StringIO()):
            path = os.path.join(d, "HostCache.dat")
            self.assertEqual(s.main(["", "prepare", path]), 0)
            self.assertEqual(s.main(["", "check", path]), 1)
            with open(path, "wb") as f:
                f.write(saved_by_the_client())
            self.assertEqual(s.main(["", "check", path]), 0)


if __name__ == "__main__":
    unittest.main()

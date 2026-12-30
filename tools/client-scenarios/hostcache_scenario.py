#!/usr/bin/env python3
"""Scenario: the client loads each record of a saved host cache into its own list (#230, #234).

    hostcache_scenario.py prepare FILE    write the file the client starts with
    hostcache_scenario.py check FILE      check the file the client saved on exit

The prepared file has a record for each of the client's lists and one of a protocol that has no
list. A correct client saves its lists again, each with the hosts it had, and drops the other record.
The hosts are documentation addresses (192.0.2.0/24).
"""

import sys

import hostcache as hc

# The client's lists in the order CHostCache's constructor adds them, which is the order of the file.
LISTS = [("Gnutella", hc.G1), ("Gnutella2", hc.G2), ("eDonkey2000", hc.ED2K), ("Gnutella (GnucDNA)", hc.G1),
         ("BitTorrent", hc.BT), ("Kademlia", hc.KAD), ("DC++", hc.DC)]
HOSTS_PER_LIST = 2


def _hosts(record):
    first = 10 * (record + 1)
    return [hc.Host("192.0.2.%d" % (first + i), 6346) for i in range(HOSTS_PER_LIST)]


NO_LIST = (hc.HTTP, _hosts(len(LISTS)))


# The order of the lists' records in the prepared file: not the client's own, so that a client that
# goes by a record's place and not by its protocol fails. The two of Gnutella keep their order.
ORDER = [0, 6, 5, 3, 1, 4, 2]


def prepare():
    """The bytes of the file. The record with no list is the second one: when it is not read to its
    end, or takes the place of a list, the records after it show it."""
    records = [(LISTS[i][1], _hosts(i)) for i in ORDER]
    return hc.write(records[:1] + [NO_LIST] + records[1:])


def _keys(hosts):
    return sorted((h.address, h.port) for h in hosts)


def _names(keys):
    return ", ".join("%s:%d" % k for k in keys)


def check(data):
    """What is wrong with the file the client saved, as a list of sentences; empty when it is right."""
    if data == prepare():
        return ["the client did not write the file: it is still the prepared one"]
    try:
        records = hc.read(data)
    except hc.HostCacheError as e:
        return ["the file cannot be read: %s" % e]
    protocols = [protocol for protocol, _ in records]
    if protocols != [protocol for _, protocol in LISTS]:
        return ["the file has records of the protocols %s" % protocols]
    problems = []
    for i, ((name, _), (_, hosts)) in enumerate(zip(LISTS, records)):
        saved, expected = _keys(hosts), _keys(_hosts(i))
        lost = [k for k in expected if k not in saved]
        added = list(saved)
        for k in expected:
            if k in added:
                added.remove(k)
        if lost:
            problems.append("%s lost %s" % (name, _names(lost)))
        if added:
            problems.append("%s has %s, which is not its own" % (name, _names(added)))
    return problems


def main(argv):
    if len(argv) != 3 or argv[1] not in ("prepare", "check"):
        print(__doc__, file=sys.stderr)
        return 2
    if argv[1] == "prepare":
        with open(argv[2], "wb") as f:
            f.write(prepare())
        return 0
    with open(argv[2], "rb") as f:
        problems = check(f.read())
    for p in problems:
        print("host cache: " + p)
    if not problems:
        print("host cache: each list has its own hosts, and the record with no list is gone")
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))

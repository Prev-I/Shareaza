import contextlib
import io
import os
import socket
import struct
import tempfile
import unittest

from benchfmt import CTRL, MAGIC, TO, read_trace
import gtk_capture
from benchfmt import Annotation
from gtk_capture import (check_reply, convert_stream, parse_property_value,
                         refuse_if_filtered, refuse_if_g2, ShellError)

TCP, IPV4 = 0x02, 0x04
RAW_HEADER = bytes(range(16)) + bytes([0x00, 7, 1]) + struct.pack("<I", 5)
MESSAGE = RAW_HEADER + b"hello"


def dump_header(flags, ip, port):
    return bytes([flags]) + socket.inet_aton(ip) + bytes(12) + struct.pack(">H", port)


class ConvertStreamTest(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.TemporaryDirectory()
        self.addCleanup(self.dir.cleanup)

    def convert(self, data):
        out = bytearray()
        stats = convert_stream(io.BytesIO(data).read, out.extend, lambda: 1700000000000)
        path = os.path.join(self.dir.name, "t.g1b")
        with open(path, "wb") as f:
            f.write(MAGIC + bytes(out))
        return stats, bytes(out), read_trace([path])

    def test_rx_record(self):
        data = dump_header(TCP | IPV4, "192.0.2.10", 6346) + MESSAGE
        stats, _, trace = self.convert(data)
        self.assertEqual(stats.records, 1)
        self.assertFalse(stats.out_of_step)
        m = trace.records[0]
        self.assertFalse(m.outgoing)
        self.assertEqual((m.time_ms, m.addr, m.port, m.raw),
                         (1700000000000, "192.0.2.10", 6346, MESSAGE))

    def test_tx_record_drops_from(self):
        data = (dump_header(TCP | IPV4 | TO, "192.0.2.20", 6347)
                + dump_header(TCP | IPV4, "198.51.100.7", 6346) + MESSAGE)
        stats, _, trace = self.convert(data)
        self.assertEqual(stats.records, 1)
        m = trace.records[0]
        self.assertTrue(m.outgoing)
        self.assertEqual((m.addr, m.port, m.raw), ("192.0.2.20", 6347, MESSAGE))

    def test_ctrl_kept(self):
        data = (dump_header(TCP | IPV4 | TO | CTRL, "192.0.2.20", 6347)
                + dump_header(TCP | IPV4, "198.51.100.7", 6346) + MESSAGE)
        _, _, trace = self.convert(data)
        self.assertEqual(trace.records[0].flags, TCP | IPV4 | TO | CTRL)

    def test_oversize_out_of_step(self):
        big = RAW_HEADER[:19] + struct.pack("<I", 0x00200000)
        stats, out, _ = self.convert(dump_header(TCP | IPV4, "192.0.2.10", 6346) + big)
        self.assertTrue(stats.out_of_step)
        self.assertEqual((stats.records, out), (0, b""))

    def test_invalid_header_flags_out_of_step(self):
        good = dump_header(TCP | IPV4, "192.0.2.10", 6346) + MESSAGE
        for flags in (0x42 | IPV4, TCP | 0x01 | IPV4, IPV4, TCP, TCP | IPV4 | 0x08):
            stats, out, _ = self.convert(good + dump_header(flags, "192.0.2.11", 6346) + MESSAGE)
            self.assertEqual((stats.records, stats.out_of_step), (1, True), hex(flags))
            self.assertEqual(len(out), 9 + len(good) , hex(flags))

    def test_eof_mid_record(self):
        good = dump_header(TCP | IPV4, "192.0.2.10", 6346) + MESSAGE
        data = good + dump_header(TCP | IPV4, "192.0.2.11", 6346) + MESSAGE[:-2]
        stats, _, trace = self.convert(data)
        self.assertTrue(stats.out_of_step)
        self.assertEqual((stats.records, len(trace.records)), (1, 1))

    def test_clean_eof(self):
        stats, out, _ = self.convert(b"")
        self.assertEqual((stats.records, stats.out_of_step, out), (0, False, b""))


class ShellTest(unittest.TestCase):
    def test_parse_property_value(self):
        self.assertEqual(parse_property_value("Value: \"\"\n"), "")
        self.assertEqual(parse_property_value("Value: \"192.0.2.1\"\n"), "192.0.2.1")
        self.assertEqual(parse_property_value("Value: TRUE\n"), "TRUE")

    def test_parse_property_value_rejects_error(self):
        with self.assertRaises(ShellError):
            parse_property_value("500-Error for: \"print x\"\n500 Unknown property\n")

    def test_refuse_if_filtered(self):
        values = {"dump_rx_addrs": "", "dump_tx_from_addrs": "", "dump_tx_to_addrs": ""}
        refuse_if_filtered(lambda cmd: "Value: \"%s\"\n" % values[cmd.split()[1]])
        values["dump_tx_to_addrs"] = "198.51.100.1"
        with self.assertRaises(ShellError) as e:
            refuse_if_filtered(lambda cmd: "Value: \"%s\"\n" % values[cmd.split()[1]])
        self.assertIn("dump_tx_to_addrs", str(e.exception))

    def test_refuse_if_g2(self):
        refuse_if_g2(lambda cmd: "Value: FALSE\n")
        for on in ("TRUE", "", "1"):
            with self.assertRaises(ShellError) as e:
                refuse_if_g2(lambda cmd: "Value: %s\n" % on)
            self.assertIn("enable_g2", str(e.exception))
            self.assertIn("set enable_g2 FALSE", str(e.exception))

    def test_check_reply(self):
        self.assertEqual(check_reply("Value: TRUE\n"), "Value: TRUE\n")
        for bad in ("500-Error for: \"set x\"\n500 Unknown\n", "400 Bad\n"):
            with self.assertRaises(ShellError):
                check_reply(bad)


class CaptureTest(unittest.TestCase):
    def test_refuses_to_overwrite_an_existing_capture(self):
        with tempfile.TemporaryDirectory() as d:
            out = os.path.join(d, "o.g1b")
            with open(out, "wb") as f:
                f.write(b"earlier")
            calls = []
            with self.assertRaises(FileExistsError):
                gtk_capture.capture("unused", d, out, shell=calls.append, now_ms=lambda: 1)
            self.assertEqual(calls, [])
            self.assertEqual(os.listdir(d), ["o.g1b"])    # no FIFO was created
            with open(out, "rb") as f:
                self.assertEqual(f.read(), b"earlier")

    def test_refuses_while_g2_is_on(self):
        with tempfile.TemporaryDirectory() as d:
            out = os.path.join(d, "o.g1b")
            calls = []

            def shell(cmd):
                calls.append(cmd)
                if cmd == "print enable_g2":
                    return "Value: TRUE\n"
                return 'Value: ""\n'

            with self.assertRaises(ShellError) as e:
                gtk_capture.capture("unused", d, out, shell=shell, now_ms=lambda: 1)
            self.assertIn("enable_g2", str(e.exception))
            self.assertFalse(any(c.startswith("set") for c in calls))
            self.assertEqual(os.listdir(d), [])    # no FIFO, no capture file

    def test_g2_check_does_not_precede_the_existing_file_check(self):
        with tempfile.TemporaryDirectory() as d:
            out = os.path.join(d, "o.g1b")
            open(out, "wb").close()
            calls = []
            with self.assertRaises(FileExistsError):
                gtk_capture.capture("unused", d, out, shell=calls.append, now_ms=lambda: 1)
            self.assertEqual(calls, [])

    def run_capture(self, tx_goes_off):
        d = tempfile.TemporaryDirectory()
        self.addCleanup(d.cleanup)
        out = os.path.join(d.name, "o.g1b")
        state = {"prints": 0}

        def shell(cmd):
            if cmd == "print enable_g2":
                return "Value: FALSE\n"
            if cmd == "version":
                return "100 gtk-gnutella/1.2\n"
            if cmd.startswith("print dump_") and "packets" not in cmd:
                return 'Value: ""\n'
            if cmd.startswith("print"):
                state["prints"] += 1
                if state["prints"] > 6:
                    raise KeyboardInterrupt
                off = tx_goes_off and "transmitted" in cmd and state["prints"] > 2
                return "Value: %s\n" % ("FALSE" if off else "TRUE")
            return ""

        old_check, old_sleep = gtk_capture.CHECK_SECONDS, gtk_capture.time.sleep
        gtk_capture.CHECK_SECONDS = 0
        gtk_capture.time.sleep = lambda s: None
        try:
            gtk_capture.capture("unused", d.name, out, shell=shell, now_ms=lambda: 1)
        finally:
            gtk_capture.CHECK_SECONDS, gtk_capture.time.sleep = old_check, old_sleep
        return [r.text for r in read_trace([out]).records if isinstance(r, Annotation)]

    def test_one_direction_lost_is_reported_once(self):
        notes = self.run_capture(True)
        self.assertEqual(notes, ["start\tgtk-gnutella\tgtk-gnutella/1.2",
                                 "dump-disabled\ttx", "stop\t0\t0"])

    def test_error_ends_capture_with_a_cause_before_stop(self):
        d = tempfile.TemporaryDirectory()
        self.addCleanup(d.cleanup)
        out = os.path.join(d.name, "o.g1b")
        state = {"prints": 0}

        def shell(cmd):
            if cmd == "print enable_g2":
                return "Value: FALSE\n"
            if cmd == "version":
                return "100 gtk-gnutella/1.2\n"
            if cmd.startswith("print"):
                state["prints"] += 1
                if state["prints"] > 5:
                    raise ShellError("gone")
                return 'Value: ""\n' if "packets" not in cmd else "Value: TRUE\n"
            return ""

        old = gtk_capture.CHECK_SECONDS
        gtk_capture.CHECK_SECONDS = 0
        try:
            with self.assertRaises(ShellError):
                gtk_capture.capture("unused", d.name, out, shell=shell, now_ms=lambda: 1)
        finally:
            gtk_capture.CHECK_SECONDS = old
        notes = [r.text for r in read_trace([out]).records if isinstance(r, Annotation)]
        self.assertEqual(notes, ["start\tgtk-gnutella\tgtk-gnutella/1.2",
                                 "dump-disabled\tcapture-error", "stop\t0\t0"])

    def test_out_of_step_is_reported_with_its_cause(self):
        d = tempfile.TemporaryDirectory()
        self.addCleanup(d.cleanup)
        out = os.path.join(d.name, "o.g1b")
        state = {"prints": 0}

        def feed():
            fd = os.open(os.path.join(d.name, "packets_rx.dump"), os.O_WRONLY)
            try:
                os.write(fd, dump_header(TCP | IPV4, "192.0.2.10", 6346)
                         + RAW_HEADER[:19] + struct.pack("<I", 0x00200000))
            finally:
                os.close(fd)

        def shell(cmd):
            if cmd == "print enable_g2":
                return "Value: FALSE\n"
            if cmd == "version":
                return "100 gtk-gnutella/1.2\n"
            if cmd == "set %s TRUE" % gtk_capture.PROP_RX:
                feed()
            if cmd.startswith("print"):
                state["prints"] += 1
                if state["prints"] > 8:
                    raise KeyboardInterrupt
                return 'Value: ""\n' if "packets" not in cmd else "Value: TRUE\n"
            return ""

        old = gtk_capture.CHECK_SECONDS
        gtk_capture.CHECK_SECONDS = 0
        err = io.StringIO()
        try:
            with contextlib.redirect_stderr(err):
                gtk_capture.capture("unused", d.name, out, shell=shell, now_ms=lambda: 1)
        finally:
            gtk_capture.CHECK_SECONDS = old
        notes = [r.text for r in read_trace([out]).records if isinstance(r, Annotation)]
        self.assertEqual(notes, ["start\tgtk-gnutella\tgtk-gnutella/1.2",
                                 "dump-disabled\trx\tout-of-step", "stop\t0\t0"])
        self.assertIn("rx dump out of step after 0 records", err.getvalue())

    def test_no_loss_no_report(self):
        notes = self.run_capture(False)
        self.assertEqual([n.split("\t")[0] for n in notes], ["start", "stop"])


class SigtermTest(unittest.TestCase):
    def test_handler_raises_keyboard_interrupt(self):
        with self.assertRaises(KeyboardInterrupt):
            gtk_capture._on_sigterm(15, None)


if __name__ == "__main__":
    unittest.main()

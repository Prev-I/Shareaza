"""Converts gtk-gnutella's packet dumps to the G1 bench format.

gtk-gnutella writes every Gnutella message it sends or receives to a named
pipe. Each dump record starts with a 19-byte header that is the bench message
header (flags, 16 address bytes, port). A transmitted record carries two
headers, the destination (flag TO) and then the sender, and only the
destination is kept. The Gnutella message follows.
"""

import argparse
import os
import re
import signal
import stat
import subprocess
import struct
import sys
import threading
import time
from collections import namedtuple

from benchfmt import MAGIC, TO, encode_annotation, valid_flags

DUMP_HEADER = 19
GNUTELLA_HEADER = 23
MAX_PAYLOAD = 1 << 20
CHECK_SECONDS = 10

CaptureStats = namedtuple("CaptureStats", "records out_of_step")

PROP_RX = "dump_received_gnutella_packets"
PROP_TX = "dump_transmitted_gnutella_packets"
FILTER_PROPS = ("dump_rx_addrs", "dump_tx_from_addrs", "dump_tx_to_addrs")


class ShellError(Exception):
    pass


def convert_stream(read, write, now_ms):
    """Converts dump records from read(n) to bench records through write(bytes).

    read(n) returns n bytes, or fewer only at end of file. Stops at a clean
    end of file, or flags the stream out of step on a payload above 1 MiB or an
    end of file inside a record, or on a kept header whose flags the bench
    reader would reject.
    """
    records = 0
    while True:
        header = read(DUMP_HEADER)
        if not header:
            return CaptureStats(records, False)
        if len(header) < DUMP_HEADER:
            return CaptureStats(records, True)
        if not valid_flags(header[0]):
            return CaptureStats(records, True)
        if header[0] & TO:
            if len(read(DUMP_HEADER)) < DUMP_HEADER:
                return CaptureStats(records, True)
        gnutella = read(GNUTELLA_HEADER)
        if len(gnutella) < GNUTELLA_HEADER:
            return CaptureStats(records, True)
        length = struct.unpack("<I", gnutella[19:23])[0]
        if length > MAX_PAYLOAD:
            return CaptureStats(records, True)
        payload = read(length) if length else b""
        if len(payload) < length:
            return CaptureStats(records, True)
        write(struct.pack("<QB", now_ms(), 0) + header + gnutella + payload)
        records += 1


def parse_property_value(output):
    """Returns the value in the shell's reply to a print command."""
    for line in output.splitlines():
        if line.startswith("Value: "):
            value = line[len("Value: "):].strip()
            if len(value) >= 2 and value[0] == value[-1] == '"':
                value = value[1:-1]
            return value
    raise ShellError("unexpected shell reply: %r" % output.strip())


_ERROR_LINE = re.compile(r"^[45]\d\d[ -]")
_REPLY_CODE = re.compile(r"^\d{3}[ -]")


def check_reply(output):
    """Raises ShellError when the shell reports a rejected command."""
    for line in output.splitlines():
        if _ERROR_LINE.match(line):
            raise ShellError("shell: " + line.strip())
    return output


def run_shell(gtkg, config_dir, command):
    """Sends one command to a running gtk-gnutella and returns its output."""
    env = dict(os.environ, GTK_GNUTELLA_DIR=os.path.abspath(config_dir))
    try:
        done = subprocess.run([gtkg, "--shell"], input=command + "\n", env=env,
                              capture_output=True, text=True, timeout=30)
    except subprocess.TimeoutExpired:
        raise ShellError("%s --shell timed out on %r" % (gtkg, command))
    if done.returncode != 0:
        raise ShellError("%s --shell failed: %s" % (gtkg, done.stderr.strip()))
    return check_reply(done.stdout)


def refuse_if_filtered(shell):
    for name in FILTER_PROPS:
        value = parse_property_value(shell("print " + name))
        if value:
            raise ShellError("%s is not empty (%s): the dump would miss traffic"
                             % (name, value))


def refuse_if_g2(shell):
    value = parse_property_value(shell("print enable_g2"))
    if value != "FALSE":
        raise ShellError("enable_g2 is on (%s): gtk-gnutella must run G1 only, as Shareaza "
                         "does, and its G2 packets in the dump would break the capture; "
                         "run `set enable_g2 FALSE` in its shell" % (value or "empty"))


def _read_exact(fd):
    def read(n):
        chunks = []
        while n > 0:
            chunk = os.read(fd, n)
            if not chunk:
                break
            chunks.append(chunk)
            n -= len(chunk)
        return b"".join(chunks)
    return read


def _make_fifo(path):
    if os.path.lexists(path):
        if not stat.S_ISFIFO(os.lstat(path).st_mode):
            raise ShellError("%s exists and is not a FIFO" % path)
        return
    os.mkfifo(path, 0o600)


def _open_fifo(path):
    # gtk-gnutella opens the pipe without waiting, so a reader must exist first.
    # Holding a write end too keeps reads blocking instead of reporting end of
    # file whenever gtk-gnutella closes its side. Returns the read descriptor;
    # the write end stays open until the process exits.
    fd = os.open(path, os.O_RDONLY | os.O_NONBLOCK)
    os.open(path, os.O_WRONLY)
    os.set_blocking(fd, True)
    return fd


def _pump(fd, out, lock, now_ms, results, key):
    def write(data):
        with lock:
            if not out.closed:
                out.write(data)
                out.flush()

    results[key] = convert_stream(_read_exact(fd), write, now_ms)


def _annotate(out, lock, now_ms, text):
    with lock:
        if not out.closed:
            out.write(encode_annotation(now_ms(), text))
            out.flush()


def _guarded(shell, command):
    try:
        shell(command)
    except (ShellError, OSError) as e:
        sys.stderr.write("gtk_capture.py: %s failed: %s\n" % (command, e))


def capture(gtkg, config_dir, out_path, shell=None, now_ms=None):
    shell = shell or (lambda cmd: run_shell(gtkg, config_dir, cmd))
    now_ms = now_ms or (lambda: int(time.time() * 1000))
    if os.path.lexists(out_path):    # checked first: nothing is touched in gtk-gnutella
        raise FileExistsError("%s already exists; refusing to overwrite it" % out_path)
    refuse_if_filtered(shell)
    refuse_if_g2(shell)
    version = (shell("version").strip().splitlines() or ["unknown"])[0]
    version = _REPLY_CODE.sub("", version).replace("\t", " ")
    rx = os.path.join(config_dir, "packets_rx.dump")
    tx = os.path.join(config_dir, "packets_tx.dump")
    _make_fifo(rx)
    _make_fifo(tx)
    lock = threading.Lock()
    results = {}
    reported = set()
    props = {"rx": PROP_RX, "tx": PROP_TX}

    def lost(key, cause=None):
        if key not in reported:
            reported.add(key)
            _annotate(out, lock, now_ms,
                      "dump-disabled\t" + key + ("\t" + cause if cause else ""))

    def check():
        for key, prop in props.items():
            if parse_property_value(shell("print " + prop)) != "TRUE":
                lost(key)
        check_steps()

    def check_steps():
        for key, stats in list(results.items()):
            if stats.out_of_step and ("step", key) not in reported:
                reported.add(("step", key))
                sys.stderr.write("gtk_capture.py: %s dump out of step after %d records\n"
                                 % (key, stats.records))
                lost(key, "out-of-step")

    with open(out_path, "xb") as out:    # never truncates an earlier capture
        out.write(MAGIC)
        _annotate(out, lock, now_ms, "start\tgtk-gnutella\t" + version)
        try:
            for key, path in (("rx", rx), ("tx", tx)):
                threading.Thread(target=_pump,
                                 args=(_open_fifo(path), out, lock, now_ms, results, key),
                                 daemon=True).start()
            shell("set %s TRUE" % PROP_RX)
            shell("set %s TRUE" % PROP_TX)
            while True:
                time.sleep(CHECK_SECONDS)
                check()
        except KeyboardInterrupt:
            pass
        except BaseException:
            # Any other exit ends the capture early: say so before `stop`.
            _annotate(out, lock, now_ms, "dump-disabled\tcapture-error")
            raise
        finally:
            _guarded(shell, "set %s FALSE" % PROP_RX)
            _guarded(shell, "set %s FALSE" % PROP_TX)
            time.sleep(0.5)
            try:
                check_steps()
            finally:
                _annotate(out, lock, now_ms, "stop\t0\t0")
    return 0


def _on_sigterm(signum, frame):
    # Take the same clean stop path as Ctrl-C: dump properties off, `stop` written.
    raise KeyboardInterrupt


def main(argv):
    p = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    p.add_argument("--gtkg", required=True, help="gtk-gnutella binary")
    p.add_argument("--config-dir", required=True, help="its configuration directory")
    p.add_argument("--out", required=True, help="bench file to write")
    args = p.parse_args(argv)
    signal.signal(signal.SIGTERM, _on_sigterm)
    try:
        return capture(args.gtkg, args.config_dir, args.out)
    except (ShellError, OSError) as e:
        sys.stderr.write("gtk_capture.py: %s\n" % e)
        return 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))

import copy
import io
import json
import tempfile
import unittest
from contextlib import redirect_stderr
from pathlib import Path
from unittest import mock

import render

DATA = Path(__file__).resolve().parent / "testdata"
ISS = '#define Publisher     "Shareaza Development Team"\n#define Other "x"\n'


def good_release():
    return json.loads((DATA / "release-v2.7.11.7-previ.12.json").read_text())


def good_sums():
    return (DATA / "SHA256SUMS.txt").read_text()


class ParseTests(unittest.TestCase):
    def parse(self, release=None, sums=None, iss=ISS):
        return render.parse_release(release or good_release(), sums or good_sums(), iss)

    def test_good_release(self):
        r = self.parse()
        self.assertEqual((r.version, r.previ, r.tag), ("2.7.11.7", 12, "v2.7.11.7-previ.12"))
        self.assertEqual(r.date, "2026-12-07")
        self.assertEqual(r.arp_publisher, "Shareaza Development Team")
        self.assertEqual(r.x64.sha256, "bece73c0f6f28c4a9980a08b56d66e9cab47eb27ec7f122af1a7ee87b8b01c79")
        self.assertIn("Win32_Release", r.x86.url)

    def test_bad_tags(self):
        for tag in ("v2.7.11.7", "2.7.11.7-previ.12", "v2.7.11-previ.12", "v2.7.11.7-previ.x",
                    "v2.7.11.7-previ.12-rc1", None):
            rel = good_release()
            rel["tag_name"] = tag
            with self.assertRaisesRegex(render.Refused, "tag"):
                self.parse(rel)

    def test_missing_installer(self):
        for needle in ("_x64_Release_", "_Win32_Release_"):
            rel = good_release()
            rel["assets"] = [a for a in rel["assets"] if needle not in a["name"]]
            with self.assertRaisesRegex(render.Refused, "has no .* installer"):
                self.parse(rel)

    def test_symbols_archive_is_not_an_installer(self):
        rel = good_release()
        rel["assets"] = [a for a in rel["assets"] if "_x64_Release_" not in a["name"]]
        with self.assertRaises(render.Refused):
            self.parse(rel)

    def test_digest_disagrees_with_sums(self):
        rel = good_release()
        for a in rel["assets"]:
            if "_x64_Release_" in a["name"]:
                a["digest"] = "sha256:" + "0" * 64
        with self.assertRaisesRegex(render.Refused, "disagrees"):
            self.parse(rel)

    def test_missing_digest(self):
        rel = good_release()
        for a in rel["assets"]:
            a.pop("digest", None)
        with self.assertRaisesRegex(render.Refused, "no sha256 digest"):
            self.parse(rel)

    def test_installer_not_listed_in_sums(self):
        sums = "\n".join(l for l in good_sums().splitlines() if "Win32_Release" not in l)
        with self.assertRaisesRegex(render.Refused, "does not list"):
            self.parse(sums=sums)

    def test_malformed_sums(self):
        with self.assertRaisesRegex(render.Refused, "not '<sha256>"):
            self.parse(sums=good_sums() + "garbage\n")

    def test_draft_and_prerelease(self):
        for flag in ("draft", "prerelease"):
            rel = good_release()
            rel[flag] = True
            with self.assertRaisesRegex(render.Refused, flag):
                self.parse(rel)

    def test_asset_for_another_version(self):
        rel = good_release()
        rel["assets"][0]["name"] = rel["assets"][0]["name"].replace("2.7.11.7", "2.7.11.6")
        with self.assertRaisesRegex(render.Refused, "tag is"):
            self.parse(rel)

    def test_publisher_missing(self):
        with self.assertRaisesRegex(render.Refused, "Publisher"):
            self.parse(iss="; nothing here\n")

    def test_publisher_after_unit_1(self):
        self.assertEqual(self.parse(iss='#define Publisher "Prev-I"\n').arp_publisher, "Prev-I")


class RenderTests(unittest.TestCase):
    def setUp(self):
        self.release = render.parse_release(good_release(), good_sums(), ISS)
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.out = Path(self.tmp.name)
        render.render(self.release, self.out)

    def text(self, rel):
        return (self.out / rel).read_text()

    def test_files_exist(self):
        base = "winget/manifests/p/Prev-I/Shareaza/2.7.11.7/Prev-I.Shareaza"
        for suffix in (".yaml", ".installer.yaml", ".locale.en-US.yaml"):
            self.assertTrue((self.out / (base + suffix)).is_file(), suffix)
        for rel in ("chocolatey/shareaza-previ/shareaza-previ.nuspec",
                    "chocolatey/shareaza-previ/tools/chocolateyinstall.ps1",
                    "chocolatey/shareaza-previ/tools/chocolateyuninstall.ps1",
                    "scoop/shareaza-previ.json"):
            self.assertTrue((self.out / rel).is_file(), rel)

    def test_winget_carries_the_arp_values(self):
        t = self.text("winget/manifests/p/Prev-I/Shareaza/2.7.11.7/Prev-I.Shareaza.installer.yaml")
        self.assertIn('Publisher: "Shareaza Development Team"', t)
        self.assertIn('DisplayName: "Shareaza 2.7.11.7"', t)
        self.assertEqual(t.count("ProductCode: Shareaza_is1"), 4)
        self.assertIn("BECE73C0F6F28C4A9980A08B56D66E9CAB47EB27EC7F122AF1A7EE87B8B01C79", t)

    def test_chocolatey_checksums_and_urls(self):
        t = self.text("chocolatey/shareaza-previ/tools/chocolateyinstall.ps1")
        self.assertIn("url64bit       = '" + self.release.x64.url, t)
        self.assertIn("checksum       = '" + self.release.x86.sha256, t)
        self.assertIn("/VERYSILENT /SUPPRESSMSGBOXES /NORESTART /SP-", t)
        nuspec = self.text("chocolatey/shareaza-previ/shareaza-previ.nuspec")
        self.assertIn("UNOFFICIAL", nuspec)
        self.assertIn("shares the install of an original Shareaza", nuspec)

    def test_scoop_manifest(self):
        m = json.loads(self.text("scoop/shareaza-previ.json"))
        self.assertEqual(m["version"], "2.7.11.7")
        self.assertEqual(m["architecture"]["64bit"]["hash"], self.release.x64.sha256)
        self.assertIn("$matchDate", m["autoupdate"]["architecture"]["64bit"]["url"])

    def test_rendering_twice_gives_the_same_files(self):
        again = Path(self.tmp.name) / "again"
        render.render(self.release, again)
        for p in self.out.rglob("*"):
            if p.is_file() and "again" not in p.parts:
                self.assertEqual(p.read_bytes(), (again / p.relative_to(self.out)).read_bytes())


class LoadTests(unittest.TestCase):
    def fakes(self, release):
        def get_json(url):
            self.assertTrue(url.endswith("/releases/tags/" + release["tag_name"]))
            return release

        def get_text(url):
            if url.endswith("SHA256SUMS.txt"):
                return good_sums()
            self.assertIn("contents/setup/scripts/main.iss?ref=" + release["tag_name"], url)
            return ISS
        return get_json, get_text

    def test_load(self):
        rel = good_release()
        r = render.load_release(rel["tag_name"], *self.fakes(rel))
        self.assertEqual(r.arp_publisher, "Shareaza Development Team")

    def test_missing_sums_asset(self):
        rel = good_release()
        rel["assets"] = [a for a in rel["assets"] if a["name"] != "SHA256SUMS.txt"]
        with self.assertRaisesRegex(render.Refused, "SHA256SUMS.txt"):
            render.load_release(rel["tag_name"], *self.fakes(rel))

    def test_bad_tag_argument_is_refused_before_any_fetch(self):
        boom = mock.Mock(side_effect=AssertionError("fetched"))
        with self.assertRaises(render.Refused):
            render.load_release("latest", boom, boom)

    def test_main_exits_non_zero_with_a_message(self):
        err = io.StringIO()
        with tempfile.TemporaryDirectory() as d, redirect_stderr(err):
            code = render.main(["render.py", "v1.0-previ.1", d])
        self.assertEqual(code, 2)
        self.assertIn("refused:", err.getvalue())


if __name__ == "__main__":
    unittest.main()

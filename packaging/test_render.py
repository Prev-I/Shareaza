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
        self.assertEqual(r.version, "2.7.11.7")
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
        symbols = [a for a in rel["assets"] if not a["name"].endswith(".exe") and a["name"] != "SHA256SUMS.txt"]
        self.assertTrue(symbols, "the test data has no non-installer archive")
        rel["assets"] = [a for a in rel["assets"] if a["name"].endswith((".exe", "SHA256SUMS.txt"))] + symbols
        r = self.parse(rel)
        self.assertNotIn(symbols[0]["name"], (r.x64.url, r.x86.url))
        self.assertTrue(r.x64.url.endswith(".exe") and r.x86.url.endswith(".exe"))
        # an archive named like an installer's symbols must not stand in for a missing installer
        rel["assets"] = symbols
        with self.assertRaisesRegex(render.Refused, "has no .* installer"):
            self.parse(rel)

    def test_duplicate_architecture(self):
        rel = good_release()
        x64 = next(a for a in rel["assets"] if "_x64_Release_" in a["name"])
        twin = dict(x64, name=x64["name"].replace("2026-12-07", "2026-12-06"))
        rel["assets"].append(twin)
        with self.assertRaisesRegex(render.Refused, "two x64 installers"):
            self.parse(rel)

    def test_installers_with_different_dates(self):
        rel = good_release()
        for a in rel["assets"]:
            if "_Win32_Release_" in a["name"]:
                a["name"] = a["name"].replace("2026-12-07", "2026-12-06")
                a["browser_download_url"] = a["browser_download_url"].replace("2026-12-07", "2026-12-06")
        sums = "\n".join(l.replace("Win32_Release_2026-12-07", "Win32_Release_2026-12-06")
                         for l in good_sums().splitlines())
        with self.assertRaisesRegex(render.Refused, "different dates"):
            self.parse(rel, sums=sums)

    def test_malformed_digest(self):
        for bad in ("sha256:abc", "sha256:" + "G" * 64, "sha256:" + "A" * 64, "md5:" + "0" * 32):
            rel = good_release()
            for a in rel["assets"]:
                if "_x64_Release_" in a["name"]:
                    a["digest"] = bad
            with self.assertRaisesRegex(render.Refused, "malformed digest|no sha256 digest"):
                self.parse(rel)

    def test_installer_url_must_be_the_release_download_url(self):
        for url in ("https://example.com/x.exe", None, "http://github.com/gnutella2-community/Shareaza/releases/download/"
                    "v2.7.11.7-previ.12/", "https://github.com/gnutella2-community/Shareaza/releases/download/"
                    "v2.7.11.6-previ.11/iShareaza_2.7.11.7_x64_Release_2026-12-07.exe"):
            rel = good_release()
            for a in rel["assets"]:
                if "_x64_Release_" in a["name"]:
                    a["browser_download_url"] = url
            with self.assertRaisesRegex(render.Refused, "download URL"):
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
        self.assertNotIn("ProductCode", t)
        self.assertIn("AppsAndFeaturesEntries", t)
        self.assertIn("BECE73C0F6F28C4A9980A08B56D66E9CAB47EB27EC7F122AF1A7EE87B8B01C79", t)

    def test_chocolatey_checksums_and_urls(self):
        t = self.text("chocolatey/shareaza-previ/tools/chocolateyinstall.ps1")
        self.assertIn("url64bit       = '" + self.release.x64.url, t)
        self.assertIn("checksum       = '" + self.release.x86.sha256, t)
        self.assertIn("/VERYSILENT /SUPPRESSMSGBOXES /NORESTART /SP-", t)
        nuspec = self.text("chocolatey/shareaza-previ/shareaza-previ.nuspec")
        self.assertIn("an unofficial continuation, not made by the original Shareaza team", nuspec)
        self.assertIn("shares the install of an original Shareaza", nuspec)

    def test_scoop_manifest(self):
        m = json.loads(self.text("scoop/shareaza-previ.json"))
        self.assertEqual(m["version"], "2.7.11.7")
        self.assertEqual(m["architecture"]["64bit"]["hash"], self.release.x64.sha256)
        self.assertIn("$matchDate", m["autoupdate"]["architecture"]["64bit"]["url"])

    def test_scoop_maps_32bit_to_the_win32_installer(self):
        m = json.loads(self.text("scoop/shareaza-previ.json"))
        self.assertEqual(m["architecture"]["32bit"]["url"], self.release.x86.url)
        self.assertEqual(m["architecture"]["32bit"]["hash"], self.release.x86.sha256)
        self.assertIn("_Win32_Release_", m["architecture"]["32bit"]["url"])
        self.assertIn("_x64_Release_", m["architecture"]["64bit"]["url"])
        self.assertIn("_Win32_Release_", m["autoupdate"]["architecture"]["32bit"]["url"])

    def test_scoop_names_and_cleanup(self):
        m = json.loads(self.text("scoop/shareaza-previ.json"))
        self.assertEqual(m["bin"], [["Shareaza.exe", "shareaza-previ"]])
        self.assertEqual(m["shortcuts"], [["Shareaza.exe", "Shareaza (Prev-I fork)"]])
        self.assertEqual(m["suggest"], {"vcredist": "extras/vcredist2022"})
        script = "\n".join(m["uninstaller"]["script"])
        self.assertIn("/UnregServer$s", script)
        self.assertIn("/s /u /n /i:user", script)
        self.assertIn('$regsvr32 = "$env:SystemRoot\\System32\\regsvr32.exe"', script)
        self.assertNotIn("regsvr32.exe -ArgumentList", script)
        self.assertNotIn("-FilePath regsvr32", script)
        self.assertIn("Stop-Process", script)
        self.assertIn("ImageViewer", script)
        self.assertIn("MediaPlayer", script)

    def test_scoop_uninstall_is_all_or_nothing(self):
        m = json.loads(self.text("scoop/shareaza-previ.json"))
        script = "\n".join(m["uninstaller"]["script"])
        self.assertIn(render.LIBID_SHAREAZA, script)
        self.assertIn(render.CLSID_APPLICATION, script)
        self.assertIn("HKCU:\\Software\\Classes", script)
        self.assertIn("HKLM:\\SOFTWARE\\Classes", script)
        self.assertIn("WOW6432Node\\CLSID", script)
        self.assertIn("\\0\\win32", script)
        self.assertIn("Shareaza_is1", script)
        self.assertIn("Software\\Magnet\\Handlers\\Shareaza", script)
        # The check precedes every unregistration, which sits in the one else branch.
        self.assertIn("if ($arp.Count -or $foreign.Count)", script)
        self.assertIn("Another Shareaza, or a Shareaza registration that is not this copy''s, is present", script)
        self.assertLess(script.index("$arp.Count -or $foreign.Count"), script.index("Invoke-Unregister $true"))
        self.assertEqual(script.count("Invoke-Unregister $"), 2)  # the two calls
        self.assertEqual(script.count("Start-Process"), 3)
        self.assertIn("throw 'Shareaza is registered for the machine (HKLM): run ''scoop uninstall'' or ''scoop update'' from an elevated shell.'", script)
        self.assertLess(script.index("throw 'Shareaza is registered"), script.index("Invoke-Unregister $true"))

    def test_scoop_uninstall_matches_paths_literally(self):
        m = json.loads(self.text("scoop/shareaza-previ.json"))
        script = "\n".join(m["uninstaller"]["script"])
        self.assertIn('StartsWith("$appRoot\\", [StringComparison]::OrdinalIgnoreCase)', script)
        self.assertNotIn("-like \"$appRoot", script)
        self.assertNotRegex(script, r"Test-Path (?!-LiteralPath)")
        self.assertIn("Test-Path -LiteralPath", script)

    def test_scoop_uninstall_names_what_it_stops_and_spares_explorer(self):
        m = json.loads(self.text("scoop/shareaza-previ.json"))
        script = "\n".join(m["uninstaller"]["script"])
        self.assertIn("Write-Host \"Stopping $($p.Name)", script)
        self.assertIn("-eq 'explorer'", script)
        self.assertLess(script.index("Write-Host \"Stopping"), script.index("Stop-Process"))

    def test_scoop_notes_mention_link_handlers(self):
        m = json.loads(self.text("scoop/shareaza-previ.json"))
        self.assertIn("link handlers (magnet:", " ".join(m["notes"]))

    def test_winget_description_mentions_data_removal(self):
        t = self.text("winget/manifests/p/Prev-I/Shareaza/2.7.11.7/Prev-I.Shareaza.locale.en-US.yaml")
        self.assertIn("Uninstalling removes Shareaza's settings and library data", t)

    def test_chocolatey_uninstall_tells_which_view_to_use(self):
        t = self.text("chocolatey/shareaza-previ/tools/chocolateyuninstall.ps1")
        self.assertIn("throw \"Shareaza is installed under $otherKey", t)
        self.assertIn("with --x86", t)
        self.assertIn("without --x86", t)

    def test_chocolatey_uninstall_reads_one_registry_view(self):
        t = self.text("chocolatey/shareaza-previ/tools/chocolateyuninstall.ps1")
        self.assertEqual(t.count("Shareaza_is1"), 3)
        self.assertNotIn("HKCU", t)
        self.assertIn("WOW6432Node", t)
        self.assertIn("settings and library data", self.text("chocolatey/shareaza-previ/shareaza-previ.nuspec"))

    def test_a_non_empty_outdir_is_refused(self):
        with self.assertRaisesRegex(render.Refused, "empty directory"):
            render.render(self.release, self.out)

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

    def test_tag_name_mismatch(self):
        rel = good_release()
        other = dict(rel, tag_name="v2.7.11.6-previ.11")
        with self.assertRaisesRegex(render.Refused, "GitHub returned"):
            render.load_release("v2.7.11.7-previ.12", lambda url: other, lambda url: "")

    def test_sums_url_is_validated(self):
        rel = good_release()
        for a in rel["assets"]:
            if a["name"] == "SHA256SUMS.txt":
                a["browser_download_url"] = "https://example.com/SHA256SUMS.txt"
        with self.assertRaisesRegex(render.Refused, "download URL"):
            render.load_release(rel["tag_name"], *self.fakes(rel))

    def test_bad_tag_argument_is_refused_before_any_fetch(self):
        boom = mock.Mock(side_effect=AssertionError("fetched"))
        with self.assertRaises(render.Refused):
            render.load_release("latest", boom, boom)

    def test_main_refuses_a_non_empty_outdir_before_any_fetch(self):
        boom = mock.Mock(side_effect=AssertionError("fetched"))
        err = io.StringIO()
        with tempfile.TemporaryDirectory() as d, redirect_stderr(err), \
                mock.patch.object(render, "fetch_json", boom), mock.patch.object(render, "load_release", boom):
            (Path(d) / "stale").write_text("x")
            code = render.main(["render.py", "v2.7.11.7-previ.12", d])
        self.assertEqual(code, 2)
        self.assertIn("empty directory", err.getvalue())

    def test_main_exits_non_zero_with_a_message(self):
        err = io.StringIO()
        with tempfile.TemporaryDirectory() as d, redirect_stderr(err):
            code = render.main(["render.py", "v1.0-previ.1", d])
        self.assertEqual(code, 2)
        self.assertIn("refused:", err.getvalue())


if __name__ == "__main__":
    unittest.main()

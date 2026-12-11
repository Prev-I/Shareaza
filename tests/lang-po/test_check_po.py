import os
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import check_po  # noqa: E402

SPECS = "% specifiers or | separators differ from the English text"
SLASH = "its backslashes differ from the English text"
MENU = "a menu item: its tab, or the text after it, differs from the English text"


class Problems(unittest.TestCase):
    def p(self, msgid, msgstr, refs=("string;1",)):
        return check_po.problems(list(refs), msgid, msgstr)

    def test_matching_translation_passes(self):
        self.assertEqual(self.p("Moved %s to %s.", "Spostato %s in %s."), [])

    def test_missing_specifier(self):
        self.assertEqual(self.p("Moved %s to %s.", "Spostato in %s."), [SPECS])

    def test_specifiers_out_of_order(self):
        self.assertEqual(self.p("%s of %i", "%i di %s"), [SPECS])

    def test_flagged_like_skintranslate_after_dot(self):
        # SkinTranslate compares the character right after %, so %.2f and %.1f match.
        self.assertEqual(self.p("%.2f%%", "%.1f%%"), [])

    def test_flags_after_percent_are_skipped(self):
        # SkinTranslate skips . + - to decide whether a specifier follows.
        self.assertEqual(self.p("%-5s left", "rimasti"), [SPECS])

    def test_conversion_after_precision_must_match(self):
        self.assertEqual(self.p("%.2f MB", "%.2s MB"), [SPECS])

    def test_integer_sign_may_differ(self):
        self.assertEqual(self.p("%I64u bytes", "%I64i byte"), [])

    def test_missing_conversion_letter(self):
        # "%I64fra": the i was lost, so the client would read a float.
        self.assertEqual(self.p("%I64i-%I64i from", "%I64i-%I64fra"), [SPECS])

    def test_literal_percent_before_a_letter_is_a_specifier(self):
        # "100%ig" reads as a %i to SkinTranslate, which then drops the translation.
        self.assertEqual(self.p("100% free", "100%ig frei"), [SPECS])

    def test_separator_count(self):
        self.assertEqual(self.p("Male|Female", "|Maschio|Femmina"), [SPECS])

    def test_layout_line_breaks_may_differ(self):
        self.assertEqual(self.p("A\\n\\nB", "A\\nB"), [])

    def test_broken_escape(self):
        self.assertEqual(self.p("A\\n\\nB", "A\\n\\B"), [SLASH])

    def test_visible_carriage_return(self):
        self.assertEqual(self.p("A\\nB", "A\\r\\nB"), [SLASH])

    def test_line_break_outside_a_string_table_text(self):
        # Only string;N texts get \n turned into a line break; elsewhere it shows.
        self.assertEqual(self.p("Name:", "Nome:\\n", ("cdialog;control;3",)), [SLASH])
        self.assertEqual(self.p("Name:", "Nome:\\n"), [])

    def test_menu_shortcut(self):
        refs = ("cmainwnd;item;id_file_open",)
        self.assertEqual(self.p("_Open\tCtrl+O", "_Apri\tCtrl+O", refs), [])
        self.assertEqual(self.p("_Open\tCtrl+O", "_Apri\tCtrl+A", refs), [MENU])
        self.assertEqual(self.p("_Open\tCtrl+O", "_Apri", refs), [MENU])
        self.assertEqual(self.p("_Open", "_Apri\tCtrl+A", refs), [MENU])

    def test_tab_outside_a_menu_is_not_a_shortcut(self):
        self.assertEqual(self.p("Line one\n\t\tline two", "Riga uno\n\triga due", ("help;text;2",)), [])


PO = r'''msgid ""
msgstr ""
"Content-Type: text/plain; charset=UTF-8\n"

#: string;1
msgid "Moved %s"
msgstr "Spostato"

#: string;2
#, fuzzy
msgid "Copied %s"
msgstr "Copiato"

#: string;3
#, c-format
msgid ""
"First %s line,\n"
"\t\tsecond %s"
msgstr ""
"Prima riga,\n"
"\t\tseconda %s"
#: string;5
msgid "Next %s"
msgstr "Prossimo"

#: string;4
msgid "Empty %s"
msgstr ""

#~ msgid "Old %s"
#~ msgstr "Vecchio"
'''


class Catalogue(unittest.TestCase):
    def test_reports_only_live_translated_unfuzzy_entries(self):
        # string;3 spans lines and carries a flag other than fuzzy; string;5
        # follows a msgstr without a blank line, which still starts an entry.
        with tempfile.TemporaryDirectory() as tmp:
            path = os.path.join(tmp, "default-xx.po")
            with open(path, "w", encoding="utf-8") as po:
                po.write(PO)
            self.assertEqual(check_po.check(path), [
                f"{path}:5: string;1: {SPECS}",
                f"{path}:14: string;3: {SPECS}",
                f"{path}:22: string;5: {SPECS}",
            ])


if __name__ == "__main__":
    unittest.main()

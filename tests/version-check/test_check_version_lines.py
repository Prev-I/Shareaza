"""Tests for check_version_lines.py, on resource text written here."""
import os
import sys
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import check_version_lines  # noqa: E402


def rc(file='2,8,1,3', product='2,8,1,3', file_text='2.8.1.3', product_text='2.8.1.3'):
    return (f"VS_VERSION_INFO VERSIONINFO\r\n FILEVERSION {file}\r\n PRODUCTVERSION {product}\r\n"
            f" FILEFLAGSMASK 0x1fL\r\n"
            f'            VALUE "FileDescription", "Shareaza Ultimate File Sharing"\r\n'
            f'            VALUE "FileVersion", "{file_text}"\r\n'
            f'            VALUE "ProductName", "Shareaza"\r\n'
            f'            VALUE "ProductVersion", "{product_text}"\r\n')


def all_lines(a, b, c, d):
    return rc(f'{a},{b},{c},{d}', f'{a},{b},{c},{d}', f'{a}.{b}.{c}.{d}', f'{a}.{b}.{c}.{d}')


class VersionLinesTest(unittest.TestCase):
    def test_four_equal_lines(self):
        self.assertEqual(check_version_lines.check(rc()), [])

    def test_one_line_was_left_behind(self):
        self.assertEqual(check_version_lines.check(rc(product_text='2.8.1.2')), [
            'shareaza/Shareaza.rc: the four version lines differ: FILEVERSION 2.8.1.3,'
            ' PRODUCTVERSION 2.8.1.3, "FileVersion" 2.8.1.3, "ProductVersion" 2.8.1.2'])

    def test_line_is_missing(self):
        text = rc().replace(' PRODUCTVERSION 2,8,1,3\r\n', '')
        self.assertEqual(check_version_lines.check(text), [
            'shareaza/Shareaza.rc: 0 PRODUCTVERSION lines with four numbers, not one'])

    def test_line_is_given_twice(self):
        text = rc().replace(' FILEVERSION 2,8,1,3\r\n', ' FILEVERSION 2,8,1,3\r\n FILEVERSION 2,8,1,2\r\n')
        self.assertEqual(check_version_lines.check(text), [
            'shareaza/Shareaza.rc: 2 FILEVERSION lines with four numbers, not one'])

    def test_line_with_three_numbers(self):
        self.assertEqual(check_version_lines.check(rc(file='2,8,1')), [
            'shareaza/Shareaza.rc: 0 FILEVERSION lines with four numbers, not one'])

    def test_highest_numbers_of_a_network_line(self):
        self.assertEqual(check_version_lines.check(all_lines(2, 15, 7, 35)), [])

    def test_third_number_over_its_field(self):
        self.assertEqual(check_version_lines.check(all_lines(2, 8, 8, 0)), [
            'shareaza/Shareaza.rc: the third number of 2.8.8.0 is over 7: eDonkey2000 has 3 bits for it'])

    def test_fourth_number_over_its_field(self):
        self.assertEqual(check_version_lines.check(all_lines(2, 8, 0, 36)), [
            'shareaza/Shareaza.rc: the fourth number of 2.8.0.36 is over 35:'
            ' a BitTorrent peer ID has one character for it'])

    def test_second_number_over_its_field(self):
        self.assertEqual(check_version_lines.check(all_lines(2, 16, 0, 0)), [
            'shareaza/Shareaza.rc: the second number of 2.16.0.0 is over 15:'
            ' the Gnutella vendor field holds it in 4 bits'])

    def test_limits_hold_after_major_version_2(self):
        self.assertEqual(check_version_lines.check(all_lines(3, 0, 8, 0)), [
            'shareaza/Shareaza.rc: the third number of 3.0.8.0 is over 7: eDonkey2000 has 3 bits for it'])

    def test_maintenance_line_before_the_limits(self):
        self.assertEqual(check_version_lines.check(all_lines(2, 7, 11, 10)), [])

    def test_tag_of_the_same_version(self):
        self.assertEqual(check_version_lines.check(rc(), 'v2.8.1.3-previ.20'), [])

    def test_tag_of_another_version(self):
        self.assertEqual(check_version_lines.check(rc(), 'v2.8.1.4-previ.20'), [
            'tag v2.8.1.4-previ.20: shareaza/Shareaza.rc says 2.8.1.3'])

    def test_tag_of_another_form(self):
        self.assertEqual(check_version_lines.check(rc(), 'v2.8.1.3-beta.2'), [
            'tag v2.8.1.3-beta.2: a release tag is v<four numbers>-previ.<N>'])


if __name__ == '__main__':
    unittest.main()

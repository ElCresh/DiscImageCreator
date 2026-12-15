"""Tests for compare_reads.py, on fake folders built in a temp dir.

Run from tools/:  python3 -m unittest   (or: python -m unittest)
"""
import contextlib
import io
import os
import shutil
import tempfile
import unittest

import compare_reads

LOG_OFFICIAL = (
    b"AppVersion\r\n"
    b"\t32 bit, AnsiBuild, 20260101T233129\r\n"
    b"StartTime: 2026-12-13T18:52:44+0100\r\n"
    b"cd D: C:\\dic-compare\\win2k\\official\\CD01.bin 16 /c2 20 /q\r\n"
    b"No C2 errors\r\n"
    b"EndTime: 2026-12-13T19:40:01+0100\r\n"
)
LOG_W2K = (
    b"AppVersion\r\n"
    b"\t32 bit, AnsiBuild, 20260101T000001\r\n"
    b"\tRetroArchiver build for Windows 2000 and later (MinGW, static), w2k2\r\n"
    b"StartTime: 2026-12-13T21:02:10+0100\r\n"
    b"cd D: C:\\dic-compare\\win2k\\w2k\\CD01.bin 16 /c2 20 /q\r\n"
    b"No C2 errors\r\n"
    b"EndTime: 2026-12-13T21:50:33+0100\r\n"
)


def put(root, rel, data):
    path = os.path.join(root, *rel.split("/"))
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "wb") as f:
        f.write(data)


class CompareReads(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.mkdtemp()
        self.off = os.path.join(self.tmp, "official")
        self.w2k = os.path.join(self.tmp, "w2k")
        os.makedirs(self.off)
        os.makedirs(self.w2k)
        for root, log, stamp in ((self.off, LOG_OFFICIAL, "20260101T233129"),
                                 (self.w2k, LOG_W2K, "20260101T000001")):
            put(root, "CD01.bin", b"\x00\x01\x02" * 1000)
            put(root, "CD01.dat", b"<rom name=\"CD01.bin\" crc=\"1\"/>\r\n")
            put(root, "CD01_" + stamp + ".txt", log)
            put(root, "CD01_drive.txt", b"VendorId: ASUS\r\n")

    def tearDown(self):
        shutil.rmtree(self.tmp)

    def run_cmp(self):
        out = io.StringIO()
        with contextlib.redirect_stdout(out), contextlib.redirect_stderr(out):
            rc = compare_reads.main([self.off, self.w2k])
        return rc, out.getvalue()

    def test_equal_apart_from_normalised_lines(self):
        rc, out = self.run_cmp()
        self.assertEqual(rc, 0, out)
        self.assertIn("same", out)
        self.assertNotIn("differs", out)
        self.assertNotIn("only in", out)

    def test_stamped_log_names_are_paired(self):
        rc, out = self.run_cmp()
        self.assertEqual(rc, 0, out)
        self.assertNotIn("only in", out)

    def test_one_byte_in_bin_differs(self):
        put(self.w2k, "CD01.bin", b"\x00\x01\x03" + b"\x00\x01\x02" * 999)
        rc, out = self.run_cmp()
        self.assertEqual(rc, 1)
        self.assertIn("differs", out)
        self.assertIn("CD01.bin", out)

    def test_dat_is_compared_byte_for_byte(self):
        put(self.w2k, "CD01.dat", b"<rom name=\"CD01.bin\" crc=\"2\"/>\r\n")
        rc, out = self.run_cmp()
        self.assertEqual(rc, 1)
        self.assertIn("differs", out)

    def test_extra_file_is_only_in(self):
        put(self.w2k, "CD01.c2", b"x")
        rc, out = self.run_cmp()
        self.assertEqual(rc, 1)
        self.assertIn("only in w2k", out)
        put(self.off, "CD01.sub", b"y")
        rc, out = self.run_cmp()
        self.assertIn("only in official", out)

    def test_log_difference_outside_the_rules_counts(self):
        put(self.w2k, "CD01_drive.txt", b"VendorId: PLEXTOR\r\n")
        rc, out = self.run_cmp()
        self.assertEqual(rc, 1)
        self.assertIn("differs", out)

    def test_changed_file_name_after_a_path_counts(self):
        put(self.w2k, "CD01_20260101T000001.txt",
            LOG_W2K.replace(b"\\CD01.bin", b"\\CD02.bin"))
        rc, out = self.run_cmp()
        self.assertEqual(rc, 1)

    def test_subfolders_are_compared(self):
        put(self.off, "sub/a.bin", b"1")
        put(self.w2k, "sub/a.bin", b"2")
        rc, out = self.run_cmp()
        self.assertEqual(rc, 1)
        self.assertIn("sub/a.bin", out)

    def test_two_stamped_logs_in_one_folder_differ(self):
        put(self.w2k, "CD01_20260101T000002.txt", LOG_W2K)
        rc, out = self.run_cmp()
        self.assertEqual(rc, 1)
        self.assertIn("differs", out)
        self.assertIn("same stamped name", out)

    def test_differing_log_shows_first_differing_line(self):
        put(self.w2k, "CD01_drive.txt", b"VendorId: PLEXTOR\r\n")
        rc, out = self.run_cmp()
        self.assertIn("official: VendorId: ASUS", out)
        self.assertIn("w2k: VendorId: PLEXTOR", out)

    def test_source_line_number_is_normalised(self):
        put(self.off, "CD01_mainInfo.txt", b"uiPathTblPos: 18, byTransferLen: 1 [L:611]\r\n")
        put(self.w2k, "CD01_mainInfo.txt", b"uiPathTblPos: 18, byTransferLen: 1 [L:610]\r\n")
        rc, out = self.run_cmp()
        self.assertEqual(rc, 0, out)

    def test_difference_next_to_source_line_number_counts(self):
        put(self.off, "CD01_mainInfo.txt", b"uiPathTblPos: 18, byTransferLen: 1 [L:611]\r\n")
        put(self.w2k, "CD01_mainInfo.txt", b"uiPathTblPos: 19, byTransferLen: 1 [L:610]\r\n")
        rc, out = self.run_cmp()
        self.assertEqual(rc, 1)

    DAT = (b'<datafile>\r\n  <game name="%s">\r\n    <description>%s</description>\r\n'
           b'    <rom name="CD01.bin" size="1" crc="%s" />\r\n  </game>\r\n</datafile>\r\n')

    def test_dat_folder_name_is_normalised(self):
        put(self.off, "CD01.dat", self.DAT % (b"official", b"official", b"aa"))
        put(self.w2k, "CD01.dat", self.DAT % (b"w2k", b"w2k", b"aa"))
        rc, out = self.run_cmp()
        self.assertEqual(rc, 0, out)

    def test_dat_hash_difference_counts(self):
        put(self.off, "CD01.dat", self.DAT % (b"official", b"official", b"aa"))
        put(self.w2k, "CD01.dat", self.DAT % (b"w2k", b"w2k", b"bb"))
        rc, out = self.run_cmp()
        self.assertEqual(rc, 1)
        self.assertIn("differs: CD01.dat", out)

    def test_missing_or_empty_folder_is_an_error(self):
        out = io.StringIO()
        with contextlib.redirect_stdout(out), contextlib.redirect_stderr(out):
            self.assertEqual(compare_reads.main([self.off, os.path.join(self.tmp, "nope")]), 2)
            empty = os.path.join(self.tmp, "empty")
            os.makedirs(empty)
            self.assertEqual(compare_reads.main([empty, empty]), 2)
            self.assertEqual(compare_reads.main([]), 2)


if __name__ == "__main__":
    unittest.main()

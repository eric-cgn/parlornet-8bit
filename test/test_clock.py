"""The turn clock's sums (src/core/table.c). The part of table.c between its "The turn clock" comment and the
line that ends it is compiled with the host's C compiler and run with some times, so that the 16-bit sums are
checked as the program makes them. The test is skipped when no C compiler is installed."""
import os
import shutil
import subprocess
import tempfile
import unittest

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

SHIM = r"""
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#define __fastcall__
static char out[64];
static void put(const char *s) { strcat(out, s); }
static void putn(unsigned int n) { char b[8]; sprintf(b, "%u", n); strcat(out, b); }
#include "clock_part.c"
int main(int argc, char **argv)
{
    /* each argument is seconds, and the seconds gone since the parlor sent them */
    for (int i = 1; i + 1 < argc; i += 2) {
        out[0] = 0;
        clk_parse(argv[i]);
        if (clk_left((unsigned int)atoi(argv[i + 1])))
            clk_left_text();
        else
            strcpy(out, "none");
        printf("%s\n", out);
    }
    return 0;
}
"""


def clock_part():
    with open(os.path.join(ROOT, "src", "core", "table.c")) as f:
        src = f.read()
    a = src.index("static unsigned int turn_min;")
    b = src.index("/* end of the turn clock */")
    return src[a:b]


class TurnClock(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cc = shutil.which("cc") or shutil.which("gcc") or shutil.which("clang")
        if not cc:
            raise unittest.SkipTest("no C compiler")
        cls.tmp = tempfile.mkdtemp()
        with open(os.path.join(cls.tmp, "clock_part.c"), "w") as f:
            f.write(clock_part())
        with open(os.path.join(cls.tmp, "shim.c"), "w") as f:
            f.write(SHIM)
        cls.exe = os.path.join(cls.tmp, "clock")
        subprocess.run([cc, "-I", cls.tmp, "-o", cls.exe, os.path.join(cls.tmp, "shim.c")], check=True)

    @classmethod
    def tearDownClass(cls):
        shutil.rmtree(cls.tmp, ignore_errors=True)

    def show(self, *pairs):
        args = [self.exe]
        for secs, gone in pairs:
            args += [str(secs), str(gone)]
        return subprocess.run(args, capture_output=True, text=True, check=True).stdout.split("\n")[:-1]

    def test_thirty_days(self):
        self.assertEqual(self.show((30 * 86400, 0)), ["30d 0h"])

    def test_five_days_three_hours_one_minute(self):
        self.assertEqual(self.show((5 * 86400 + 3 * 3600 + 60, 0)), ["5d 3h"])

    def test_the_default_of_five_days(self):
        self.assertEqual(self.show((5 * 86400, 0)), ["5d 0h"])

    def test_shorter_times(self):
        self.assertEqual(self.show((3 * 3600 + 5 * 60, 0), (240, 0), (59, 0), (45, 0), (5, 0)),
                         ["3h 5m", "4m", "0:59", "0:45", "0:05"])

    def test_time_gone(self):
        self.assertEqual(self.show((30 * 86400, 3600), (125, 5), (125, 125), (125, 200)),
                         ["29d 23h", "2m", "none", "none"])

    def test_the_most_the_sums_hold(self):
        # 65,535 minutes is 45 days and 12 hours, and a longer time is held there, never wrapped
        self.assertEqual(self.show((65535 * 60 + 59, 0), (65536 * 60, 0), (99 * 86400, 0), (99999999999, 0)),
                         ["45d 12h"] * 4)


if __name__ == "__main__":
    unittest.main()

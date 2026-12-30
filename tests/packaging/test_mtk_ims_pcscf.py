#!/usr/bin/env python3
"""Run the packaged P-CSCF URC callback against GLib and a fake AT sink.

Requires a C compiler, pkg-config and GLib development files. No modem,
network or ModemManager daemon is used. The package's actual ModemManager
uint helper is replaced with a range-checked unsigned decimal test double.
"""
import os
from pathlib import Path
import re
import shlex
import shutil
import subprocess
import tempfile

root = Path(__file__).resolve().parents[2]
patch = (root / "packaging/packages/modemmanager-mtk-ccci/"
         "0138-mtk-ccci-answer-the-P-CSCF-discovery-requests.patch")
added = "\n".join(line[1:] for line in patch.read_text().splitlines()
                  if line.startswith("+") and not line.startswith("+++"))
handler = re.search(r"static void\neimspdis_received \(.*?\n\}", added, re.S).group()
regex = re.search(r"eimspdis_regex = (g_regex_new \(.*?\));", added, re.S).group(1)
assert "GRegex *eimspdis_regex;" in added
assert re.search(r"self->priv->eimspdis_regex,\s*"
                 r"\(MMPortSerialAtUnsolicitedMsgFn\) eimspdis_received", added)
assert "g_regex_unref (self->priv->eimspdis_regex);" in added

cc = shlex.split(os.environ.get("CC", "cc"))
if not cc or not shutil.which(cc[0]) or not shutil.which("pkg-config"):
    print("SKIP: C compiler and pkg-config required")
    raise SystemExit(77)
if subprocess.run(["pkg-config", "--exists", "glib-2.0"]).returncode:
    print("SKIP: GLib development files required")
    raise SystemExit(77)
flags = shlex.split(subprocess.check_output(
    ["pkg-config", "--cflags", "--libs", "glib-2.0"], text=True))

harness = r'''
#include <glib.h>
#include <errno.h>
#include <stdarg.h>
#include <stdlib.h>

typedef void MMPortSerialAt;
typedef void MMBroadbandModemMtkCcci;
#define MM_BASE_MODEM(self) (self)
static gchar *sent_command;
static guint sent_count;

static gboolean
mm_get_uint_from_match_info (GMatchInfo *info, int index, guint *out)
{
    g_autofree gchar *value = g_match_info_fetch (info, index);
    gchar *end;
    errno = 0;
    guint64 number = g_ascii_strtoull (value, &end, 10);
    if (errno || end == value || *end || number > G_MAXUINT)
        return FALSE;
    *out = (guint) number;
    return TRUE;
}

static void mm_obj_msg (void *self, const gchar *format, ...) {
    (void) self;
    va_list args;
    va_start (args, format);
    g_autofree gchar *message = g_strdup_vprintf (format, args);
    va_end (args);
    g_assert_nonnull (message);
}

static void mm_base_modem_at_command (void *self, const gchar *command,
                                      guint timeout, gboolean cached,
                                      void *callback, void *data) {
    (void) self;
    g_assert_cmpuint (timeout, ==, 10);
    g_assert_false (cached);
    g_assert_null (callback);
    g_assert_null (data);
    g_clear_pointer (&sent_command, g_free);
    sent_command = g_strdup (command);
    sent_count++;
}
''' + handler + r'''

static void check (GRegex *regex, const gchar *urc, const gchar *expected) {
    GMatchInfo *info = NULL;
    guint before = sent_count;
    g_clear_pointer (&sent_command, g_free);
    if (g_regex_match (regex, urc, 0, &info))
        eimspdis_received (NULL, info, NULL);
    g_match_info_free (info);
    if (expected) {
        g_assert_cmpuint (sent_count, ==, before + 1);
        g_assert_cmpstr (sent_command, ==, expected);
    } else {
        g_assert_cmpuint (sent_count, ==, before);
        g_assert_null (sent_command);
    }
}

int main (void) {
    GRegex *regex = ''' + regex + r''';
    g_assert_nonnull (regex);
    check (regex, "\r\n+EIMSPDIS: 42, 0, 2, \"ccmni1\"\r\n",
           "+EIMSPDIS= 42, 2, 0");
    check (regex, "\r\n+EIMSPDIS:7,1,3,\"ccmni2\"\r\n",
           "+EIMSPDIS= 7, 3, 0");
    check (regex, "\r\n+EIMSPDIS: 0,0,0,\"\"\r\n",
           "+EIMSPDIS= 0, 0, 0");
    check (regex, "\r\n+EIMSPDIS: 4294967295,0,4294967295,\"ccmni1\"\r\n",
           "+EIMSPDIS= 4294967295, 4294967295, 0");
    check (regex, "\r\n+EIMSPDIS: 11,0,1,\"ccmni1;AT+OTHER\"\r\n",
           "+EIMSPDIS= 11, 1, 0");
    check (regex, "\r\n+EIMSPDIS: 4294967296,0,2,\"ccmni1\"\r\n", NULL);
    check (regex, "\r\n+EIMSPDIS: 1,4294967296,2,\"ccmni1\"\r\n", NULL);
    check (regex, "\r\n+EIMSPDIS: 1,0,4294967296,\"ccmni1\"\r\n", NULL);
    check (regex, "\r\n+EIMSPDIS: -1,0,2,\"ccmni1\"\r\n", NULL);
    check (regex, "\r\n+EIMSPDIS: 1,0,2,ccmni1\r\n", NULL);
    check (regex, "\r\n+EIMSPDIS: 1,0,\"ccmni1\"\r\n", NULL);
    check (regex, "\r\n+EIMSPDN: 1,0,2,\"ccmni1\"\r\n", NULL);
    check (regex, "+EIMSPDIS: 1,0,2,\"ccmni1\"", NULL);
    g_assert_cmpuint (sent_count, ==, 5);
    g_clear_pointer (&sent_command, g_free);
    g_regex_unref (regex);
    return 0;
}
'''
with tempfile.TemporaryDirectory() as directory:
    source = Path(directory) / "pcscf.c"
    binary = Path(directory) / "pcscf"
    source.write_text(harness)
    subprocess.run([*cc, "-std=gnu11", "-Wall", "-Wextra", "-Werror",
                    "-Wno-unused-parameter", str(source), "-o", str(binary),
                    *flags], check=True)
    subprocess.run([str(binary)], check=True)
print("PASS: P-CSCF URC parser and 13 mocked AT sink fixtures")

#!/usr/bin/env python3
"""Where the encrypted /home's container is looked for, by the root's kind."""
import contextlib
import os
import re
import signal
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

PACKAGES = Path(__file__).resolve().parents[2] / 'packaging/packages'
SCRIPTS = {
    'mp01': PACKAGES / 'marathon-carrier/marathon-carrier-home-crypt',
    'q25': PACKAGES / 'device-zinwa-q25-marathon/q25-home-crypt',
}


class HomeContainer(unittest.TestCase):
    def container(self, name, source, images=True):
        """The script's own lookup, on a carrier in a temporary directory."""
        lookup = re.search(r'^dev=\$\(findmnt.*?^container=[^\n]*$', SCRIPTS[name].read_text(), re.M | re.S)[0]
        with tempfile.TemporaryDirectory() as tmp:
            rel = f'.{name}-carrier/root/var/lib/marathon/images'
            if images:
                (Path(tmp) / rel).mkdir(parents=True)
            findmnt = Path(tmp) / 'findmnt'
            findmnt.write_text(f'#!/bin/sh\necho {source}\n')
            findmnt.chmod(0o755)
            script = f'carrier={name}\n' + lookup.replace('dir=/.', f'dir={tmp}/.') + '\necho "$container"\n'
            out = subprocess.run(['sh', '-c', script], check=True, capture_output=True, text=True,
                                 env={'PATH': f"{tmp}:{os.environ['PATH']}"}).stdout.strip()
            return out.replace(f'{tmp}/', '/')

    def test_layer_pair(self):
        for name in SCRIPTS:
            with self.subTest(name):
                self.assertEqual(self.container(name, 'overlay'),
                                 f'/.{name}-carrier/root/var/lib/marathon/images/home.luks')

    def test_not_a_carrier(self):
        for name in SCRIPTS:
            with self.subTest(name):
                self.assertEqual(self.container(name, '/dev/sda2'), '')
                self.assertEqual(self.container(name, 'overlay', images=False), '')

    def test_q25_carrier_sizing(self):
        """Run the script's create() with fake free blocks and no LUKS or disk writes."""
        create = re.search(r"^create\(\) \{.*?^\}", SCRIPTS['q25'].read_text(),
                           re.M | re.S)[0]
        fixture = r"""
dir=.
container=home.luks
mapper=not-a-device
name=q25-home
open='cryptsetup open'
stat() {
    case "$3" in
        %a) echo "$((FREE_GIB << 18))" ;;
        %S) echo 4096 ;;
        *) return 1 ;;
    esac
}
log() { :; }
truncate() { echo "$2"; : > "$3"; }
cryptsetup() { cat > /dev/null; }
mke2fs() { :; }
"""
        # 32 GiB spare capacity on large carriers; the existing 8 GiB
        # minimum container and insufficient-space refusal remain intact.
        for free, expected in ((220, 188), (100, 68), (40, 8), (39, 8), (8, None)):
            with self.subTest(free=free), tempfile.TemporaryDirectory() as tmp:
                run = subprocess.run(
                    ['sh', '-c', fixture + '\n' + create + '\ncreate\n'],
                    cwd=tmp, env=dict(os.environ, FREE_GIB=str(free)),
                    capture_output=True, text=True,
                )
                if expected is None:
                    self.assertNotEqual(run.returncode, 0)
                    self.assertEqual(run.stdout, '')
                    self.assertFalse((Path(tmp) / 'home.luks').exists())
                else:
                    self.assertEqual(run.returncode, 0, run.stderr)
                    self.assertEqual(run.stdout.strip(), str(expected << 30))
                    self.assertTrue((Path(tmp) / 'home.luks').exists())


class Unattended(unittest.TestCase):
    """What unlock() does when nobody types the PIN, or somebody does."""

    def unlock(self, name, pin=False, dev=False, cmdline='', keyboard=False, behind=False,
               fallback=None, already_open_during_prompt=False, pad_exit_with_mapper=None,
               developer_pin_confirmed=False, carrier="mp01", sshd_pam=False):
        script = SCRIPTS[name].read_text()
        script = script[:script.index('# On the phone, so each one gets its own volume key.')]
        with tempfile.TemporaryDirectory() as tmp:
            tmp = Path(tmp)
            (tmp / 'images').mkdir()
            (tmp / 'cmdline').write_text(f'quiet {cmdline}\n')
            (tmp / 'conf').write_text(f'CARRIER_NAME={carrier}\n' + 'CARRIER_BOOT_BEHIND_PIN=1\n' * behind)
            (tmp / 'preview.env').touch()
            (tmp / 'card0-DSI-1').mkdir()
            (tmp / 'card0-DSI-1/status').write_text('connected\n')
            if dev:
                (tmp / 'dev').touch()
            sshd = tmp / ('no-sshd.pam' if sshd_pam else 'no-sshd')
            sshd.write_text(f'#!/bin/sh\ntouch {tmp}/sshd-ran\n')
            sshd.chmod(0o755)
            wait = f'sleep .3; touch {tmp}/open' if pin else 'exec sleep 60'
            # Child PIDs identify the actual prompt processes, not mocks
            # that return immediately and never exercise the deadline.
            trace = tmp / 'trace'
            deadlines = tmp / 'deadlines'
            pad = (f'echo "pad $$" >> {trace}; touch {tmp}/graph-failed; exit 1'
                   if fallback else f'{wait}; echo open; exec sleep 60')
            if pad_exit_with_mapper is not None:
                # A mapper can become active independently of the graphical prompt.
                marker = tmp / 'run/marathon-carrier/remote-unlock'
                confirmation = f'touch {marker}; ' if developer_pin_confirmed else ''
                pad = f'touch {tmp}/open; {confirmation}exit {pad_exit_with_mapper}'
            timeout = shutil.which('timeout')
            self.assertIsNotNone(timeout, 'GNU timeout is required for the prompt tests')
            mocks = {
                'timeout': f'printf "%s\\n" "$*" >> {deadlines}; exec "{timeout}" "$@"',
                'findmnt': 'echo overlay',
                'cryptsetup': (f'if [ "$1" = status ]; then [ -e {tmp}/open ]; '
                               f'else read -r pin && [ "$pin" = valid ] && touch {tmp}/open; fi'),
                'udevadm': 'exit 0',
                'ssh-keygen': 'exit 0',
                'shell': pad,
                'plymouth': (f'case $1 in --ping) exit 0 ;; ask-for-password) '
                             f'echo "plymouth $$" >> {trace}; {wait} ;; esac'),
            }
            if fallback == 'unl0kr':
                result = 'printf "valid\\n"' if pin else 'exec sleep 60'
                mocks['unl0kr'] = f'echo "unl0kr $$" >> {trace}; {result}'
            for cmd, body in mocks.items():
                (tmp / cmd).write_text(f'#!/bin/sh\n{body}\n')
                (tmp / cmd).chmod(0o755)
            for old, new in {
                '/usr/share/factory/etc/ssh/sshd_config.d/99-marathon-dev.conf': f'{tmp}/dev',
                '/usr/share/marathon/carrier.conf': f'{tmp}/conf',
                '/etc/q25/keyboard-layout-preview.env': f'{tmp}/preview.env',
                '/usr/bin/marathon-shell-bin': f'{tmp}/shell',
                '/sys/class/drm/': f'{tmp}/',
                '/proc/cmdline': f'{tmp}/cmdline',
                '/dev/kmsg': '/dev/null',
                '/usr/sbin/sshd': f'{tmp}/no-sshd',
                '/run/': f'{tmp}/run/',
                'timeout -k 5 180': 'timeout -k 1 1',
                'sleep 0.5': 'sleep 0.01',
            }.items():
                script = script.replace(old, new)
            script = re.sub(r'dir=/\.\S+', f'dir={tmp}/images', script)
            keyboard_check = ('true' if keyboard else 'false')
            if fallback == 'plymouth':
                # The keyboard can enumerate after the graphical attempt.
                keyboard_check = f'[ -e {tmp}/graph-failed ]'
            script = script.replace(
                'has_keyboard() {', f'has_keyboard() {{ {keyboard_check}; }}\n_original_has_keyboard() {{',
                1,
            )
            if name != 'q25':
                script = script.replace(
                    'has_touchscreen() {', 'has_touchscreen() { true; }\n_original_has_touchscreen() {',
                    1,
                )
            if already_open_during_prompt:
                # Model a mapper that opens during the worker, without a local PIN.
                script = script.replace(
                    'prompt_for_pin() {', f'prompt_for_pin() {{ touch {tmp}/open; return 0;',
                    1,
                )
            path = tmp / 'home-crypt'
            path.write_text(script + '\nunlock\necho "$?${pin_typed:-}"\n')
            path.chmod(0o755)
            out = tmp / 'out'
            with out.open('w') as f:
                run = subprocess.Popen([str(path)], stdout=f, stderr=subprocess.DEVNULL,
                                       start_new_session=True, env={'PATH': f"{tmp}:{os.environ['PATH']}"})
            try:
                run.wait(4)
            except subprocess.TimeoutExpired:
                pass
            with contextlib.suppress(ProcessLookupError):
                os.killpg(run.pid, signal.SIGKILL)
            run.wait()
            if fallback:
                self.assertTrue(trace.exists(), 'neither prompt ran')
                self.assertEqual(len(deadlines.read_text().splitlines()), 1)
                calls = [line.split() for line in trace.read_text().splitlines()]
                self.assertEqual([call for call, _ in calls], ['pad', fallback])
                for call, pid in calls:
                    try:
                        state = Path(f'/proc/{pid}/stat').read_text().rsplit(')', 1)[1].split()[0]
                    except FileNotFoundError:
                        continue
                    self.assertEqual(state, 'Z', f'{call} process survived timeout')
                self.assertEqual((tmp / 'open').exists(), pin)
            self.sshd_ran = (tmp / 'sshd-ran').exists()
            out = out.read_text().strip()
            return {'01': 'open', '0': 'open without PIN', '1': 'goes on'}.get(out, 'waits' if not out else out)

    def test_public_image_waits(self):
        for name in SCRIPTS:
            for keyboard in (False, True):
                with self.subTest(name, keyboard=keyboard):
                    self.assertEqual(self.unlock(name, keyboard=keyboard), 'waits')

    def test_developer_image_and_marked_start_go_on(self):
        for name in SCRIPTS:
            for keyboard in (False, True):
                for how in ({'dev': True}, {'cmdline': 'marathon.unattended=1'}):
                    with self.subTest(name, keyboard=keyboard, **how):
                        self.assertEqual(self.unlock(name, keyboard=keyboard, **how), 'goes on')

    def test_a_typed_pin_opens(self):
        for name in SCRIPTS:
            for keyboard in (False, True):
                with self.subTest(name, keyboard=keyboard):
                    self.assertEqual(self.unlock(name, pin=True, dev=True, keyboard=keyboard), 'open')

    def test_failed_graphical_pad_keeps_deadline_on_every_fallback(self):
        for name in SCRIPTS:
            for fallback in ('plymouth', 'unl0kr'):
                with self.subTest(name, fallback=fallback):
                    self.assertEqual(self.unlock(name, dev=True, fallback=fallback), 'goes on')

    def test_successful_fallback_still_requires_a_real_open(self):
        for name in SCRIPTS:
            for fallback in ('plymouth', 'unl0kr'):
                with self.subTest(name, fallback=fallback):
                    self.assertEqual(self.unlock(name, pin=True, dev=True, fallback=fallback), 'open')

    def test_mapper_open_without_local_pin_does_not_unlock_shell(self):
        for name in SCRIPTS:
            with self.subTest(name):
                self.assertEqual(
                    self.unlock(name, dev=True, already_open_during_prompt=True),
                    'open without PIN',
                )

    def test_graphical_exit_without_confirmation_does_not_unlock_shell(self):
        for name in SCRIPTS:
            for code in (0, 1):
                with self.subTest(name, code=code):
                    self.assertEqual(
                        self.unlock(name, dev=True, pad_exit_with_mapper=code),
                        'open without PIN',
                    )

    def test_developer_pin_confirmation_is_preserved(self):
        self.assertEqual(
            self.unlock('mp01', dev=True, pad_exit_with_mapper=1,
                        developer_pin_confirmed=True),
            'open',
        )

    def test_behind_the_pin_it_waits(self):
        self.assertEqual(self.unlock('mp01', dev=True, behind=True), 'waits')
        self.assertEqual(self.unlock('mp01', dev=True, cmdline='marathon.carrier.early=1'), 'waits')


    def test_jolla_developer_boot_continues_without_unlocked_home(self):
        for how in ({'dev': True}, {'cmdline': 'marathon.unattended=1'}):
            with self.subTest(**how):
                self.assertEqual(self.unlock('mp01', carrier='jp2601', behind=True, **how), 'goes on')
                self.assertFalse(self.sshd_ran)
        self.assertEqual(self.unlock('mp01', carrier='jp2601', behind=True), 'waits')
        self.assertEqual(self.unlock('mp01', carrier='jp2601', behind=True, dev=True,
                                     pin=True), 'open')

    def test_developer_usb_sshd_with_pam_fallback(self):
        for pam in (False, True):
            with self.subTest(pam=pam):
                self.unlock('mp01', dev=True, sshd_pam=pam)
                self.assertTrue(self.sshd_ran)
        self.unlock('mp01')
        self.assertFalse(self.sshd_ran)
        for how in ({'behind': True}, {'cmdline': 'marathon.carrier.early=1'}):
            self.unlock('mp01', dev=True, **how)
            self.assertFalse(self.sshd_ran)


if __name__ == '__main__':
    unittest.main()

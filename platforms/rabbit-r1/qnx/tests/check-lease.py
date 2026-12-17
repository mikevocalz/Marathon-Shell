"""Check the DHCP hook in an isolated directory on a host build."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile

exe = Path(sys.argv[1]).resolve()
with tempfile.TemporaryDirectory() as d:
    path = Path(d, 'resolv.conf')

    def event(reason, servers='', interface='wlan0', expected=0):
        env = dict(os.environ, interface=interface, reason=reason, new_domain_name_servers=servers)
        assert subprocess.run([exe], cwd=d, env=env).returncode == expected

    event('BOUND', '10.0.2.3  192.168.1.1')
    assert path.read_text() == 'nameserver 10.0.2.3\nnameserver 192.168.1.1\n'
    event('NOCARRIER', interface='unmanaged', expected=1)
    assert path.exists()
    event('RENEW', '1.1.1.1 8.8.8.8 9.9.9.9 10.0.0.1')
    assert path.read_text().count('nameserver') == 3
    for bad in ['', '10.0.0.2\nsearch invalid', '1.1.1.1;false', '224.0.0.1',
                '127.0.0.1', '169.254.1.1', '0.0.0.0', 'x'*513]:
        event('REBIND', bad, expected=1)
        assert not path.exists()
    target = Path(d, 'untouched')
    target.write_text('safe')
    path.symlink_to(target)
    event('REBOOT', '10.0.2.3')
    assert target.read_text() == 'safe' and not path.is_symlink()
    for why in ['PREINIT', 'STOP', 'NOCARRIER', 'RELEASE', 'EXPIRE', 'DEPARTED', 'FAIL']:
        event('BOUND', '10.0.2.3')
        event(why)
        assert not path.exists()
print('PASS DHCP DNS update, renew, link loss, malformed inputs and link protection')

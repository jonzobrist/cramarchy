"""Boot disposable Debian cloud guests. Only the QEMU child is ever killed."""
import lzma
import os
from pathlib import Path
import select
import shutil
import subprocess
import sys
import tempfile
import time

driver = Path(sys.argv[1]).resolve()
kernel, = Path('/boot').glob('vmlinuz-*-cloud-amd64')
module, = Path('/lib/modules', kernel.name[8:]).rglob('virtio_blk.ko.xz')


def boot(phase, cut=False):
    cmd = ['qemu-system-x86_64', '-machine', 'accel=kvm:tcg', '-m', '384',
           '-nodefaults', '-display', 'none', '-serial', 'stdio', '-no-reboot',
           '-kernel', str(kernel), '-initrd', 'initrd',
           '-append', 'console=ttyS0 quiet panic=1 phase=' + phase,
           '-drive', 'file=disk,format=raw,if=virtio,cache=none']
    with subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                          stderr=subprocess.STDOUT) as guest:
        log = b''
        deadline = time.monotonic() + 45
        try:
            while time.monotonic() < deadline:
                if not select.select([guest.stdout], [], [], 1)[0]:
                    continue
                chunk = os.read(guest.stdout.fileno(), 4096)
                if not chunk:
                    break
                log += chunk
                if cut and b'ARMED\n!' in log.replace(b'\r', b''):
                    return  # finally cuts power while the driver waits for stdin
            if cut or b'VERIFIED' not in log or guest.wait(timeout=5):
                raise RuntimeError((phase, log.split(b"Kernel panic")[0][-850:]))
        finally:
            if guest.poll() is None:
                guest.kill()
            guest.wait()


with tempfile.TemporaryDirectory() as tmp:
    root = Path(tmp)/'root'
    for name in ['bin', 'proc', 'dev', 'tmp', 'data']:
        (root/name).mkdir(parents=True)
    shutil.copy('/bin/busybox', root/'bin')
    shutil.copy(driver, root/'driver')
    shutil.copy(Path(__file__).with_name('init'), root/'init')
    (root/'init').chmod(0o755)
    (root/'virtio_blk.ko').write_bytes(lzma.decompress(module.read_bytes()))
    (root/'seed').write_text('''{"padding":"''' + 'a' * 524288 + '''","version":1,"spaces":["A"],"selectedId":1,"nextId":2,
        "split":false,"archive":[],"history":[],"tabs":[{"id":1,"space":0,"title":"latest-edit",
        "folder":"","home":"","favorite":false,"visited":1,"url":"about:blank"}]}''')
    shutil.copy('/usr/bin/sqlite3', root/'bin')
    for word in subprocess.check_output(['ldd', driver, '/usr/bin/sqlite3'], text=True).split():
        if word.startswith('/') and not word.endswith(':'):
            dest = root/word[1:]
            dest.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy(word, dest)
    os.chdir(tmp)
    subprocess.run(['sh', '-ec', 'cd root && find . | cpio -o -H newc >../initrd'], check=True)
    for phase in ['full', 'created', 'verified', 'renamed', 'activated',
                  'export-primary', 'export-backup', 'marker-removed', 'cleanup-primary', 'cleanup-backup']:
        with open('disk', 'wb') as disk:
            disk.truncate(32 * 1024 * 1024)
        subprocess.run(['mkfs.ext4', '-q', '-F', 'disk'], check=True)
        boot(phase, cut=phase != 'full')
        expected = 'json' if phase in ('full', 'created', 'verified', 'renamed', 'marker-removed') else 'sqlite'
        for _ in range(2):
            boot('check-' + expected)
        if expected == 'sqlite':
            boot('finish-cleanup' if phase.startswith('cleanup-') else 'finish')
            boot('check-json')
        print('PASS', phase, expected, flush=True)

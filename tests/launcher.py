"""Exercise the shipped binary on an isolated session bus and disposable XDG roots."""
import contextlib
import json
import os
from pathlib import Path
import sqlite3
import subprocess
import sys
import tempfile
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

exe, version = sys.argv[1:]
hits = set()


class Site(BaseHTTPRequestHandler):
    def do_GET(self):
        hits.add(self.path)
        self.send_response(200)
        self.end_headers()
        self.wfile.write(b"<title>Local test</title>")

    def log_message(self, *_):
        pass


def wait(check):
    for _ in range(150):
        if check():
            return
        time.sleep(.08)
    raise AssertionError("Timed out waiting for " + str(check))


def run(env, *args, expected=0):
    result = subprocess.run([exe, *args], env=env, timeout=12, capture_output=True, text=True)
    assert result.returncode == expected, (args, result.returncode, result.stderr[-250:])
    return result.stdout


@contextlib.contextmanager
def window(env, *args):
    proc = subprocess.Popen([exe, *args], env=env, stderr=subprocess.DEVNULL)
    try:
        yield proc
    finally:
        if proc.poll() is None:
            proc.terminate()
        proc.wait(timeout=8)


def contains(file, *paths):
    if not file.exists():
        return False
    try:
        addresses = [t['url'] for t in json.loads(file.read_text())['tabs']]
    except (ValueError, KeyError):
        return False
    return all(base + suffix in addresses for suffix in paths)


with tempfile.TemporaryDirectory() as tmp, ThreadingHTTPServer(('127.0.0.1', 0), Site) as site:
    threading.Thread(target=site.serve_forever, daemon=True).start()
    base = 'http://127.0.0.1:%d' % site.server_port
    root = Path(tmp)
    env = dict(os.environ, XDG_DATA_HOME=tmp, XDG_CACHE_HOME=tmp+'/cache', XDG_CONFIG_HOME=tmp+'/config')
    offline = dict(env, QT_QPA_PLATFORM='invalid', DBUS_SESSION_BUS_ADDRESS='unix:path=/nonexistent')
    assert version in run(offline, '--version')
    assert '--incognito' in run(offline, '--help')
    for invalid in ('--mystery', 'file:///bad', 'javascript:alert(1)', 'http://'):
        run(offline, base+'/bad', invalid, expected=2)
    assert not (root/'cramarchy').exists()
    state = root/'cramarchy/sidebar.json'
    with window(env, base+'/alpha') as a, window(env, base+'/beta') as b:
        wait(lambda: contains(state, '/alpha', '/beta'))
        wait(lambda: (a.poll() is None) != (b.poll() is None))
        assert 0 in (a.poll(), b.poll())
        run(env, base+'/one', base+'/two')
        wait(lambda: contains(state, '/one', '/two'))
        for i, flag in enumerate(('--private','--incognito','--private-window','--inprivate','--temporary-profile')):
            suffix = '/private%d' % i
            with window(env, base+suffix, flag) as private:
                wait(lambda: suffix in hits)
                assert private.poll() is None
        run(env, base+'/regular')
        wait(lambda: contains(state, '/regular'))
        assert '/private' not in state.read_text()
        assert '/bad' not in hits
    print('PASS headless options, simultaneous handoff, links and private aliases', flush=True)
    no_bus = dict(env, DBUS_SESSION_BUS_ADDRESS='unix:path=/nonexistent')
    old = root/'cra-omarchy/sidebar.json'
    state.parent.rename(old.parent)
    with window(no_bus, base+'/legacy'):
        wait(lambda: contains(old, '/legacy', '/one'))
        assert not state.exists()
        run(no_bus, base+'/duplicate', expected=1)
    original = old.read_bytes()
    state.parent.mkdir()
    with window(env, base+'/current'):
        wait(lambda: contains(state, '/current'))
        assert original == old.read_bytes() and not contains(state, '/legacy')
    backup = state.with_suffix('.json.bak')
    backup.write_bytes(state.read_bytes())
    state.write_text('{broken')
    with window(env, base+'/recovered'):
        wait(lambda: contains(state, '/current', '/recovered'))
    run(offline, 'storage', 'migrate')
    db = state.parent/'browser.db'

    def saved_in_database():
        with contextlib.closing(sqlite3.connect(db)) as con:
            return any(json.loads(row[0])['url'] == base+'/sqlite'
                       for row in con.execute('SELECT data FROM tabs'))

    with window(env, base+'/sqlite'):
        wait(saved_in_database)
        run(offline, 'storage', 'rollback', expected=1)
        with window(env, '--private', base+'/hidden'):
            wait(lambda: '/hidden' in hits)
        assert (state.parent/'browser.db-wal').exists()
        assert all(b'/hidden' not in part.read_bytes() for part in state.parent.glob('browser.db*'))
    run(offline, 'storage', 'rollback')
    assert contains(state, '/sqlite', '/current', '/recovered')
    assert '/hidden' not in state.read_text()
    print('PASS SQLite restart, private isolation, lock and rollback', flush=True)
    state.chmod(0o400)
    previous = state.read_bytes()
    with window(env, base+'/readonly'):
        wait(lambda: '/readonly' in hits)
        time.sleep(.6)
        assert previous == state.read_bytes()
    state.chmod(0o600)
    backup.write_bytes(previous)
    future = json.loads(previous)
    future['version'] = 999
    state.write_text(json.dumps(future))
    with window(env, base+'/newer'):
        wait(lambda: '/newer' in hits)
        time.sleep(.6)
        assert json.loads(state.read_text()) == future and backup.read_bytes() == previous
    state.write_text('{damaged')
    backup.write_text('{also damaged')
    with window(env, base+'/damaged'):
        wait(lambda: '/damaged' in hits)
        time.sleep(.6)
        assert state.read_text() == '{damaged' and backup.read_text() == '{also damaged'
    print('PASS no bus, exclusive writer, legacy, both roots, backup and read-only recovery')
    site.shutdown()

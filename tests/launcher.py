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

exe, version, *legacy_binaries = sys.argv[1:]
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
def window(env, *args, binary=exe):
    proc = subprocess.Popen([binary, *args], env=env, stderr=subprocess.DEVNULL)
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

    # Recreate a development schema 2 save. The first live edit must
    # upgrade all old items, including tabs untouched by that edit.
    with contextlib.closing(sqlite3.connect(db)) as con, con:
        assert not con.execute('SELECT id FROM archived_tabs').fetchall()
        con.execute('DROP TABLE archived_tabs')
        con.execute('INSERT INTO sections VALUES(2,?)',(b'[]',))
        visits = [json.loads(r[0]) for r in con.execute('SELECT data FROM history_entries ORDER BY position')]
        con.execute('INSERT INTO sections VALUES(3,?)',(json.dumps(visits).encode(),))
        con.execute('DROP TABLE history_entries')
        con.execute('DROP TABLE privacy_cleanup')
        con.execute('DROP TABLE history_profiles')
        con.execute('DROP TABLE item_spaces')
        con.execute('PRAGMA user_version=2')
        metadata = json.loads(con.execute('SELECT data FROM sections WHERE kind=0').fetchone()[0])
        del metadata['tabOwnershipVersion']
        del metadata['historyOwnershipVersion']
        con.execute('UPDATE sections SET data=? WHERE kind=0', (json.dumps(metadata).encode(),))
        for ident, raw in con.execute('SELECT id,data FROM tabs').fetchall():
            tab = json.loads(raw)
            del tab['spaceKey']
            con.execute('UPDATE tabs SET data=? WHERE id=?', (json.dumps(tab).encode(), ident))

    def saved_in_database():
        with contextlib.closing(sqlite3.connect(db)) as con:
            return any(json.loads(row[0])['url'] == base+'/sqlite'
                       for row in con.execute('SELECT data FROM tabs'))

    with window(env, base+'/sqlite'):
        wait(saved_in_database)
        with contextlib.closing(sqlite3.connect(db)) as con:
            assert con.execute('PRAGMA user_version').fetchone() == (6,)
            assert not con.execute('PRAGMA foreign_key_check').fetchall()
            assert not con.execute('SELECT id FROM tabs EXCEPT SELECT id FROM item_spaces WHERE archived=0').fetchall()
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
    ambiguous = json.loads(previous)
    ambiguous['profileKeys'] = ['']
    state.write_text(json.dumps(ambiguous))
    with window(env, base+'/ambiguous'):
        wait(lambda: '/ambiguous' in hits)
        time.sleep(.6)
        assert json.loads(state.read_text()) == ambiguous and backup.read_bytes() == previous
    conflicting = json.loads(previous)
    assert conflicting['tabOwnershipVersion'] == 1
    conflicting['tabs'][0]['spaceKey'] = 'missing-owner'
    state.write_text(json.dumps(conflicting))
    with window(env, base+'/wrong-owner'):
        wait(lambda: '/wrong-owner' in hits)
        time.sleep(.6)
        assert json.loads(state.read_text()) == conflicting and backup.read_bytes() == previous
    state.write_text('{damaged')
    backup.write_text('{also damaged')
    with window(env, base+'/damaged'):
        wait(lambda: '/damaged' in hits)
        time.sleep(.6)
        assert state.read_text() == '{damaged' and backup.read_text() == '{also damaged'
    print('PASS no bus, exclusive writer, legacy, both roots, backup and read-only recovery')

    # Only the optional staged rehearsal supplies a separately built old binary.
    if legacy_binaries:
        old, = legacy_binaries
        with tempfile.TemporaryDirectory() as upgrade:
            isolated = dict(env, HOME=upgrade, XDG_DATA_HOME=upgrade,
                            XDG_CACHE_HOME=upgrade+'/cache', XDG_CONFIG_HOME=upgrade+'/config',
                            DBUS_SESSION_BUS_ADDRESS='unix:path=/nonexistent')
            assert subprocess.check_output([old, '--version'], env=isolated, text=True,
                                           timeout=10).strip() == 'Cramarchy 1.3.2'
            folder = Path(upgrade)/'cramarchy'
            primary = folder/'sidebar.json'
            marker = folder/'storage.sqlite'
            database = folder/'browser.db'
            with window(isolated, base+'/original', binary=old):
                wait(lambda: '/original' in hits and contains(primary, '/original'))
            original = primary.read_bytes()
            run(isolated, 'storage', 'migrate')
            assert marker.is_file() and database.is_file() and primary.read_bytes() == original

            def committed():
                with contextlib.closing(sqlite3.connect(database)) as con:
                    urls = {json.loads(row[0])['url'] for row in con.execute('SELECT data FROM tabs')}
                    return {base+'/original', base+'/upgraded'} <= urls

            with window(isolated, base+'/upgraded'):
                wait(lambda: '/upgraded' in hits and committed())
            run(isolated, 'storage', 'rollback')
            assert not marker.exists() and not database.exists()
            assert contains(primary, '/original', '/upgraded')
            with window(isolated, base+'/downgraded', binary=old):
                wait(lambda: '/downgraded' in hits and contains(primary, '/original', '/upgraded', '/downgraded'))
            with window(isolated, base+'/reopened'):
                wait(lambda: '/reopened' in hits and contains(primary, '/original', '/upgraded', '/downgraded', '/reopened'))
            assert not marker.exists() and not database.exists()
            print('PASS 1.3.2 upgrade, SQLite edits, reverse export, 1.3.2 edits and JSON reopen')
    site.shutdown()

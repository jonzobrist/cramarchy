"""Exercise offline 1.3 -> SQLite -> 1.3 migration with artificial records."""
import json
import os
from pathlib import Path
import sqlite3
import subprocess
import sys
import tempfile

exe = sys.argv[1]


def command(*args, success=True):
    result = subprocess.run([exe, *args, '--json'], env=env, text=True,
                            capture_output=True, timeout=10)
    assert result.returncode == (0 if success else 1), result
    assert 'sensitive.example' not in result.stdout and str(root) not in result.stdout
    doc = json.loads(result.stdout)
    assert doc['ok'] == success
    return doc


def item(i):
    url = f'https://sensitive.example/story/{i}'
    return dict(id=i, space=i % 2, title=f'Page {i}', folder='A/B' if i % 4 == 0 else '',
                url=url, home=url if i % 2 == 0 else '', favorite=i % 6 == 0, visited=1800000000000)


for tabs, archived in [(20, 0), (1000, 0), (20, 10000), (1000, 10000)]:
    with tempfile.TemporaryDirectory() as directory:
        root = Path(directory)
        env = dict(os.environ, QT_QPA_PLATFORM='invalid', XDG_DATA_HOME=directory)
        folder = root/'cramarchy'
        assert command('doctor')['sessionCheck'] == 'fresh'
        assert command('memory','status')['totalMiB'] > 0
        assert not folder.exists()
        folder.mkdir()
        path = folder/'sidebar.json'
        marker = folder/'storage.sqlite'
        db = folder/'browser.db'
        state = dict(version=1, selectedId=1, nextId=tabs+archived+1, space=1,
                     spaces=['Personal','Work'], profiles=['Home','Work'], profileIds=[0,1],
                     tabs=[item(i+1) for i in range(tabs)], split=True, secondary='https://example.org/',
                     archive=[item(i+1+tabs) for i in range(archived)],
                     history=[dict(url='https://sensitive.example/', title='A', account=1)],
                     engines=[0,1], routes=[[],['sensitive.example']], unknownFutureField=15)
        path.write_text(json.dumps(state))
        assert command('doctor')['storage'] == 'json'
        assert command('storage','migrate')['storage'] == 'sqlite'
        assert command('storage','migrate')['storage'] == 'sqlite'
        assert command('doctor')['storage'] == 'sqlite'
        assert marker.exists() and db.stat().st_mode & 0o077 == 0
        assert json.loads(path.read_text()) == state
        with sqlite3.connect(db) as con:
            assert con.execute('PRAGMA integrity_check').fetchone()[0] == 'ok'
            assert con.execute('SELECT count(*) FROM tabs').fetchone()[0] == tabs
            state['tabs'][0]['title'] = 'after migration'
            con.execute('UPDATE tabs SET data=? WHERE id=1',(json.dumps(state['tabs'][0]).encode(),))
        con.close()
        assert command('storage','rollback')['storage'] == 'json'
        assert json.loads(path.read_text()) == state
        assert not db.exists() and not marker.exists()
        print('Round trip passed', tabs, archived)

with tempfile.TemporaryDirectory() as directory:
    root = Path(directory)
    env = dict(os.environ, XDG_DATA_HOME=directory, QT_QPA_PLATFORM='invalid')
    folder = root/'cramarchy'
    folder.mkdir()
    path = folder/'sidebar.json'
    path.write_text('{broken')
    command('doctor', success=False)
    command('storage','migrate',success=False)
    assert path.read_text() == '{broken'
    path.write_text(json.dumps(dict(state, selectedId=0)))
    command('storage','migrate',success=False)
    path.write_text(json.dumps(dict(state, tabs=[item(1),item(1)])))
    command('storage','migrate',success=False)
    path.write_text(json.dumps(state))
    candidate = folder/'browser.db.candidate'
    candidate.write_text('interrupted')
    command('storage','migrate',success=False)
    assert not (folder/'storage.sqlite').exists() and candidate.read_text() == 'interrupted'
    candidate.unlink()
    command('storage','migrate')
    with sqlite3.connect(folder/'browser.db') as con:
        con.execute('PRAGMA user_version=999')
    con.close()
    command('doctor',success=False)
    command('storage','rollback',success=False)
    assert (folder/'storage.sqlite').exists()
    assert json.loads(path.read_text()) == state
    print('Rejected invalid records, interrupted migration and incompatible schema')


# Cause real short writes in a child without filling the host filesystem.
def limited_write(verb):
    import resource
    import signal

    def limit():
        signal.signal(signal.SIGXFSZ, signal.SIG_IGN)
        resource.setrlimit(resource.RLIMIT_FSIZE, (32768, 32768))

    result = subprocess.run([exe, 'storage', verb, '--json'], env=env,
                            preexec_fn=limit, timeout=15, capture_output=True)
    assert result.returncode == 1 and not json.loads(result.stdout)['ok'], result


with tempfile.TemporaryDirectory() as directory:
    root = Path(directory)
    env = dict(os.environ, XDG_DATA_HOME=directory, QT_QPA_PLATFORM='invalid')
    folder = root/'cramarchy'
    folder.mkdir()
    path = folder/'sidebar.json'
    marker = folder/'storage.sqlite'
    db = folder/'browser.db'
    backup = folder/'sidebar.json.bak'
    backup.write_text(json.dumps(state))
    path.write_text(json.dumps(dict(state, version=2)))
    command('storage', 'migrate', success=False)
    assert not marker.exists() and not db.exists()
    path.write_bytes(backup.read_bytes())
    original = path.read_bytes()
    limited_write('migrate')
    assert not marker.exists() and not db.exists() and path.read_bytes() == original
    assert not (folder/'browser.db.candidate').exists()
    assert not (folder/"browser.db.candidate-journal").exists()
    command('storage', 'migrate')
    limited_write('rollback')
    assert marker.exists() and db.exists() and path.read_bytes() == original
    assert command('doctor')['storage'] == 'sqlite'

    # Force a dirty-page spill, then exit without closing SQLite. The next
    # read/write open must recover the pre-transaction data from the hot journal.
    subprocess.run([sys.executable, '-c', """
import os, sqlite3, sys
con = sqlite3.connect(sys.argv[1])
con.execute("PRAGMA cache_size=5")
con.execute("BEGIN IMMEDIATE")
con.execute("UPDATE sections SET data=zeroblob(2000000) WHERE kind=2")
assert os.path.getsize(sys.argv[1]+'-journal') > 512
os._exit(0)
""", str(db)], check=True, timeout=15)
    assert (folder/'browser.db-journal').exists()
    command('storage', 'rollback')
    assert json.loads(path.read_text()) == state
    print('Recovered after interrupted transaction and rejected file size limits and newer JSON')

# A snapshot reader must block rollback while it needs old pages. After it
# releases them, recover the latest committed change even after abrupt exit.
with tempfile.TemporaryDirectory() as directory:
    root = Path(directory)
    env = dict(os.environ, XDG_DATA_HOME=directory, QT_QPA_PLATFORM='invalid')
    folder = root/'cramarchy'
    folder.mkdir()
    path = folder/'sidebar.json'
    marker = folder/'storage.sqlite'
    db = folder/'browser.db'
    small = dict(state, tabs=[item(1)], archive=[], nextId=2)
    path.write_text(json.dumps(small))
    stale = folder/'browser.db-wal'
    stale.write_bytes(b'preserve')
    assert command('doctor', success=False)['error'] == 'incomplete_migration'
    command('storage', 'migrate', success=False)
    assert stale.read_bytes() == b'preserve'
    stale.unlink()
    command('storage', 'migrate')
    reader = sqlite3.connect(db)
    assert reader.execute('PRAGMA journal_mode=WAL').fetchone()[0] == 'wal'
    reader.execute('BEGIN')
    reader.execute('SELECT * FROM tabs').fetchall()
    subprocess.run([sys.executable, '-c', """
import os, sqlite3, sys, json
db = sqlite3.connect(sys.argv[1])
tab = json.loads(db.execute('SELECT data FROM tabs WHERE id=1').fetchone()[0])
tab['title'] = 'after WAL commit'
db.execute('UPDATE tabs SET data=? WHERE id=1',(json.dumps(tab).encode(),))
db.commit()
os._exit(0)
""", str(db)], check=True, timeout=10)
    command('storage', 'rollback', success=False)
    assert marker.exists() and json.loads(path.read_text()) == small
    reader.close()
    command('storage', 'rollback')
    small['tabs'][0]['title'] = 'after WAL commit'
    assert json.loads(path.read_text()) == small
    assert not marker.exists() and not list(folder.glob('browser.db*'))
    print('Preserved stale sidecar, blocked pinned reader and recovered latest WAL edit')

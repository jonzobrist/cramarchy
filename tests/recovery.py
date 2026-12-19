"""Process-loss tests for the offline driver only. All data is synthetic."""
import json
import os
from pathlib import Path
import select
import sqlite3
import subprocess
import sys
import tempfile
from contextlib import closing, contextmanager

exe = sys.argv[1]
tab = dict(id=1, folder='', favorite=False, visited=100, home='', space=0, title='private-title', url='https://sensitive.example/')
source = dict(version=1, split=False, selectedId=1, nextId=2, space=0, spaces=['Personal'],
              profiles=['Home'], profileIds=[0], tabs=[tab], archive=[], history=[])
edited = dict(source, tabs=[dict(tab, title='latest-edit')])


@contextmanager
def fixture():
    global env, folder, primary, backup, marker, db, candidate
    with tempfile.TemporaryDirectory() as root:
        env = dict(os.environ, XDG_DATA_HOME=root, QT_QPA_PLATFORM='invalid')
        for key in ('CRAMARCHY_TEST_EXIT', 'CRAMARCHY_TEST_PAUSE', 'CRAMARCHY_TEST_PAGE_LIMIT'):
            env.pop(key, None)
        folder = Path(root)/'cramarchy'
        folder.mkdir()
        primary, backup, marker, db, candidate = (folder/name for name in (
            'sidebar.json', 'sidebar.json.bak', 'storage.sqlite', 'browser.db', 'browser.db.candidate'))
        primary.write_text(json.dumps(source))
        backup.write_text(json.dumps(dict(source, cleared='stale-secret')))
        yield


def command(*args, fail=False, fault=None):
    child = dict(env, CRAMARCHY_TEST_EXIT=fault) if fault else env
    result = subprocess.run([exe, *args, '--json'], env=child, capture_output=True,
                            text=True, timeout=10)
    assert result.returncode == (86 if fault else int(fail)), (args, fault, result)
    for secret in (env['XDG_DATA_HOME'], 'sensitive.example', 'private-title', 'stale-secret', 'latest-edit'):
        assert secret not in result.stdout + result.stderr
    if 'CRAMARCHY_TEST_PAGE_LIMIT' in child:
        assert 'SQLITE_FULL' in result.stderr, result
    if not fault:
        report = json.loads(result.stdout)
        assert report['ok'] == (not fail)
        return report


def restart(storage, error=None, pending=False):
    for _ in range(2):
        report = command('doctor', fail=bool(error))
        assert report['storage'] == storage and report.get('error') == error, report
        if error or pending:
            assert report['nextStep']
        if storage == 'sqlite' and not error:
            assert report['cleanupPending'] == pending


def edit_database(cleanup=False):
    command('storage', 'migrate')
    with closing(sqlite3.connect(db)) as con, con:
        con.execute('UPDATE tabs SET data=? WHERE id=1', (json.dumps(edited['tabs'][0]).encode(),))
        if cleanup:
            con.execute('INSERT INTO privacy_cleanup VALUES(1)')


for point in ('created', 'verified', 'renamed', 'activated'):
    with fixture():
        original = primary.read_bytes(), backup.read_bytes()
        command('storage', 'migrate', fault=point)
        assert candidate.exists() == (point in ('created', 'verified'))
        assert db.exists() == (not candidate.exists())
        assert marker.exists() == (point == 'activated')
        if marker.exists():
            restart('sqlite')
            command('storage', 'rollback')
            assert json.loads(primary.read_text()) == source
        else:
            restart('json', 'incomplete_migration')
            leftover = db if db.exists() else candidate
            before = leftover.read_bytes()
            command('storage', 'migrate', fail=True)
            command('storage', 'rollback', fail=True)
            assert leftover.read_bytes() == before
            assert (primary.read_bytes(), backup.read_bytes()) == original


for point in ('export-primary', 'export-backup', 'marker-removed', 'cleanup-primary', 'cleanup-backup'):
    with fixture():
        clearing = point.startswith('cleanup')
        edit_database(clearing)
        if clearing:
            stale = dict(source, history=[dict(url=tab['url'], title='stale-secret', account=0)])
            for copy in (primary, backup):
                copy.write_text(json.dumps(stale))
        command('storage', 'rollback', fault=point)
        if clearing:
            assert not primary.exists() and backup.exists() == (point == 'cleanup-primary')
        if point == 'marker-removed':
            restart('json', 'incomplete_migration')
            command('storage', 'migrate', fail=True)
            assert db.exists()
        else:
            restart('sqlite', pending=clearing)
            command('storage', 'rollback')
            restart('json')
        assert json.loads(primary.read_text()) == edited
        if clearing:
            assert not backup.exists()
        else:
            assert json.loads(backup.read_text()) == edited


# Keep a real writer inside the lock until both competitors have returned.
with fixture():
    with subprocess.Popen([exe, 'storage', 'migrate', '--json'], stdin=subprocess.PIPE,
                          stdout=subprocess.PIPE, env=dict(env, CRAMARCHY_TEST_PAUSE='verified')) as writer:
        try:
            assert select.select([writer.stdout], [], [], 10)[0] and writer.stdout.read(1) == b'!'
            assert candidate.exists() and not marker.exists()
            command('storage', 'migrate', fail=True)
            command('storage', 'rollback', fail=True)
            assert command('doctor', fail=True)['locked']
        finally:
            output, _ = writer.communicate(b'1', timeout=10)
        assert writer.returncode == 0 and json.loads(output)['ok']
    restart('sqlite')


with fixture():
    edit_database()
    good = db.read_bytes()
    for damaged in (good[:100], b'broken header' + good[13:]):
        db.write_bytes(damaged)
        before = {p.name: p.read_bytes() for p in folder.iterdir()}
        restart('sqlite', 'invalid_database')
        command('storage', 'rollback', fail=True)
        command('storage', 'migrate', fail=True)
        assert before == {p.name: p.read_bytes() for p in folder.iterdir()}
    # Simulate restoring a verified independent copy, never retained JSON.
    db.write_bytes(good)
    restart('sqlite')
    command('storage', 'rollback')
    assert json.loads(primary.read_text()) == edited == json.loads(backup.read_text())


for name in ('sidebar.json', 'sidebar.json.bak'):
    with fixture():
        edit_database()
        outside = folder.parent/'unrelated'
        outside.write_bytes(b'untouched')
        destination = folder/name
        destination.unlink()
        destination.symlink_to(outside)
        command('storage', 'rollback', fail=True)
        assert destination.is_symlink() and outside.read_bytes() == b'untouched'
        if destination == backup:
            assert json.loads(primary.read_text()) == source
        restart('sqlite')


with fixture():
    marker.symlink_to(folder/'absent')
    restart('sqlite', 'invalid_marker')
    command('storage', 'migrate', fail=True)
    assert marker.is_symlink() and not db.exists()
    marker.unlink()
    (folder/'browser.db-wal').symlink_to(folder/'absent')
    restart('json', 'incomplete_migration')
    command('storage', 'migrate', fail=True)
    assert not db.exists()


with fixture():
    edit_database()
    saved = folder.parent/'separate.db'
    db.rename(saved)
    db.symlink_to(saved)
    before = saved.read_bytes()
    restart('sqlite', 'invalid_database')
    command('storage', 'rollback', fail=True)
    assert saved.read_bytes() == before and db.is_symlink()


with fixture():
    os.mkfifo(marker)
    restart('sqlite', 'invalid_marker')
    command('storage', 'migrate', fail=True)
    assert not db.exists()


# A partially written primary and a valid backup must both survive failed activation.
with fixture():
    primary.write_bytes(b'{"version":1,')
    original = primary.read_bytes(), backup.read_bytes()
    command('storage', 'migrate', fault='verified')
    restart('json', 'invalid_session')
    report = command('doctor', fail=True)
    assert report['backupValid'] and report['migrationDebris']
    assert original == (primary.read_bytes(), backup.read_bytes())
    candidate.rename(folder.parent/'preserved-candidate')
    command('storage', 'migrate')
    restart('sqlite')
    command('storage', 'rollback')
    assert json.loads(primary.read_text()) == json.loads(backup.read_text()) == dict(source, cleared='stale-secret')


with fixture():
    original = primary.read_bytes(), backup.read_bytes()
    env['CRAMARCHY_TEST_PAGE_LIMIT'] = '1'
    command('storage', 'migrate', fail=True)
    del env['CRAMARCHY_TEST_PAGE_LIMIT']
    assert {p.name for p in folder.iterdir()} == {primary.name, backup.name}
    assert original == (primary.read_bytes(), backup.read_bytes())
    restart('json')
    command('storage', 'migrate')
    restart('sqlite')

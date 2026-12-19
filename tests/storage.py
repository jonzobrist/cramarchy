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


def legacy_history(con):
    rows = con.execute('SELECT data FROM history_entries ORDER BY position')
    con.execute('INSERT INTO sections VALUES(3,?)',(json.dumps([json.loads(r[0]) for r in rows]).encode(),))
    con.execute('DROP TABLE history_entries')
    con.execute('DROP TABLE privacy_cleanup')


def legacy_archive(con):
    legacy_history(con)
    rows = con.execute('SELECT data FROM archived_tabs ORDER BY rank DESC')
    archive = [json.loads(row[0]) for row in rows]
    con.execute('INSERT INTO sections VALUES(2,?)',(json.dumps(archive).encode(),))
    con.execute('DROP TABLE archived_tabs')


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
        memory = command('memory','status')
        assert memory['totalMiB'] > 0 and memory['scope'] == 'system' and memory['readOnly']
        assert set(memory['memoryPressure']) == {'some', 'full'}
        for row in memory['memoryPressure'].values():
            assert set(row) == {'avg10Percent', 'avg60Percent', 'avg300Percent', 'totalUs'}
            for field in ('avg10Percent', 'avg60Percent', 'avg300Percent'):
                assert row[field] is None or 0 <= row[field] <= 100
            assert row['totalUs'] is None or (type(row['totalUs']) is int and row['totalUs'] >= 0)
        assert set(memory['swapActivity']) == {'pagesInTotal', 'pagesOutTotal'}
        for value in memory['swapActivity'].values():
            assert value is None or (type(value) is int and value >= 0)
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
    fallback = folder/'sidebar.json.bak'
    fallback.write_text(json.dumps(state))
    for invalid in (dict(spaceKeys=['same','same']), dict(profileKeys=['only-one']),
                    dict(spaceKeys=['one',' ']), dict(profileKeys=['one',None]),
                    dict(history=[dict(state['history'][0],account=2)]),
                    dict(history=[dict(state['history'][0],account='0')])):
        source = json.dumps(dict(state, **invalid))
        path.write_text(source)
        assert command('doctor',success=False)['error'] == 'invalid_ownership'
        command('storage','migrate',success=False)
        assert path.read_text() == source and not (folder/'browser.db').exists()
        assert json.loads(fallback.read_text()) == state
    fallback.unlink()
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
    report = command('doctor',success=False)
    assert report['error'] == 'unsupported_database' and report['nextStep']
    assert 'doctor' in command('storage','rollback',success=False)['nextStep']
    assert (folder/'storage.sqlite').exists()
    assert json.loads(path.read_text()) == state
    print('Rejected invalid records, interrupted migration and incompatible schema')


# Stable links are keyed, independent of their serialization order. The
# positional mirror is needed by 1.3.2, so a disagreement must block startup.
with tempfile.TemporaryDirectory() as directory:
    root = Path(directory)
    env = dict(os.environ, XDG_DATA_HOME=directory, QT_QPA_PLATFORM='invalid')
    folder = root/'cramarchy'
    folder.mkdir()
    path = folder/'sidebar.json'
    db = folder/'browser.db'
    marker = folder/'storage.sqlite'
    mapping = dict(version=1, storageKeys=['left-key', 'work-key'],
                   links=[['home', 'left-key'], ['office', 'work-key']])
    original = dict(state, tabs=[item(1), item(2)], nextId=3, archive=[],
                    spaceKeys=['office','home'], profileKeys=mapping['storageKeys'],
                    profileIds=[1,0], profileOwnership=mapping)
    original['tabs'][1]['url'] = original['tabs'][0]['url']
    backup = folder/'sidebar.json.bak'
    backup.write_text(json.dumps(original))
    for invalid in (dict(profileIds=[0,1]), dict(profileIds=[1,0,0]),
                    dict(profileIds=[1,None]), dict(profileKeys=['work-key','left-key']),
                    dict(profileOwnership=dict(mapping,version=2)),
                    dict(profileOwnership=dict(mapping,links=[['office','work-key']]*2)),
                    dict(profileOwnership=dict(mapping,links=[['office','absent'],['home','left-key']]))):
        path.write_text(json.dumps(dict(original, **invalid)))
        before = path.read_bytes()
        assert command('doctor', success=False)['error'] == 'invalid_ownership'
        command('storage','migrate',success=False)
        assert path.read_bytes() == before and not db.exists() and not marker.exists()
    path.write_bytes(backup.read_bytes())
    command('storage','migrate')
    with sqlite3.connect(db) as con:
        assert con.execute('PRAGMA user_version').fetchone() == (6,)
        assert not con.execute('PRAGMA foreign_key_check').fetchall()
        assert con.execute('SELECT slot,profile_key FROM profile_slots ORDER BY slot').fetchall() == [
            (0,b'left-key'), (1,b'work-key')]
        assert con.execute('SELECT space_key,profile_key FROM space_profiles ORDER BY position').fetchall() == [
            (b'office',b'work-key'), (b'home',b'left-key')]
        con.execute('UPDATE space_profiles SET profile_key=? WHERE position=0',(b'left-key',))
    con.close()
    command('doctor', success=False)
    command('storage','rollback', success=False)
    assert marker.exists() and path.read_bytes() == backup.read_bytes()
    with sqlite3.connect(db) as con:
        con.execute('UPDATE space_profiles SET profile_key=? WHERE position=0',(b'work-key',))
    con.close()
    command('storage','rollback')
    assert json.loads(path.read_text()) == original

    # Simulate the exact development v1 tables. Trigger a failure after DDL
    # and owner inserts. Both schema version and original data must roll back.
    legacy = dict(original)
    for key in ('profileOwnership','spaceKeys','profileKeys'):
        del legacy[key]
    legacy['profileIds'] = [1,None]
    path.write_text(json.dumps(legacy))
    command('storage','migrate')
    with sqlite3.connect(db) as con:
        legacy_archive(con)
        con.executescript("""DROP TABLE history_profiles; DROP TABLE item_spaces; DROP TABLE space_profiles; DROP TABLE profile_slots;
            PRAGMA user_version=1;
            CREATE TRIGGER reject_upgrade BEFORE INSERT ON sections
            BEGIN SELECT RAISE(ABORT,'test'); END;""")
    con.close()
    command('doctor')
    command('storage','migrate',success=False)
    with sqlite3.connect(db) as con:
        assert con.execute('PRAGMA user_version').fetchone() == (1,)
        assert {r[0] for r in con.execute("SELECT name FROM sqlite_master WHERE type='table'")} == {'sections','tabs'}
        con.execute('DROP TRIGGER reject_upgrade')
    con.close()
    command('storage','migrate')
    def owners():
        con = sqlite3.connect(db)
        try:
            assert con.execute('PRAGMA user_version').fetchone() == (6,)
            return con.execute('SELECT space_key,profile_key,slot FROM space_profiles '
                               'JOIN profile_slots USING(profile_key) ORDER BY position').fetchall()
        finally:
            con.close()
    first = owners()
    assert [row[2] for row in first] == [1,0]
    assert len({key for row in first for key in row[:2] if key}) == 4
    command('storage','migrate')
    assert owners() == first
    # Legacy metadata has no keys to compare against. Never silently decode
    # a corrupt key as a replacement character and then export it.
    with sqlite3.connect(db) as con:
        con.execute("UPDATE space_profiles SET space_key=x'ff' WHERE position=0")
    con.close()
    command('doctor', success=False)
    command('storage','rollback', success=False)
    with sqlite3.connect(db) as con:
        con.execute('UPDATE space_profiles SET space_key=? WHERE position=0', (first[0][0],))
    con.close()
    command('storage','rollback')
    assert json.loads(path.read_text()) == legacy
    print('Verified keyed ownership, conflict handling, atomic v1 upgrade and exact legacy rollback')


# Tab ownership must agree across the two collections, including when
# every substituted space index and key would be individually valid.
with tempfile.TemporaryDirectory() as directory:
    root = Path(directory)
    env = dict(os.environ, XDG_DATA_HOME=directory, QT_QPA_PLATFORM='invalid')
    folder = root/'cramarchy'
    folder.mkdir()
    path = folder/'sidebar.json'
    db = folder/'browser.db'
    marker = folder/'storage.sqlite'
    keyed = dict(original, tabOwnershipVersion=1, nextId=4,
                 tabs=[dict(item(1), spaceKey='home'), dict(item(2), spaceKey='office')],
                 archive=[dict(item(3), spaceKey='home')])
    backup = folder/'sidebar.json.bak'
    backup.write_text(json.dumps(keyed))
    for change in (dict(tabOwnershipVersion=2), dict(archive=[item(3)]),
                   dict(selectedId=3), dict(space=2), dict(nextId=3), dict(profiles=[]),
                   dict(history={}), dict(profileIds=[True,0]),
                   dict(archive=[dict(item(3), spaceKey='office')]),
                   dict(archive=[dict(item(3), space=2, spaceKey='home')]),
                   dict(archive=[dict(item(1), spaceKey='home')]),
                   dict(tabs=[dict(item(1), space=0, spaceKey='home')]),
                   dict(tabs=[dict(item(1), spaceKey=None)]),
                   dict(tabs=[dict(item(1), space=0.5, spaceKey='home')])):
        path.write_text(json.dumps(dict(keyed, **change)))
        before = path.read_bytes()
        assert command('doctor', success=False)['error'] == 'invalid_ownership'
        command('storage','migrate',success=False)
        assert path.read_bytes() == before and not marker.exists() and not db.exists()
    path.write_bytes(backup.read_bytes())
    command('storage','migrate')
    with sqlite3.connect(db) as con:
        assert con.execute('SELECT * FROM item_spaces ORDER BY id').fetchall() == [
            (1,0,b'home'), (2,0,b'office'), (3,1,b'home')]
        assert not con.execute('PRAGMA foreign_key_check').fetchall()
    con.close()
    for sql in ("UPDATE item_spaces SET space_key=x'6f6666696365' WHERE id=3",
                "UPDATE item_spaces SET archived=1 WHERE id=1",
                "DELETE FROM item_spaces WHERE id=2",
                "INSERT INTO item_spaces SELECT 42,1,space_key FROM item_spaces WHERE id=1"):
        with sqlite3.connect(db) as con:
            con.execute(sql)
        con.close()
        command('doctor',success=False)
        command('storage','rollback',success=False)
        assert marker.exists() and path.read_bytes() == backup.read_bytes()
        with sqlite3.connect(db) as con:
            con.execute('DELETE FROM item_spaces')
            con.executemany('INSERT INTO item_spaces VALUES(?,?,?)',
                            [(1,0,b'home'),(2,0,b'office'),(3,1,b'home')])
        con.close()
    command('storage','rollback')
    assert json.loads(path.read_text()) == keyed

    # A v2 database can have generated keys only in its ownership tables.
    source = dict(legacy, archive=[item(3)], nextId=4)
    path.write_text(json.dumps(source))
    command('storage','migrate')
    with sqlite3.connect(db) as con:
        keys = con.execute('SELECT space_key FROM space_profiles ORDER BY position').fetchall()
        legacy_archive(con)
        con.executescript("""DROP TABLE history_profiles; DROP TABLE item_spaces; PRAGMA user_version=2;
            CREATE TRIGGER fail_tabs BEFORE INSERT ON tabs BEGIN SELECT RAISE(ABORT,'test'); END;""")
    con.close()
    command('doctor')
    command('storage','migrate',success=False)
    with sqlite3.connect(db) as con:
        assert con.execute('PRAGMA user_version').fetchone() == (2,)
        assert not con.execute("SELECT name FROM sqlite_master WHERE name='item_spaces'").fetchall()
        con.execute('DROP TRIGGER fail_tabs')
    con.close()
    command('storage','migrate')
    with sqlite3.connect(db) as con:
        assert con.execute('SELECT space_key FROM item_spaces ORDER BY id').fetchall() == [
            keys[1], keys[0], keys[1]]
        con.execute('UPDATE tabs SET data=? WHERE id=1',(json.dumps(dict(item(1),space=0)).encode(),))
    con.close()
    command('doctor',success=False)
    command('storage','rollback',success=False)
    with sqlite3.connect(db) as con:
        con.execute('UPDATE tabs SET data=? WHERE id=1',(json.dumps(source['tabs'][0]).encode(),))
    con.close()
    command('storage','rollback')
    assert json.loads(path.read_text()) == source
    print('Verified item ownership, schema 2 upgrade, injected rollback and positional conflicts')


# Visits can share an origin and URL. Their permanent profile slots are
# independent of the current assignment of spaces to accounts.
with tempfile.TemporaryDirectory() as directory:
    root = Path(directory)
    env = dict(os.environ, XDG_DATA_HOME=directory, QT_QPA_PLATFORM='invalid')
    folder = root/'cramarchy'
    folder.mkdir()
    path = folder/'sidebar.json'
    db = folder/'browser.db'
    marker = folder/'storage.sqlite'
    backup = folder/'sidebar.json.bak'
    visits = [dict(url='https://sensitive.example/page',title='A'),
              dict(url='https://sensitive.example/page',title='B',account=1)]
    linked = [dict(visits[0],profileKey='left-key'),dict(visits[1],profileKey='work-key')]
    source = dict(original, historyOwnershipVersion=1, history=linked)
    backup.write_text(json.dumps(source))
    for change in (dict(historyOwnershipVersion=999), dict(history=visits),
                   dict(history=[dict(linked[1],account=0)]),
                   dict(history=[dict(linked[0],profileKey='missing')]),
                   dict(history=[dict(linked[1],account=None)])):
        path.write_text(json.dumps(dict(source, **change)))
        before = path.read_bytes()
        assert command('doctor',success=False)['error'] == 'invalid_ownership'
        command('storage','migrate',success=False)
        assert path.read_bytes() == before and not db.exists() and not marker.exists()
    path.write_bytes(backup.read_bytes())
    command('storage','migrate')
    owners = [(0,b'left-key'),(1,b'work-key')]
    for sql in ("UPDATE history_profiles SET profile_key=(SELECT profile_key FROM profile_slots WHERE slot=0) WHERE position=1",
                "DELETE FROM history_profiles WHERE position=0",
                "UPDATE history_profiles SET position=2 WHERE position=1",
                "INSERT INTO history_profiles SELECT 2,profile_key FROM history_profiles WHERE position=1",
                "PRAGMA user_version=999", "PRAGMA user_version=0"):
        with sqlite3.connect(db) as con:
            assert con.execute('SELECT * FROM history_profiles ORDER BY position').fetchall() == owners
            con.execute(sql)
        con.close()
        command('doctor',success=False)
        command('storage','migrate',success=False)
        command('storage','rollback',success=False)
        assert marker.exists() and path.read_bytes() == backup.read_bytes()
        with sqlite3.connect(db) as con:
            if sql.startswith('PRAGMA'):
                assert con.execute('PRAGMA user_version').fetchone()[0] == int(sql.split('=')[1])
            con.execute('PRAGMA user_version=6')
            con.execute('DELETE FROM history_profiles')
            con.executemany('INSERT INTO history_profiles VALUES(?,?)',owners)
        con.close()
    command('storage','rollback')
    assert json.loads(path.read_text()) == source

    # Schema 3 can have generated slots and no keys in its original metadata.
    old = dict(legacy,history=visits)
    path.write_text(json.dumps(old))
    command('storage','migrate')
    with sqlite3.connect(db) as con:
        slots = con.execute('SELECT slot,profile_key FROM profile_slots ORDER BY slot').fetchall()
        legacy_archive(con)
        con.executescript("""DROP TABLE history_profiles; PRAGMA user_version=3;
            CREATE TRIGGER block_history BEFORE INSERT ON sections WHEN new.kind=0
            BEGIN SELECT RAISE(ABORT,'history'); END;""")
    con.close()
    command('doctor')
    command('storage','migrate',success=False)
    with sqlite3.connect(db) as con:
        assert con.execute('PRAGMA user_version').fetchone() == (3,)
        assert not con.execute("SELECT name FROM sqlite_master WHERE name='history_profiles'").fetchall()
        assert json.loads(con.execute('SELECT data FROM sections WHERE kind=3').fetchone()[0]) == visits
        con.execute('DROP TRIGGER block_history')
    con.close()
    command('storage','migrate')
    with sqlite3.connect(db) as con:
        assert con.execute('SELECT * FROM history_profiles ORDER BY position').fetchall() == slots
        assert not con.execute('PRAGMA foreign_key_check').fetchall()
    con.close()
    command('storage','rollback')
    assert json.loads(path.read_text()) == old
    print('Verified same-URL history owners, unknown versions, atomic v3 upgrade and rollback')


# Schema 4 archive order is authoritative, even when visit times tie and
# IDs are not monotonic. Abort after the payloads have moved to indexed rows.
with tempfile.TemporaryDirectory() as directory:
    root = Path(directory)
    env = dict(os.environ, XDG_DATA_HOME=directory, QT_QPA_PLATFORM='invalid')
    folder = root/'cramarchy'
    folder.mkdir()
    path = folder/'sidebar.json'
    db = folder/'browser.db'
    marker = folder/'storage.sqlite'
    source = dict(legacy, archive=[item(5),item(3),item(4)],nextId=6)
    source['archive'][1]['unknownFutureField'] = {'opaque': True}
    path.write_text(json.dumps(source))
    command('storage','migrate')
    with sqlite3.connect(db) as con:
        legacy_archive(con)
        con.executescript("""PRAGMA user_version=4;
            CREATE TRIGGER block_archive_upgrade BEFORE INSERT ON tabs
            BEGIN SELECT RAISE(ABORT,'after archive migration'); END;""")
    con.close()
    command('doctor')
    command('storage','migrate',success=False)
    with sqlite3.connect(db) as con:
        assert con.execute('PRAGMA user_version').fetchone() == (4,)
        assert not con.execute("SELECT name FROM sqlite_master WHERE name='archived_tabs'").fetchall()
        assert json.loads(con.execute('SELECT data FROM sections WHERE kind=2').fetchone()[0]) == source['archive']
        con.execute('DROP TRIGGER block_archive_upgrade')
    con.close()
    command('storage','migrate')
    command('storage','migrate')
    with sqlite3.connect(db) as con:
        assert con.execute('PRAGMA user_version').fetchone() == (6,)
        assert not con.execute('SELECT data FROM sections WHERE kind=2').fetchall()
        assert not con.execute('PRAGMA foreign_key_check').fetchall()
        assert con.execute('SELECT id FROM archived_tabs ORDER BY rank DESC').fetchall() == [(5,),(3,),(4,)]
        assert not any('TEMP B-TREE' in r[-1] for r in con.execute(
            'EXPLAIN QUERY PLAN SELECT id,data FROM archived_tabs ORDER BY rank DESC'))
        payload = con.execute('SELECT data FROM archived_tabs WHERE id=3').fetchone()[0]
        con.execute('UPDATE archived_tabs SET data=? WHERE id=3',(json.dumps(item(4)).encode(),))
    con.close()
    command('doctor',success=False)
    command('storage','rollback',success=False)
    assert marker.exists() and json.loads(path.read_text()) == source
    with sqlite3.connect(db) as con:
        con.execute('UPDATE archived_tabs SET data=? WHERE id=3',(payload,))
    con.close()
    command('storage','rollback')
    assert json.loads(path.read_text()) == source
    print('Verified v4 archive rollback on failure, indexed order and exact reverse export')


# Upgrade the final history blob only after checking its schema 5 profile links.
with tempfile.TemporaryDirectory() as directory:
    root = Path(directory)
    env = dict(os.environ, XDG_DATA_HOME=directory, QT_QPA_PLATFORM='invalid')
    folder = root/'cramarchy'
    folder.mkdir()
    path = folder/'sidebar.json'
    backup = folder/'sidebar.json.bak'
    db = folder/'browser.db'
    marker = folder/'storage.sqlite'
    visits = [dict(url='https://sensitive.example/same', title=str(i), account=i%2,
                   opaque={'index':i}) for i in range(500)]
    source = dict(original, history=visits)
    path.write_text(json.dumps(source))
    command('storage','migrate')
    with sqlite3.connect(db) as con:
        legacy_history(con)
        con.executescript("""PRAGMA user_version=5;
            CREATE TRIGGER abort_history_upgrade BEFORE INSERT ON sections WHEN new.kind=0
            BEGIN SELECT RAISE(ABORT,'after indexed history'); END;""")
    con.close()
    command('doctor')
    command('storage','migrate',success=False)
    with sqlite3.connect(db) as con:
        assert con.execute('PRAGMA user_version').fetchone() == (5,)
        assert json.loads(con.execute('SELECT data FROM sections WHERE kind=3').fetchone()[0]) == visits
        assert not con.execute("SELECT name FROM sqlite_master WHERE name IN ('history_entries','privacy_cleanup')").fetchall()
        con.execute('DROP TRIGGER abort_history_upgrade')
    con.close()
    command('storage','migrate')
    with sqlite3.connect(db) as con:
        assert con.execute('PRAGMA user_version').fetchone() == (6,)
        assert not con.execute('SELECT data FROM sections WHERE kind=3').fetchall()
        query = ('SELECT h.data FROM history_profiles p JOIN history_entries h USING(position) '
                 'WHERE p.profile_key=? ORDER BY p.position')
        for slot, key in enumerate((b'left-key',b'work-key')):
            assert [json.loads(row[0]) for row in con.execute(query,(key,))] == visits[slot::2]
        assert any('history_by_profile' in row[-1] for row in con.execute('EXPLAIN QUERY PLAN '+query,(key,)))
        assert not con.execute('PRAGMA foreign_key_check').fetchall()
        con.execute('DELETE FROM history_entries WHERE position=499')
    con.close()
    command('doctor',success=False)
    command('storage','rollback',success=False)
    assert marker.exists() and json.loads(path.read_text()) == source
    with sqlite3.connect(db) as con:
        con.execute('INSERT INTO history_entries VALUES(499,?)',(json.dumps(visits[-1]).encode(),))
    con.close()
    backup.write_text(json.dumps(dict(source, history=[dict(visits[0],title='StaleBackup')])))
    command('storage','rollback')
    assert json.loads(path.read_text()) == source == json.loads(backup.read_text())
    print('Verified transactional v5 history upgrade, account index and safe backup replacement')


# Recovery advice must not expose, rewrite or choose a sensitive backup.
with tempfile.TemporaryDirectory() as directory:
    root = Path(directory)
    env = dict(os.environ, XDG_DATA_HOME=directory, QT_QPA_PLATFORM='invalid')
    folder = root/'cramarchy'
    folder.mkdir()
    path = folder/'sidebar.json'
    backup = folder/'sidebar.json.bak'
    marker = folder/'storage.sqlite'
    backup.write_text(json.dumps(dict(state, tabs=[item(1)], archive=[], nextId=2)))

    def finding(error, **fields):
        before = {p.name: p.read_bytes() for p in folder.iterdir()}
        doc = command('doctor', success=False)
        assert doc['error'] == error and doc['readOnly'] and doc['nextStep'], doc
        assert all(doc[k] == v for k,v in fields.items()), doc
        assert {p.name: p.read_bytes() for p in folder.iterdir()} == before

    finding('missing_session', sessionCheck='backup-only', backupValid=True)
    path.write_text('{bad')
    finding('invalid_session', backupValid=True)
    path.write_text('{"version":42}')
    finding('unsupported_session', backupValid=True)
    backup.write_text('{bad')
    path.write_text('{bad')
    finding('invalid_session', backupValid=False)
    marker.write_text('unknown')
    finding('invalid_marker')
    marker.write_text('1\n')
    finding('missing_database')
    (folder/'browser.db').write_bytes(b'not a database')
    finding('invalid_database')
    marker.unlink()
    finding('invalid_session', migrationDebris=True, backupValid=False)
    path.write_text(json.dumps(dict(state, tabs=[item(1)], archive=[], nextId=2)))
    finding('incomplete_migration', sessionCheck='incomplete-migration')
    print('Verified redacted recovery guidance without modifying damaged data')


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
con.execute("UPDATE archived_tabs SET data=zeroblob(2000000) WHERE rank=1")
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


# A 1.3.2 save drops root ownership tables while retaining nested 1.4 keys.
# Positions may have changed, and newly created rows have no keys at all.
with tempfile.TemporaryDirectory() as directory:
    root = Path(directory)
    env = dict(os.environ, XDG_DATA_HOME=directory, QT_QPA_PLATFORM='invalid')
    folder = root/'cramarchy'
    folder.mkdir()
    path = folder/'sidebar.json'
    backup = folder/'sidebar.json.bak'
    visit = dict(url='https://sensitive.example/', title='After downgrade', account=1)
    original = dict(version=1, split=False, space=1, spaces=['Two', 'One'],
                    profiles=['Home', 'Work'], profileIds=[1, 0],
                    tabs=[item(1), item(2)], selectedId=2, nextId=4,
                    archive=[item(3)], history=[visit, dict(visit, account=0)])
    legacy = dict(original, tabs=[dict(item(1), spaceKey='old-office'), item(2)],
                  archive=[dict(item(3), spaceKey='old-home')],
                  history=[dict(visit, profileKey='old-account'), dict(visit, account=0)])
    backup.write_text(json.dumps(original))
    for invalid in (dict(profileIds=[2, 0]), dict(history=[dict(visit, account=-1)]),
                    dict(tabs=[dict(item(1), space=2), item(2)]),
                    dict(spaceKeys=['two', 'one']), dict(tabOwnershipVersion=1),
                    dict(historyOwnershipVersion=1), dict(profileOwnership={}),
                    dict(archive=[dict(item(3), spaceKey=None)])):
        raw = json.dumps(dict(legacy, **invalid))
        path.write_text(raw)
        assert command('doctor', success=False)['error'] == 'invalid_ownership'
        command('storage', 'migrate', success=False)
        assert path.read_text() == raw
    for fallback in (False, True):
        raw = json.dumps(legacy)
        path.write_text('{broken' if fallback else raw)
        backup.write_text(raw if fallback else json.dumps(original))
        report = command('doctor', success=not fallback)
        if fallback:
            assert report['backupValid']
        command('storage', 'migrate')
        assert (backup if fallback else path).read_text() == raw
        command('storage', 'rollback')
        assert json.loads(path.read_text()) == json.loads(backup.read_text()) == original
    print('Reimported mixed legacy rows after downgrade and rejected partial ownership')

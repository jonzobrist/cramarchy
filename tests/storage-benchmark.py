"""Compare SQLite journal costs on a disposable database on the build volume."""
from pathlib import Path
from statistics import median
import sqlite3
import tempfile
import time


def run(folder, mode):
    db = folder / ('trial-' + mode + '.db')
    con = sqlite3.connect(db, isolation_level=None)
    try:
        assert con.execute('PRAGMA journal_mode=' + mode).fetchone()[0] == mode
        con.execute('PRAGMA synchronous=FULL')
        con.execute('PRAGMA secure_delete=ON')
        con.execute('CREATE TABLE tabs(id INTEGER PRIMARY KEY, data BLOB NOT NULL)')
        con.execute('CREATE TABLE sections(kind INTEGER PRIMARY KEY, data BLOB NOT NULL)')
        con.execute('INSERT INTO tabs VALUES(1,zeroblob(180))')
        con.execute('INSERT INTO sections VALUES(2,zeroblob(1600000))')
        if mode == 'wal':
            con.execute('PRAGMA wal_checkpoint(TRUNCATE)')
        samples = []
        peak = 0
        for i in range(103):
            start = time.monotonic_ns()
            con.execute('BEGIN IMMEDIATE')
            con.execute('UPDATE tabs SET data=? WHERE id=1', (bytes([i])*180,))
            con.execute('COMMIT')
            elapsed = (time.monotonic_ns() - start) / 1e6
            if i >= 3:
                samples.append(elapsed)
            peak = max(peak, sum(f.stat().st_size for f in folder.glob(db.name + '-*')))
        print(mode, 'ms p50 %.3f p95 %.3f, peak sidecar bytes after commit %d' %
              (median(samples), sorted(samples)[94], peak))
        if mode == 'wal':
            start = time.monotonic_ns()
            assert con.execute('PRAGMA wal_checkpoint(TRUNCATE)').fetchone()[0] == 0
            print('WAL truncate ms %.3f' % ((time.monotonic_ns()-start)/1e6))
    finally:
        con.close()


if __name__ == '__main__':
    with tempfile.TemporaryDirectory(dir=Path(__file__).resolve().parents[1]/'build') as tmp:
        for journal in ('delete', 'wal'):
            run(Path(tmp), journal)

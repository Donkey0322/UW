#!/usr/bin/env python3
"""Paired on/off logical I/O / memory observations; no speed or disk-I/O claim."""
import csv
import os
import platform
import random
import sys
import tempfile

from source_metadata import git_metadata

SRC = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(SRC, 'tests'))
import test_read_ahead as ra
import test_cache_runs as h


def main():
    version, status = git_metadata(SRC, short=True)
    if status and status.strip():
        version += "-dirty"
    rows = []
    with tempfile.TemporaryDirectory(prefix='cs764-bench-ra-') as work:
        for name, budget, page, count in (
            ('memory', 65536, 4096, 32),
            ('fallback', 4096, 128, 300),
            ('final-stream', 65536, 1024, 2000),
            ('multi-round', 65536, 4096, 8000),
        ):
            binary = h.compile_driver(os.path.join(work, name), budget, page, 512)
            source = os.path.join(work, 'in.txt')
            output = os.path.join(work, 'out.txt')
            records = ['%08d' % i for i in range(count)]
            random.Random(764).shuffle(records)
            h.write_fixed(source, records)
            pair = []
            for mode in ('off', 'on'):
                info, stats = ra.execute(binary, source, output, mode)
                assert h.read_fixed(output) == sorted(records)
                pair.append(info)
                row = dict(version=version,
                           platform=platform.platform(), configuration=name, n=count, seed=764,
                           page=page, cache=512, adaptive='on', cache_runs='on', read_ahead=mode,
                           observer='off', test_hooks='off', oracle='full-row-pass', physical_io='not-measured')
                row.update(info)
                row.update(stats)
                rows.append(row)
                print('%s %s runs=%s rounds=%s comparisons=%d enabled=%s fallback=%s worker=%s consumed=%s peak=%s alloc_peak=%s' % (
                    name, mode, info['runs'], info['rounds'], int(info['run_comparisons'])+int(info['merge_comparisons']),
                    stats['ra_enabled'], stats['ra_fallback'], stats['ra_workers_started'], stats['ra_used_bytes'], info['peak'], info['alloc_peak']))
            ra.same_schedule(*pair)
            if name in ('final-stream', 'multi-round'):
                assert rows[-1]['ra_enabled'] == '1' and int(rows[-1]['ra_used_bytes']) > 0
            if name == 'fallback': assert rows[-1]['ra_fallback'] == 'buffer-small'
            if name == 'memory': assert rows[-1]['ra_workers_started'] == '0'
    target = os.path.join(SRC, 'bench', 'read-ahead', 'stats.csv')
    os.makedirs(os.path.dirname(target), exist_ok=True)
    columns = list(dict.fromkeys(key for row in rows for key in row))
    with open(target, 'w', newline='') as f:
        writer = csv.DictWriter(f, fieldnames=columns)
        writer.writeheader()
        writer.writerows(rows)
    print('wrote %s (%d rows)' % (target, len(rows)))


if __name__ == '__main__':
    main()

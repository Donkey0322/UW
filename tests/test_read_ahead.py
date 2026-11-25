#!/usr/bin/env python3
"""Bounded asynchronous read-ahead: full-row oracles and deterministic hooks."""
import itertools
import os
import random
import subprocess
import sys
import tempfile
import test_cache_runs as h


def stats(stderr):
    lines = [line for line in stderr.splitlines() if line.startswith('sort-stats-read-ahead ')]
    assert len(lines) == 1, stderr
    return h.fields(lines[0])


def execute(binary, source, output, mode, adaptive='on', cache='on', tsv=False,
            query='sort-tsv-alloc', keys='0', extra=()):
    args = ([query, source, output, keys] + list(extra) if tsv else
            ['sort-fixed', source, output, str(len(h.read_fixed(source))), '8'])
    p = h.run(binary, args + ['adaptive=' + adaptive, 'cache-runs=' + cache, 'read-ahead=' + mode])
    assert p.returncode == 0, p.stdout + p.stderr
    info = h.fields(h.result_line(p.stdout))
    h.require_budget(info)
    ra = stats(p.stderr)
    assert int(ra['ra_workers_started']) <= 1 and ra['ra_workers_started'] == ra['ra_workers_ended'], ra
    assert int(ra['ra_max_alive']) <= 1, ra
    assert int(ra['ra_controlled_alloc_bytes']) <= int(info['budget']), ra
    if ra['ra_enabled'] == '1':
        assert 2*int(ra['ra_block_bytes']) + int(ra['ra_control_bytes']) <= int(ra['ra_reader_buffer_bytes']), ra
        assert int(ra['ra_off_thread_reads']) == int(ra['ra_reads']), ra
    return info, ra


def same_schedule(off, on):
    for k in ('runs', 'rounds', 'fan_in', 'fan_in_limit', 'intermediate_fan_in',
              'run_comparisons', 'merge_comparisons', 'write_bytes', 'read_bytes',
              'resident_rows', 'intermediate_out_rows', 'intermediate_out_bytes'):
        if k in off:
            assert off[k] == on[k], (k, off, on)


def fixed_matrix(binary, work, n, shapes, require_enabled=False):
    enabled = False
    rounds = set()
    for shape in shapes:
        rows = ['%08d' % i for i in range(n)]
        if shape == 'reverse': rows.reverse()
        elif shape == 'random': random.Random(764).shuffle(rows)
        elif shape == 'equal': rows = ['00000001']*n
        source = os.path.join(work, 'fixed.txt')
        output = os.path.join(work, 'out.txt')
        h.write_fixed(source, rows)
        for adaptive, cache in itertools.product(('on', 'off'), repeat=2):
            pair = []
            for mode in ('off', 'on'):
                info, ra = execute(binary, source, output, mode, adaptive, cache)
                assert h.read_fixed(output) == sorted(rows)
                pair.append(info)
                rounds.add(int(info['rounds']))
                if ra['ra_enabled'] == '1':
                    assert int(ra['ra_requests']) > 0 and int(ra['ra_used_bytes']) > 0, ra
                    assert int(ra['ra_off_thread_reads']) > 0, ra
                    enabled = True
                if int(info['runs']) == 0: assert ra['ra_workers_started'] == '0'
            same_schedule(*pair)
    if require_enabled: assert enabled, ('no enabled/consumed run', n, sorted(rounds))
    print('  n=%d rounds=%s enabled=%s' % (n, sorted(rounds), enabled))


def tsv_matrix(binary, work):
    rng = random.Random(37)
    # Equal keys carry unique original payloads: full-row stable-order oracle.
    rows = [(None if i % 13 == 0 else str(rng.randrange(8)), str(i % 3),
             ('x'*(5000 + i % 31) if i % 79 == 0 else str(i))) for i in range(1200)]
    source, output = os.path.join(work, 'in.tsv'), os.path.join(work, 'out.tsv')
    h.write_tsv(source, rows, 'k\ts\tp')
    key = lambda row: tuple((v is not None, v or '') for v in row[:2])
    expected = sorted(rows, key=key)
    for adaptive, cache, mode in itertools.product(('on', 'off'), repeat=3):
        execute(binary, source, output, mode, adaptive, cache, True, keys='0,1')
        assert h.read_tsv(output) == expected, 'stable TSV full-row oracle'
    # DISTINCT and COUNT use full-row oracles independently of engine summaries.
    rows = [(None if i % 5 == 0 else str(i % 11), str(i % 7)) for i in range(1500)]
    h.write_tsv(source, rows, 'k\tp')
    for mode, adaptive, cache in itertools.product(('on', 'off'), repeat=3):
        execute(binary, source, output, mode, adaptive, cache, True,
                query='sort-distinct-alloc', keys='0,1')
        assert h.read_tsv(output) == sorted(set(rows), key=lambda r: tuple((x is not None, x or '') for x in r))
        execute(binary, source, output, mode, adaptive, cache, True,
                query='sort-count-alloc', keys='0', extra=('*',))
        counts = {}
        for k, _ in rows: counts[k] = counts.get(k, 0) + 1
        assert h.read_tsv(output) == [(k, str(counts[k])) for k in sorted(counts, key=lambda x: (x is not None, x or ''))]


def compile_probe(directory):
    original = h.FLAGS
    h.FLAGS = (original or '-std=c++11 -O1') + ' -DCS764_READ_AHEAD_TEST'
    try: return h.compile_driver(directory, 65536, 4096, 512)
    finally: h.FLAGS = original


def main():
    with tempfile.TemporaryDirectory(prefix='cs764-ra-') as work:
        single = h.compile_driver(os.path.join(work, 'single'), 65536, 1024, 512)
        large = h.compile_driver(os.path.join(work, 'large'), 65536, 4096, 512)
        tiny = h.compile_driver(os.path.join(work, 'tiny'), 4096, 128, 512)
        page800 = h.compile_driver(os.path.join(work, 'p800'), 4096, 800, 512)
        probe = compile_probe(os.path.join(work, 'probe'))
        h.case('in-memory empty / singleton / duplicates / shapes', lambda: [
            fixed_matrix(large, work, n, ('ascending', 'reverse', 'equal', 'random')) for n in (0, 1, 32)])
        h.case('single-round / resident + disk on/off schedule', lambda: fixed_matrix(single, work, 2000, ('random',), True))
        h.case('multi-round and actual worker consumption', lambda: fixed_matrix(large, work, 8000, ('ascending', 'reverse', 'equal', 'random'), True))
        h.case('4096/page128 synchronous fallback', lambda: fixed_matrix(tiny, work, 300, ('random',)))
        h.case('4096/page800 support preserved', lambda: fixed_matrix(page800, work, 300, ('random',)))
        h.case('stable TSV / NULL / composite / long cross-block / DISTINCT / COUNT', lambda: tsv_matrix(large, work))
        source = os.path.join(work, 'ascending.txt')
        h.write_fixed(source, ['%08d' % i for i in range(8000)])
        for mode in ('barrier', 'early', 'start-fail', 'eintr', 'short', 'io-error',
                     'late-error', 'init-fail', 'record-fail', 'isolation', 'run-truncate',
                     'run-tail', 'run-corrupt', 'run-tsv'):
            def check(mode=mode):
                p = h.run(probe, ['ra-probe', mode, source], timeout=60)
                assert p.returncode == 0, p.stdout + p.stderr
                assert 'cleanup=1' in p.stdout, p.stdout
                if mode in ('barrier', 'early'): assert 'pending_read=1 correct_output=1' in p.stdout
                if mode == 'start-fail':
                    assert 'ra_fallback=thread-start' in p.stderr
                    assert stats(p.stderr)['ra_raw_pread_bytes'] == '0'
                print('  ' + p.stdout.strip().replace('\n', '\n  '))
            if mode == 'record-fail' and h.SANITIZER:
                print('NOT-RUN deterministic probe Record operator-new failure injection (ASan); not counted as passed')
            else:
                h.case('deterministic probe ' + mode, check)
        def cli():
            for args in (['--read-ahead'], ['--read-ahead', 'maybe'],
                         ['--read-ahead', 'on', '--read-ahead', 'off'],
                         ['--adaptive', 'on', '--adaptive', 'off'],
                         ['--cache-runs', 'on', '--cache-runs', 'off']):
                assert h.run(h.TEST, args).returncode != 0
            output = os.path.join(work, 'cli.txt')
            p = h.run(h.TEST, ['--count', '32', '--size', '8', '--output', output,
                              '--adaptive', 'off', '--cache-runs', 'off', '--read-ahead', 'on'])
            assert p.returncode == 0, p.stdout + p.stderr
            assert stats(p.stderr)['ra_workers_started'] == '0'
            for tokens in (['read-ahead=maybe'], ['read-ahead=on', 'read-ahead=off'],
                           ['adaptive=on', 'adaptive=off'], ['cache-runs=on', 'cache-runs=off']):
                assert h.run(large, ['sort-fixed', source, output, '8000', '8'] + tokens).returncode != 0
            assert h.run(large, ['sort-fixed']).returncode != 0
        h.case('CLI on/off, invalid / duplicate / missing options', cli)
    print('read-ahead: %d passed, %d failed' % (h.PASSED, h.FAILED))
    if h.SANITIZER: print('NOT-RUN independent allocation tracking / operator-new injection / worker-new guard under ASan')
    return 1 if h.FAILED else 0


if __name__ == '__main__':
    sys.exit(main())

#!/usr/bin/env python3
"""Logical SSD/HDD placement, exact quotas, stable full-row oracles."""
import collections
import itertools
import os
import random
import subprocess
import sys
import tempfile
from pathlib import Path
import test_cache_runs as h


def compile_driver(folder, memory=8192, page=128, cache=4096, hooks=False, ssd=None, hdd=None):
    folder=Path(folder); folder.mkdir(parents=True,exist_ok=True)
    override=folder/'override'; override.mkdir(exist_ok=True)
    h.write_header(str(override),memory,page,cache)
    if ssd is not None or hdd is not None:
        p=override/'MemHierarchy.h'; text=p.read_text()
        import re
        if ssd is not None: text=re.sub(r'^#define SSD_SIZE.*$', '#define SSD_SIZE %dUL'%ssd,text,flags=re.M)
        if hdd is not None: text=re.sub(r'^#define HDD_SIZE.*$', '#define HDD_SIZE %dUL'%hdd,text,flags=re.M)
        p.write_text(text)
    binary=folder/'driver'
    flags=h.FLAGS.split() if h.FLAGS else ['-std=c++11','-O1','-Wall','-pedantic','-pthread']
    cmd=['g++','-pthread','-I'+str(override),'-I'+h.SRC]+flags
    if hooks: cmd+=['-DCS764_STORAGE_TIERS_TEST','-DCS764_READ_AHEAD_TEST']
    cmd+=['-o',str(binary)]+[os.path.join(h.SRC,s) for s in h.SOURCES]
    p=subprocess.run(cmd,capture_output=True,text=True)
    assert p.returncode==0,p.stderr
    return str(binary)


def tier_stats(stderr):
    lines=[x for x in stderr.splitlines() if x.startswith('sort-stats-tiers ')]
    assert len(lines)==1,stderr
    return h.fields(lines[0])


def roots(work):
    a=Path(work)/'ssd root'; b=Path(work)/'hdd root'
    for p in (a,b):
        p.mkdir(exist_ok=True); (p/'sentinel').write_text('keep\n')
    return a,b


def clean_roots(pair):
    for p in set(pair):
        assert sorted(x.name for x in p.iterdir())==['sentinel'],list(p.iterdir())
        assert (p/'sentinel').read_text()=='keep\n'


def run_case(binary,work,rows,ssd=4096,hdd=0,on=True,flags=(),tsv=False,mode='plain',keys=(0,),counted=2,pair=None,error=False):
    pair=pair or roots(work)
    src=Path(work)/'in'; out=Path(work)/'out'
    if tsv:
        width=len(rows[0]) if rows else 3
        h.write_tsv(str(src),rows,'\t'.join('c%d'%i for i in range(width)))
        command={'plain':'sort-tsv-alloc','distinct':'sort-distinct-alloc','count':'sort-count-alloc'}[mode]
        args=[command,str(src),str(out),','.join(map(str,keys))]
        if mode=='count': args.append(str(counted))
    else:
        h.write_fixed(str(src),rows)
        args=['sort-fixed',str(src),str(out),str(len(rows)),str(len(rows[0]) if rows else 8)]
    args+=['storage-tiers='+('on' if on else 'off')]
    if on: args+=['ssd-dir='+str(pair[0]),'hdd-dir='+str(pair[1]),'ssd-limit='+str(ssd),'hdd-limit='+str(hdd)]
    p=h.run(binary,args+list(flags),timeout=180)
    assert p.returncode==(1 if error else 0),p.stdout+p.stderr
    clean_roots(pair)
    if error: return p,None,None
    info=h.fields(h.result_line(p.stdout)); h.require_budget(info)
    stats=tier_stats(p.stderr)
    assert int(stats['tier_ssd_committed'])==int(stats['tier_hdd_committed'])==int(stats['tier_ssd_reserved'])==int(stats['tier_hdd_reserved'])==0,stats
    assert int(stats['tier_ssd_peak'])<=ssd if on else True
    if hdd and on: assert int(stats['tier_hdd_peak'])<=hdd
    if tsv:
        result=h.read_tsv(str(out))
        key=lambda r:tuple((r[k] is not None,r[k] or '') for k in keys)
        ordered=sorted(rows,key=key)
        if mode=='plain': want=ordered
        elif mode=='distinct':
            want=[]
            for r in ordered:
                if not want or tuple(r)!=tuple(want[-1]): want.append(r)
        else:
            want=[]
            for _,group in itertools.groupby(ordered,key=lambda r:tuple(r[k] for k in keys)):
                group=list(group); want.append(tuple(group[0][k] for k in keys)+(str(sum(counted==-1 or r[counted] is not None for r in group)),))
        assert [tuple(r) for r in result]==[tuple(r) for r in want],(result[:5],want[:5],p.stdout,p.stderr)
    else: assert h.read_fixed(str(out))==sorted(rows)
    return p,info,stats


def fixed(n,width=8,seed=714):
    rng=random.Random(seed)
    return [('q'*(width-8)+'%08d'%rng.randrange(max(1,n//3))) for _ in range(n)]


def section(stderr,prefix):
    lines=[x for x in stderr.splitlines() if x.startswith(prefix+' ')]
    assert len(lines)==1,stderr
    return h.fields(lines[0])


def probe(binary,mode,source,pair,timeout=240):
    p=h.run(binary,['tier-probe',mode,str(source),str(pair[0]),str(pair[1])],timeout=timeout)
    assert p.returncode==0,p.stdout+p.stderr
    clean_roots(pair)
    for line in p.stdout.splitlines():
        if line.startswith(('TIER-PROBE','TIER-SYNC','TIER-RESOURCES','TIER-NEW-SCAN','TIER-QUOTA','NOT-RUN')): print('  '+line)
    return p


def main():
    with tempfile.TemporaryDirectory(prefix='tiers-tests-') as temp:
        work=Path(temp); pair=roots(work)
        small=compile_driver(work/'small')
        large=compile_driver(work/'large',65536,4096)
        hooks=compile_driver(work/'hooks',hooks=True)
        async_hooks=compile_driver(work/'async-hooks',65536,4096,hooks=True)
        capped=compile_driver(work/'capped',ssd=10000,hdd=20000)
        def placement():
            for n in (0,1):
                p,i,s=run_case(small,work,fixed(n)); assert i['runs']=='0' and s['tier_ssd_initial_runs']==s['tier_hdd_initial_runs']=='0'
            data=fixed(1500)
            for cap in (0,1,4096,1000000):
                p,i,s=run_case(small,work,data,ssd=cap)
                if cap in (0,1): assert s['tier_ssd_initial_runs']==s['tier_ssd_intermediate_runs']=='0'
                if cap==1000000: assert s['tier_hdd_initial_runs']==s['tier_hdd_intermediate_runs']=='0'
                if cap==4096: assert int(s['tier_ssd_initial_runs']) and int(s['tier_hdd_initial_runs']) and int(s['tier_mixed_groups'])
                print('  cap=%d runs=%s rounds=%s fan=%s SSD/HDD=%s/%s mixed=%s reuse=%s peak=%s alloc=%s'%(cap,i['runs'],i['rounds'],i['fan_in'],s['tier_ssd_initial_runs'],s['tier_hdd_initial_runs'],s['tier_mixed_groups'],s['tier_ssd_reuse_runs'],i['peak'],i.get('alloc_peak')))
            p,i,s=run_case(small,work,fixed(200),ssd=500)
            assert int(s['tier_mixed_final']) and int(s['tier_resident_disk']),s
            run_case(small,work,data,ssd=0,hdd=200,error=True)
            run_case(small,work,fixed(300),pair=(pair[0],pair[0]),ssd=500)
            run_case(capped,work,fixed(300),ssd=5000,hdd=20000)
            probe(hooks,'quota',work/'in',pair)
        h.case('placement, exact quotas, overlap, reuse, mixed final and resident',placement)
        def correctness():
            rng=random.Random(714)
            data=[(None if rng.randrange(9)==0 else 'q'*27+str(rng.randrange(13)),
                   None if rng.randrange(7)==0 else 'payload-%04d'%i,
                   None if rng.randrange(9)==0 else 'k'*27+str(rng.randrange(11))) for i in range(350)]
            for shape in ([],data[:1],data,list(reversed(data)),sorted(data,key=lambda r:((r[2] is not None,r[2] or ''),(r[0] is not None,r[0] or '')))):
                run_case(small,work,shape,tsv=True,keys=(2,0))
            duplicate=data+data[:80]
            rng.shuffle(duplicate)
            run_case(small,work,duplicate,tsv=True,mode='distinct',keys=(2,0,1))
            for counted in (-1,1,2): run_case(small,work,duplicate,tsv=True,mode='count',keys=(2,0),counted=counted)
            for mode in ('distinct','count'):
                p,i,s=run_case(large,work,duplicate*3,tsv=True,mode=mode,
                               keys=(2,0,1) if mode=='distinct' else (2,0),
                               flags=['read-ahead=on','ovc=on'],ssd=32768)
                assert int(i['runs'])>1,i
                r=section(p.stderr,'sort-stats-read-ahead'); o=section(p.stderr,'sort-stats-ovc')
                print('  %s tiers=1 requested_ra=1 actual_ra=%s requested_ovc=1 actual_ovc=%s fallback=%s runs=%s peak=%s alloc=%s'%
                      (mode,r['ra_enabled'],o['ovc_enabled'],o['ovc_fallback'],i['runs'],i['peak'],i.get('alloc_peak')))
            for length in (22,23,28,31,32,47,48,128):
                rows=[('x'*length+str(i%5),'payload-%d'%i,None if i%7==0 else 'k') for i in range(160)]
                run_case(small,work,rows,tsv=True,keys=(2,0))
            rows=[('k','payload-%04d'%i,'same') for i in range(350)]; rng.shuffle(rows)
            run_case(small,work,rows,tsv=True,keys=(2,0))
            source=work/'probe-input'; h.write_tsv(str(source),data[:128],'c0\tc1\tc2')
            for m in ('evidence','interleave'): probe(hooks,m,source,pair)
        h.case('stable fixed/TSV, NULL, permutations, DISTINCT/COUNT and iterator isolation',correctness)
        def matrix():
            # Same truly external rows in all 32 combinations. Try deterministic
            # lengths only to find a tail with room for actual optional metadata.
            data=fixed(8000,256)
            records=[]
            for adaptive,cache,ahead,ovc,tiers in itertools.product((False,True),repeat=5):
                flags=['adaptive='+('on' if adaptive else 'off'),'cache-runs='+('on' if cache else 'off'),
                       'read-ahead='+('on' if ahead else 'off'),'ovc='+('on' if ovc else 'off')]
                p,i,s=run_case(large,work,data,ssd=32768,on=tiers,flags=flags)
                assert int(i['runs'])>1,i
                a=section(p.stderr,'sort-stats-adaptive'); c=section(p.stderr,'sort-stats-cache')
                r=section(p.stderr,'sort-stats-read-ahead'); o=section(p.stderr,'sort-stats-ovc')
                assert a['enabled']==str(int(adaptive)) and c['cache_enabled']==str(int(cache))
                assert r['ra_requested']==str(int(ahead)) and o['ovc_requested']==str(int(ovc)) and s['tier_requested']==str(int(tiers))
                records.append((adaptive,cache,ahead,ovc,tiers,r['ra_enabled'],o['ovc_enabled'],o['ovc_fallback']))
                print('  MATRIX requested=%s actual_ra=%s actual_ovc=%s fallback=%s runs=%s'%(''.join(str(int(x)) for x in (adaptive,cache,ahead,ovc,tiers)),r['ra_enabled'],o['ovc_enabled'],o['ovc_fallback'],i['runs']))
            assert len(records)==32
            assert any(x[2] and x[4] and x[5]=='1' for x in records),'no actual tier/read-ahead combination'
            assert any(x[3] and x[4] and x[6]=='1' for x in records),'no actual tier/OVC combination'
        h.case('adaptive x cache x read-ahead x OVC x tiers: 32 external combinations',matrix)
        def failures():
            rng=random.Random(714)
            rows=[('q'*27+str(i%13),'v'*27+str(i%11),'k'*27+str(i%7)) for i in range(128)]
            rng.shuffle(rows); source=work/'probe-input'; h.write_tsv(str(source),rows,'c0\tc1\tc2')
            for mode in ('mkdir0','mkdir1','dir-new','reserve-new','reserve','write','flush','close','remove',
                         'truncate-ssd','truncate-hdd','corrupt-ssd','corrupt-hdd','tail-ssd','tail-hdd','scan'):
                probe(hooks,mode,source,pair,timeout=900)
            h.write_tsv(str(source),rows*4,'c0\tc1\tc2')
            for mode in ('intermediate-read','intermediate-write','intermediate-flush','intermediate-close'):
                probe(hooks,mode,source,pair)
            blobs=[('q'*500+str(i%13),'v'*500+str(i%11),'k'*500+str(i%7)) for i in range(300)]
            rng.shuffle(blobs); h.write_tsv(str(source),blobs,'c0\tc1\tc2')
            for mode, output in (('early', '3'), ('pending-delete', '0'), ('async-error', '0')):
                for trial in range(1, 31):
                    p = probe(async_hooks, mode, source, pair, timeout=30)
                    sync = section(p.stdout, 'TIER-SYNC')
                    cancelled = '0' if mode == 'early' else '1'
                    assert sync == dict(mode=mode, entered='1', output=output, stop='1',
                                        joined='1', pending_cancelled=cancelled,
                                        close_after_wakeup=cancelled, removed_after_join='1'), (trial, sync)
                print('  SYNC mode=%s trials=30 passed=30 exit=0' % mode)
        h.case('allocation/I/O/corruption failures, live workers, sticky failure and pre-exit cleanup',failures)
        def cli():
            source=work/'cli-in'; out=work/'cli-out'; data=fixed(20); h.write_fixed(str(source),data)
            base=['--count','20','--size','8','--input',str(source),'--output',str(out)]
            valid=['--storage-tiers','on','--ssd-dir',str(pair[0]),'--hdd-dir',str(pair[1]),'--ssd-limit','4096','--hdd-limit','0']
            p=h.run(h.TEST,base+valid); assert p.returncode==0,p.stdout+p.stderr; clean_roots(pair)
            assert h.read_fixed(str(out))==sorted(data)
            for extra in (['--storage-tiers'],['--storage-tiers','bad'],['--storage-tiers','on'],
                          ['--ssd-dir',str(pair[0])],['--ssd-limit','-1'],['--ssd-limit','18446744073709551616'],
                          ['--hdd-limit','1x'],['--ssd-dir',str(pair[0]),'--ssd-dir',str(pair[0])],
                          valid+['--storage-tiers','off'],['--storage-tiers','on','--ssd-dir',str(work/'absent'),'--hdd-dir',str(pair[1])],
                          ['--storage-tiers','on','--ssd-dir',str(pair[0]/'sentinel'),'--hdd-dir',str(pair[1])],
                          ['--storage-tiers','on','--ssd-dir','x'*401,'--hdd-dir',str(pair[1])]):
                p=h.run(h.TEST,base+extra); assert p.returncode==1,p.stdout+p.stderr;clean_roots(pair)
            args=['sort-fixed',str(source),str(out),'20','8','storage-tiers=on','ssd-dir='+str(pair[0]),'hdd-dir='+str(pair[1])]
            for extra in (['ssd-limit=-1'],['ssd-limit=18446744073709551616'],['hdd-limit=1x'],['storage-tiers=off'],['ssd-dir=']):
                p=h.run(small,args+extra); assert p.returncode==1,p.stdout+p.stderr
            for extra in (['ssd-limit=10001'],['hdd-limit=0'],['hdd-limit=20001']):
                p=h.run(capped,args+extra); assert p.returncode==1,p.stdout+p.stderr
        h.case('CLI validation, space paths, roots, static capacity ceilings',cli)
    if h.SANITIZER: print('NOT-RUN operator-new injection and independent allocation peak/balance under ASan; LSan support is checked separately')
    print('storage-tiers: %d passed, %d failed'%(h.PASSED,h.FAILED))
    return bool(h.FAILED)


if __name__=='__main__': sys.exit(main())

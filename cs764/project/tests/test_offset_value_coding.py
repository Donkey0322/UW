#!/usr/bin/env python3
"""OVC: stable full-row oracles, code invariant, byte-work and lifecycle."""
import os,sys,random,itertools,tempfile
import test_cache_runs as h

def ovc(stderr):
    lines=[s for s in stderr.splitlines() if s.startswith('sort-stats-ovc ')]
    assert len(lines)==1,stderr
    return h.fields(lines[0])

def run_case(binary,work,rows,on='on',adaptive='on',cache='on',read='off',control=False,tsv=False,query='sort-tsv-alloc',keys='0',extra=(),header=None):
    source=os.path.join(work,'in');out=os.path.join(work,'out')
    if tsv:h.write_tsv(source,rows,header or ('a\tb\tc' if len(rows[0])==3 else 'a\tb'))
    else:h.write_fixed(source,rows)
    args=([query,source,out,keys]+list(extra) if tsv else ['sort-fixed',source,out,str(len(rows)),str(len(rows[0]) if rows else 8)])
    p=h.run(binary,args+['adaptive='+adaptive,'cache-runs='+cache,'read-ahead='+read,'ovc='+on,'ovc-control='+('on' if control else 'off')])
    assert p.returncode==0,p.stdout+p.stderr
    info=h.fields(h.result_line(p.stdout));h.require_budget(info)
    s=ovc(p.stderr)
    assert int(s['ovc_comparisons'])==sum(int(s[k]) for k in ('ovc_code_only','ovc_continuations','ovc_initial','ovc_successor'))
    if not tsv:h.require_classified_keys(info)
    result=h.read_tsv(out) if tsv else h.read_fixed(out)
    return info,s,result,p.stderr

def schedule(a,b):
    for k in ('runs','rounds','fan_in','fan_in_limit','intermediate_fan_in','intermediate_out_rows','intermediate_out_bytes','write_bytes','read_bytes','resident_rows'):
        assert a[k]==b[k],(k,a,b)

def data(shape,n=8000,seed=42):
    if shape=='long-tail':rows=['x'*248+'%08d'%i for i in range(n)]
    elif shape=='long-groups':rows=['x'*192+'%04d'%(i%41)+'y'*52+'%08d'%i for i in range(n)]
    elif shape=='equal':rows=['x'*256]*n
    else:
        rng=random.Random(seed)
        rows=[''.join(rng.choice('abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789') for _ in range(8)) for i in range(n)]
    random.Random(seed).shuffle(rows);return rows

def benefit(binary,work,shape,seed=42):
    rows=data(shape,seed=seed)
    a,sa,oa,_=run_case(binary,work,rows,control=True,read='on')
    b,sb,ob,_=run_case(binary,work,rows,read='on')
    assert sa['ovc_enabled']==sb['ovc_enabled']=='1',(sa,sb)
    assert oa==ob==sorted(rows)
    schedule(a,b)
    assert int(sb['ovc_code_only'])>0
    ratio=int(sb['ovc_symbols'])/int(sa['ovc_symbols'])
    if shape in ('long-tail','long-groups'):assert ratio<=.70,(shape,ratio,sa,sb)
    print('BENEFIT shape=%s seed=%d ratio=%.4f on=%s full=%s code_only=%s metadata=%s peak=%s independent=%s'%(shape,seed,ratio,sb['ovc_symbols'],sa['ovc_symbols'],sb['ovc_code_only'],sb['ovc_metadata_bytes'],b['peak'],b['alloc_peak']))
    return a,sa,b,sb

def main():
    with tempfile.TemporaryDirectory(prefix='cs764-ovc-') as w:
        large=h.compile_driver(os.path.join(w,'large'),65536,4096,512)
        tiny=h.compile_driver(os.path.join(w,'tiny'),4096,128,512)
        p800=h.compile_driver(os.path.join(w,'p800'),4096,800,512)
        old=h.FLAGS;h.FLAGS=(old or '-std=c++11 -O1')+' -DCS764_OVC_TEST -DCS764_READ_AHEAD_TEST'
        try:probe=h.compile_driver(os.path.join(w,'probe'),65536,4096,512)
        finally:h.FLAGS=old
        import ovc_admission
        h.case('admission A/B/C and capacity boundaries',lambda:ovc_admission.check(sys.modules[__name__],h,tiny,large,w))
        def shapes():
            for n in (0,1,32,1000,8000):
                for kind in ('ascending','reverse','random','equal'):
                    rows=['%08d'%i for i in range(n)]
                    if kind=='reverse':rows.reverse()
                    if kind=='random':random.Random(7).shuffle(rows)
                    if kind=='equal':rows=['00000000']*n
                    off,_,a,_=run_case(large,w,rows,on='off')
                    on,s,b,_=run_case(large,w,rows)
                    assert a==b==sorted(rows);schedule(off,on)
                    if n<33:assert s['ovc_enabled']=='0'
        h.case('shape / memory / external / stable full rows',shapes)
        def matrix():
            rows=data('short')
            enabled=[]
            for a,c,r,o in itertools.product(('off','on'),repeat=4):
                info,s,out,err=run_case(large,w,rows,o,a,c,r)
                assert out==sorted(rows)
                ra=[h.fields(x) for x in err.splitlines() if x.startswith('sort-stats-read-ahead ')][0]
                if o=='on':assert s['ovc_enabled']=='1'
                if r=='on':assert ra['ra_enabled']=='1'
                enabled.append((a,c,r,o,s['ovc_enabled'],ra['ra_enabled']))
            print('MATRIX adaptive,cache,read,ovc,ovc_enabled,ra_enabled='+repr(enabled))
        h.case('16 external combinations actual OVC + read-ahead',matrix)
        def tsv():
            rows=[(None if i%11==0 else ['a','a','aa','ab'][i%4],str(i),'x'*(i%7+1)) for i in range(1800)]
            key=lambda r:tuple((v is not None,v or '') for v in (r[2],r[0]))
            for mode in ('on','off'):
                _,_,out,_=run_case(large,w,rows,on=mode,tsv=True,keys='2,0',read='on')
                assert out==sorted(rows,key=key)
            # DISTINCT/COUNT full row oracle, no OVC code used as oracle.
            rows=[(None if i%11==0 else str(i%17),str(i%5)) for i in range(1800)]
            k=lambda r:tuple((v is not None,v or '') for v in r)
            for mode in ('on','off'):
                _,_,out,_=run_case(large,w,rows,on=mode,tsv=True,query='sort-distinct-alloc',keys='0,1',read='on')
                assert out==sorted(set(rows),key=k)
                _,_,out,_=run_case(large,w,rows,on=mode,tsv=True,query='sort-count-alloc',keys='0',extra=('*',),read='on')
                counts={}
                for x,_ in rows:counts[x]=counts.get(x,0)+1
                assert out==[(x,str(counts[x])) for x in sorted(counts,key=lambda x:(x is not None,x or ''))]
            rows=[(None if i%11==0 else str(i%17),str(i%5)) for i in range(8000)]
            source=os.path.join(w,'witness.in');dest=os.path.join(w,'witness.out')
            h.write_tsv(source,rows,'a\tb')
            for query,keys,extra in [('witness-tsv','0',[]),('sort-distinct','0,1',[]),('sort-count','0',['*'])]:
                p=h.run(large,[query,source,dest,keys]+extra+['ovc=on','read-ahead=on'])
                assert p.returncode==0 and 'verified=1' in p.stdout,p.stdout+p.stderr
                print('WITNESS',query,'ovc='+ovc(p.stderr)['ovc_enabled'])
        h.case('TSV NULL/prefix/composite/non-natural keys/reducers',tsv)
        def budgets():
            for b in (tiny,p800):
                off,_,a,_=run_case(b,w,data('short',300),on='off')
                on,s,c,_=run_case(b,w,data('short',300),read='on')
                assert a==c;schedule(off,on)
                print('BUDGET',on['budget'],s['ovc_enabled'],s['ovc_fallback'],on['peak'],on['alloc_peak'])
            _,s,_,_=run_case(large,w,data('short',2000))
            assert s['ovc_enabled']=='0' and s['ovc_fallback']=='budget',s
        h.case('small budgets / safe metadata fallback',budgets)
        for shape in ('long-tail','long-groups','equal','short'):
            for seed in (7,42):h.case('byte work '+shape+' '+str(seed),lambda shape=shape,seed=seed:benefit(large,w,shape,seed))
        source=os.path.join(w,'probe.in');h.write_fixed(source,['%08d'%i for i in range(8000)])
        for mode in ('differential','state','state-scan','build','replay','successor','scan','early','read-error','isolation','fixed-count','roundtrip'):
            if h.SANITIZER and mode in ('state','state-scan','successor','scan'):
                print('NOT-RUN operator-new '+mode+' (ASan); not counted as passed');continue
            def check(mode=mode):
                p=h.run(probe,['ovc-probe',mode,source],timeout=120)
                assert p.returncode==0,p.stdout+p.stderr
                assert 'cleanup=1' in p.stdout
                print('\n'.join(x for x in p.stdout.splitlines() if x.startswith(('DIFFERENTIAL','FAILURE','OVCPROBE'))))
            h.case('probe '+mode,check)
        def cli():
            for args in (['--ovc'],['--ovc','bad'],['--ovc','on','--ovc','off']):assert h.run(h.TEST,args).returncode!=0
            for tokens in (['ovc=bad'],['ovc=on','ovc=off']):
                assert h.run(large,['sort-fixed',source,os.path.join(w,'out'),'8000','8']+tokens).returncode!=0
            p=h.run(h.TEST,['--input',source,'--count','8000','--size','8','--output',os.path.join(w,'cli.out'),'--ovc','on'])
            assert p.returncode==0,p.stdout+p.stderr
        h.case('CLI parsing and PlanOwner path',cli)
    print('OVC tests: %d passed, %d failed'%(h.PASSED,h.FAILED))
    return bool(h.FAILED)
if __name__=='__main__':sys.exit(main())

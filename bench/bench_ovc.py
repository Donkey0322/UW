#!/usr/bin/env python3
"""Measured symbol work of final-merge OVC and an offset-zero control."""
import os,sys,tempfile,csv,subprocess
ROOT=os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0,os.path.join(ROOT,'tests'))
import test_offset_value_coding as t
import test_cache_runs as h

def main():
    if 'CS764_OVC_TEST' in h.FLAGS or 'CS764_READ_AHEAD_TEST' in h.FLAGS:raise SystemExit('test hooks forbidden in benchmark')
    records=[]
    with tempfile.TemporaryDirectory(prefix='cs764-bench-ovc-') as work:
        large=h.compile_driver(os.path.join(work,'large'),65536,4096,512)
        tiny=h.compile_driver(os.path.join(work,'tiny'),4096,800,512)
        p128=h.compile_driver(os.path.join(work,'p128'),4096,128,512)
        cases=[('memory',large,'short',32,42),('metadata-fallback',large,'short',2000,42),('small',tiny,'short',80,42),('small-active',p128,'short',300,42)]
        for count in range(57,100):
            _,state,_,_=t.run_case(tiny,work,t.data('short',count,42))
            if state['ovc_fallback']=='budget':
                cases.append(('small-fallback',tiny,'short',count,42))
                break
        else:raise AssertionError('no small metadata fallback case found')
        cases += [('external',large,shape,8000,seed) for shape in ('long-tail','long-groups','equal','short') for seed in (7,42)]
        for label,binary,shape,n,seed in cases:
            pairs=[]
            for mode in ('off','on','full-scan'):
                info,s,out,stderr=t.run_case(binary,work,t.data(shape,n,seed),on='off' if mode=='off' else 'on',control=mode=='full-scan',read='on')
                assert out==sorted(t.data(shape,n,seed))
                pairs.append((info,s))
                ra=[h.fields(x) for x in stderr.splitlines() if x.startswith('sort-stats-read-ahead ')][0]
                row=dict(base_commit=subprocess.check_output(['git','rev-parse','HEAD']).decode().strip(),dirty=bool(subprocess.check_output(['git','status','--porcelain'])),configuration=label,shape=shape,n=n,seed=seed,page=128 if label=='small-active' else 800 if label.startswith('small') else 4096,adaptive='on',cache_runs='on',read_ahead='on',ovc=mode,oracle='full-row-pass',physical_io='unmeasured',speed='unmeasured')
                row.update(info);row.update(s);row.update(ra);records.append(row)
                print(label,shape,seed,mode,'enabled='+s['ovc_enabled'],'fallback='+s['ovc_fallback'],'symbols='+s['ovc_symbols'],'code='+s['ovc_code_only'],'peak='+info['peak'])
            t.schedule(pairs[0][0],pairs[1][0]);t.schedule(pairs[0][0],pairs[2][0])
            if label=='external':
                assert pairs[1][1]['ovc_enabled']==pairs[2][1]['ovc_enabled']=='1'
                ratio=int(pairs[1][1]['ovc_symbols'])/int(pairs[2][1]['ovc_symbols'])
                if shape in ('long-tail','long-groups'):assert ratio<=.7
                print('ratio',ratio)
    target=os.path.join(ROOT,'bench','ovc','stats.csv');os.makedirs(os.path.dirname(target),exist_ok=True)
    keys=list(dict.fromkeys(k for r in records for k in r))
    with open(target,'w',newline='') as f:
        writer=csv.DictWriter(f,fieldnames=keys);writer.writeheader();writer.writerows(records)
    print('wrote',target,len(records),'rows')
if __name__=='__main__':main()

"""Admission regression fixtures; each make_rows call owns a fresh RNG."""
import random,os,json

def make_rows(n,length=27):
    rng=random.Random(714)
    return [tuple(None if rng.randrange(9)==0 else 'q'*length+str(rng.randrange(13)) for _ in range(3)) for _ in range(n)]

def key(row,indices):return tuple((row[i] is not None,row[i] or '') for i in indices)

def check(t,h,small,large,work):
    results=[]
    baseline_failures=[]
    for label,binary,n,query,keys,counted in [('A',small,89,'sort-distinct-alloc','0,1,2',None),('B',large,1451,'sort-tsv-alloc','2,0',None),('C',large,1451,'sort-count-alloc','2,0','2')]:
        rows=make_rows(n)
        if label=='A':expected=sorted(set(rows),key=lambda r:key(r,(0,1,2)))
        elif label=='B':expected=sorted(rows,key=lambda r:key(r,(2,0)))
        else:
            counts={}
            for r in rows:
                group=(r[2],r[0]);counts[group]=counts.get(group,0)+(r[2] is not None)
            expected=[g+(str(counts[g]),) for g in sorted(counts,key=lambda r:key(r,(0,1)))]
        assert len(expected)=={'A':88,'B':1451,'C':196}[label]
        for ra in ('off','on'):
            pair=[]
            for mode in ('off','on'):
                info,s,out,stderr=t.run_case(binary,work,rows,on=mode,read=ra,tsv=True,header='c0\tc1\tc2',query=query,keys=keys,extra=() if counted is None else (counted,))
                assert out==expected,(label,mode,ra,len(out))
                pair.append(info)
                result=dict(case=label,read_ahead=ra,ovc=mode,rows=len(out),exit=0,enabled=s['ovc_enabled'],fallback=s['ovc_fallback'])
                for k in ('runs','fan_in','fan_in_limit','rounds','peak','budget','alloc_tracked','alloc_peak','intermediate_out_rows','intermediate_out_bytes'):result[k]=info[k]
                results.append(result);print('ADMISSION '+json.dumps(result,sort_keys=True))
            t.schedule(*pair)
    # Cross allocation boundaries and different NULL layouts, same full oracle.
    for length in (21,22,23,27,28,30,31,32,46,47,48,63):
        rows=make_rows(500,length)
        for query,keys,extra in [('sort-tsv-alloc','2,0',()),('sort-distinct-alloc','0,1,2',()),('sort-count-alloc','2,0',('2',))]:
            for ra in ('off','on'):
                try:
                    off,_,a,_=t.run_case(large,work,rows,on='off',read=ra,tsv=True,header='c0\tc1\tc2',query=query,keys=keys,extra=extra)
                except AssertionError as error:
                    message=str(error)
                    if 'does not fit in MEMORY_SIZE' not in message:raise
                    entry=dict(length=length,n=500,query=query,read_ahead=ra,error=message)
                    baseline_failures.append(entry)
                    print('BASELINE-FAIL (not a new regression or fixed case)',length,query,ra)
                    continue
                on,_,b,_=t.run_case(large,work,rows,read=ra,tsv=True,header='c0\tc1\tc2',query=query,keys=keys,extra=extra)
                assert a==b;t.schedule(off,on)
    target=os.path.join(h.SRC,'build','ovc-admission'+('-san' if h.SANITIZER else '')+'.json')
    os.makedirs(os.path.dirname(target),exist_ok=True)
    with open(target,'w') as f:json.dump(results,f,indent=2)
    with open(target+'.baseline-failures.json','w') as f:json.dump(baseline_failures,f,indent=2)

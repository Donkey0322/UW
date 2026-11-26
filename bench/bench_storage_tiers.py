#!/usr/bin/env python3
"""Logical tier validation; requested program I/O is not physical device I/O."""
import csv
import os
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'tests'))
import test_storage_tiers as t
import test_cache_runs as h


def main():
    demo='--demo' in sys.argv
    budget,page=(8192,128) if demo else (65536,4096)
    seed=714
    base=subprocess.check_output(['git','rev-parse','HEAD'],cwd=str(ROOT),text=True).strip()
    dirty=bool(subprocess.check_output(['git','status','--porcelain'],cwd=str(ROOT),text=True).strip())
    records=[]
    with tempfile.TemporaryDirectory(prefix='storage-tier-demo-' if demo else 'storage-tier-bench-') as temp:
        work=Path(temp); pair=t.roots(work)
        binary=t.compile_driver(work/'build',budget,page)
        scenarios=[('demo-mixed',1500,8,4096)] if demo else [
            ('in-memory',20,256,32768),('all-HDD',8000,256,0),
            ('all-SSD',8000,256,1000000000),('mixed',8000,256,32768),
            ('multi-HDD',24000,256,0),('multi-mixed',24000,256,32768)]
        flags=['adaptive=on','cache-runs=on','read-ahead=on','ovc=on']
        for name,n,width,limit in scenarios:
            data=t.fixed(n,width,seed)
            p,info,stats=t.run_case(binary,work,data,ssd=limit,flags=flags,pair=pair)
            run=t.section(p.stderr,'sort-stats-runs')
            ra=t.section(p.stderr,'sort-stats-read-ahead'); ovc=t.section(p.stderr,'sort-stats-ovc')
            if name=='in-memory': assert info['runs']=='0'
            if name in ('mixed','multi-mixed','demo-mixed'): assert int(stats['tier_mixed_groups'])>0,stats
            if name=='multi-mixed': assert int(info['rounds'])>=2,info
            row=dict(scenario=name,base_commit=base,dirty=int(dirty),seed=seed,budget=budget,page_size=page,
                     rows=n,width=width,oracle='PASS',exit_status=p.returncode,validation='logical-tier',hardware_benefit='NOT-MEASURED')
            row.update(info); row.update(run); row.update(stats)
            for k in ('ra_requested','ra_enabled','ra_fallback','ra_raw_pread_bytes'): row[k]=ra[k]
            for k in ('ovc_requested','ovc_enabled','ovc_fallback'): row[k]=ovc[k]
            records.append(row)
            print('%s rows=%d runs=%s rounds=%s fan=%s mixed_groups=%s mixed_final=%s resident_disk=%s SSD/HDD_write=%s/%s SSD/HDD_read=%s/%s SSD/HDD_peak=%s/%s memory=%s/%s oracle=PASS exit=0'%
                  (name,n,info['runs'],info['rounds'],info['fan_in'],stats['tier_mixed_groups'],stats['tier_mixed_final'],stats['tier_resident_disk'],stats['tier_ssd_write_bytes'],stats['tier_hdd_write_bytes'],stats['tier_ssd_read_bytes'],stats['tier_hdd_read_bytes'],stats['tier_ssd_peak'],stats['tier_hdd_peak'],info['peak'],info.get('alloc_peak','NOT-RUN')))
            if demo:
                print('Actual output prefix:',h.read_fixed(str(work/'out'))[:5])
                print('Device IDs: %s / %s; same-filesystem=%s; hardware benefit NOT-MEASURED'%
                      (stats['tier_ssd_device'],stats['tier_hdd_device'],stats['tier_same_device']))
                print(next(x for x in p.stderr.splitlines() if x.startswith('sort-stats-tiers ')))
        if not demo:
            controls={r['rows']:r for r in records if r['scenario'] in ('all-HDD','multi-HDD')}
            schedule=('runs','rounds','fan_in','intermediate_fan_in','intermediate_out_rows','intermediate_out_bytes','serialized_run_bytes')
            for r in records:
                c=controls.get(r['rows'])
                same=bool(c) and all(r.get(k)==c.get(k) for k in schedule)
                r['same_schedule_as_HDD']=int(same)
                r['HDD_logical_bytes_saved']=str(int(c['tier_hdd_read_bytes'])+int(c['tier_hdd_write_bytes'])-int(r['tier_hdd_read_bytes'])-int(r['tier_hdd_write_bytes'])) if same else 'NOT-ATTRIBUTED'
                if c: print('%s schedule_equal=%d HDD_logical_bytes_saved=%s'%(r['scenario'],same,r['HDD_logical_bytes_saved']))
            folder=ROOT/'bench/storage-tiers'; folder.mkdir(exist_ok=True)
            with (folder/'stats.csv').open('w',newline='') as f:
                writer=csv.DictWriter(f,fieldnames=list(records[0]),lineterminator='\n');writer.writeheader();writer.writerows(records)
        t.clean_roots(pair)
    print('Logical-tier validation only. Common HDD_PAGE_SIZE buffer; no per-tier tuning or simulated delays. Owned directories cleaned.')
    return 0


if __name__=='__main__': sys.exit(main())

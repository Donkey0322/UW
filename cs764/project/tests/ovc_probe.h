// Test driver only: direct sorted-run differential and failure lifecycle checks.
#include <memory>
#include <algorithm>
#include <fcntl.h>
extern void (*cs764_ovc_test_hook)(int);
static void ovcCheck(bool b,char const * m) { if(!b) throw PlanError(m); }
static int ovcFds() { DIR *d=opendir("/dev/fd"); int n=0; if(!d)throw PlanError("fd count"); while(dirent*e=readdir(d))if(e->d_name[0]!='.')++n;closedir(d);return n; }
static int ovcStage=0, ovcCalls=0, ovcAllow=0;
static void ovcHook(int stage)
{
    if(stage==ovcStage) {
        if(stage==1) armNewFail(ovcAllow?ovcAllow:1);
        else if(stage!=3 || ++ovcCalls>10) throw PlanError("OVC injected failure");
    }
}
static int ovcProbe(char const * mode,char const * input)
{
    int rec=Record::liveCount(), iters=SortIterator::liveCount(), tmp=tempDirs(), fd=ovcFds(), heap=outstandingNew();
    if(strcmp(mode,"roundtrip")==0)
    {
        char path[]="/tmp/ovc-roundtrip-XXXXXX";
        int f=mkstemp(path);ovcCheck(f>=0,"roundtrip tempfile");close(f);
        struct Remove {char *p;~Remove(){remove(p);}} removePath={path};
        for(size_t length : {size_t(0),size_t(22),size_t(23),size_t(28),size_t(29),size_t(31),size_t(32),size_t(47),size_t(48),size_t(64),size_t(5000)})
        {
            for(int mask=0;mask<8;++mask)
            {
                std::vector<TsvField> fields(3);
                for(int c=0;c<3;++c){fields[c].null=(mask&(1<<c))!=0;fields[c].text=std::string(length,'q');}
                Record original(std::move(fields));
                {RunWriter writer(path,true,0,3);for(int r=0;r<50;++r)writer.write(original);writer.finish();}
                for(bool ahead : {false,true})
                {
                    RunReader reader(path);if(ahead)reader.enableReadAhead();
                    for(int r=0;r<50;++r)
                    {
                        std::unique_ptr<Record> decoded(reader.next());
                        std::unique_ptr<Record> clone(decoded->clone());
                        ovcCheck(decoded->accountedBytes()<=original.accountedBytes(),"decoded exceeds source bound");
                        ovcCheck(clone->accountedBytes()<=original.accountedBytes(),"clone exceeds source bound");
                        ovcCheck(decoded->compareKeys(original,NULL,NULL)==0,"roundtrip bytes");
                        for(int c=0;c<3;++c)if(!(mask&(1<<c)))
                            ovcCheck(decoded->tsvFields()[c].text.capacity()==original.tsvFields()[c].text.capacity(),"roundtrip capacity");
                    }
                    ovcCheck(!reader.next() && !reader.next(),"roundtrip EOF");
                }
            }
        }
        printf("ROUNDTRIP direct/decode/clone bounded; 11 lengths x 8 NULL masks x sync/async\n");
    }
    else if(strcmp(mode,"differential")==0)
    {
        OvcStats aggregate;
        // All 10 sorted pairs of four symbols, for 2, 3 and 5 sources.
        for(int sources : {2,3,5}) for(int trial=0;trial<(sources==3?1000:300);++trial)
        {
            std::vector<std::unique_ptr<Record> > owned;
            std::vector<std::vector<Record *> > runs((size_t)sources);
            std::vector<Record *> oracle;
            std::vector<int> keys; keys.push_back(2);keys.push_back(0);
            std::string alphabet[4]={"",std::string("a\0",2),"aa",std::string(1,(char)0xff)};
            int number=trial;
            for(int r=0;r<sources;++r)
            {
                int choice=number%10;number/=10;
                int lo=0,hi=0,c=0;
                for(int a=0;a<4;++a)for(int b=a;b<4;++b)if(c++==choice){lo=a;hi=b;}
                for(int v : {lo,hi})
                {
                    std::vector<TsvField> f(3); f[0].null=(v==0);f[0].text=alphabet[v];
                    f[1].null=false;f[1].text=std::to_string(owned.size());
                    f[2].null=false;f[2].text=(trial%2)?"shared-prefix":alphabet[v];
                    owned.emplace_back(new Record(std::move(f)));runs[(size_t)r].push_back(owned.back().get());
                }
                std::stable_sort(runs[(size_t)r].begin(),runs[(size_t)r].end(),[&](Record*a,Record*b){return a->compareKeys(*b,&keys,NULL)<0;});
                for(auto row:runs[(size_t)r])oracle.push_back(row);
            }
            std::stable_sort(oracle.begin(),oracle.end(),[&](Record*a,Record*b){return a->compareKeys(*b,&keys,NULL)<0;});
            for(bool control : {false,true})
            {
                std::vector<size_t> pos((size_t)sources,0);
                auto rows=[&](int i)->Record* {return pos[(size_t)i]<runs[(size_t)i].size()?runs[(size_t)i][pos[(size_t)i]]:NULL;};
                size_t base=1;while(base<(size_t)sources)base*=2;
                OvcTree tree(base,&keys,control,aggregate);
                tree.build((size_t)sources,rows,[](int a,int b){return a<b;});
                for(Record * expected:oracle)
                {
                    int w=tree.winner();ovcCheck(w>=0 && rows(w)==expected,"stable differential");
                    Record * previous=rows(w);++pos[(size_t)w];
                    tree.replace(w,*previous,rows,[](int a,int b){return a<b;});
                }
                ovcCheck(tree.winner()<0,"differential EOF");
            }
        }
        // Direct byte-order and long-offset tests, independent compareKeys oracle.
        std::vector<int> key(1,0);
        for(bool tsv : {false,true})for(size_t difference : {size_t(0),size_t(333),size_t(70000)})
        {
            std::string a(70002,'x'), b=a;b[difference]=(char)0xff;a[difference]=0;
            std::unique_ptr<Record> x,y;
            if(tsv){std::vector<TsvField>f(1);f[0].null=false;f[0].text=a;x.reset(new Record(f));f[0].text=b;y.reset(new Record(f));}
            else {x.reset(new Record((RowSize)a.size()));y.reset(new Record((RowSize)b.size()));memcpy(x->fixedData(),a.data(),a.size());memcpy(y->fixedData(),b.data(),b.size());}
            OvcCode c;OvcKeys view(tsv?&key:NULL);
            ovcCheck(view.compare(*x,*y,OvcPosition(),c,aggregate)<0 && !c.equal && c.at.byte>=difference,"long binary offset");
            ovcCheck(x->compareKeys(*y,tsv?&key:NULL,NULL)<0,"binary oracle");
        }
        printf("DIFFERENTIAL offset=%llu value=%llu continuation=%llu equal=%llu empty=%llu\n",(unsigned long long)aggregate.offsets,(unsigned long long)aggregate.values,(unsigned long long)aggregate.continuation,(unsigned long long)aggregate.equalities,(unsigned long long)aggregate.empty);
        ovcCheck(aggregate.offsets && aggregate.values && aggregate.continuation && aggregate.equalities && aggregate.empty,"uncovered tree state");
    }
    else
    {
        // Run allocation scans from a fixed post-start stage, not across N rows.
        int scans=(strcmp(mode,"scan")==0 || strcmp(mode,"state-scan")==0)?40:1;
        if((strcmp(mode,"scan")==0 || strcmp(mode,"state-scan")==0) && !newFailAvailable()) {printf("NOT-RUN OVC allocation scan (ASan)\n");return 0;}
        int failures=0,successes=0;
        for(int attempt=0;attempt<scans;++attempt)
        {
            bool failed=false;int output=0;
            ReadGate gate(strcmp(mode,"read-error")==0?"late-error":"none");
            ReadAheadTestHooks hooks={&gate,ReadGate::read,ReadGate::stop,false,false,0};
            if(strcmp(mode,"read-error")==0)cs764_read_ahead_test_hooks=&hooks;
            {
                std::unique_ptr<SortPlan> sort;
                if(strcmp(mode,"fixed-count")==0)
                    sort.reset(new SortPlan(new WitnessPlan(new ScanPlan(8000,(RowSize)8,input)),std::vector<int>(1,0),COUNT));
                else sort.reset(new SortPlan(new WitnessPlan(new ScanPlan(8000,(RowSize)8,input))));
                sort->setOffsetValueCodingEnabled(true);sort->setReadAheadEnabled(true);
                std::unique_ptr<WitnessPlan> plan(new WitnessPlan(sort.release()));
                std::unique_ptr<Iterator> it;
                ovcCalls=0;ovcAllow=strcmp(mode,"state-scan")==0?attempt+1:0;
                ovcStage=(strcmp(mode,"state")==0 || strcmp(mode,"state-scan")==0)?1:strcmp(mode,"build")==0?2:strcmp(mode,"replay")==0?3:0;
                if(ovcStage==1 && !newFailAvailable()) {printf("NOT-RUN OVC state operator-new (ASan)\n");return 0;}
                cs764_ovc_test_hook=ovcHook;
                try
                {
                    it.reset(plan->init());
                    if(strcmp(mode,"successor")==0 && newFailAvailable())armNewFail(1);
                    if(strcmp(mode,"scan")==0)armNewFail(attempt+1);
                    int limit=strcmp(mode,"early")==0?3:8001;
                    for(int i=0;i<limit;++i)
                    {std::unique_ptr<Record> row(it->next());if(i==0 && (strcmp(mode,"scan")==0 || strcmp(mode,"state-scan")==0))disarmNewFail();if(!row)break;++output;}
                    disarmNewFail();
                    if(strcmp(mode,"early")!=0){ovcCheck(it->next()==NULL && it->next()==NULL,"repeat EOF");ovcCheck(cs764_ra_live_workers.load()==0,"worker after EOF");}
                }
                catch(std::bad_alloc const &){disarmNewFail();failed=true;}
                catch(PlanError const & e){
                    disarmNewFail();
                    if(strstr(e.message(),"injected") || strcmp(mode,"scan")==0 || (strcmp(mode,"read-error")==0 && strstr(e.message(),"cannot read run")))failed=true;else throw;
                }
                cs764_ovc_test_hook=NULL;ovcStage=0;
                if(failed)
                {
                    ++failures;
                    if(strcmp(mode,"replay")==0 || strcmp(mode,"read-error")==0)ovcCheck(output>0,"OVC error preceded output");
                    ovcCheck(!plan->sortVerified(),"failed witness verified");
                    if(it){bool sticky=false;try{std::unique_ptr<Record> row(it->next());}catch(PlanError const&){sticky=true;}ovcCheck(sticky,"failure became EOF");}
                }
                else {++successes; if(strcmp(mode,"early")!=0)ovcCheck(plan->sortVerified() && output==8000,"successful witness/output count");}
                if(strcmp(mode,"isolation")==0)
                {
                    // Separate plan + same-plan repeated init, settings copied at init.
                    std::unique_ptr<SortPlan> q(new SortPlan(new ScanPlan(8000,(RowSize)8,input)));
                    q->setOffsetValueCodingEnabled(true);
                    std::unique_ptr<Iterator> a(q->init());q->setOffsetValueCodingEnabled(false);
                    std::unique_ptr<Iterator> b(q->init());
                    for(int i=0;i<8000;++i){std::unique_ptr<Record>x(a->next()),y(b->next());ovcCheck(x && y && x->compare(*y)==0,"interleaved output");}
                    ovcCheck(!a->next() && !b->next(),"interleaved EOF");
                }
            }
            cs764_read_ahead_test_hooks=NULL;
            ovcCheck(Record::liveCount()==rec && SortIterator::liveCount()==iters && tempDirs()==tmp && ovcFds()==fd && cs764_ra_live_workers.load()==0 && outstandingNew()==heap,"failure resource cleanup");
            if((strcmp(mode,"scan")==0 || strcmp(mode,"state-scan")==0) && successes)break;
        }
        printf("FAILURE mode=%s failures=%d successes=%d cleanup=1\n",mode,failures,successes);
        if(strcmp(mode,"early")==0 || strcmp(mode,"isolation")==0 || strcmp(mode,"fixed-count")==0)ovcCheck(successes==1,"early failed");
        else if(strcmp(mode,"scan")==0 || strcmp(mode,"state-scan")==0)ovcCheck(failures>2 && successes,"scan did not reach success");
        else if(strcmp(mode,"successor")!=0 || newFailAvailable())ovcCheck(failures==1,"injection not reached");
    }
    ovcCheck(Record::liveCount()==rec && SortIterator::liveCount()==iters && tempDirs()==tmp && ovcFds()==fd && outstandingNew()==heap,"probe resources");
    printf("OVCPROBE mode=%s cleanup=1\n",mode);return 0;
}

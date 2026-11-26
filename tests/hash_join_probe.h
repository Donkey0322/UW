// Only compiled into external_driver with CS764_HASH_JOIN_TEST.
#include <memory>
#include <limits>
#include <fcntl.h>
#include "Write.h"
#include "tests/adapters/EnginePlans.h"

extern int cs764_hash_fault;
extern bool cs764_hash_collision;
extern void (*cs764_hash_site)(int);
static void hashCheck(bool condition, char const *message)
{ if(!condition) throw PlanError(message); }
static int hashFds()
{
    DIR *d=opendir("/dev/fd"); hashCheck(d!=NULL,"fd inventory"); int n=0;
    while(dirent *e=readdir(d)) if(e->d_name[0]!='.') ++n;
    closedir(d); return n;
}
static std::vector<int> hashKeys(char const *text)
{
    std::vector<int> result;
    while(*text) {
        char *end=NULL; long k=strtol(text,&end,10);
        hashCheck(end!=text && k>=-1 && k<10000,"test key syntax");
        result.push_back((int)k); text=end;
        if(*text==',') ++text; else hashCheck(!*text,"test key separator");
    }
    return result;
}
static Plan *hashSort(std::unique_ptr<Plan> &input, std::vector<int> const &keys)
{
    // Sort's constructor takes ownership even on a throw. Allocate its
    // outer block before transferring input, unlike HashJoin's contract.
    void *storage=::operator new(sizeof(SortPlan));
    try { return new(storage) SortPlan(input.release(),keys); }
    catch(...) { ::operator delete(storage); throw; }
}
static Plan *hashMake(std::unique_ptr<Plan> &left, std::unique_ptr<Plan> &right,
                      std::vector<int> const &lk, std::vector<int> const &rk, bool adapter=false)
{
    std::unique_ptr<Plan> p(adapter
        ? static_cast<Plan *>(new cs764_tests::HashJoinPlan(left.get(),right.get(),lk,rk))
        : static_cast<Plan *>(new HashJoinPlan(left.get(),right.get(),lk,rk)));
    left.release(); right.release(); return p.release();
}
static HashJoinIterator *hashOf(Iterator *it)
{
    WitnessIterator *w=dynamic_cast<WitnessIterator *>(it);
    if(w) return hashOf(w->input());
    return dynamic_cast<HashJoinIterator *>(it);
}
static std::unique_ptr<Plan> hashSources(char const *path, char const *source, bool left)
{
    std::unique_ptr<Plan> p(new ScanPlan(path));
    if(strcmp(source,"hidden")==0) {
        std::unique_ptr<Plan> wrap(new HiddenSchemaPlan(p.get())); p.release(); p=std::move(wrap);
    } else if(strcmp(source,"opaque")==0) {
        std::unique_ptr<Plan> wrap(new OpaquePlan(p.get())); p.release(); p=std::move(wrap);
    } else if(strcmp(source,"room")==0 || strcmp(source,"room-unknown")==0) {
        std::unique_ptr<Plan> wrap(new RoomPlan(p.get(),strcmp(source,"room-unknown")==0)); p.release(); p=std::move(wrap);
    } else if(strcmp(source,"filter")==0) p.reset(ownFilter(p.release(),0,NOT_NULL,NULL));
    else if((left && strncmp(source,"left-",5)==0) || (!left && strncmp(source,"right-",6)==0)) {
        char const *mode=source+(left?5:6);
        bool atInit=strcmp(mode,"init")==0;
        int succeed=strcmp(mode,"late")==0?2:0;
        std::unique_ptr<Plan> wrap(new BoomPlan(p.get(),atInit,succeed)); p.release(); p=std::move(wrap);
    }
    p.reset(ownWitness(p.release()));
    return p;
}
static void hashPrint(HashJoinStats const &s, uint64_t independent, int verified, int complete, int failed)
{
    printf("HASH build=%llu probe=%llu output=%llu buckets=%llu entries=%llu load=%.6f rehashes=%llu "
           "hash_bytes=%llu hash_calls=%llu candidates=%llu equality=%llu observer_comparisons=%llu "
           "observer_keys=%llu observer_bytes=%llu ledger_peak=%llu independent_peak=%llu alloc_tracked=%d "
           "budget=%llu verified=%d complete=%d failed=%d\n",
           (unsigned long long)s.buildRows,(unsigned long long)s.probeRows,(unsigned long long)s.outputRows,
           (unsigned long long)s.buckets,(unsigned long long)s.entries,s.buckets?(double)s.entries/s.buckets:0.,
           (unsigned long long)s.rehashes,(unsigned long long)s.hashBytes,(unsigned long long)s.hashCalls,
           (unsigned long long)s.candidates,(unsigned long long)s.equalityChecks,(unsigned long long)s.observerComparisons,
           (unsigned long long)s.observerKeys,(unsigned long long)s.observerBytes,(unsigned long long)s.peak,
           (unsigned long long)independent,allocTracked(),(unsigned long long)MEMORY_SIZE,verified,complete,failed);
}
static int hashRun(int argc, char **argv)
{
    hashCheck(argc==13,"hash run arguments");
    char const *mode=argv[2], *source=argv[12];
    std::vector<int> lk=hashKeys(argv[6]), rk=hashKeys(argv[7]);
    cs764_hash_fault=atoi(argv[8]); cs764_hash_collision=atoi(argv[9])!=0;
    long limit=strtol(argv[10],NULL,10); bool sorted=atoi(argv[11])!=0;
    bool merge=strcmp(mode,"merge")==0;
    HashJoinStats stats; uint64_t independent=0; bool verified=false, complete=false, failed=false;
    int status=0;
    allocStart();
    {
        std::unique_ptr<Plan> left, right, root;
        std::unique_ptr<Iterator> it;
        HashJoinIterator *hash=NULL;
        FILE *out=fopen(argv[5],"wb"); hashCheck(out!=NULL,"output open");
        try {
            left=hashSources(argv[3],source,true); right=hashSources(argv[4],source,false);
            if(merge) {
                left.reset(hashSort(left,lk)); right.reset(hashSort(right,rk));
                root.reset(new MergeJoinPlan(left.get(),right.get(),lk,rk)); left.release(); right.release();
            } else root.reset(hashMake(left,right,lk,rk,strcmp(mode,"adapter")==0));
            root.reset(ownWitness(root.release()));
            WitnessPlan *joinWitness=dynamic_cast<WitnessPlan *>(root.get());
            if(sorted) {
                int columns=root->columnCount(); std::vector<int> all;
                for(int c=0;c<columns;++c) all.push_back(c);
                root.reset(hashSort(root,all)); root.reset(ownWitness(root.release()));
            }
            it.reset(root->init()); hash=sorted?NULL:hashOf(it.get());
            if(!merge && !sorted) hashCheck(hash!=NULL,"adapter did not instantiate HashJoin");
            long emitted=0;
            while(limit<0 || emitted<limit) {
                std::unique_ptr<Record> row(it->next());
                if(!row) break;
                hashCheck(root->columnCount()<0 || row->columns()==root->columnCount(),"output schema");
                hashCheck(row->write(out),"output write"); ++emitted;
            }
            if(limit<0) hashCheck(!it->next() && !it->next(),"repeated EOF");
            verified=dynamic_cast<WitnessPlan *>(root.get())->sortVerified();
            if(limit<0) hashCheck(verified && joinWitness->sortVerified(),"Witness incomplete");
            else hashCheck(!verified,"prefix verified");
        } catch(std::bad_alloc const &) { status=1; printf("ERROR bad_alloc\n"); }
          catch(PlanError const &e) { status=1; printf("ERROR %s\n",e.message()); }
        if(hash) {
            stats=hash->stats(); independent=sortOwnerPeak(hash);
            complete=hash->expectedPairs()->complete; failed=hash->expectedPairs()->failed;
        }
        if(status && it) {
            bool sticky=false;
            try { std::unique_ptr<Record> row(it->next()); } catch(PlanError const &) { sticky=true; }
            hashCheck(sticky,"error became normal EOF");
            hashCheck(!dynamic_cast<WitnessPlan *>(root.get())->sortVerified(),"failed Witness verified");
        }
        hashCheck(fclose(out)==0,"output close");
    }
    allocWorkingPeak();
    if(!merge && !sorted) {
        hashPrint(stats,independent,verified,complete,failed);
        if(!status) hashCheck(stats.peak<=MEMORY_SIZE && (!allocTracked() || independent<=MEMORY_SIZE),"success exceeds budget");
    }
    cs764_hash_fault=0; cs764_hash_collision=false;
    return status;
}

// Direct Records permit empty/binary strings and a virtual probe stream with
// a million rows. Stored fixtures are child-owned and never transferred.
class HashMemoryIterator : public Iterator
{
public:
    HashMemoryIterator(std::vector<Record *> const *rows, uint64_t n) : _rows(rows), _n(n), _pos(0) {}
    InputPeek peekNext(uint64_t room) {
        if(_pos==_n) return InputPeek::eof();
        uint64_t bytes=(*_rows)[(size_t)(_pos%_rows->size())]->accountedBytes();
        return bytes<=room?InputPeek::known(bytes):InputPeek::needRoom();
    }
    Record *next() {
        if(_pos==_n) return NULL;
        Record *row=(*_rows)[(size_t)(_pos%_rows->size())]->clone(); ++_pos; return row;
    }
private:
    std::vector<Record *> const *_rows;
    uint64_t _n, _pos;
};
class HashMemoryPlan : public Plan
{
public:
    HashMemoryPlan(std::vector<Record *> const *rows, uint64_t n, int width=2) : _rows(rows), _n(n), _width(width) {}
    Iterator *init() const { return new HashMemoryIterator(_rows,_n); }
    int columnCount() const { return _width; }
private:
    std::vector<Record *> const *_rows;
    uint64_t _n;
    int _width;
};
static void hashDirect()
{
    for(size_t len : {size_t(0),size_t(22),size_t(23),size_t(28),size_t(31),size_t(32),size_t(47),size_t(48),size_t(1024)}) {
        // Each trial is a new measurement, so allocator address reuse cannot
        // inherit a previous iterator instance's historical owner peak.
        allocStart();
        std::vector<TsvField> f(2);
        f[0].null=false; f[0].text=(len ? std::string(len,'q')+std::string("\0\xff",2) : std::string());
        f[1].null=true; f[1].text=std::string(len,'n');
        std::unique_ptr<Record> rec(new Record(f)); std::vector<Record *> rows(1,rec.get());
        std::vector<int> key(1,0);
        std::unique_ptr<Plan> l(new HashMemoryPlan(&rows,1)), r(new HashMemoryPlan(&rows,1));
        std::unique_ptr<Plan> p(hashMake(l,r,key,key)); p.reset(ownWitness(p.release()));
        std::unique_ptr<Iterator> it(p->init()); std::unique_ptr<Record> out(it->next());
        hashCheck(out && out->columns()==4,"binary output width");
        for(int c=0;c<4;++c) hashCheck(out->compareColumn(c,*rec,c%2)==0,"binary complete row");
        out.reset(); hashCheck(!it->next(),"binary EOF");
        hashCheck(dynamic_cast<WitnessPlan *>(p.get())->sortVerified(),"binary Witness");
        HashJoinIterator *h=hashOf(it.get());
        hashCheck(!allocTracked() || sortOwnerPeak(h)==h->stats().peak,"NULL heap missing from independent ownership");
    }
    // One million probes x 40 retained duplicates: consume just five pairs.
    allocStart();
    std::vector<TsvField> f(2); f[0].null=f[1].null=false; f[0].text="k"; f[1].text="p";
    std::unique_ptr<Record> rec(new Record(f)); std::vector<Record *> rows(1,rec.get());
    std::vector<int> key(1,0);
    std::unique_ptr<Plan> l(new HashMemoryPlan(&rows,1000000)), r(new HashMemoryPlan(&rows,40));
    std::unique_ptr<Plan> p(hashMake(l,r,key,key)); p.reset(ownWitness(p.release()));
    std::unique_ptr<Iterator> a(p->init());
    for(int i=0;i<5;++i) { std::unique_ptr<Record> out(a->next()); hashCheck(out!=NULL,"prefix output"); }
    HashJoinIterator *h=hashOf(a.get());
    hashCheck(h->stats().probeRows==1 && h->stats().buildRows==40 && h->stats().outputRows==5,"product materialized");
    hashCheck(!h->expectedPairs()->complete && !dynamic_cast<WitnessPlan *>(p.get())->sortVerified(),"prefix complete");
    printf("STREAM potential=40000000 consumed_probe=1 output=5 retained_records=%d\n",Record::liveCount());
    // Repeated init and interleaving preserve each execution's own summary.
    std::unique_ptr<Iterator> b(p->init());
    for(int i=0;i<5;++i) { std::unique_ptr<Record> x(a->next()), y(b->next()); hashCheck(x && y && x->compare(*y)==0,"interleaving"); }
    a.reset(); b.reset();
    // An older execution finishing must not verify a newer partial one.
    l.reset(new HashMemoryPlan(&rows,2)); r.reset(new HashMemoryPlan(&rows,1));
    p.reset(hashMake(l,r,key,key)); p.reset(ownWitness(p.release()));
    a.reset(p->init()); b.reset(p->init());
    l.reset(new HashMemoryPlan(&rows,2)); r.reset(new HashMemoryPlan(&rows,1));
    std::unique_ptr<Plan> other(hashMake(l,r,key,key)); other.reset(ownWitness(other.release()));
    std::unique_ptr<Iterator> c(other->init());
    for(int i=0;i<2;++i) {
        std::unique_ptr<Record> x(a->next()), y(c->next());
        hashCheck(x && y && x->compare(*y)==0,"separate plan interleaving");
    }
    hashCheck(!a->next() && dynamic_cast<WitnessIterator *>(a.get())->sortVerified(),"older iterator incomplete");
    hashCheck(!dynamic_cast<WitnessPlan *>(p.get())->sortVerified(),"older run verified newer execution");
    while(std::unique_ptr<Record> out{b->next()}) {}
    hashCheck(!c->next() && dynamic_cast<WitnessPlan *>(other.get())->sortVerified(),"separate plan incomplete");
    hashCheck(dynamic_cast<WitnessPlan *>(p.get())->sortVerified(),"newer execution unverified");
    a.reset(); b.reset(); c.reset(); other.reset();
    allocStart();
    l.reset(new HashMemoryPlan(&rows,20000)); r.reset(new HashMemoryPlan(&rows,1));
    p.reset(hashMake(l,r,key,key)); p.reset(ownWitness(p.release())); a.reset(p->init());
    int maxLive=0; uint64_t n=0;
    while(std::unique_ptr<Record> out{a->next()}) { maxLive=std::max(maxLive,Record::liveCount()); ++n; }
    hashCheck(n==20000 && maxLive<=4,"probe retention grew");
    hashCheck(dynamic_cast<WitnessPlan *>(p.get())->sortVerified(),"stream Witness");
    h=hashOf(a.get());
    uint64_t independent=sortOwnerPeak(h);
    hashCheck(h->stats().peak<=MEMORY_SIZE && (!allocTracked() || (independent<=MEMORY_SIZE && independent<=h->stats().peak)),"stream budget");
    printf("STREAM probe=20000 output=%llu max_live_records=%d ledger_peak=%llu independent_peak=%llu alloc_tracked=%d\n",
           (unsigned long long)n,maxLive,(unsigned long long)h->stats().peak,(unsigned long long)independent,allocTracked());
    printf("DIRECT binary/empty/NULL-owned-heaps/length-boundaries/reinit/interleave passed\n");
}

static void hashWriteFailure()
{
    std::vector<TsvField> f(2); f[0].null=f[1].null=false; f[0].text="k"; f[1].text="payload";
    std::unique_ptr<Record> rec(new Record(f)); std::vector<Record *> rows(1,rec.get());
    std::vector<int> key(1,0);
    std::unique_ptr<Plan> l(new HashMemoryPlan(&rows,1000)), r(new HashMemoryPlan(&rows,2));
    std::unique_ptr<Plan> p(hashMake(l,r,key,key)); p.reset(ownWitness(p.release()));
    // A file-size limit exercises WritePlan before the input is exhausted.
    char path[]="/tmp/cs764-hash-write-XXXXXX";
    int fd=mkstemp(path); hashCheck(fd>=0,"write fixture"); close(fd);
    struct Remove { char *p; ~Remove() { remove(p); } } cleanup={path};
    std::unique_ptr<Plan> writer(new WritePlan(p.get(),path));
    WitnessPlan *w=dynamic_cast<WitnessPlan *>(p.get()); p.release();
    // Use a file-size limit to force the actual WritePlan flush path. The
    // test process is isolated; restore it before any reporting/cleanup.
    struct rlimit oldLimit, limit;
    hashCheck(getrlimit(RLIMIT_FSIZE,&oldLimit)==0,"get write limit");
    limit=oldLimit; limit.rlim_cur=0;
    void (*oldSignal)(int)=signal(SIGXFSZ,SIG_IGN);
    hashCheck(setrlimit(RLIMIT_FSIZE,&limit)==0,"set write limit");
    bool caught=false, sticky=false;
    try {
        std::unique_ptr<Iterator> it(writer->init());
        try { while(std::unique_ptr<Record> row{it->next()}) {} }
        catch(PlanError const &) {
            caught=true;
            try { std::unique_ptr<Record> row(it->next()); } catch(PlanError const &) { sticky=true; }
        }
    } catch(...) {
        setrlimit(RLIMIT_FSIZE,&oldLimit); signal(SIGXFSZ,oldSignal); throw;
    }
    hashCheck(setrlimit(RLIMIT_FSIZE,&oldLimit)==0,"restore write limit"); signal(SIGXFSZ,oldSignal);
    hashCheck(caught && sticky && !w->sortVerified(),"write failure lifecycle");
    printf("WRITE actual_WritePlan_failure=1 sticky=1 verified=0 cleanup=1\n");
}

static int hashFailSite=0;
static void hashFail(int site) { if(site==hashFailSite) throw PlanError("HashJoin injected allocation site"); }
static void hashFailures(char const *leftPath, char const *rightPath)
{
    std::vector<int> key(1,0);
    int failures=0, successes=0;
    for(int mode=0;mode<2;++mode) {
        if(mode==1 && !newFailAvailable()) { printf("NOT-RUN HashJoin successive operator-new injection (ASan)\n"); continue; }
        int max=mode?3000:5;
        for(int attempt=1;attempt<=max;++attempt) {
            int heap=outstandingNew(), rec=Record::liveCount(), fd=hashFds(), dirs=tempDirs();
            bool failed=false;
            {
                std::unique_ptr<Plan> l,r,p; std::unique_ptr<Iterator> it;
                if(mode) armNewFail(attempt);
                else { hashFailSite=attempt; cs764_hash_site=hashFail; }
                try {
                    l=hashSources(leftPath,"scan",true); r=hashSources(rightPath,"scan",false);
                    p.reset(hashMake(l,r,key,key)); p.reset(ownWitness(p.release()));
                    it.reset(p->init());
                    while(std::unique_ptr<Record> row{it->next()}) {}
                    hashCheck(dynamic_cast<WitnessPlan *>(p.get())->sortVerified(),"injection success unverified");
                } catch(std::bad_alloc const &) { failed=true; }
                  catch(PlanError const &e) { hashCheck(strstr(e.message(),"injected")!=NULL,"unexpected injected run error"); failed=true; }
                disarmNewFail(); cs764_hash_site=NULL; hashFailSite=0;
                if(failed) {
                    ++failures;
                    if(p) hashCheck(!dynamic_cast<WitnessPlan *>(p.get())->sortVerified(),"injection verified");
                    if(it) {
                        bool sticky=false;
                        try { std::unique_ptr<Record> row(it->next()); } catch(PlanError const &) { sticky=true; }
                        hashCheck(sticky,"injection lost sticky failure");
                        HashJoinIterator *h=hashOf(it.get());
                        hashCheck(h && h->expectedPairs()->failed && !h->expectedPairs()->complete,"failure summary");
                        hashCheck(Record::liveCount()==rec && hashFds()==fd && tempDirs()==dirs,
                                  "failed iterator retained child resources");
                    }
                } else ++successes;
            }
            hashCheck(outstandingNew()==heap && Record::liveCount()==rec && hashFds()==fd && tempDirs()==dirs && HashJoinIterator::liveCount()==0,"injection resource leak");
            if(mode && !failed) { printf("NEW-SCAN failures=%d first_success=%d cleanup=1\n",attempt-1,attempt); break; }
            if(mode && attempt==max) throw PlanError("new injection scan did not reach success");
            if(!mode) hashCheck(failed,"deterministic site not reached");
        }
    }
    hashCheck(failures>=5 && (successes || !newFailAvailable()),"failure scan coverage");
    printf("FAILURES deterministic=5 total_failures=%d successes=%d cleanup=1\n",failures,successes);
}
static void hashValidation(char const *leftPath, char const *rightPath)
{
    std::vector<int> k(1,0), bad(1,999), empty, two(2,0);
    std::vector<int> negative(1,-1);
    for(int mode=0;mode<11;++mode) {
        std::unique_ptr<Plan> l(new ScanPlan(leftPath)), r(new ScanPlan(rightPath));
        bool caught=false;
        try {
            std::vector<int> const &lk=mode==0?empty:mode==1?bad:mode==2?two:mode==10?negative:k;
            JoinType type=mode>=3 && mode<10?(JoinType)(mode-2):INNER;
            std::unique_ptr<Plan> p(new HashJoinPlan(l.get(),r.get(),lk,k,type));
            l.release(); r.release();
        } catch(PlanError const &) { caught=true; }
        hashCheck(caught,"invalid constructor accepted");
    }
    std::unique_ptr<Plan> l(new ScanPlan(1,(RowSize)8)), r(new ScanPlan(0,(RowSize)8));
    bool caught=false;
    try { std::unique_ptr<Plan> p(hashMake(l,r,k,k)); } catch(PlanError const &) { caught=true; }
    hashCheck(caught,"fixed input accepted");
    // Empty known schemas still reject keys. Unknown source kinds are
    // checked on first handoff, including a fixed Record behind a wrapper.
    std::vector<Record *> rows;
    l.reset(new HashMemoryPlan(&rows,0)); r.reset(new HashMemoryPlan(&rows,0));
    caught=false;
    try { std::unique_ptr<Plan> q(hashMake(l,r,bad,bad)); } catch(PlanError const &) { caught=true; }
    hashCheck(caught,"invalid empty keys accepted");
    std::unique_ptr<Plan> fixed(new ScanPlan(1,(RowSize)8));
    l.reset(new HiddenSchemaPlan(fixed.get())); fixed.release();
    r.reset(new HashMemoryPlan(&rows,0));
    std::unique_ptr<Plan> p(hashMake(l,r,k,k));
    std::unique_ptr<Iterator> it(p->init()); caught=false;
    try { std::unique_ptr<Record> row(it->next()); } catch(PlanError const &) { caught=true; }
    hashCheck(caught && hashOf(it.get())->expectedPairs()->failed,"unknown fixed input accepted");
    printf("VALIDATION empty/keys/types/fixed passed\n");
}
static int hashProbe(int argc, char **argv)
{
    int heap=outstandingNew(), rec=Record::liveCount(), fd=hashFds(), dirs=tempDirs();
    int status=0;
    if(strcmp(argv[2],"direct")==0) { allocStart(); hashDirect(); allocWorkingPeak(); }
    else if(strcmp(argv[2],"write-failure")==0) hashWriteFailure();
    else if(strcmp(argv[2],"failures")==0 && argc==5) hashFailures(argv[3],argv[4]);
    else if(strcmp(argv[2],"validation")==0 && argc==5) hashValidation(argv[3],argv[4]);
    else status=hashRun(argc,argv);
    hashCheck(outstandingNew()==heap && Record::liveCount()==rec && hashFds()==fd && tempDirs()==dirs && HashJoinIterator::liveCount()==0,"HashJoin pre-exit cleanup");
    char allocations[32];
    snprintf(allocations,sizeof allocations,"%d",outstandingNew()-heap);
    printf("CLEANUP records=%d hash_iterators=%d allocations=%s descriptors=%d temp_dirs=%d ok=1\n",Record::liveCount()-rec,HashJoinIterator::liveCount(),newFailAvailable()?allocations:"NOT-RUN",hashFds()-fd,tempDirs()-dirs);
    if(!allocTracked()) printf("NOT-RUN HashJoin independent operator-new peak and allocation balance (ASan)\n");
    return status;
}

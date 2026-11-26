// Test-only: allocation identity, real paths, failure lifecycle and workers.
#include <memory>
#include "StorageTiers.h"
extern bool (*cs764_tier_io_fail)(int);
static void tierCheck(bool b,char const *m) { if(!b) throw PlanError(m); }
static int tierFds() { DIR*d=opendir("/dev/fd"); tierCheck(d!=NULL,"fd inventory"); int n=0;
    while(dirent*e=readdir(d)) if(e->d_name[0]!='.') ++n; closedir(d); return n; }
static int tierDirs(char const *root) { DIR*d=opendir(root); tierCheck(d!=NULL,"root inventory"); int n=0;
    while(dirent*e=readdir(d)) if(!strncmp(e->d_name,"cs764-exsort-",13)) ++n; closedir(d); return n; }
static char const *tierProbeMode=NULL,*tierProbeRoots[2];
static int tierSeenMask=0,tierMixed=0,tierStage=0,tierTarget=-1,tierIO=0;
static bool tierDidFail=false,tierBadWorkerDelete=false,tierMute=false,tierIntermediate=false,tierOnlyIntermediate=false;
static unsigned tierRunRemovals=0;
static void tierObserve(int event,int t,uint64_t seq,char const *path,uint64_t bytes)
{
    if(event==8 || event==10) {
        if(cs764_ra_live_workers.load()!=0) tierBadWorkerDelete=true;
        if(path && strstr(path,"/run-")) ++tierRunRemovals;
    }
    if(event==9) { if(t==2) ++tierMixed; tierIntermediate=(bytes&2)==0; return; }
    if(event==4 || event==7 || event==8) {
        tierCheck(t==0 || t==1,"invalid tier hook");
        tierCheck(path && !strncmp(path,tierProbeRoots[t],strlen(tierProbeRoots[t])) && strstr(path,"/cs764-exsort-") && strstr(path,"/run-"),"run routed outside owned tier");
        if(event==4) tierSeenMask|=1<<t;
        if(!tierMute) printf("TIER-EVENT event=%d tier=%d seq=%llu bytes=%llu path=%s\n",event,t,(unsigned long long)seq,(unsigned long long)bytes,path);
    }
    if(tierDidFail) return;
    if(event==7 && tierTarget==t && tierProbeMode &&
       (!strncmp(tierProbeMode,"truncate",8)||!strncmp(tierProbeMode,"corrupt",7)||!strncmp(tierProbeMode,"tail",4))) {
        tierDidFail=true;
        FILE *f=fopen(path,"r+b"); tierCheck(f!=NULL,"corruption open");
        if(!strncmp(tierProbeMode,"truncate",8)) tierCheck(ftruncate(fileno(f),(off_t)(bytes-1))==0,"truncate");
        else if(!strncmp(tierProbeMode,"corrupt",7)) tierCheck(fputc(0,f)!=EOF,"corrupt header");
        else { tierCheck(fseek(f,0,SEEK_END)==0 && fputc(0,f)!=EOF,"append tail"); }
        tierCheck(fclose(f)==0,"corruption close");
    }
    if(event==tierStage && (tierTarget<0 || t==tierTarget)) {
        tierDidFail=true;
        if(!strcmp(tierProbeMode,"dir-new") || !strcmp(tierProbeMode,"reserve-new")) armNewFail(1);
        else throw PlanError("injected storage tier site");
    }
}
static bool tierIOFail(int site) { if((tierOnlyIntermediate && !tierIntermediate) || site!=tierIO || tierDidFail) return false; tierDidFail=true; return true; }
static Plan *tierSort(std::unique_ptr<Plan> &input,std::vector<int> const &keys)
{
    void *p=::operator new(sizeof(SortPlan));
    try { return new(p) SortPlan(input.release(),keys); }
    catch(...) { ::operator delete(p); throw; }
}
static Plan *tierPlan(char const *input,char const *ssd,char const *hdd,SortPlan *&sort)
{
    std::unique_ptr<Plan> p(new ScanPlan(input));
    p.reset(ownWitness(p.release()));
    std::vector<int> keys{2,0};
    p.reset(tierSort(p,keys)); sort=static_cast<SortPlan *>(p.get());
    sort->setStorageTiersEnabled(true); sort->setStorageTierDirectories(ssd,hdd); sort->setStorageTierLimits(4096,0);
    sort->setReadAheadEnabled(true); sort->setOffsetValueCodingEnabled(true);
    p.reset(ownWitness(p.release())); return p.release();
}
static SortIterator *tierOf(Iterator *i) { WitnessIterator *w=dynamic_cast<WitnessIterator *>(i);
    return dynamic_cast<SortIterator *>(w?w->input():i); }
static void tierQuotaUnit(char const *ssd,char const *hdd)
{
    Record row((RowSize)8); row.fillRandom();
    for(uint64_t limit : {uint64_t(40),uint64_t(39)}) {
        TierStorage state(ssd,hdd,limit,80); state.ensure();
        DiskRun meta={}; meta.seq=0; meta.rows=1; meta.bytes=40; meta.fixedSize=8; meta.columns=1;
        { TierReservation ticket(&state,40,0,false,1);
          tierCheck(ticket.tier==(limit==40?0:1),"exact/one-byte tier boundary");
          meta.tier=ticket.tier; RunWriter writer(ticket.file,false,8,1); writer.write(row); writer.finish();
          tierCheck(writer.bytesWritten()==40 && writer.fwriteBytes()==48,"header/overwrite size"); ticket.commit(writer.fwriteBytes()); }
        state.erase(meta);
        { TierReservation ticket(&state,40,1,false,1); meta.seq=1;meta.tier=ticket.tier;
          RunWriter writer(ticket.file,false,8,1);writer.write(row);writer.finish();ticket.commit(writer.fwriteBytes()); }
        if(limit==40) tierCheck(state.stats[0].reuseRuns==1 && state.stats[0].reuseBytes==40,"SSD quota not reused");
        state.erase(meta);state.cleanup(true);
    }
    {
        TierStorage state(ssd,hdd,0,80); state.ensure(); DiskRun files[2]={};
        for(int i=0;i<2;++i) { TierReservation t(&state,40,i,false,1); RunWriter w(t.file,false,8,1);w.write(row);w.finish();t.commit(w.fwriteBytes()); files[i].tier=1;files[i].seq=i;files[i].bytes=40; }
        bool refused=false; try { TierReservation t(&state,48,2,true,2); } catch(PlanError const &) { refused=true; }
        tierCheck(refused && state.stats[1].committed==80 && state.stats[1].reserved==0,"premature input quota release");
        state.erase(files[0]); refused=false;
        try { TierReservation t(&state,48,2,true,2); } catch(PlanError const &) { refused=true; }
        tierCheck(refused,"overlapping output incorrectly admitted");
        state.erase(files[1]);
        { TierReservation t(&state,48,2,true,2);RunWriter w(t.file,false,8,1);w.write(row);w.write(row);w.finish();t.commit(w.fwriteBytes()); }
        state.cleanup(true);
    }
    bool overflow=false; try { tierAdd(UINT64_MAX,1); } catch(PlanError const &) { overflow=true; }
    tierCheck(overflow,"quota overflow accepted");
    printf("TIER-QUOTA exact=40 one_byte_short=39 header=32 overwrite=8 overlap_refused=1 reuse_bytes=40 overflow_rejected=1\n");
}

// Reuse the read-ahead probe's timed gate. The hook and its state outlive
// iterator destruction, including unwinding through an init/next failure.
class TierReadGate : private ReadGate
{
public:
    explicit TierReadGate(bool enabled)
        : ReadGate("early"),
          hooks{static_cast<ReadGate *>(this), read, ReadGate::stop, false, false, 0},
          previous(cs764_read_ahead_test_hooks)
    {
        if (enabled) cs764_read_ahead_test_hooks = &hooks;
    }
    ~TierReadGate() { cs764_read_ahead_test_hooks = previous; }

    void waitForPendingRead()
    {
        wait();
        pthread_mutex_lock(&mutex);
        bool pending = !released && !stopped && !timeout;
        pthread_mutex_unlock(&mutex);
        tierCheck(pending && cs764_ra_live_workers.load() > 0,
                  "expected a live worker blocked in the background read hook");
    }

    using ReadGate::release;

    // Called after the iterator has joined the worker. The callback checked
    // that its descriptor was still open when stop woke the pending read.
    void verifyShutdown(bool expectCancellation) const
    {
        tierCheck(stopped && !timeout && cs764_ra_live_workers.load() == 0,
                  "read gate did not stop and join cleanly");
        if (expectCancellation)
            tierCheck(cancelledFd >= 0 && openAtCancellation &&
                      fcntl(cancelledFd, F_GETFD) == -1 && errno == EBADF,
                      "pending read must wake before its descriptor closes");
    }

private:
    static ssize_t read(void *data, int fd, void *out, size_t n, off_t at)
    {
        TierReadGate &gate = *static_cast<TierReadGate *>(static_cast<ReadGate *>(data));
        ssize_t result = ReadGate::read(data, fd, out, n, at);
        if (result < 0 && errno == ECANCELED) {
            gate.cancelledFd = fd;
            gate.openAtCancellation = fcntl(fd, F_GETFD) >= 0;
            errno = ECANCELED;
        }
        return result;
    }

    ReadAheadTestHooks hooks;
    ReadAheadTestHooks *previous;
    int cancelledFd = -1;
    bool openAtCancellation = false;
};

static int storageTierProbe(char const *mode,char const *input,char const *ssd,char const *hdd)
{
    int rec=Record::liveCount(),iters=SortIterator::liveCount(),fd=tierFds(),heap=outstandingNew(),temps=tempDirs();
    int dirs=tierDirs(ssd)+(strcmp(ssd,hdd)?tierDirs(hdd):0);
    tierProbeRoots[0]=ssd; tierProbeRoots[1]=hdd; tierProbeMode=mode;
    bool scan=!strcmp(mode,"scan"); int failures=0,successes=0;
    bool const early = !strcmp(mode,"early");
    bool const pendingDelete = !strcmp(mode,"pending-delete");
    bool const asyncError = !strcmp(mode,"async-error");
    bool const asyncCase = early || pendingDelete || asyncError;
    if(!strcmp(mode,"quota")) { tierQuotaUnit(ssd,hdd); goto resources; }
    if((scan || !strcmp(mode,"dir-new") || !strcmp(mode,"reserve-new")) && !newFailAvailable()) {
        printf("NOT-RUN tier operator-new injection (ASan)\n"); return 0;
    }
    for(int attempt=1;attempt<15000;++attempt) {
        bool failed=false; uint64_t output=0,peak=0,independent=0;
        tierDidFail=false; tierIntermediate=false; tierOnlyIntermediate=!strncmp(mode,"intermediate-",13); tierSeenMask=tierMixed=tierIO=0; tierStage=0; tierTarget=-1;
        tierRunRemovals=0;
        tierMute=scan;
        if(!strcmp(mode,"mkdir0")) { tierStage=1;tierTarget=0; }
        if(!strcmp(mode,"mkdir1")) { tierStage=1;tierTarget=1; }
        if(!strcmp(mode,"dir-new")) { tierStage=2;tierTarget=attempt-1; }
        if(!strcmp(mode,"reserve-new")) tierStage=3;
        if(!strcmp(mode,"reserve")) tierStage=3;
        if(!strcmp(mode,"write") || !strcmp(mode,"intermediate-write")) tierIO=1;
        if(!strcmp(mode,"flush") || !strcmp(mode,"intermediate-flush")) tierIO=2;
        if(!strcmp(mode,"close") || !strcmp(mode,"intermediate-close")) tierIO=3;
        if(!strcmp(mode,"intermediate-read")) tierStage=7;
        if(!strcmp(mode,"remove")) tierStage=8;
        if(strstr(mode,"-ssd")) tierTarget=0;
        if(strstr(mode,"-hdd")) tierTarget=1;
        allocStart();
        {
            TierReadGate gate(asyncCase);
            std::unique_ptr<Plan> p; std::unique_ptr<Iterator> it;
            if(scan) armNewFail(attempt);
            cs764_tier_hook=tierObserve; cs764_tier_io_fail=tierIOFail;
            try {
                SortPlan *sort=NULL; p.reset(tierPlan(input,ssd,hdd,sort));
                it.reset(p->init());
                SortIterator *s=tierOf(it.get()); tierCheck(s && s->storageTierState(),"missing tier state");
                if(!strcmp(mode,"interleave")) {
                    std::string old=s->storageTierState()->roots[0];
                    sort->setStorageTiersEnabled(false); sort->setStorageTierLimits(0,0);
                    sort->setStorageTierDirectories(hdd,ssd);
                    std::unique_ptr<Iterator> other(p->init());
                    tierCheck(tierOf(other.get())->storageTierState()==NULL && s->storageTierState()->roots[0]==old && s->storageTierState()->limits[0]==4096,"iterator configuration not snapshotted");
                    sort->setStorageTiersEnabled(true);
                    SortPlan *thirdSort=NULL;
                    std::unique_ptr<Plan> thirdPlan(tierPlan(input,ssd,hdd,thirdSort));
                    thirdSort->setStorageTierLimits(0,0);
                    std::unique_ptr<Iterator> third(thirdPlan->init());
                    tierCheck(tierOf(third.get())->storageTierState()!=s->storageTierState(),"shared quota state");
                    while(true) { std::unique_ptr<Record>a(it->next()),b(other->next()),c(third->next());
                        tierCheck(bool(a)==bool(b) && bool(a)==bool(c),"interleave lengths");
                        if(!a) break;
                        tierCheck(a->compare(*b)==0 && a->compare(*c)==0,"interleave rows"); ++output;
                    }
                    tierCheck(dynamic_cast<WitnessIterator *>(it.get())->sortVerified() && dynamic_cast<WitnessIterator *>(other.get())->sortVerified() && dynamic_cast<WitnessIterator *>(third.get())->sortVerified(),"interleave verification");
                } else {
                    bool prefix=scan || early || pendingDelete;
                    if (asyncCase) gate.waitForPendingRead();
                    if (early) gate.release(); // next() may need the prefetched block
                    if (asyncError) tierStage=11; // before any final disk replacement read
                    while (!pendingDelete && (!prefix || output<3)) {
                        std::unique_ptr<Record> row(it->next());
                        if (!row) break;
                        ++output;
                    }
                    if(!prefix) { tierCheck(!it->next() && !it->next(),"repeated EOF"); tierCheck(dynamic_cast<WitnessPlan *>(p.get())->sortVerified(),"Witness did not verify"); }
                    else tierCheck(!dynamic_cast<WitnessPlan *>(p.get())->sortVerified(),"prefix verified");
                    if (early) tierCheck(output==3,"early delete did not consume three rows");
                }
                peak=s->peakAccountedBytes(); independent=sortOwnerPeak(s);
                tierCheck(peak<=MEMORY_SIZE && (!allocTracked() || independent<=MEMORY_SIZE),"tier memory budget");
                if(!strcmp(mode,"evidence")) tierCheck(tierSeenMask==3 && tierMixed>0,"no actual mixed-tier read group");
                ++successes;
            } catch(std::bad_alloc const &) { failed=true; }
              catch(PlanError const &e) {
                if(!scan && !tierDidFail) throw;
                printf("TIER-ERROR %s\n",e.message()); failed=true;
            }
            if (asyncError) {
                tierCheck(failed && tierDidFail && it, "async error injection did not fire");
                gate.verifyShutdown(true);
                tierCheck(tierRunRemovals > 0 && !tierBadWorkerDelete &&
                          cs764_tier_active_reservations == 0 &&
                          tierDirs(ssd)+(strcmp(ssd,hdd)?tierDirs(hdd):0)==dirs,
                          "async error must clean up before iterator destruction");
            }
            disarmNewFail(); Record::armAllocFail(0); tierStage=0; tierIO=0; tierDidFail=true; cs764_tier_io_fail=NULL;
            if(failed) {
                ++failures;
                if(p) tierCheck(!dynamic_cast<WitnessPlan *>(p.get())->sortVerified(),"failed plan verified");
                if(it) {
                    bool sticky=false; try { std::unique_ptr<Record>r(it->next()); } catch(PlanError const &) { sticky=true; }
                    tierCheck(sticky,"failure became EOF");
                    WitnessRun const &r=dynamic_cast<WitnessIterator *>(it.get())->emittedRun();
                    tierCheck(r.failed && !r.complete,"failure summary complete");
                    tierCheck(!dynamic_cast<WitnessIterator *>(it.get())->sortVerified(),
                              "failed iterator verified");
                }
            }
            if (asyncCase) {
                it.reset();
                gate.verifyShutdown(!early);
                tierCheck(tierRunRemovals > 0 && !tierBadWorkerDelete,
                          "expected owned run cleanup after worker shutdown");
                printf("TIER-SYNC mode=%s entered=1 output=%llu stop=1 joined=1 "
                       "pending_cancelled=%d close_after_wakeup=%d removed_after_join=1\n",
                       mode,(unsigned long long)output,!early,!early);
            }
        }
        cs764_tier_hook=NULL;
        allocWorkingPeak();
        tierCheck(Record::liveCount()==rec && SortIterator::liveCount()==iters && outstandingNew()==heap && tierFds()==fd && tempDirs()==temps &&
            tierDirs(ssd)+(strcmp(ssd,hdd)?tierDirs(hdd):0)==dirs && cs764_ra_live_workers.load()==0 && cs764_tier_active_reservations==0 && cs764_tier_live_states==0 && !tierBadWorkerDelete,"pre-exit tier resource cleanup");
        if(scan && !failed) { printf("TIER-NEW-SCAN failures=%d first_success=%d\n",failures,attempt); break; }
        if(scan) continue;
        if(!strcmp(mode,"dir-new") && attempt==1) { tierCheck(failed,"first directory new not injected"); continue; }
        bool normal=!strcmp(mode,"evidence") || early || pendingDelete || !strcmp(mode,"interleave");
        tierCheck(normal?!failed:failed,"expected tier failure not observed");
        printf("TIER-PROBE mode=%s output=%llu ledger=%llu independent=%llu tracked=%d mixed=%d cleanup=1\n",mode,(unsigned long long)output,(unsigned long long)peak,(unsigned long long)independent,allocTracked(),tierMixed);
        break;
    }
    tierCheck(!scan || successes==1,"tier allocation scan did not reach success");
resources:
    tierCheck(Record::liveCount()==rec && SortIterator::liveCount()==iters && outstandingNew()==heap && tierFds()==fd && cs764_tier_active_reservations==0 && cs764_tier_live_states==0,"tier unit cleanup");
    if(!allocTracked()) printf("NOT-RUN independent tier allocation peak/balance (ASan)\n");
    printf("TIER-RESOURCES records=0 iterators=0 allocations=%s workers=0 fd=0 owned_dirs=0 reservations=0 states=0 failures=%d successes=%d\n",newFailAvailable()?"0":"NOT-RUN",failures,successes);
    return 0;
}

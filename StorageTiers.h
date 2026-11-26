#pragma once

#include <algorithm>
#include <cstring>
#include <cstdio>
#include <cstdlib>
#include <cerrno>
#include <dirent.h>
#include <limits>
#include <string>
#include <vector>
#include <sys/stat.h>
#include <unistd.h>
#include "Record.h"

// Preserve the old 40-byte in-memory manifest window. The on-disk off
// manifest is still 36 bytes; tier mode adds a serialized-size word.
struct DiskRun
{
    uint64_t seq, order, rows, bytes;
    uint32_t fixedSize;
    uint32_t columns:30;
    uint32_t tsv:1;
    uint32_t tier:1;
};
static_assert(sizeof(DiskRun)==40,"bounded run metadata layout");

#ifdef CS764_STORAGE_TIERS_TEST
// Main-thread, test-only observation/failure sites. Production/benchmarks
// do not compile this hook. No callback is invoked by a read-ahead worker.
extern int cs764_tier_active_reservations;
extern int cs764_tier_live_states;
extern void (*cs764_tier_hook)(int event, int tier, uint64_t seq,
                              char const *path, uint64_t bytes);
#define TIER_EVENT(e,t,s,p,b) do { if(cs764_tier_hook) cs764_tier_hook(e,t,s,p,b); } while(false)
#else
#define TIER_EVENT(e,t,s,p,b) ((void)0)
#endif

inline uint64_t tierAdd(uint64_t a,uint64_t b)
{
    if(b>UINT64_MAX-a) throw PlanError("storage tier size overflow");
    return a+b;
}
inline void tierRoot(char const *path)
{
    // Leave room for the owned name and the longest sequence-number leaf.
    if(!path || !*path || strlen(path)>400) throw PlanError("invalid storage tier root length");
    struct stat st;
    if(stat(path,&st)!=0 || !S_ISDIR(st.st_mode)) throw PlanError("storage tier root is not a directory");
}
struct TierCounters
{
    uint64_t initialRuns,initialRows,initialBytes,intermediateRuns,intermediateRows,intermediateBytes;
    uint64_t readBytes,writeBytes,committed,reserved,peak,deletedRuns,deletedBytes,reuseRuns,reuseBytes;
    TierCounters() : initialRuns(0),initialRows(0),initialBytes(0),intermediateRuns(0),intermediateRows(0),intermediateBytes(0),
        readBytes(0),writeBytes(0),committed(0),reserved(0),peak(0),deletedRuns(0),deletedBytes(0),reuseRuns(0),reuseBytes(0) {}
};
class TierStorage
{
public:
    TierStorage(std::string const &ssd,std::string const &hdd,uint64_t s,uint64_t h)
        : roots{std::string(ssd.data(),ssd.size()),std::string(hdd.data(),hdd.size())},
          limits{s,h}, devices{0,0}, credit{0,0}, live{0,0}, pending{0,0}, fallbacks(0),mixedGroups(0),mixedFinal(0),residentDisk(0) {
        for(int t=0;t<2;++t) { tierRoot(roots[t].c_str()); struct stat st;
            if(stat(roots[t].c_str(),&st)!=0) throw PlanError("cannot stat storage tier root"); devices[t]=(uint64_t)st.st_dev; }
#ifdef CS764_STORAGE_TIERS_TEST
        ++cs764_tier_live_states;
#endif
    }
    ~TierStorage() { cleanup(false);
#ifdef CS764_STORAGE_TIERS_TEST
        --cs764_tier_live_states;
#endif
    }
    uint64_t directoryBytes() const {
        uint64_t bytes=0;
        for(int t=0;t<2;++t) { char path[512]; directoryTemplate(path,sizeof path,t);
            bytes=tierAdd(bytes,Record::plannedStringHeap(strlen(path))); }
        return bytes;
    }
    void directoryTemplate(char *path,size_t n,int t) const {
        int k=snprintf(path,n,"%s/cs764-exsort-%ld-XXXXXX",roots[t].c_str(),(long)getpid());
        if(k<0 || (size_t)k>=n) throw PlanError("storage tier path too long");
    }
    void ensure() {
        if(!owned[0].empty() && !owned[1].empty()) return;
        try {
            for(int t=0;t<2;++t) {
                char path[512]; directoryTemplate(path,sizeof path,t);
                TIER_EVENT(1,t,0,path,0);
                if(!mkdtemp(path)) throw PlanError("cannot create storage tier directory");
                try { TIER_EVENT(2,t,0,path,0); std::string(path).swap(owned[t]); }
                catch(...) { rmdir(path); throw; }
            }
        } catch(...) { cleanup(false); throw; }
    }
    void path(char *out,size_t n,int t,uint64_t seq) const {
        int k=snprintf(out,n,"%s/run-%llu.bin",owned[t].c_str(),(unsigned long long)seq);
        if(owned[t].empty() || k<0 || (size_t)k>=n) throw PlanError("storage tier path too long");
    }
    bool fits(int t,uint64_t bytes) const {
        uint64_t used=tierAdd(stats[t].committed,stats[t].reserved);
        if(bytes>UINT64_MAX-used) return false;
        return t==1 && limits[t]==0 ? true : used<=limits[t] && bytes<=limits[t]-used;
    }
    int choose(uint64_t bytes) {
        if(limits[0] && fits(0,bytes)) return 0;
        if(!fits(1,bytes)) throw PlanError("storage tier quota exhausted");
        if(limits[0]) fallbacks=tierAdd(fallbacks,1);
        return 1;
    }
    void erase(DiskRun const &run) {
        char file[512]; path(file,sizeof file,run.tier,run.seq);
        TIER_EVENT(8,run.tier,run.seq,file,run.bytes);
        if(unlink(file)!=0) throw PlanError("cannot remove storage tier run");
        TierCounters &s=stats[run.tier];
        if(run.bytes>s.committed || !live[run.tier]) throw PlanError("storage tier quota underflow");
        s.committed-=run.bytes; --live[run.tier]; ++s.deletedRuns; s.deletedBytes=tierAdd(s.deletedBytes,run.bytes);
        credit[run.tier]=std::min(UINT64_MAX-credit[run.tier],run.bytes)+credit[run.tier];
    }
    void group(DiskRun const *runs,size_t count,bool final,bool resident) {
        bool a=false,b=false;
        for(size_t i=0;i<count;++i) { a|=runs[i].tier==0; b|=runs[i].tier==1; }
        if(a&&b) { ++mixedGroups; if(final) ++mixedFinal; }
        if(resident && count) ++residentDisk;
        TIER_EVENT(9,a&&b?2:(a?0:1),count,NULL,(resident?1:0)|(final?2:0));
    }
    void cleanup(bool checked) {
        bool allOk=true;
        for(int t=0;t<2;++t) if(!owned[t].empty()) {
            bool ok=true;
            DIR *dir=opendir(owned[t].c_str());
            if(!dir) ok=false;
            else {
                while(dirent *e=readdir(dir)) {
                    if(!strcmp(e->d_name,".") || !strcmp(e->d_name,"..")) continue;
                    char p[512]; int n=snprintf(p,sizeof p,"%s/%s",owned[t].c_str(),e->d_name);
                    TIER_EVENT(10,t,0,p,0);
                    if(n<0 || (size_t)n>=sizeof p || unlink(p)!=0) ok=false;
                }
                closedir(dir);
            }
            if(rmdir(owned[t].c_str())!=0) ok=false;
            if(ok) { stats[t].deletedRuns+=live[t]; stats[t].deletedBytes+=stats[t].committed;
                #ifdef CS764_STORAGE_TIERS_TEST
                cs764_tier_active_reservations-=(int)pending[t];
#endif
                stats[t].committed=stats[t].reserved=live[t]=pending[t]=0; owned[t].clear(); }
            allOk &= ok;
        }
        if(checked && !allOk) throw PlanError("cannot clean storage tier directory");
    }
    std::string roots[2],owned[2];
    uint64_t limits[2],devices[2],credit[2],live[2],pending[2];
    TierCounters stats[2];
    uint64_t fallbacks,mixedGroups,mixedFinal,residentDisk;
    std::vector<DiskRun> finalRuns; // bounded by final fan-in; never all paths
};

class TierReservation
{
public:
    TierReservation(TierStorage *state,uint64_t size,uint64_t seq,bool intermediate,uint64_t rows)
        : _state(state),_size(size),_seq(seq),_rows(rows),_reuse(0),_intermediate(intermediate),_active(false),tier(1) {
        file[0]=0;
        if(!_state) return;
        tier=_state->choose(size); _state->path(file,sizeof file,tier,seq);
        TierCounters &s=_state->stats[tier];
        s.reserved=tierAdd(s.reserved,size); s.peak=std::max(s.peak,tierAdd(s.committed,s.reserved));
        _reuse=std::min(size,_state->credit[tier]); _state->credit[tier]-=_reuse;
        ++_state->pending[tier];
        _active=true;
#ifdef CS764_STORAGE_TIERS_TEST
        ++cs764_tier_active_reservations;
#endif
        try { TIER_EVENT(3,tier,seq,file,size); }
        catch(...) { rollback(); throw; }
    }
    ~TierReservation() { rollback(); }
    void rollback() noexcept {
        if(!_active) return;
        // Failed unlink leaves the logical reservation in state until owned
        // directory cleanup succeeds; never claim that an existing partial
        // file occupies no space. ENOENT means allocation failed before open.
        if(unlink(file)!=0 && errno!=ENOENT) { _active=false; return; }
        _state->stats[tier].reserved-=_size; --_state->pending[tier];
        _state->credit[tier]+=_reuse; _active=false;
#ifdef CS764_STORAGE_TIERS_TEST
        --cs764_tier_active_reservations;
#endif
    }
    void commit(uint64_t rawBytes) {
        if(!_state) return;
        (void)_seq;
        TIER_EVENT(6,tier,_seq,file,_size);
        struct stat st;
        if(stat(file,&st)!=0 || st.st_size<0 || (uint64_t)st.st_size!=_size) throw PlanError("storage tier run size mismatch");
        TierCounters &s=_state->stats[tier];
        if(_size>s.reserved) throw PlanError("storage tier reservation underflow");
        TierCounters next=s;
        next.reserved-=_size; next.committed=tierAdd(next.committed,_size);
        uint64_t nextLive=tierAdd(_state->live[tier],1);
        if(_intermediate) { next.intermediateRuns=tierAdd(next.intermediateRuns,1); next.intermediateRows=tierAdd(next.intermediateRows,_rows); next.intermediateBytes=tierAdd(next.intermediateBytes,_size); }
        else { next.initialRuns=tierAdd(next.initialRuns,1); next.initialRows=tierAdd(next.initialRows,_rows); next.initialBytes=tierAdd(next.initialBytes,_size); }
        next.writeBytes=tierAdd(next.writeBytes,rawBytes);
        if(_reuse) { next.reuseRuns=tierAdd(next.reuseRuns,1); next.reuseBytes=tierAdd(next.reuseBytes,_reuse); }
        s=next; _state->live[tier]=nextLive; --_state->pending[tier];
        _active=false;
#ifdef CS764_STORAGE_TIERS_TEST
        --cs764_tier_active_reservations;
#endif
    }
private:
    TierStorage *_state;
    uint64_t _size,_seq,_rows,_reuse;
    bool _intermediate,_active;
public:
    int tier;
    char file[512]; // stack storage, no controlled heap
};

inline uint64_t tierSerializedRow(Record const &row)
{
    if(!row.isTsv()) return row.size();
    uint64_t bytes=0;
    for(size_t c=0;c<row.tsvFields().size();++c) {
        TsvField const &f=row.tsvFields()[c];
        bytes=tierAdd(bytes,1);
        if(!f.null) {
            if(f.text.size()>UINT32_MAX) throw PlanError("run field too long");
            bytes=tierAdd(bytes,tierAdd(4,f.text.size()));
        }
    }
    return bytes;
}

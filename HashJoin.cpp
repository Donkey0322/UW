#include <algorithm>
#include <limits>
#include <memory>
#include <new>
#include <string.h>
#include <MemHierarchy.h>
#include "HashJoin.h"

extern "C" {
extern void (*cs764_alloc_phase_hook)(int);
extern void (*cs764_push_sort_owner)(void *);
extern void (*cs764_pop_sort_owner)();
extern void (*cs764_adopt_record)(Record *);
// Measurement-only handoff: detach caller-owned output after measuring its
// allocation peak. Nested consumers subsequently adopt the same blocks.
void (*cs764_hash_handoff)(Record *) = NULL;
}

#ifdef CS764_HASH_JOIN_TEST
// Reducer-only hooks. The observer never reads any of these.
int cs764_hash_fault = 0;
bool cs764_hash_collision = false;
void (*cs764_hash_site)(int) = NULL;
#define HASH_SITE(n) do { if(cs764_hash_site) cs764_hash_site(n); } while(false)
#define HASH_FAULT(n) (cs764_hash_fault == (n))
#else
#define HASH_SITE(n) ((void)0)
#define HASH_FAULT(n) false
#endif

namespace {
char const *const fit = "HashJoin working set does not fit in MEMORY_SIZE";
void phase(int n) { if(cs764_alloc_phase_hook) cs764_alloc_phase_hook(n); }
struct Owner {
    explicit Owner(void *self) { if(cs764_push_sort_owner) cs764_push_sort_owner(self); phase(0); }
    ~Owner() { if(cs764_pop_sort_owner) cs764_pop_sort_owner(); }
};
uint64_t add(uint64_t a, uint64_t b)
{
    if(b > std::numeric_limits<uint64_t>::max()-a) throw PlanError(fit);
    return a+b;
}
void checkKeys(Plan const *p, std::vector<int> const &keys)
{
    if(!p || keys.empty()) throw PlanError("HashJoin requires inputs and nonempty keys");
    if(p->recordKind()==PlanRecordsFixed) throw PlanError("HashJoin supports TSV records only");
    int columns=p->columnCount();
    for(size_t i=0;i<keys.size();++i)
        if(keys[i]<0 || (columns>=0 && keys[i]>=columns)) throw PlanError("invalid HashJoin key");
}
}

HashJoinStats::HashJoinStats()
    : buildRows(0), probeRows(0), outputRows(0), buckets(0), entries(0), rehashes(0),
      hashBytes(0), hashCalls(0), candidates(0), equalityChecks(0),
      observerComparisons(0), observerKeys(0), observerBytes(0), peak(0) {}

HashJoinPlan::HashJoinPlan(Plan *left, Plan *right, std::vector<int> const &leftKeys,
                         std::vector<int> const &rightKeys, JoinType type)
    : _left(left), _right(right), _leftKeys(leftKeys), _rightKeys(rightKeys)
{
    if(type!=INNER) throw PlanError("HashJoin supports INNER only");
    if(leftKeys.size()!=rightKeys.size()) throw PlanError("HashJoin key counts differ");
    checkKeys(left,leftKeys); checkKeys(right,rightKeys);
    columnCount();
}
HashJoinPlan::~HashJoinPlan() { delete _left; delete _right; }
int HashJoinPlan::columnCount() const
{
    int l=_left->columnCount(), r=_right->columnCount();
    if(l<0 || r<0) return -1;
    if(l>std::numeric_limits<int>::max()-r) throw PlanError("HashJoin schema is too wide");
    return l+r;
}
Iterator *HashJoinPlan::init() const
{
    std::unique_ptr<Iterator> left(_left->init()), right(_right->init());
    std::unique_ptr<HashJoinIterator> result(new HashJoinIterator(this,left.get(),right.get()));
    left.release(); right.release();
    return result.release();
}
int HashJoinIterator::_live=0;
void *HashJoinIterator::operator new(size_t bytes)
{
    phase(4);
    try { void *p=::operator new(bytes); phase(0); return p; }
    catch(...) { phase(0); throw; }
}
void HashJoinIterator::operator delete(void *p) noexcept { ::operator delete(p); }
HashJoinIterator::HashJoinIterator(HashJoinPlan const *plan, Iterator *left, Iterator *right)
    : _plan(plan), _left(left), _right(right), _buckets(NULL), _capacity(0), _entries(0),
      _observer(NULL), _probe(NULL), _cursor(NULL), _repeat(NULL), _probeHash(0), _accounted(0),
      _leftColumns(plan->_left->columnCount()), _rightColumns(plan->_right->columnCount()),
      _built(false), _done(false), _failed(false), _faultUsed(false)
{ ++_live; }
HashJoinIterator::~HashJoinIterator()
{ clear(); delete _left; delete _right; --_live; }
void HashJoinIterator::charge(uint64_t bytes)
{
    if(bytes>MEMORY_SIZE || _accounted>MEMORY_SIZE-bytes) throw PlanError(fit);
    _accounted+=bytes; _stats.peak=std::max(_stats.peak,_accounted);
}
void HashJoinIterator::release(uint64_t bytes) { DebugAssert(bytes<=_accounted); _accounted-=bytes; }
void HashJoinIterator::drop(Record *&row)
{ if(row) { release(row->accountedBytes()); delete row; row=NULL; } }
void HashJoinIterator::freeObserver(Obs *n)
{
    if(!n) return;
    freeObserver(n->left); freeObserver(n->right);
    release(sizeof(Obs)+n->bytes); delete [] n->key; delete n;
}
void HashJoinIterator::clear()
{
    drop(_probe); _cursor=_repeat=NULL;
    for(size_t b=0;b<_capacity;++b) {
        Node *n=_buckets[b];
        while(n) { Node *next=n->next; drop(n->row); release(sizeof(Node)); delete n; n=next; }
    }
    if(_buckets) { release(_capacity*sizeof(Node *)); delete [] _buckets; }
    _buckets=NULL; _capacity=_entries=0;
    freeObserver(_observer); _observer=NULL;
}
Record *HashJoinIterator::read(bool left)
{
    Iterator *input=left?_left:_right;
    uint64_t room=MEMORY_SIZE-_accounted;
    phase(1);
    InputPeek peek=input->peekNext(room);
    phase(0);
    if(peek.kind==InputPeekNeedRoom) throw PlanError(fit);
    if(peek.kind==InputPeekKnown) charge(peek.bytes);
    std::unique_ptr<Record> row;
    try { phase(7); row.reset(input->next()); phase(0); }
    catch(...) { phase(0); if(peek.kind==InputPeekKnown) release(peek.bytes); throw; }
    // next() has transferred ownership, including a row whose Unknown
    // preview could not be admitted in advance. Measure that real handoff
    // even when the following charge rejects it; the local guard frees it.
    if(row && cs764_adopt_record) cs764_adopt_record(row.get());
    if(peek.kind==InputPeekKnown) release(peek.bytes);
    if(!row) { endInput(left); return NULL; }
    // An oversized opaque handoff can exceed the independent peak on this
    // failed attempt. Known previews are reserved before the handoff above.
    uint64_t bytes=row->accountedBytes();
    charge(bytes);
    try {
        if(!row->isTsv()) throw PlanError("HashJoin supports TSV records only");
        int &columns=left?_leftColumns:_rightColumns;
        if(columns<0) columns=row->columns();
        if(columns!=row->columns()) throw PlanError("HashJoin schema changed");
        std::vector<int> const &keys=left?_plan->_leftKeys:_plan->_rightKeys;
        for(size_t k=0;k<keys.size();++k)
            if(keys[k]>=columns) throw PlanError("invalid HashJoin key");
        WitnessRun &raw=left?_rawLeft:_rawRight;
        witnessMixRow(*row,raw.sum1,raw.sum2); raw.count=add(raw.count,1);
        observe(left,*row);
    } catch(...) { release(bytes); throw; }
    if(left) ++_stats.probeRows; else ++_stats.buildRows;
    return row.release();
}
void HashJoinIterator::endInput(bool left)
{
    WitnessRun &raw=left?_rawLeft:_rawRight;
    WitnessIterator const *w=dynamic_cast<WitnessIterator const *>(left?_left:_right);
    if(w) {
        WitnessRun const &r=w->emittedRun();
        if(!r.complete || r.failed || r.count!=raw.count || r.sum1!=raw.sum1 || r.sum2!=raw.sum2)
            throw PlanError("HashJoin raw input witness mismatch");
    }
    raw.complete=true;
}
bool HashJoinIterator::nullKey(Record const &row, bool left) const
{
    std::vector<int> const &keys=left?_plan->_leftKeys:_plan->_rightKeys;
    for(size_t k=0;k<keys.size();++k) if(row.tsvFields()[keys[k]].null) return true;
    return false;
}
uint64_t HashJoinIterator::hash(Record const &row, bool left)
{
    ++_stats.hashCalls;
    uint64_t h=14695981039346656037ULL;
    std::vector<int> const &keys=left?_plan->_leftKeys:_plan->_rightKeys;
    size_t count=HASH_FAULT(4)?1:keys.size();
    for(size_t k=0;k<count;++k) {
        TsvField const &f=row.tsvFields()[keys[k]];
        uint64_t length=f.text.size();
        h^=f.null?0:1; h*=1099511628211ULL; ++_stats.hashBytes;
        for(int shift=56;shift>=0;shift-=8) { h^=(length>>shift)&255; h*=1099511628211ULL; ++_stats.hashBytes; }
        if(!f.null) for(size_t i=0;i<f.text.size();++i) { h^=(unsigned char)f.text[i]; h*=1099511628211ULL; ++_stats.hashBytes; }
    }
    if(HASH_FAULT(7)) for(int c=0;c<row.columns();++c)
        for(size_t i=0;i<row.tsvFields()[c].text.size();++i) { h^=(unsigned char)row.tsvFields()[c].text[i]; h*=1099511628211ULL; ++_stats.hashBytes; }
#ifdef CS764_HASH_JOIN_TEST
    if(cs764_hash_collision) return 0;
#endif
    return h;
}
bool HashJoinIterator::equal(Record const &left, Record const &right)
{
    ++_stats.equalityChecks;
    if(HASH_FAULT(5)) return true;
    size_t count=HASH_FAULT(4)?1:_plan->_leftKeys.size();
    for(size_t k=0;k<count;++k)
        if(left.compareColumn(_plan->_leftKeys[k],right,_plan->_rightKeys[k])!=0) return false;
    return true;
}
void HashJoinIterator::grow()
{
    size_t cap=_capacity?_capacity*2:8;
    if(cap<_capacity || cap>std::numeric_limits<size_t>::max()/sizeof(Node *)) throw PlanError(fit);
    uint64_t bytes=cap*sizeof(Node *);
    charge(bytes);
    Node **b=NULL;
    try { HASH_SITE(_capacity?3:1); b=new Node *[cap](); }
    catch(...) { release(bytes); throw; }
    for(size_t i=0;i<_capacity;++i) {
        Node *n=_buckets[i];
        while(n) { Node *next=n->next; size_t slot=n->hash%cap; n->next=b[slot]; b[slot]=n; n=next; }
    }
    if(_buckets) { delete [] _buckets; release(_capacity*sizeof(Node *)); ++_stats.rehashes; }
    _buckets=b; _capacity=cap; _stats.buckets=cap;
}
size_t HashJoinIterator::keyBytes(Record const &row) const
{
    uint64_t size=0;
    for(size_t k=0;k<_plan->_rightKeys.size();++k)
        size=add(size,add(8,row.tsvFields()[_plan->_rightKeys[k]].text.size()));
    if(size>std::numeric_limits<size_t>::max()) throw PlanError(fit);
    return (size_t)size;
}
int HashJoinIterator::compareObserver(Record const &row, bool left, Obs const *node)
{
    ++_stats.observerComparisons;
    std::vector<int> const &keys=left?_plan->_leftKeys:_plan->_rightKeys;
    unsigned char const *p=node->key;
    for(size_t k=0;k<keys.size();++k) {
        uint64_t len=0;
        for(int i=0;i<8;++i) len=(len<<8)|*p++;
        std::string const &s=row.tsvFields()[keys[k]].text;
        if(s.size()!=len) return s.size()<len?-1:1;
        int c=memcmp(s.data(),p,s.size());
        if(c) return c<0?-1:1;
        p+=len;
    }
    return 0;
}
int HashJoinIterator::height(Obs const *n) { return n?n->height:0; }
HashJoinIterator::Obs *HashJoinIterator::balance(Obs *n)
{
    n->height=1+std::max(height(n->left),height(n->right));
    int skew=height(n->left)-height(n->right);
    if(skew>1) {
        Obs *l=n->left;
        if(height(l->left)<height(l->right)) {
            Obs *r=l->right; l->right=r->left; r->left=l; n->left=r;
            l->height=1+std::max(height(l->left),height(l->right));
            r->height=1+std::max(height(r->left),height(r->right)); l=r;
        }
        n->left=l->right; l->right=n;
        n->height=1+std::max(height(n->left),height(n->right));
        l->height=1+std::max(height(l->left),height(l->right)); return l;
    }
    if(skew< -1) {
        Obs *r=n->right;
        if(height(r->right)<height(r->left)) {
            Obs *l=r->left; r->left=l->right; l->right=r; n->right=l;
            r->height=1+std::max(height(r->left),height(r->right));
            l->height=1+std::max(height(l->left),height(l->right)); r=l;
        }
        n->right=r->left; r->left=n;
        n->height=1+std::max(height(n->left),height(n->right));
        r->height=1+std::max(height(r->left),height(r->right)); return r;
    }
    return n;
}
HashJoinIterator::Obs *HashJoinIterator::insertObserver(Obs *n, Record const &row, uint64_t h1, uint64_t h2)
{
    if(!n) {
        size_t bytes=keyBytes(row);
        uint64_t cost=add(sizeof(Obs),bytes);
        charge(cost);
        try {
            HASH_SITE(4);
            std::unique_ptr<Obs> fresh(new Obs());
            std::unique_ptr<unsigned char[]> key(new unsigned char[bytes]);
            unsigned char *p=key.get();
            for(size_t k=0;k<_plan->_rightKeys.size();++k) {
                std::string const &s=row.tsvFields()[_plan->_rightKeys[k]].text;
                uint64_t len=s.size();
                for(int shift=56;shift>=0;shift-=8) *p++=(unsigned char)(len>>shift);
                memcpy(p,s.data(),s.size()); p+=s.size();
            }
            fresh->height=1; fresh->bytes=bytes; fresh->key=key.release();
            fresh->count=1; fresh->sum1=h1; fresh->sum2=h2;
            ++_stats.observerKeys; _stats.observerBytes+=cost;
            return fresh.release();
        } catch(...) { release(cost); throw; }
    }
    int cmp=compareObserver(row,false,n);
    if(cmp<0) n->left=insertObserver(n->left,row,h1,h2);
    else if(cmp>0) n->right=insertObserver(n->right,row,h1,h2);
    else {
        if(n->count==std::numeric_limits<uint64_t>::max()) throw PlanError("HashJoin count overflow");
        ++n->count; n->sum1+=h1; n->sum2+=h2;
    }
    return balance(n);
}
void HashJoinIterator::observe(bool left, Record const &row)
{
    if(nullKey(row,left)) return;
    uint64_t h1,h2;
    row.fingerprintRange(0,row.columns(),h1,h2,left?'L':'R');
    if(!left) { _observer=insertObserver(_observer,row,h1,h2); return; }
    Obs const *n=_observer;
    while(n) {
        int cmp=compareObserver(row,true,n);
        if(cmp<0) n=n->left;
        else if(cmp>0) n=n->right;
        else {
            _expected.count=add(_expected.count,n->count);
            _expected.sum1+=h1*n->sum1; _expected.sum2+=h2*n->sum2;
            break;
        }
    }
}
void HashJoinIterator::build()
{
    Record *row=NULL;
    while((row=read(false))!=NULL) {
        // A read has already fed the independent observer. Keep a charged
        // guard until a reducer node takes ownership, including grow failure.
        try {
            if((nullKey(*row,false) && !HASH_FAULT(6)) ||
               (HASH_FAULT(8) && !_faultUsed)) {
                if(HASH_FAULT(8)) _faultUsed=true;
                drop(row); continue;
            }
            uint64_t h=hash(*row,false);
            // Reducer fault: suppress the first build hash group before
            // insertion, including later occurrences in unsorted input.
            // _probeHash is otherwise unused until build has finished.
            if(HASH_FAULT(9)) {
                if(!_faultUsed) { _probeHash=h; _faultUsed=true; }
                if(h==_probeHash) { drop(row); continue; }
            }
            if(!_capacity || _entries>=_capacity) grow();
            charge(sizeof(Node));
            Node *n=NULL;
            try { HASH_SITE(2); n=new Node; }
            catch(...) { release(sizeof(Node)); throw; }
            size_t slot=h%_capacity;
            n->row=row; n->hash=h; n->next=_buckets[slot]; _buckets[slot]=n;
            row=NULL; ++_entries; _stats.entries=_entries;
        } catch(...) { drop(row); throw; }
    }
    _built=true;
}
uint64_t HashJoinIterator::outputBytes(Record const &left, Record const &right) const
{
    uint64_t bytes=add(sizeof(Record),(uint64_t)(left.columns()+right.columns())*sizeof(TsvField));
    Record const *rows[]={&left,&right};
    for(int side=0;side<2;++side) for(int c=0;c<rows[side]->columns();++c) {
        TsvField const &f=rows[side]->tsvFields()[c];
        if(!f.null) bytes=add(bytes,Record::plannedStringHeap(f.text.size()));
    }
    return bytes;
}
Record *HashJoinIterator::output(Record const &right)
{
    uint64_t bytes=outputBytes(*_probe,right);
    charge(bytes);
    try {
        HASH_SITE(5);
        std::vector<TsvField> fields;
        fields.reserve((size_t)_probe->columns()+right.columns());
        Record const *first=HASH_FAULT(12)?&right:_probe;
        Record const *second=HASH_FAULT(12)?_probe:&right;
        Record const *rows[]={first,second};
        for(int s=0;s<2;++s) for(int c=0;c<rows[s]->columns();++c) {
            TsvField const &f=rows[s]->tsvFields()[c];
            fields.emplace_back();
            fields.back().null=f.null;
            // Direct construction, no resize/assignment growth discrepancy.
            if(!f.null) std::string(f.text.data(),f.text.size()).swap(fields.back().text);
        }
        // Test fixtures keep a non-key payload in the final right column.
        // Change its bytes without allocating or changing the pair count.
        if(HASH_FAULT(11)) {
            if(!fields.back().text.empty()) fields.back().text[0]^=1;
            else fields.back().null=!fields.back().null;
        }
        std::unique_ptr<Record> out(new Record(std::move(fields)));
        DebugAssert(out->accountedBytes()<=bytes);
        ++_stats.outputRows;
        if(cs764_hash_handoff) cs764_hash_handoff(out.get());
        release(bytes);
        return out.release();
    } catch(...) { release(bytes); throw; }
}
Record *HashJoinIterator::next()
{
    Owner owner(this);
    if(_failed) throw PlanError("HashJoin stream failed");
    if(_done) return NULL;
    try {
        if(!_built) build();
        for(;;) {
            if(_repeat) { Node *n=_repeat; _repeat=NULL; return output(*n->row); }
            while(_cursor) {
                Node *n=_cursor; _cursor=n->next; ++_stats.candidates;
                if(n->hash!=_probeHash || !equal(*_probe,*n->row)) continue;
                if(HASH_FAULT(3) && !_faultUsed) { _faultUsed=true; continue; }
                if(HASH_FAULT(1)) _cursor=NULL;
                if(HASH_FAULT(2) && !_faultUsed) { _faultUsed=true; _repeat=n; }
                return output(*n->row);
            }
            drop(_probe);
            _probe=read(true);
            if(!_probe) {
                _done=true;
                _expected.complete=_rawLeft.complete && _rawRight.complete;
                clear();
                delete _left; _left=NULL;
                delete _right; _right=NULL;
                return NULL;
            }
            if(HASH_FAULT(10) && !_faultUsed) { _faultUsed=true; continue; }
            if(nullKey(*_probe,true) && !HASH_FAULT(6)) continue;
            _probeHash=hash(*_probe,true);
            _cursor=_capacity?_buckets[_probeHash%_capacity]:NULL;
        }
    } catch(...) {
        _failed=true; _expected.failed=true; _expected.complete=false;
        clear();
        // No further child calls are legal after failure. Release their
        // prefetch, readers and workers now while preserving this iterator's
        // sticky state and independent summary for the outer Witness.
        delete _left; _left=NULL;
        delete _right; _right=NULL;
        throw;
    }
}

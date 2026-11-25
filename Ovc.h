#pragma once
#include <stdint.h>
#include <stddef.h>
#include "Record.h"
#ifdef CS764_OVC_TEST
extern void (*cs764_ovc_test_hook)(int);
#endif

// Final-merge-only tree of LOSERS (the existing Tournament stores winners).
// See README's OVC invariant and Graefe/Do EDBT 2023 section 3; Do/Graefe
// arXiv:2209.08420 sections 3.2-3.4. Nodes own indices/codes, never Records.
struct OvcPosition
{
    uint64_t field, byte;
    OvcPosition () : field(0), byte(0) {}
};
struct OvcCode
{
    OvcPosition at;
    uint16_t value;
    bool equal;
    OvcCode () : value(0), equal(true) {}
};
struct OvcStats
{
    uint64_t initial, successor, continuation, codeOnly, offsets, values;
    uint64_t symbols, bytes, fields, equalities, empty;
    OvcStats () : initial(0), successor(0), continuation(0), codeOnly(0),
        offsets(0), values(0), symbols(0), bytes(0), fields(0), equalities(0), empty(0) {}
    uint64_t comparisons () const { return initial+successor+continuation+codeOnly; }
};

// A virtual lexicographic alphabet. TSV: NULL=[0], non-NULL=[1,
// unsigned byte+1...,0]. Slots follow keys, not schema order. Fixed records:
// unsigned byte+1...,0. Field boundaries cannot alias payload; no copies or
// scans are needed to seek directly to a (slot,byte) continuation coordinate.
class OvcKeys
{
    std::vector<int> const * keys;
public:
    explicit OvcKeys (std::vector<int> const * k) : keys(k) {}
    size_t count (Record const & r) const { return r.isTsv() ? (keys ? keys->size() : (size_t)r.columns()) : 1; }
    TsvField const & field (Record const & r, uint64_t slot) const
    { return r.tsvFields().at(keys ? (size_t)keys->at((size_t)slot) : (size_t)slot); }
    uint16_t symbol (Record const & r, OvcPosition p, OvcStats & s) const
    {
        ++s.symbols;
        if (!r.isTsv())
        {
            if (p.byte == r.size()) return 0;
            if (p.byte > r.size()) throw PlanError("invalid OVC fixed offset");
            ++s.bytes;
            return (unsigned char)r.fixedBytes()[p.byte] + 1u;
        }
        TsvField const & f = field(r,p.field);
        if (!p.byte) return f.null ? 0 : 1;
        if (f.null || p.byte-1 > f.text.size()) throw PlanError("invalid OVC field offset");
        if (p.byte-1 == f.text.size()) return 0;
        ++s.bytes;
        return (unsigned char)f.text[(size_t)p.byte-1] + 1u;
    }
    void advance (Record const & r, OvcPosition & p, uint16_t v) const
    {
        if (v == 0) { ++p.field; p.byte=0; }
        else
        {
            if (p.byte == UINT64_MAX) throw PlanError("OVC offset overflow");
            ++p.byte;
        }
        (void)r;
    }
    // Two direct views, with a known equal prefix before p. A matching code
    // already proves the symbol at p equal, so collision continuation starts
    // at its successor coordinate. Full equality has a distinct state.
    int compare (Record const & a, Record const & b, OvcPosition p,
                 OvcCode & loser, OvcStats & s) const
    {
        if (a.isTsv()!=b.isTsv() || count(a)!=count(b)) throw PlanError("OVC key kind mismatch");
        bool entered=false;
        while (p.field < count(a))
        {
            if (!entered || p.byte==0) { ++s.fields; entered=true; }
            uint16_t x=symbol(a,p,s), y=symbol(b,p,s);
            if (x!=y)
            {
                loser.equal=false; loser.at=p; loser.value=x<y?y:x;
                return x<y?-1:1;
            }
            advance(a,p,x);
        }
        loser=OvcCode(); ++s.equalities;
        return 0;
    }
};

class OvcTree
{
    struct Node { int loser; OvcCode code; Node () : loser(-1) {} };
    Node * nodes;
    size_t base;
    int root;
    OvcKeys key;
    bool control;
    OvcStats & stats;
    OvcTree(OvcTree const &);
    OvcTree & operator=(OvcTree const &);
    template<class Rows, class Tie>
    int buildAt (size_t p, size_t n, Rows rows, Tie tie)
    {
        if (p>=base) return p-base<n && rows((int)(p-base)) ? (int)(p-base) : -1;
        int a=buildAt(p*2,n,rows,tie), b=buildAt(p*2+1,n,rows,tie);
        if (a<0 || b<0) { ++stats.empty; nodes[p].loser=-1; return a<0?b:a; }
        ++stats.initial;
        OvcCode code;
        int c=key.compare(*rows(a),*rows(b),OvcPosition(),code,stats);
        bool aw=c<0 || (c==0 && tie(a,b));
        nodes[p].loser=aw?b:a; nodes[p].code=code;
#ifdef CS764_OVC_TEST
        // Fail with a real local loser/code already installed, not just an
        // allocated-but-unbuilt array. Production contains no callback.
        if (cs764_ovc_test_hook) cs764_ovc_test_hook(2);
#endif
        return aw?a:b;
    }
public:
    static uint64_t bytes (size_t b)
    {
        if (b>(UINT64_MAX-sizeof(OvcTree))/sizeof(Node)) throw PlanError("OVC metadata overflow");
        return sizeof(OvcTree)+b*sizeof(Node);
    }
    OvcTree (size_t b, std::vector<int> const * k, bool full, OvcStats & s)
        : nodes(new Node[b]), base(b), root(-1), key(k), control(full), stats(s) {}
    ~OvcTree () { delete[] nodes; }
    int winner () const { return root; }
    template<class Rows, class Tie> void build (size_t n, Rows rows, Tie tie)
    { root=buildAt(1,n,rows,tie); }
    template<class Rows, class Tie>
    void replace (int leaf, Record const & predecessor, Rows rows, Tie tie)
    {
        int a=rows(leaf)?leaf:-1;
        OvcCode carry;
        if (a>=0 && !control)
        {
            // Charge OVC's extra code-building comparison only to OVC.
            // The offset-zero control does not need a successor code.
            ++stats.successor;
            int c=key.compare(predecessor,*rows(a),OvcPosition(),carry,stats);
            if (c>0) throw PlanError("OVC run is not sorted");
        }
        // On this old-winner path every stored loser and carry is relative
        // to predecessor. Retain the winning OLD code as carry; update only
        // the stored loser's code relative to its NEW local winner. The
        // reference key itself is never retained beyond this call.
        for (size_t p=(base+(size_t)leaf)/2; p; p/=2)
        {
            int b=nodes[p].loser;
            if (a<0 || b<0)
            {
                ++stats.empty;
                if (a<0) { a=b; carry=nodes[p].code; }
                nodes[p].loser=-1;
                continue;
            }
            OvcCode oldB=nodes[p].code, loser;
            int c=0;
            bool decided=false;
            if (!control)
            {
                if (carry.equal || oldB.equal)
                { c=carry.equal?(oldB.equal?0:-1):1; decided=true; }
                else if (carry.at.field!=oldB.at.field || carry.at.byte!=oldB.at.byte)
                {
                    bool higher=carry.at.field>oldB.at.field ||
                        (carry.at.field==oldB.at.field && carry.at.byte>oldB.at.byte);
                    c=higher?-1:1; decided=true; ++stats.offsets;
                }
                else if (carry.value!=oldB.value)
                { c=carry.value<oldB.value?-1:1; decided=true; ++stats.values; }
            }
            if (decided)
            { ++stats.codeOnly; if (c==0) ++stats.equalities; }
            else
            {
                ++stats.continuation;
                OvcPosition at;
                if (!control)
                {
                    at=carry.at;
                    key.advance(*rows(a),at,carry.value); // equal code symbol is already known
                }
                c=key.compare(*rows(a),*rows(b),at,loser,stats);
            }
            bool aw=c<0 || (c==0 && tie(a,b));
            if (decided) loser=aw?oldB:carry;
            nodes[p].loser=aw?b:a; nodes[p].code=loser;
            if (!aw) { a=b; carry=oldB; }
        }
        root=a;
    }
};

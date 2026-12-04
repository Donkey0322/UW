#pragma once

#include "Iterator.h"
#include "PlanTypes.h"
#include "Witness.h"

// Children remain caller-owned if construction throws (including key copies).
// A successfully constructed plan owns both children, like MergeJoinPlan.
class HashJoinPlan : public Plan
{
    friend class HashJoinIterator;
public:
    HashJoinPlan(Plan *left, Plan *right, std::vector<int> const &leftKeys,
                 std::vector<int> const &rightKeys, JoinType type = INNER);
    ~HashJoinPlan();
    Iterator *init() const;
    int columnCount() const;
    PlanRecordKind recordKind() const { return PlanRecordsTsv; }
private:
    Plan *const _left;
    Plan *const _right;
    std::vector<int> const _leftKeys, _rightKeys;
};

struct HashJoinStats
{
    uint64_t buildRows, probeRows, outputRows, buckets, entries, rehashes;
    uint64_t hashBytes, hashCalls, candidates, equalityChecks;
    uint64_t observerComparisons, observerKeys, observerBytes, peak;
    HashJoinStats();
};

class HashJoinIterator : public Iterator, public JoinCheck
{
public:
    HashJoinIterator(HashJoinPlan const *plan, Iterator *left, Iterator *right);
    ~HashJoinIterator();
    Record *next();
    int joinLeftColumns() const { return _leftColumns; }
    WitnessRun const *expectedPairs() const { return &_expected; }
    HashJoinStats const &stats() const { return _stats; }
    static int liveCount() { return _live; }
    void *operator new(size_t bytes);
    void operator delete(void *pointer) noexcept;
private:
    // Each retained build row has one intrusive chain link. Rehash allocates
    // an exactly sized pointer array; no library container/node estimates.
    struct Node { Record *row; Node *next; uint64_t hash; };
    // Independent AVL tree. Keys are length-delimited byte tuples copied
    // from the ORIGINAL right input, never from the reducer table.
    struct Obs {
        Obs *left, *right;
        int height;
        size_t bytes;
        unsigned char *key;
        uint64_t count, sum1, sum2;
    };
    void charge(uint64_t bytes);
    void release(uint64_t bytes);
    void drop(Record *&row);
    void clear();
    void freeObserver(Obs *node);
    Record *read(bool left);
    bool nullKey(Record const &row, bool left) const;
    uint64_t hash(Record const &row, bool left);
    bool equal(Record const &left, Record const &right);
    void grow();
    void build();
    size_t keyBytes(Record const &row) const;
    int compareObserver(Record const &row, bool left, Obs const *node);
    Obs *insertObserver(Obs *node, Record const &row, uint64_t h1, uint64_t h2);
    static int height(Obs const *node);
    static Obs *balance(Obs *node);
    void observe(bool left, Record const &row);
    void endInput(bool left);
    uint64_t outputBytes(Record const &left, Record const &right) const;
    Record *output(Record const &right);
    HashJoinPlan const *_plan;
    Iterator *_left, *_right;
    Node **_buckets;
    size_t _capacity, _entries;
    Obs *_observer;
    Record *_probe;
    Node *_cursor;
    Node *_repeat;
    uint64_t _probeHash, _accounted;
    int _leftColumns, _rightColumns;
    bool _built, _done, _failed, _faultUsed;
    WitnessRun _expected, _rawLeft, _rawRight;
    HashJoinStats _stats;
    static int _live;
    HashJoinIterator(HashJoinIterator const &);
    HashJoinIterator &operator=(HashJoinIterator const &);
};

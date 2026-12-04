#pragma once

#include <string>
#include <vector>

#include "Iterator.h"

class RunReader;
class RunWriter;
#include "PlanTypes.h"
#include "Witness.h"

class MergeJoinPlan : public Plan
{
	friend class MergeJoinIterator;
public:
	MergeJoinPlan (Plan * const left, Plan * const right,
			std::vector<int> const & leftKeys, std::vector<int> const & rightKeys,
			JoinType const type = INNER);
	MergeJoinPlan (Plan * const left, Plan * const right, SetType const type);
	~MergeJoinPlan ();
	Iterator * init () const;
	int columnCount () const;
	PlanRecordKind recordKind () const { return PlanRecordsTsv; }
private:
	Plan * const _left;
	Plan * const _right;
	std::vector<int> const _leftKeys;
	std::vector<int> const _rightKeys;
	bool const _setOperation;
	int const _kind;
}; // class MergeJoinPlan

// Merge join for INNER, the three outer joins, and the four semi/anti joins.
// Inputs are already ordered on their own keys. The iterator does not
// sort them again. One next() yields one output row. SEMI and ANTI emit
// the preserved side only and do not build the cartesian product.
// Set operations use the same iterator. They compare full rows, NULL equal
// to NULL, and emit each distinct row once. They do not use the join keys.
class MergeJoinIterator : public Iterator, public JoinCheck
{
public:
	MergeJoinIterator (MergeJoinPlan const * const plan,
			Iterator * const left, Iterator * const right);
	~MergeJoinIterator ();
	Record * next ();
	InputPeek peekNext (uint64_t const room);
	int joinLeftColumns () const;
	int joinOutputSide () const;
	bool joinChecksSet () const;
	WitnessRun const * expectedPairs () const;
	int leftReads () const { return _leftReads; }
	int rightReads () const { return _rightReads; }
	uint64_t accountedPeak () const { return _peak; }
	int spillFiles () const { return _spills; }
	Iterator * leftInput () const { return _left; }
	Iterator * rightInput () const { return _right; }
	static int liveCount () { return _live; }
	void * operator new (size_t const bytes);
	void operator delete (void * const pointer) noexcept;
private:
	bool room (uint64_t const extra) const;
	void charge (uint64_t const bytes);
	void release (uint64_t const bytes);
	void dropRecord (Record * const row);
	void mark () const;
	Record * readSide (Iterator * const input, std::vector<int> const & keys,
			Record const * const previous);
	int compareJoin (Record const & left, Record const & right, bool const firstOnly) const;
	int compareSame (Record const & left, Record const & right,
			std::vector<int> const & keys, bool const firstOnly) const;
	bool keyNull (Record const & row, std::vector<int> const & keys) const;
	bool reducerMatch (Record const & left, Record const & right) const;
	bool keepUnmatchedLeft () const;
	bool keepUnmatchedRight () const;
	uint64_t nullPadBytes (Record const & row, bool const rowIsLeft) const;
	Record * padOutput (Record const & row, bool const rowIsLeft);
	Record * takeUnmatched (bool const isLeft);
	// One full-key bucket. The expected summary is the product of these
	// sums, sealed from the input groups. A second full key is the only
	// time the vectors below are used.
	struct KeyFold
	{
		uint64_t key1;
		uint64_t key2;
		uint64_t sum1;
		uint64_t sum2;
		uint64_t count;
		bool nullKey;
		KeyFold ()
			: key1 (0), key2 (0), sum1 (0), sum2 (0), count (0), nullKey (false)
		{
		}
	};
	// One side of the streaming summary. The open key is a scalar. One
	// finished key waits in `held` with no heap block. A second finished
	// key is the only time `extra` allocates, and that buffer is charged.
	struct SideObs
	{
		KeyFold cur;
		bool curOpen;
		KeyFold held;
		bool heldOpen;
		std::vector<KeyFold> extra;
		size_t pos;
		uint64_t bytes;
		bool ended;
		SideObs ()
			: curOpen (false), heldOpen (false), pos (0), bytes (0), ended (false)
		{
		}
	};
	void hashKeys (Record const & row, std::vector<int> const & keys,
			uint64_t & hash1, uint64_t & hash2) const;
	KeyFold foldRow (Record const & row, std::vector<int> const & keys,
			bool const isLeft) const;
	void observeIncoming (bool const isLeft, Record const & row,
			Record const * const previous);
	void endSide (bool const isLeft, Record const * const previous);
	void closeKey (bool const isLeft, KeyFold done, Record const * const finishedRow);
	void parkFold (SideObs & side, KeyFold const & fold);
	bool takeMatch (SideObs & side, KeyFold const & want, KeyFold & found);
	bool popFinished (SideObs & side, KeyFold & out);
	void releaseFolds (SideObs & side);
	void flushFinished ();
	void contribute (KeyFold const & left, KeyFold const & right);
	void contributeUnmatched (bool const isLeft, KeyFold const & fold);
	void addPreserved (KeyFold const & fold);
	bool isExistence () const;
	bool isSemi () const;
	bool preservesLeft () const;
	bool preservesRight () const;
	bool sameEmitKey (Record const & row, bool const isLeft) const;
	void rememberEmitKey (Record const & row, bool const isLeft);
	Record * cloneOutput (Record const & row, bool const mutate);
	void dropSide (bool const isLeft);
	void skipMatchingPreserved ();
	Record * stepSide (bool const isLeft, bool const matched);
	Record * pumpExistence ();
	void noteSetAdvance (bool const isLeft, Record const * const previous,
			Record const * const now);
	void sealSet ();
	// The set summary. Fed only by readSide and EOF, never by the reducer.
	struct SetCursor
	{
		SetCursor ()
			: has (false), ended (false), eof (false), sawOther (false),
			  credited (false), h1 (0), h2 (0)
		{
		}
		bool has;
		bool ended;
		bool eof;
		bool sawOther;
		bool credited;
		uint64_t h1;
		uint64_t h2;
	};
	void observeSet (bool const isLeft, Record const * const previous,
			Record const * const row);
	void bindSetOrder (bool const installedLeft, Record const & installed);
	void settleSet ();
	void releaseSetCursor (bool const isLeft);
	void creditSetGroup (int const presence, uint64_t const h1, uint64_t const h2);
	void skipFirstSetGroup ();
	Record * emitSet (Record const & source, bool const mutate,
			bool const advanceLeft, bool const advanceRight,
			bool const remember, bool const repeat);
	void skipSet ();
	Record * pumpSet ();
	uint64_t outputBytesFor (Record const & left, Record const & right) const;
	// 1: bytes is the next output and that row has not been allocated when
	// it is larger than the caller will accept. 0: no more rows. -1: the
	// next output cannot be sized without building it.
	int forecastConcat (uint64_t & bytes);
	// Read one spilled group row into _replayHold without building output.
	bool pullReplay ();
	uint64_t outputBytes (Record const & right) const;
	uint64_t outputUpper (uint64_t const rightAccounted) const;
	uint64_t outputFromAccounted (uint64_t const leftAccounted,
			uint64_t const rightAccounted) const;
	uint64_t directoryReserve () const;
	void noteOutput (Record const & right);
	void refreshOutputNeed ();
	bool handoffFits (uint64_t const nextLeft, uint64_t const out) const;
	void releaseReader ();
	InputPeek peekIncoming (Iterator * const input);
	void prepareUnknown (bool const releaseDoneReader, bool const finishSpill);
	void prepareLeftHandoff ();
	void ensureLeft ();
	void ensureRight ();
	void dropLeft ();
	void dropRight ();
	// An unmatched row stays in its slot until the next next() reads past it.
	void advancePending ();
	void drain ();
	uint64_t growthBytes () const;
	uint64_t sideBytes () const;
	void growSlot ();
	void ensureTemp ();
	void removeTemp ();
	void openWriter (Record const & sample);
	void finishWriter ();
	void writeKeep (Record * const row);
	void freeGroupBuffer ();
	void spillInMemory ();
	void prepareForRightRow ();
	void pushGroup (Record * const row);
	void loadGroup ();
	void rewindGroup ();
	void closeGroup ();
	Record * concat (Record const & left, Record const & right, bool const mutate);
	Record * takeQueued ();
	void holdCross (Record const & right);
	void queueCross (Record const & right);
	void flushCross ();
	Record * emitOne ();
	bool advanceLeft ();
	bool prime ();
	Record * pump ();

	MergeJoinPlan const * const _plan;
	Iterator * const _left;
	Iterator * const _right;
	Record * _leftRow;
	Record * _rightRow;
	std::vector<Record *> _group;
	Record * _cursor;
	RunReader * _reader;
	RunWriter * _writer;
	Record * _repeatOut;
	Record * _crossLeft;
	Record * _crossRight;
	Record * _queued [2];
	Record * _outputHold;
	// One spilled source row sized by peek and consumed by the next emit.
	Record * _replayHold;
	int _queuedCount;
	int _queuedPos;
	bool _spilling;
	bool _emitting;
	bool _leftDone;
	bool _rightDone;
	bool _done;
	bool _failed;
	bool _dropped;
	bool _duplicated;
	bool _mutated;
	bool _skipGroup;
	bool _didSkip;
	bool _loadDropped;
	bool _preSkipped;
	bool _unmatchDropped;
	bool _unmatchDuped;
	bool _leftAdvance;
	bool _rightAdvance;
	bool _emitKeySet;
	int _leftReads;
	int _rightReads;
	bool _setSealed;
	bool _setEmitted;
	bool _setDisordered;
	bool _setBlindDrop;
	int _setPresence;
	int _setWidth;
	// Reducer seal state stays above. This cursor is the observer's own.
	SetCursor _setLeft;
	SetCursor _setRight;
	int _setCmp;
	uint64_t _emitKey1;
	uint64_t _emitKey2;
	int _leftColumns;
	int _rightColumns;
	int _spills;
	size_t _index;
	uint64_t _accounted;
	uint64_t _peak;
	uint64_t _groupBytes;
	uint64_t _dirBytes;
	uint64_t _writerBytes;
	uint64_t _readerBytes;
	uint64_t _outputNeed;
	uint64_t _maxRight;
	SideObs _obsLeft;
	SideObs _obsRight;
	bool _tempReady;
	bool _ownChildren;
	int _growAttempts;
	std::string _dir;
	char _filePath [512];
	WitnessRun _expected;
	static int _live;
}; // class MergeJoinIterator

#pragma once

#include <stdint.h>
#include <stdio.h>

#include "Record.h"
#include <sys/types.h>

// Only the worker sets this TLS marker; allocation probes check it before
// touching their single-threaded registries. No phase hooks run on the worker.
extern thread_local bool cs764_read_ahead_worker;

struct ReadAheadStats
{
    uint64_t starts, ends, maxAlive, requests, reads, rawBytes;
    uint64_t usedBlocks, usedBytes, waits, discarded, blockBytes, controlBytes;
    uint64_t offThreadReads;
    ReadAheadStats ();
};

#ifdef CS764_READ_AHEAD_TEST
#include <atomic>
extern std::atomic<int> cs764_ra_live_workers;
// Compiled out of production and benchmarks. Callbacks must not throw or
// allocate; a blocking callback must have a timeout and a stop callback.
struct ReadAheadTestHooks
{
    void * data;
    ssize_t (*read) (void *, int, void *, size_t, off_t);
    void (*stop) (void *);
    bool failStart;
    bool failAfterStart;
    uint64_t activeBytes; // main-thread-only progress observer
};
extern ReadAheadTestHooks * cs764_read_ahead_test_hooks;
#endif

struct ReadAheadContext;

// One sorted run on disk. The bytes are the program's reads and writes.
// They are not a count of physical disk transfers.

class RunWriter
{
public:
	RunWriter (char const * const path, bool const tsv,
			uint32_t const fixedSize, uint32_t const columns);
	~RunWriter ();
	void write (Record const & row);
	void finish ();
	// File size. The 8-byte row count is counted once.
	uint64_t bytesWritten () const { return _bytes; }
	// Every byte passed to fwrite, including the row-count rewrite in finish().
	uint64_t fwriteBytes () const { return _finished ? _fwrite : _bytes; }
	static uint64_t bufferBytes ();
private:
	FILE * _file;
	char * _buffer;
	uint64_t _bytes;
	uint64_t _fwrite;
	uint64_t _rows;
	bool _tsv;
	uint32_t _fixedSize;
	uint32_t _columns;
	bool _finished;
}; // class RunWriter

class RunReader
{
public:
	explicit RunReader (char const * const path);
	~RunReader ();
	// NULL after exactly the records the header promised.
	// A short file, a bad magic, or a partial record throws PlanError.
	Record * next ();
	// Returns none, buffer-small, short-file, or thread-start. Throws on real I/O.
    char const * enableReadAhead ();
    void stopReadAhead (ReadAheadStats & stats) noexcept;
    static size_t readAheadControlBytes ();
    static size_t readAheadBlockBytes ();
    // Rows still unread. Zero after the promised records are consumed.
    uint64_t remaining () const { return _left; }
	uint64_t bytesRead () const { return _bytes; }
	uint64_t rowCount () const { return _rows; }
	bool tsv () const { return _tsv; }
	uint32_t fixedSize () const { return _fixedSize; }
	uint32_t columns () const { return _columns; }
	static uint64_t bufferBytes ();
private:
    size_t readSome (void * data, size_t n);
    void readExact (void * data, size_t n);
    uint32_t readU32 ();
    uint64_t readU64 ();
    Record * nextBody ();
    union { FILE * _file; ReadAheadContext * _ahead; };
	char * _buffer;
	uint64_t _bytes;
	uint64_t _rows;
	uint64_t _left;
	bool _tsv;
    bool _async;
    bool _failed;
	uint32_t _fixedSize;
	uint32_t _columns;
}; // class RunReader

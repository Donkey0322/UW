#include <string.h>
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
#include <pthread.h>
#include <new>
#include <memory>
#include <cstddef>
#include <algorithm>

#include "RunStore.h"
#include <MemHierarchy.h>

#ifdef CS764_STORAGE_TIERS_TEST
bool (*cs764_tier_io_fail)(int)=NULL;
static bool tierIOFail(int site) { return cs764_tier_io_fail && cs764_tier_io_fail(site); }
#else
static bool tierIOFail(int) { return false; }
#endif

static char const RUN_MAGIC [8] = { 'C', 'S', '7', '6', '4', 'R', 'U', 'N' };
static uint32_t const RUN_VERSION = 1;

static void writeError ()
{
	throw PlanError ("cannot write run");
} // writeError

static void readError ()
{
	throw PlanError ("cannot read run");
} // readError

static void corrupt ()
{
	throw PlanError ("corrupt run");
} // corrupt

static void truncated ()
{
	throw PlanError ("truncated run");
} // truncated

static void putBytes (FILE * const file, void const * const data, size_t const n,
		uint64_t & bytes)
{
	if (n == 0)
		return;
	if (fwrite (data, 1, n, file) != n)
		writeError ();
	bytes += (uint64_t) n;
} // putBytes

static void putU32 (FILE * const file, uint32_t const value, uint64_t & bytes)
{
	unsigned char raw [4];
	raw [0] = (unsigned char) (value & 0xff);
	raw [1] = (unsigned char) ((value >> 8) & 0xff);
	raw [2] = (unsigned char) ((value >> 16) & 0xff);
	raw [3] = (unsigned char) ((value >> 24) & 0xff);
	putBytes (file, raw, 4, bytes);
} // putU32

static void putU64 (FILE * const file, uint64_t const value, uint64_t & bytes)
{
	unsigned char raw [8];
	for (int i = 0;  i < 8;  ++ i)
		raw [i] = (unsigned char) ((value >> (8 * i)) & 0xff);
	putBytes (file, raw, 8, bytes);
} // putU64

static uint64_t pageBytes ()
{
	if (HDD_PAGE_SIZE == 0)
		throw PlanError ("HDD_PAGE_SIZE is zero");
	return (uint64_t) HDD_PAGE_SIZE;
} // pageBytes

uint64_t RunWriter::bufferBytes ()
{
	return pageBytes ();
} // RunWriter::bufferBytes

uint64_t RunReader::bufferBytes ()
{
	return pageBytes ();
} // RunReader::bufferBytes

RunWriter::RunWriter (char const * const path, bool const tsv,
		uint32_t const fixedSize, uint32_t const columns)
	: _file (NULL), _buffer (NULL), _bytes (0), _fwrite (0), _rows (0),
	  _tsv (tsv), _fixedSize (fixedSize), _columns (columns), _finished (false)
{
	if (path == NULL  ||  path [0] == '\0')
		writeError ();
	_buffer = new char [HDD_PAGE_SIZE];
	_file = fopen (path, "w+b");
	if (_file == NULL)
	{
		delete [] _buffer;
		_buffer = NULL;
		writeError ();
	}
	if (setvbuf (_file, _buffer, _IOFBF, (size_t) HDD_PAGE_SIZE) != 0)
	{
		fclose (_file);
		_file = NULL;
		delete [] _buffer;
		_buffer = NULL;
		writeError ();
	}

	try
	{
		putBytes (_file, RUN_MAGIC, 8, _bytes);
		putU32 (_file, RUN_VERSION, _bytes);
		putU32 (_file, _tsv ? 1u : 0u, _bytes);
		putU32 (_file, _fixedSize, _bytes);
		putU32 (_file, _columns, _bytes);
		putU64 (_file, 0, _bytes);
	}
	catch (...)
	{
		fclose (_file);
		_file = NULL;
		delete [] _buffer;
		_buffer = NULL;
		throw;
	}
} // RunWriter::RunWriter

RunWriter::~RunWriter ()
{
	if (_file != NULL)
	{
		fclose (_file);
		_file = NULL;
	}
	delete [] _buffer;
	_buffer = NULL;
} // RunWriter::~RunWriter

void RunWriter::write (Record const & row)
{
    if(tierIOFail(1)) throw PlanError("injected tier write error");
	if (_file == NULL  ||  _finished)
		writeError ();
	if (row.isTsv () != _tsv)
		corrupt ();
	if ( ! _tsv)
	{
		if ((uint32_t) row.size () != _fixedSize)
			corrupt ();
		putBytes (_file, row.fixedBytes (), (size_t) _fixedSize, _bytes);
		++ _rows;
		return;
	}

	if ((uint32_t) row.columns () != _columns)
		corrupt ();
	std::vector<TsvField> const & fields = row.tsvFields ();
	for (size_t i = 0;  i < fields.size ();  ++ i)
	{
		if (fields [i].null)
		{
			unsigned char const tag = 0;
			putBytes (_file, & tag, 1, _bytes);
			continue;
		}
		unsigned char const tag = 1;
		putBytes (_file, & tag, 1, _bytes);
		if (fields [i].text.size () > 0xffffffffu)
			corrupt ();
		putU32 (_file, (uint32_t) fields [i].text.size (), _bytes);
		putBytes (_file, fields [i].text.data (), fields [i].text.size (), _bytes);
	}
	++ _rows;
} // RunWriter::write

void RunWriter::finish ()
{
    if(tierIOFail(2)) throw PlanError("injected tier flush error");
	if (_file == NULL  ||  _finished)
		writeError ();
	if (fflush (_file) != 0)
		writeError ();
	if (fseek (_file, 24, SEEK_SET) != 0)
		writeError ();
	_fwrite = _bytes;
	uint64_t ignored = 0;
	putU64 (_file, _rows, ignored);
	_fwrite += 8;
	if (fflush (_file) != 0)
		writeError ();
	bool const injectedClose=tierIOFail(3);
    int const closed=fclose(_file);
	if (closed != 0 || injectedClose)
	{
		_file = NULL;
		writeError ();
	}
	_file = NULL;
	_finished = true;
} // RunWriter::finish

RunReader::RunReader (char const * const path)
	: _file (NULL), _buffer (NULL), _bytes (0), _rows (0), _left (0),
	  _tsv (false), _async (false), _failed (false), _fixedSize (0), _columns (0)
{
	if (path == NULL  ||  path [0] == '\0')
		readError ();
	_buffer = new char [HDD_PAGE_SIZE];
	_file = fopen (path, "rb");
	if (_file == NULL)
	{
		delete [] _buffer;
		_buffer = NULL;
		readError ();
	}
	if (setvbuf (_file, _buffer, _IOFBF, (size_t) HDD_PAGE_SIZE) != 0)
	{
		fclose (_file);
		_file = NULL;
		delete [] _buffer;
		_buffer = NULL;
		readError ();
	}

	try
	{
		char magic [8];
		readExact (magic, 8);
		if (memcmp (magic, RUN_MAGIC, 8) != 0)
			corrupt ();
		uint32_t const version = readU32 ();
		if (version != RUN_VERSION)
			corrupt ();
		uint32_t const kind = readU32 ();
		if (kind != 0  &&  kind != 1)
			corrupt ();
		_tsv = kind == 1;
		_fixedSize = readU32 ();
		_columns = readU32 ();
		_rows = readU64 ();
		_left = _rows;
		if ( ! _tsv  &&  _fixedSize == 0)
			corrupt ();
		if (_columns == 0)
			corrupt ();
	}
	catch (...)
	{
		fclose (_file);
		_file = NULL;
		delete [] _buffer;
		_buffer = NULL;
		throw;
	}
} // RunReader::RunReader

thread_local bool cs764_read_ahead_worker = false;
#ifdef CS764_READ_AHEAD_TEST
ReadAheadTestHooks * cs764_read_ahead_test_hooks = NULL;
std::atomic<int> cs764_ra_live_workers (0);
#endif

ReadAheadStats::ReadAheadStats () { memset (this, 0, sizeof *this); }

// This object and both blocks live entirely inside the original new char[page].
// Only the consumer touches active/pos/size/terminal. All worker publication,
// request state and counters are protected by mutex (or read after join).
struct ReadAheadContext
{
    pthread_mutex_t mutex;
    pthread_cond_t cv;
    pthread_t thread, mainThread;
    int fd, error;
    bool started, stopped, stop, requested, ready;
    char * active;
    char * lookahead;
    size_t pos, size, readySize, capacity;
    off_t offset;
    bool terminal, prefetched;
    ReadAheadStats stats;
#ifdef CS764_READ_AHEAD_TEST
    ReadAheadTestHooks * hooks;
#endif

    ReadAheadContext (int descriptor, char * blocks, size_t block, off_t at)
        : fd (descriptor), error (0), started (false), stopped (false),
          stop (false), requested (false), ready (false), active (blocks),
          lookahead (blocks + block), pos (0), size (0), readySize (0),
          capacity (block), offset (at), terminal (false), prefetched (false)
#ifdef CS764_READ_AHEAD_TEST
          , hooks (cs764_read_ahead_test_hooks)
#endif
          , initialBytes (0)
    {
        mainThread = pthread_self ();
        if (pthread_mutex_init (&mutex, NULL) != 0)
            throw PlanError ("cannot initialize read-ahead mutex");
        if (pthread_cond_init (&cv, NULL) != 0)
        {
            pthread_mutex_destroy (&mutex);
            throw PlanError ("cannot initialize read-ahead condition");
        }
        stats.blockBytes = block;
        stats.controlBytes = RunReader::readAheadControlBytes ();
    }
    ~ReadAheadContext ()
    {
        shutdown ();
        pthread_cond_destroy (&cv);
        pthread_mutex_destroy (&mutex);
    }
    // Fill a raw block, handling EINTR and short reads. No C++ heap, records,
    // exceptions, allocation registries or sort callbacks on this path.
    size_t fill (char * target, off_t at, int & failure, bool background) noexcept
    {
        size_t got = 0;
        failure = 0;
        while (got < capacity)
        {
            ssize_t n;
#ifdef CS764_READ_AHEAD_TEST
            if (background && hooks && hooks->read)
                n = hooks->read (hooks->data, fd, target + got, capacity - got,
                                 at + (off_t) got);
            else
#endif
                n = pread (fd, target + got, capacity - got, at + (off_t) got);
            // Worker updates local counters while consumer reads none of them.
            // Snapshot is only taken after shutdown/join.
            if (background)
            {
                ++stats.reads;
                if (!pthread_equal (pthread_self (), mainThread))
                    ++stats.offThreadReads;
            }
            if (n < 0)
            {
                if (errno == EINTR) continue;
                failure = errno ? errno : EIO;
                break;
            }
            if (n == 0) break;
            got += (size_t) n;
            stats.rawBytes += (uint64_t) n;
        }
        return got;
    }
    static void * work (void * raw) noexcept
    {
        cs764_read_ahead_worker = true;
#ifdef CS764_READ_AHEAD_TEST
        ++cs764_ra_live_workers;
#endif
        ReadAheadContext & self = *static_cast<ReadAheadContext *> (raw);
        pthread_mutex_lock (&self.mutex);
        for (;;)
        {
            while (!self.stop && !self.requested)
                pthread_cond_wait (&self.cv, &self.mutex);
            if (self.stop) break;
            self.requested = false;
            char * target = self.lookahead;
            off_t at = self.offset;
            pthread_mutex_unlock (&self.mutex);
            int error = 0;
            size_t got = self.fill (target, at, error, true);
            pthread_mutex_lock (&self.mutex);
            self.readySize = got;
            self.error = error;
            self.ready = true;
            pthread_cond_broadcast (&self.cv);
        }
        ++self.stats.ends;
        pthread_mutex_unlock (&self.mutex);
#ifdef CS764_READ_AHEAD_TEST
        --cs764_ra_live_workers;
#endif
        cs764_read_ahead_worker = false;
        return NULL;
    }
    void request () // called with mutex held, or before worker exists
    {
        requested = true;
        ++stats.requests;
        pthread_cond_broadcast (&cv);
    }
    void shutdown () noexcept
    {
        if (stopped) return;
        pthread_mutex_lock (&mutex);
        stop = true;
        pthread_cond_broadcast (&cv);
        pthread_mutex_unlock (&mutex);
#ifdef CS764_READ_AHEAD_TEST
        if (hooks && hooks->stop) hooks->stop (hooks->data);
#endif
        if (started) pthread_join (thread, NULL);
        // Join precedes descriptor close, object destruction and page release.
        if (fd >= 0) { close (fd); fd = -1; }
        // rawBytes includes the initial main-thread fill. Discard only bytes
        // fetched by the worker that were never handed to the decoder.
        stats.discarded = stats.rawBytes - initialBytes - stats.usedBytes;
        stopped = true;
    }
    uint64_t initialBytes;

    size_t read (void * data, size_t n)
    {
        if (pos == size)
        {
            if (terminal) return 0;
            pthread_mutex_lock (&mutex);
            if (!ready) ++stats.waits;
            while (!ready && !stop) pthread_cond_wait (&cv, &mutex);
            if (error || !ready)
            {
                int saved = error;
                pthread_mutex_unlock (&mutex);
                char message[100];
                snprintf (message, sizeof message, "cannot read run: pread errno %d", saved);
                throw PlanError (message);
            }
            std::swap (active, lookahead);
            size = readySize;
            pos = 0;
            ready = false;
            prefetched = true;
            terminal = size < capacity;
            offset += (off_t) size;
            if (!terminal) request ();
            pthread_mutex_unlock (&mutex);
        }
        size_t got = std::min (n, size - pos);
        if (got)
        {
            memcpy (data, active + pos, got);
            if (prefetched)
            {
                if (pos == 0) ++stats.usedBlocks;
                stats.usedBytes += got;
            }
#ifdef CS764_READ_AHEAD_TEST
            if (!prefetched && hooks) hooks->activeBytes += got;
#endif
            pos += got;
        }
        return got;
    }
};

static_assert (alignof (ReadAheadContext) <= alignof (std::max_align_t),
    "reader page cannot satisfy read-ahead context alignment");

size_t RunReader::readAheadControlBytes ()
{
    // new char[] supplies ordinary object alignment. Round the data start up
    // to max_align_t too, leaving two aligned blocks of equal rounded size.
    size_t const a = alignof (std::max_align_t);
    return (sizeof (ReadAheadContext) + a - 1) / a * a;
}
size_t RunReader::readAheadBlockBytes ()
{
    size_t const control = readAheadControlBytes ();
    size_t const a = alignof (std::max_align_t);
    return HDD_PAGE_SIZE > control ? ((HDD_PAGE_SIZE - control) / (2*a))*a : 0;
}

char const * RunReader::enableReadAhead ()
{
    if (_failed) throw PlanError ("run reader failed");
    if (_async) return "none";
    if (!_file) return "short-file";
    size_t const block = readAheadBlockBytes ();
    if (block < 128) return "buffer-small";
    struct stat info;
    if (fstat (fileno (_file), &info) != 0) readError ();
    // Eligibility only. Actual EOF and trailing bytes are checked by reads.
    if (info.st_size < (off_t) _bytes ||
        (uint64_t) (info.st_size - (off_t) _bytes) < 2*block)
        return "short-file";
    int fd = dup (fileno (_file));
    if (fd < 0) readError ();
    // fclose detaches the stdio buffer before placement construction.
    int result = fclose (_file);
    _file = NULL;
    if (result != 0) { close (fd); readError (); }
    ReadAheadContext * context;
    try
    {
        context = new (static_cast<void *> (_buffer)) ReadAheadContext
            (fd, _buffer + readAheadControlBytes (), block, (off_t) _bytes);
    }
    catch (...) { close (fd); _failed = true; throw; }
    _ahead = context;
    _async = true; // owner established before any fill or worker start
    int startResult;
#ifdef CS764_READ_AHEAD_TEST
    if (context->hooks && context->hooks->failStart) startResult = EAGAIN;
    else
#endif
        startResult = pthread_create (&context->thread, NULL, ReadAheadContext::work, context);
    if (startResult != 0)
    {
        // No worker exists. Rebuild the original buffered stream using the
        // owned descriptor, at the logical decoder offset, without re-opening.
        context->fd = -1;
        context->~ReadAheadContext ();
        _async = false;
        _file = fdopen (fd, "rb");
        if (!_file) { close (fd); _failed = true; readError (); }
        if (setvbuf (_file, _buffer, _IOFBF, (size_t) HDD_PAGE_SIZE) != 0 ||
            fseeko (_file, (off_t) _bytes, SEEK_SET) != 0)
        { _failed = true; readError (); }
        return "thread-start";
    }
    context->started = true;
    context->stats.starts = context->stats.maxAlive = 1;
    // The worker waits for a request until the active block is ready. Do not
    // issue an initial pread if pthread_create will fall back to stdio.
    context->size = context->fill (context->active, context->offset, context->error, false);
    context->initialBytes = context->size;
    if (context->error)
    {
        _failed = true;
        context->shutdown ();
        readError ();
    }
    context->offset += (off_t) context->size;
    context->terminal = context->size < block;
    pthread_mutex_lock (&context->mutex);
    if (!context->terminal) context->request ();
    pthread_mutex_unlock (&context->mutex);
    return "none";
}

void RunReader::stopReadAhead (ReadAheadStats & stats) noexcept
{
    if (!_async) return;
    _ahead->shutdown ();
    stats = _ahead->stats;
}

size_t RunReader::readSome (void * data, size_t n)
{
    if (n == 0) return 0;
    size_t got;
    if (_async) got = _ahead->read (data, n);
    else
    {
        got = fread (data, 1, n, _file);
        _bytes += got;
        if (ferror (_file)) readError ();
        return got;
    }
    _bytes += got;
    return got;
}
void RunReader::readExact (void * data, size_t n)
{
    char * out = static_cast<char *> (data);
    size_t done = 0;
    while (done < n)
    {
        size_t got = readSome (out + done, n - done);
        if (!got) truncated ();
        done += got;
    }
}
uint32_t RunReader::readU32 ()
{
    unsigned char raw[4];
    readExact (raw, 4);
    return (uint32_t) raw[0] | ((uint32_t) raw[1] << 8) |
        ((uint32_t) raw[2] << 16) | ((uint32_t) raw[3] << 24);
}
uint64_t RunReader::readU64 ()
{
    unsigned char raw[8];
    readExact (raw, 8);
    uint64_t value = 0;
    for (int i = 0; i < 8; ++i) value |= (uint64_t) raw[i] << (8*i);
    return value;
}

RunReader::~RunReader ()
{
    if (_async)
    {
        ReadAheadStats ignored;
        stopReadAhead (ignored);
        _ahead->~ReadAheadContext ();
    }
    else if (_file != NULL)
        fclose (_file);
    delete [] _buffer;
}

Record * RunReader::next ()
{
    if (_failed)
        throw PlanError ("run reader failed");
    try { return nextBody (); }
    catch (...)
    {
        _failed = true;
        ReadAheadStats ignored;
        stopReadAhead (ignored);
        throw;
    }
}

Record * RunReader::nextBody ()
{
    if (!_async && _file == NULL)
        return NULL;
    if (_left == 0)
    {
        unsigned char extra;
        if (readSome (&extra, 1) != 0)
            corrupt ();
        if (_async)
        {
            ReadAheadStats ignored;
            stopReadAhead (ignored);
        }
        else
        {
            fclose (_file);
            _file = NULL;
        }
        return NULL;
    }
    if (!_tsv)
    {
        // Own the record before a throwing read, including background errors.
        std::unique_ptr<Record> row (new Record ((RowSize) _fixedSize));
        readExact (row->fixedData (), _fixedSize);
        --_left;
        return row.release ();
    }
    std::vector<TsvField> fields (_columns);
    for (uint32_t c = 0; c < _columns; ++c)
    {
        unsigned char tag;
        readExact (&tag, 1);
        if (tag == 0) { fields[c].null = true; continue; }
        if (tag != 1) corrupt ();
        uint32_t const length = readU32 ();
        if ((uint64_t) length > (uint64_t) MEMORY_SIZE) corrupt ();
        fields[c].null = false;
        // Match Scan's direct-length construction and Record's clone layout.
        // resize() grows an empty SSO string geometrically (28 -> capacity 47
        // on libc++), exceeding the run-generation maxRecord bound (31).
        // The destination is empty, so this owns just one payload allocation.
        std::string(length, '\0').swap(fields[c].text);
        if (length) readExact (&fields[c].text[0], length);
    }
    std::unique_ptr<Record> row (new Record (std::move (fields)));
    --_left;
    return row.release ();
}

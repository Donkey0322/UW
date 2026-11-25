// Included only by the test driver with CS764_READ_AHEAD_TEST.
#include <pthread.h>
#include <cstddef>
#include <fcntl.h>
#include <errno.h>
#include <time.h>
#include <memory>

struct ReadGate
{
    pthread_mutex_t mutex;
    pthread_cond_t cv;
    bool entered, released, stopped, timeout;
    int calls;
    char const * mode;
    ReadGate (char const * m) : entered(false), released(false), stopped(false),
        timeout(false), calls(0), mode(m)
    { pthread_mutex_init (&mutex, NULL); pthread_cond_init (&cv, NULL); }
    ~ReadGate () { pthread_cond_destroy (&cv); pthread_mutex_destroy (&mutex); }
    static timespec deadline ()
    { timespec t; clock_gettime (CLOCK_REALTIME, &t); t.tv_sec += 10; return t; }
    bool is (char const * m) const { return strcmp (mode, m) == 0; }
    static ssize_t read (void * data, int fd, void * out, size_t n, off_t at)
    {
        ReadGate & g = *static_cast<ReadGate *> (data);
        ++g.calls;
        if (g.calls == 1 && (g.is("barrier") || g.is("early")))
        {
            timespec limit = deadline ();
            pthread_mutex_lock (&g.mutex);
            g.entered = true;
            pthread_cond_broadcast (&g.cv);
            while (!g.released && !g.stopped)
                if (pthread_cond_timedwait (&g.cv, &g.mutex, &limit) == ETIMEDOUT)
                { g.timeout = true; break; }
            bool cancel = g.stopped || g.timeout;
            pthread_mutex_unlock (&g.mutex);
            if (cancel) { errno = ECANCELED; return -1; }
        }
        if (g.is("io-error") || (g.is("late-error") && g.calls >= 3))
        { errno = EIO; return -1; }
        if (g.is("eintr") && g.calls == 1) { errno = EINTR; return -1; }
        if (g.is("short") && n > 7) n = 7;
        return pread (fd, out, n, at);
    }
    static void stop (void * data)
    {
        ReadGate & g = *static_cast<ReadGate *> (data);
        pthread_mutex_lock (&g.mutex);
        g.stopped = true;
        pthread_cond_broadcast (&g.cv);
        pthread_mutex_unlock (&g.mutex);
    }
    void wait ()
    {
        timespec limit = deadline ();
        pthread_mutex_lock (&mutex);
        while (!entered)
            if (pthread_cond_timedwait (&cv, &mutex, &limit) == ETIMEDOUT)
            { pthread_mutex_unlock (&mutex); throw PlanError ("gate entry timeout"); }
        pthread_mutex_unlock (&mutex);
    }
    void release ()
    {
        pthread_mutex_lock (&mutex);
        released = true;
        pthread_cond_broadcast (&cv);
        pthread_mutex_unlock (&mutex);
    }
};

static int raDescriptors ()
{
    DIR * d = opendir ("/dev/fd");
    if (!d) throw PlanError ("cannot count descriptors");
    int n = 0;
    while (dirent * e = readdir (d)) if (e->d_name[0] != '.') ++n;
    closedir (d);
    return n;
}

static void raRequire (bool ok, char const * message)
{ if (!ok) throw PlanError (message); }

static void raRunProbe (char const * mode)
{
    struct OwnedPath
    {
        char path[80];
        OwnedPath ()
        {
            strcpy (path, "/tmp/cs764-ra-run-XXXXXX");
            int fd = mkstemp (path);
            if (fd < 0) throw PlanError ("probe mkstemp");
            close (fd);
        }
        ~OwnedPath () { remove (path); }
    } owned;
    bool tsv = strcmp (mode, "run-tsv") == 0 || strcmp (mode, "run-corrupt") == 0;
    size_t block = RunReader::readAheadBlockBytes ();
    {
        RunWriter writer (owned.path, tsv, tsv ? 0 : 8, tsv ? 2 : 1);
        for (unsigned i = 0; i < (tsv ? 20u : 8000u); ++i)
        {
            if (tsv)
            {
                std::vector<TsvField> fields (2);
                fields[0].null = false;
                fields[0].text.assign (block - 7, (char) ('a' + i % 26));
                fields[1].null = i % 2 != 0;
                if (!fields[1].null) fields[1].text.assign (3*block + 11, 'x');
                Record row (std::move (fields)); writer.write (row);
            }
            else
            {
                Record row ((RowSize) 8);
                char text[16]; snprintf (text, sizeof text, "%08u", i);
                memcpy (row.fixedData (), text, 8); writer.write (row);
            }
        }
        writer.finish ();
    }
    int fd = open (owned.path, O_RDWR);
    raRequire (fd >= 0, "probe mutation open");
    int changed = 0;
    if (strcmp (mode, "run-truncate") == 0)
        changed = ftruncate (fd, 32 + (off_t) (2*block) + 5);
    else if (strcmp (mode, "run-tail") == 0)
    {
        char extra = 'x';
        off_t end = lseek (fd, 0, SEEK_END);
        changed = pwrite (fd, &extra, 1, end) == 1 ? 0 : -1;
    }
    else if (strcmp (mode, "run-corrupt") == 0)
    {
        char invalidTag = 2;
        changed = pwrite (fd, &invalidTag, 1, 32 + (off_t) block - 2) == 1 ? 0 : -1;
    }
    close (fd);
    raRequire (changed == 0, "probe mutation");
    allocStart ();
    std::unique_ptr<RunReader> ownedReader (new RunReader (owned.path));
    unsigned long long readerAllocation = allocWorkingPeak ();
    if (allocTracked ()) raRequire (readerAllocation == sizeof (RunReader) + HDD_PAGE_SIZE,
        "reader allocation differs from charged size");
    printf ("READERCOST tracked=%d bytes=%llu expected=%llu\n", allocTracked (), readerAllocation,
        (unsigned long long) (sizeof (RunReader) + HDD_PAGE_SIZE));
    RunReader & reader = *ownedReader;
    raRequire (strcmp (reader.enableReadAhead (), "none") == 0, "run probe fallback");
    bool failed = false;
    unsigned count = 0;
    for (;;)
    {
        std::unique_ptr<Record> row;
        try { row.reset (reader.next ()); }
        catch (PlanError const &) { failed = true; break; }
        if (!row) break;
        if (tsv)
        {
            std::vector<TsvField> const & f = row->tsvFields ();
            raRequire (!f[0].null && f[0].text == std::string (block-7, (char) ('a'+count%26)), "TSV body oracle");
            raRequire (f[1].null == (count%2 != 0), "TSV NULL oracle");
            if (!f[1].null) raRequire (f[1].text == std::string (3*block+11, 'x'), "TSV long payload oracle");
        }
        else
        {
            char text[16]; snprintf (text, sizeof text, "%08u", count);
            raRequire (memcmp (row->fixedBytes (), text, 8) == 0, "run full-row oracle");
        }
        ++count;
    }
    raRequire (failed == (strcmp (mode, "run-tsv") != 0), "corruption not detected");
    if (failed)
    {
        bool again = false;
        try { std::unique_ptr<Record> bad (reader.next ()); }
        catch (PlanError const &) { again = true; }
        raRequire (again, "failed run became EOF");
    }
    else raRequire (count == 20 && !reader.next () && !reader.next (), "run repeated EOF");
    ReadAheadStats stats;
    reader.stopReadAhead (stats);
    raRequire (stats.starts == 1 && stats.ends == 1 && stats.offThreadReads > 0, "run worker evidence");
    printf ("RUNPROBE rows=%u failed=%d used_bytes=%llu\n", count, failed, (unsigned long long) stats.usedBytes);
}

static int readAheadProbe (char const * mode, char const * input)
{
    int const records = Record::liveCount (), iterators = SortIterator::liveCount ();
    int const temps = tempDirs (), descriptors = raDescriptors (), allocations = outstandingNew ();
    ReadGate gate (mode);
    ReadAheadTestHooks hooks = { &gate, ReadGate::read, ReadGate::stop,
        gate.is("start-fail"), gate.is("init-fail"), 0 };
    cs764_read_ahead_test_hooks = &hooks;
    bool failed = false;
    unsigned output = 0;
    try
    {
        if (strncmp (mode, "run-", 4) == 0)
            raRunProbe (mode);
        else
        {
        std::unique_ptr<SortPlan> plan (new SortPlan (new ScanPlan (8000, (RowSize) 8, input)));
        plan->setReadAheadEnabled (true);
        std::unique_ptr<Iterator> it;
        try { it.reset (plan->init ()); }
        catch (PlanError const &)
        {
            if (!gate.is("init-fail")) throw;
            failed = true;
        }
        if (it)
        {
            if (gate.is("barrier") || gate.is("early")) gate.wait ();
            if (gate.is("record-fail") && newFailAvailable ()) armNewFail (1);
            if (gate.is("record-fail") && !newFailAvailable ())
                printf ("NOT-RUN operator-new injection (ASan)\n");
            uint64_t initialActive = hooks.activeBytes;
            bool progress = false;
            for (;;)
            {
                std::unique_ptr<Record> row;
                try { row.reset (it->next ()); }
                catch (std::bad_alloc const &) { disarmNewFail (); failed = true; }
                catch (PlanError const &) { failed = true; }
                if (failed)
                {
                    // The failure remains terminal on repeated next().
                    bool again = false;
                    try { std::unique_ptr<Record> bad (it->next ()); }
                    catch (PlanError const &) { again = true; }
                    raRequire (again, "failure became success");
                    break;
                }
                if (!row) break;
                char expected[16]; snprintf (expected, sizeof expected, "%08u", output);
                raRequire (memcmp (row->fixedBytes (), expected, 8) == 0, "probe oracle");
                ++output;
                if (!progress && hooks.activeBytes > initialActive && (gate.is("barrier") || gate.is("early")))
                {
                    pthread_mutex_lock (&gate.mutex);
                    bool blocked = gate.entered && !gate.released && !gate.stopped && !gate.timeout;
                    pthread_mutex_unlock (&gate.mutex);
                    raRequire (blocked, "worker was not pending during output");
                    printf ("PROGRESS pending_read=1 correct_output=1 active_bytes=%llu output=%u\n",
                        (unsigned long long) (hooks.activeBytes - initialActive), output);
                    progress = true;
                    if (gate.is("early")) break;
                    gate.release ();
                }
            }
            if (gate.is("barrier") || gate.is("early")) raRequire (progress, "no active-block progress");
            if (!failed && !gate.is("early"))
            {
                raRequire (output == 8000, "probe row count");
                raRequire (it->next () == NULL && it->next () == NULL, "repeated EOF");
                raRequire (cs764_ra_live_workers.load () == 0, "worker alive after EOF");
            }
        }
        bool expectFail = gate.is("io-error") || gate.is("late-error") || gate.is("init-fail") ||
            (gate.is("record-fail") && newFailAvailable ());
        raRequire (failed == expectFail, "failure injection not reached");
        if (gate.is("late-error")) raRequire (output > 0, "error preceded output");
        // Repeated init / interleaving on the same and a differently configured
        // plan. Iterator settings are copied before the plan flag changes.
        if (gate.is("isolation"))
        {
            plan->setReadAheadEnabled (true);
            std::unique_ptr<Iterator> a (plan->init ());
            plan->setReadAheadEnabled (false);
            std::unique_ptr<Iterator> b (plan->init ());
            for (int i = 0; i < 8000; ++i)
            {
                std::unique_ptr<Record> x (a->next ()), y (b->next ());
                raRequire (x && y && x->compare (*y) == 0, "iterator isolation");
            }
            raRequire (!a->next () && !b->next (), "isolation EOF");
        }
        }
    }
    catch (PlanError const & e)
    {
        disarmNewFail ();
        cs764_read_ahead_test_hooks = NULL;
        return fail (e.message ());
    }
    cs764_read_ahead_test_hooks = NULL;
    raRequire (!gate.timeout, "barrier timed out");
    raRequire (Record::liveCount () == records && SortIterator::liveCount () == iterators,
        "probe record/iterator cleanup");
    raRequire (tempDirs () == temps && raDescriptors () == descriptors &&
        cs764_ra_live_workers.load () == 0, "probe path/fd/worker cleanup");
    raRequire (outstandingNew () == allocations, "probe C++ allocation cleanup");
    printf ("PROBE mode=%s output=%u failed=%d cleanup=1 worker_new_guard=%d "
        "reader_size=%zu control=%zu alignment=%zu block=%zu buffer=%lu\n",
        mode, output, failed ? 1 : 0, newFailAvailable (), sizeof (RunReader),
        RunReader::readAheadControlBytes (), alignof (std::max_align_t),
        RunReader::readAheadBlockBytes (), (unsigned long) HDD_PAGE_SIZE);
    return 0;
}

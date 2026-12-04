#pragma once

// Storage hierarchy
// Units:  sizes in bytes, latency in seconds, bandwidth in bytes per second.
// Page size is the transfer unit for a device. It is left as NONE here:
// pick a value for each device and justify it from its latency and bandwidth.

// ---- CPU cache --------------------------------------------------
#define CACHE_SIZE      1000000UL           // 1 MB

// ---- main memory ------------------------------------------------
#define MEMORY_SIZE     100000000UL         // 100 MB

// ---- SSD --------------------------------------------------------
#define SSD_SIZE        1000000000UL        // 1 GB
#define SSD_PAGE_SIZE   NONE                // bytes, to be chosen
#define SSD_LATENCY     0.0001              // 0.1 ms
#define SSD_BANDWIDTH   200000000.0         // 200 MB/s

// ---- HDD --------------------------------------------------------
#define HDD_SIZE        0UL                 // 0 means unlimited
// One transfer should be large enough that moving the page takes about as
// long as one seek. latency * bandwidth is 0.005 s * 100 MB/s = 500 KB.
// A smaller page waits on more seeks. A larger page transfers longer and
// occupies more of the sort's working memory, because each open run has one.
#define HDD_PAGE_SIZE   ((unsigned long) ((HDD_LATENCY * HDD_BANDWIDTH) + 0.5))
#define HDD_LATENCY     0.005               // 5 ms
#define HDD_BANDWIDTH   100000000.0         // 100 MB/s

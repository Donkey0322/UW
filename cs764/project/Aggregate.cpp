#include <new>
#include <string.h>

#include "Aggregate.h"
#include "PlanTypes.h"

void requireCountPlan (std::vector<int> const & keys, int const counted,
		int const columns)
{
	if (keys.empty ())
		throw PlanError ("COUNT requires a grouping key");
	if (columns < 0)
		throw PlanError ("COUNT requires a known column count");
	for (size_t i = 0;  i < keys.size ();  ++ i)
	{
		if (keys [i] < 0  ||  keys [i] >= columns)
			throw PlanError ("invalid sort key");
	}
	if (counted == ALL_ROWS)
		return;
	if (counted < 0  ||  counted >= columns)
		throw PlanError ("invalid count column");
} // requireCountPlan

std::vector<int> countOutputKeys (size_t const groups)
{
	std::vector<int> keys (groups);
	for (size_t i = 0;  i < groups;  ++ i)
		keys [i] = (int) i;
	return keys;
} // countOutputKeys

namespace
{

struct AggHash
{
	uint64_t first;
	uint64_t second;
	AggHash ()
		: first (14695981039346656037ull), second (0x6c62272e07bb0142ull) {}
	void byte (unsigned char const value)
	{
		first ^= (uint64_t) value;
		first *= 1099511628211ull;
		second ^= (uint64_t) value;
		second *= 0xC6A4A7935BD1E995ull;
	}
	void bytes (void const * const data, size_t const size)
	{
		unsigned char const * const raw = (unsigned char const *) data;
		for (size_t i = 0;  i < size;  ++ i)
			byte (raw [i]);
	}
	void u32 (uint32_t const value)
	{
		for (int shift = 0;  shift < 32;  shift += 8)
			byte ((unsigned char) ((value >> shift) & 0xff));
	}
	void field (bool const isNull, char const * const data, size_t const size)
	{
		if (isNull)
		{
			byte ('N');
			return;
		}
		byte ('S');
		u32 ((uint32_t) size);
		if (size > 0)
			bytes (data, size);
	}
}; // struct AggHash

struct FieldView
{
	bool isNull;
	char const * data;
	size_t size;
}; // struct FieldView

FieldView viewColumn (Record const & row, int const column)
{
	FieldView view;
	view.isNull = false;
	view.data = NULL;
	view.size = 0;
	if ( ! row.isTsv ())
	{
		if (column != 0)
			throw PlanError ("invalid sort key");
		view.data = (char const *) row.fixedBytes ();
		view.size = (size_t) row.size ();
		return view;
	}
	if (column < 0  ||  (size_t) column >= row.tsvFields ().size ())
		throw PlanError ("invalid sort key");
	TsvField const & field = row.tsvFields () [(size_t) column];
	view.isNull = field.null;
	if ( ! field.null)
	{
		view.data = field.text.data ();
		view.size = field.text.size ();
	}
	return view;
} // viewColumn

void feedKeys (AggHash & hash, Record const & row, std::vector<int> const & keys)
{
	for (size_t i = 0;  i < keys.size ();  ++ i)
	{
		FieldView const view = viewColumn (row, keys [i]);
		hash.field (view.isNull, view.data, view.size);
	}
} // feedKeys

size_t decimalText (uint64_t value, char * const buf)
{
	if (value == 0)
	{
		buf [0] = '0';
		return 1;
	}
	char tmp [20];
	size_t n = 0;
	while (value > 0)
	{
		tmp [n ++] = (char) ('0' + (value % 10));
		value /= 10;
	}
	for (size_t i = 0;  i < n;  ++ i)
		buf [i] = tmp [n - 1 - i];
	return n;
} // decimalText

AggHash prefixOf (Record const & row, std::vector<int> const & keys)
{
	AggHash hash;
	hash.byte ('T');
	hash.u32 ((uint32_t) (keys.size () + 1));
	feedKeys (hash, row, keys);
	return hash;
} // prefixOf

void sealGroup (CountObserve & obs, WitnessRun & aggregate)
{
	if ( ! obs.open)
		return;
	AggHash hash;
	hash.first = obs.prefix1;
	hash.second = obs.prefix2;
	char digits [20];
	size_t const n = decimalText (obs.count, digits);
	hash.field (false, digits, n);
	witnessAccumulate (aggregate.sum1, aggregate.sum2, hash.first, hash.second);
	++ aggregate.count;
	obs.open = false;
} // sealGroup

std::vector<TsvField> copyKeys (Record const & row, std::vector<int> const & keys)
{
	std::vector<TsvField> fields (keys.size ());
	for (size_t i = 0;  i < keys.size ();  ++ i)
	{
		FieldView const view = viewColumn (row, keys [i]);
		fields [i].null = view.isNull;
		// Constructing the exact length matches Scan. assign() onto a short
		// string grows geometrically and can allocate a second buffer.
		if ( ! view.isNull  &&  view.size > 0)
			fields [i].text = std::string (view.data, view.size);
	}
	return fields;
} // copyKeys

} // namespace

void countObserveRow (CountObserve & obs, Record const & row,
		std::vector<int> const & keys, int const counted, WitnessRun & sorted,
		WitnessRun & aggregate)
{
	Record::failArmedAlloc (Record::AllocFailSummary);
	witnessMixRow (row, sorted.sum1, sorted.sum2);
	++ sorted.count;

	AggHash const projection = prefixOf (row, keys);
	// The projection hash used as the group id is the key-only FNV, not the
	// output-row prefix. Two different keys that collide are sealed as one
	// group and a later witness check fails closed.
	AggHash ident;
	feedKeys (ident, row, keys);
	bool const boundary = ! obs.open
			||  ident.first != obs.proj1
			||  ident.second != obs.proj2;
	if (boundary)
	{
		sealGroup (obs, aggregate);
		obs.prefix1 = projection.first;
		obs.prefix2 = projection.second;
		obs.proj1 = ident.first;
		obs.proj2 = ident.second;
		obs.count = 0;
		obs.open = true;
	}
	if (countRowContributes (row, counted, CountFaultNone))
		bumpCount (obs.count);
} // countObserveRow

void countObserveFinish (CountObserve & obs, WitnessRun & sorted, WitnessRun & aggregate)
{
	if (sorted.failed  ||  aggregate.failed)
		return;
	sealGroup (obs, aggregate);
	sorted.complete = true;
	aggregate.complete = true;
} // countObserveFinish

int countClassify (Record const & projected, Record const & raw,
		std::vector<int> const & keys, CountFault const fault)
{
	size_t const limit = (fault == CountFaultMergeFirst) ? 1 : keys.size ();
	int result = 0;
	for (size_t i = 0;  i < limit;  ++ i)
	{
		int const cmp = projected.compareColumn ((int) i, raw, keys [i]);
		if (cmp != 0)
			return cmp;
		result = cmp;
	}
	return result;
} // countClassify

bool countRowContributes (Record const & row, int const counted, CountFault const fault)
{
	if (counted == ALL_ROWS)
		return true;
	if (fault == CountFaultCountNulls)
		return true;
	if ( ! row.isTsv ())
		return true;
	if (counted < 0  ||  (size_t) counted >= row.tsvFields ().size ())
		throw PlanError ("invalid count column");
	return ! row.tsvFields () [(size_t) counted].null;
} // countRowContributes

void bumpCount (uint64_t & count)
{
	if (count == ~(uint64_t) 0)
		throw PlanError ("count overflow");
	++ count;
} // bumpCount

Record * countProject (Record const & row, std::vector<int> const & keys)
{
	Record::failArmedAlloc (Record::AllocFailClone);
	std::vector<TsvField> fields = copyKeys (row, keys);
	return new Record (std::move (fields));
} // countProject

Record * countMakeOutput (Record const & projected, uint64_t const count)
{
	Record::failArmedAlloc (Record::AllocFailClone);
	// The final width is the grouping columns plus the count. Reserving that
	// many up front avoids a push_back that keeps the old and new buffers
	// alive together. The count text is built in the last slot.
	size_t const keys = projected.isTsv () ? projected.tsvFields ().size () : 1;
	std::vector<TsvField> fields (keys + 1);
	for (size_t i = 0;  i < keys;  ++ i)
	{
		FieldView const view = viewColumn (projected, (int) i);
		fields [i].null = view.isNull;
		if ( ! view.isNull  &&  view.size > 0)
			fields [i].text = std::string (view.data, view.size);
	}
	char digits [20];
	size_t const n = decimalText (count, digits);
	fields [keys].null = false;
	fields [keys].text = std::string (digits, n);
	return new Record (std::move (fields));
} // countMakeOutput

uint64_t countShown (uint64_t const count, CountFault const fault, int const index)
{
	if (fault != CountFaultRetarget)
		return count;
	if (index == 0)
	{
		if (count == ~(uint64_t) 0)
			throw PlanError ("count overflow");
		return count + 1;
	}
	if (index == 1)
	{
		if (count == 0)
			throw PlanError ("count overflow");
		return count - 1;
	}
	return count;
} // countShown

bool countSkip (uint64_t const count, CountFault const fault, bool const atEnd)
{
	if (fault == CountFaultOmitZero  &&  count == 0)
		return true;
	if (fault == CountFaultOmitLast  &&  atEnd)
		return true;
	return false;
} // countSkip

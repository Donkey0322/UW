#include "Iterator.h"

class WitnessPlan : public Plan
{
	friend class WitnessIterator;
public:
	WitnessPlan (Plan * const input);
	~WitnessPlan ();
	Iterator * init () const;
private:
	Plan * const _input;
}; // class WitnessPlan

class WitnessIterator : public Iterator
{
public:
	WitnessIterator (WitnessPlan const * const plan);
	~WitnessIterator ();
	Record * next ();
private:
	WitnessPlan const * const _plan;
	Iterator * const _input;
}; // class WitnessIterator

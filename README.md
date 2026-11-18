## Requirements
0. Verifying the sort operation – comparing input & output
1. Internal and external merge sort
2. Graceful degradation (into & beyond a single merge step)
3. Optimal comparison count: log 2 (N!) for N keys
4. [optional] Asynchronous read-ahead, forecasting
5. [optional] Cache-size runs in memory
6. [optional] Fast string comparisons (offset-value coding)
7. In-sort and in-stream duplicate removal, + verification
8. Merge join, intersection, difference, + verification

## MemHierarchy
Only main memory and HDD are required. Leveraging other tiers is a bonus. 

## Test Sets
I will release the test set in the middle of the semester. To help your code align with the tests, I want you to keep the same naming convention as the current set. Basically, all the plans that will be used are 
- Scan
- Sort
- Filter
- InStream
- Witness
- MergeJoin

Feel free to create other subplans below each plan, but don't change the main plan it's implementing. For example, in-sort duplicate removal should be implemented in the sort iterator. 

The exact arguments passed to each plan are your choice. My test cases released later may not align with the exact implementation you did, but it should be an easy fix for you to adapt them to your code. You only need to follow the fixed naming for the plans for now. I strongly recommend that you write a README in your implementation and provide examples of how to run different plans with your implementation. 

## List of queries we want to execute with your implementation
1. “from students s, enrollment e
where s.id = e.id” -- merge join
2. “from students s, enrollment e
where s.year = ‘junior’ and e.grade = ‘D’ and s.id = e.id”
3. “from students s left join enrollment e on s.id = e.id”
4. “from students s, enrollment e, courses c
where c.no = e.no and s.id = e.id” -- two merge joins
5. “count (A) group by B” – beware of “A is null”
6. “count (distinct A) group by B” – two operators
7. “count (distinct A), count (distinct B) group by C” – extra!
8. “select * from students s where not exist (
select * from courses c where c.name like “*database*”
and not exist (
select * from enrollment e
where e.no = c.no and e.id = s.id))” – extra, extra!!

## What's in this directory
A naive in-memory bubble sort is implemented. I use the Write plan to write the final results to a file just for demo. Filter is left as the original starter code and is not compiled; it still returns `bool` from `next ()` and needs to be updated to return `Record *` before it can be used. Also, it only contains a fixed-size, one-column record. You should handle composite keys in your implementation. The way to write them is your choice. I also implemented a separate Record class to represent a record, so some of the skeleton code I provided uses it, but feel free to change that if you want.


# Model Comparison

### Q1. What did the one-shot code generation cost for each model?

* Pro: $0.02
* Flash: $0.0043
* Lite: $0.00061

### Q2. Which model did you choose?  (pro, flash, or lite)?

Gemini 2.5 Pro version

### Q3. What was one thing that was better about version you chose, compared to the other two?

#### A:
One thing that was better about it was how it handled concurrency and coordination. The Lite version performed word updates inside the lock using a for loop, which made the critical section long and slowed down multiple threads. Both Flash and Pro avoided that, but they used different ways to manage the work queue. Flash used task tracking with task_done and join, while Pro simply waited for each thread to finish. Since this project only needs to process a fixed set of files, the Pro approach is simpler and more efficient for this case.
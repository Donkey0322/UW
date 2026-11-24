# Where this directory came from

This note is part of the engine repository. It is not a file from the official test package. `SHA256SUMS` and `.gitattributes` are integration files as well. Every other file in this directory is an unmodified copy of the released public tests.

The copy was taken from the `public_tests_released` package. Build output, `out/`, executables, object files, dependency files, debug symbols, `.DS_Store`, and caches were not copied. `SHA256SUMS` records the SHA-256 of each official file. A byte change in an official file fails that check.

`tools/run_public_tests.py` reads this directory, copies it under `build/public-tests/`, and runs that copy. It does not open the original download, and it does not need a previous `build/` directory. The official `Makefile`, tests, adapter, data, and expected results are left as released.

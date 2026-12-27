# Inspecting register allocation

Set `LILYCC_DUMP_RA` to an exact function name or `*` for all functions.
The compiler writes the trace to stderr and keeps assembly on stdout.

```sh
LILYCC_DUMP_RA=hidden_return build/src/main/lilycc src/test/emulator/common/abi-clobber.c > /tmp/hidden.S 2> /tmp/hidden.ra
grep -E 'hidden return|clobber|conflict|^spill ' /tmp/hidden.ra
```

Each allocation attempt starts with a fresh instruction numbering. A spill
can change the instructions and the graph on the next attempt.

1. Find the variable of interest, such as the hidden return pointer. Follow
   its name through the numbered instructions. `pred` and `succ` list
   instruction numbers. `use` and `def` contain virtual variables only.
   Fixed register operands appear directly in the printed instructions.
2. Check `in` and `out` at each clobber and call. These are the solver's
   actual sets. It includes definitions in `out` even if they have no later use.
3. Look up both endpoints in the first interference graph. Each row lists
   outgoing links as stored. A row such as `$t2 -> %.var2` does not imply
   that the reverse link exists.
4. Read the `restore` lines in order. Each shows the registers assigned to
   the node's outgoing neighbors when it is reinserted, then its chosen
   register. Fixed registers are also reinserted.
5. Compare the second graph with the first. `(!conflict)` marks an edge
   whose endpoints have the same register. Missing edges cannot trigger
   this check. Register choices and set iteration order can vary between runs.

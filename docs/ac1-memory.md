# Waiting for the memory: the prefetch rules (2026-12-26)

About half of the game's own code time on the console is waiting at loads. `app/src/cpu/hot/prefetch_ahead.txt` says at which loads to ask
for which lines ahead (`tools/prefetch_ahead.py` writes them into the generated code; a rule never changes a result). Found by
`tools/prefetch_tune.py`: the game's recorded accesses in the town, replayed through a model of the console's caches with and without
each rule.

- **Objects lie at 0x40000000 to 0x4FFFFFFF here** (the virtual heap), not at A0000000 and above as in the games before: rules through a
  pointer never fetched. The rule file's first line (`objects 40000000 50000000`) names the range; the rules that look through a pointer
  ask only for what lies in it.
- **The model** that fits the console's own profile best (correlation 0.91, the waits 1.09 times the measured): `--memory 300 --ways 4 --window 8`.
- **Functions that run as host code** (natives, hooks) are left out of the search: a rule in one would never run.
- Result: 66 rules. On a recording the search never saw: 11.1 % of the modelled cycles gone (the 32 rules before: 6.9 %), at 14 % more lines from
  the memory (before: 9 %). 14 found rules that saved under 0.03 % each were left out. The console decides.

The search: `prefetch_tune.py TRACE_2@0-40 TRACE_6@0-40 TRACE_5@0-60 --screen TRACE_2@0-20 --earlier 60 --top 80 --rounds 2 --least 0.0004 --start RULES`,
35 minutes at five threads. The recordings hold the game's memory addresses and stay outside git.

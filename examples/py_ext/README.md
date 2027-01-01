# Scripts for `[py_ext]`

| Script | Shows |
|-|-|
| `simple.py` | the parts of a script |
| `scale.py` | two inlets, `self.inlet` |
| `counter.py` | state in `[preset]` and `[pattr]` |
| `live_edit.py` | `@autowatch 1` |
| `arpeggiator.py` | notes held in a dict |
| `euclidean.py` | a rhythm from a `[metro]` |
| `step_sequencer.py` | notes sent on time with the module `clocking` |
| `life.py` | Game of Life as a melody, with the module `music` |

Ported from pktpy. The patch `patchers/tests/test_py_ext/test_py_ext.maxpat` runs them.

pktpy has scripts of the same names. With both packages installed, Max can find the wrong one.

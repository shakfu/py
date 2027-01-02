# The `api` module

`import api` works in Python code that runs in `[py]` or `[py_ext]`. It wraps the Max C API. Only `py` and its modules should use it: other externals that share `py`'s Python have no object for it to act on. This guide goes by task. [`api.pyi`](../source/projects/py/api.pyi) lists every class and method with its docstring.

- [Two rules](#two-rules)
- [Send output](#send-output)
- [Send to other objects](#send-to-other-objects)
- [Timing](#timing)
- [Samples: buffer~](#samples-buffer)
- [Jitter matrices](#jitter-matrices)
- [Dictionaries, coll and table](#dictionaries-coll-and-table)
- [Patcher scripting](#patcher-scripting)
- [Databases](#databases)
- [Files](#files)
- [Console](#console)
- [Other classes](#other-classes)

Code is for the `py` object that runs it: `api.out` sends from that object, and `api.get_patcher` returns its patcher.

## Two rules

**Use `api` on the main thread.** `Clock` and `TimeObject` callbacks run there, and so does a `[py_ext]` script. `[py]` runs a message on the thread it comes from: with Overdrive on, put `[deferlow]` between `[metro]` and `[py]`. In a Python thread, functions that need the calling `py` object raise `RuntimeError`. To return a result from a thread, let a `Clock` on the main thread look for it:

```python
import api, queue, threading

results = queue.Queue()

def work():
    results.put(sum(range(10_000_000)) % 1000)     # no api here

def check():
    if results.empty():
        clock.delay(20)
    else:
        api.out(results.get())

clock = api.Clock(check)
threading.Thread(target=work).start()
clock.delay(20)
```

**Get an object when you need it.** A user can delete it at any time. Then its wrapper raises an error.

| Class | After the object is deleted | After an undo |
|-|-|-|
| `MaxObject`, `Coll`, `Table`, `Array`, `Box`, `Patcher`, `Patchline` | `exists()` is `False`, other methods raise `RuntimeError` | get it again |
| `Buffer`, `Matrix` | raises `ValueError` | works: it is looked up by name |

## Send output

```python
import api

api.out(60)                 # int, float, str, list or dict, from the left outlet
api.bang()

outlet = api.get_outlet()   # the left outlet of [py]
outlet.list([60, 100])
outlet.anything("note", 60, 100)
```

`api.out` takes one value, and sends nothing for other types, such as a tuple. A list that starts with a word goes out as `list word ...`. Use `outlet.anything` to send a message of that name.

A `[py_ext]` script uses `self._outlets`. See "Writing a Max Object in Python" in the [README](../source/projects/py/README.md#writing-a-max-object-in-python).

## Send to other objects

Give the object a scripting name in its inspector. `api.send` finds it in the patcher and its subpatchers:

```python
import api

api.send("my_slider", 64)
api.send("my_slider", "set", 127)
api.send("my_button", "bang")
```

Each call scans the patcher. To send often, connect a patch cord instead.

## Timing

| To | Use |
|-|-|
| send a message at an exact time | `api.schedule` |
| play steps with exact output times | `clocking.Metro`; with `transport=api.ITM()` it follows the transport |
| call a function after some ms | `api.Clock` |
| call a function after a musical duration | `api.TimeObject` |

Turn on Options > Overdrive for exact times. `Clock` and `TimeObject` callbacks run on the main thread, so they can be late when Max is busy. Use them to change a pattern or a parameter, not to play notes. If the patch sets the time, `[delay 4n]` or `[metro 4n]` into `[py]` needs no Python timer.

Keep a reference to a `Clock` or `TimeObject`: an unreferenced one is freed and does not call. Timers and scheduled messages stop when their `py` object is deleted.

### Send at an exact time

```python
import api

outlet = api.get_outlet()
now = api.clock_getftime()
for i, pitch in enumerate([60, 63, 67]):
    api.schedule(now + i * 250, outlet, "list", pitch, 100)

api.unschedule(outlet)      # drop what is not sent yet
```

Max sends the messages without running Python, so a busy script does not delay them.

### Play steps

```python
import api, clocking

outlet = api.get_outlet()

def step(n, time):          # runs up to 100 ms early
    metro.send(time, outlet, "list", 60 + n % 12, 100)

metro = clocking.Metro(step, bpm=120, division="16n")
metro.start()
metro.stop()
```

### Call a function after some ms

```python
import api

clock = api.Clock(lambda: api.out("done"))
clock.delay(500)            # a new delay replaces a running one
clock.unset()
```

### Call a function in transport time

```python
import api

t = api.TimeObject(lambda: api.bang())
t.delay("2n")               # follows the tempo, and waits while the transport is stopped
t.delay("500 ms")           # needs no transport; so does a plain number
t.stop()

t.quantize = "1n"           # calls land on a bar line, in 4/4
t.delay("4n")
```

| Value | Example | Follows the transport |
|-|-|-|
| note, dotted, triplet | `"4n"`, `"8nd"`, `"16nt"` | yes |
| bars.beats.units | `"1.2.0"` is one bar and two beats | yes |
| ticks, 480 per quarter note | `"240 ticks"` | yes |
| ms | `500`, `"500 ms"` | no |
| other fixed units | `"2 hz"`, `"22050 samples"`, `"00:00:01.5"` | no |

Another value raises `ValueError`. `TimeObject(callback, transport="name")` follows a named transport. To repeat, call `t.delay()` in the callback; for exact output times use `clocking.Metro`.

### Read and control the transport

```python
import api

itm = api.ITM()             # ITM("name") for a named transport
api.post(f"{itm.tempo} bpm, running: {itm.is_running}, ticks: {itm.ticks}")
itm.resume()
itm.pause()

itm.ticks_to_ms(480)                # a quarter note at the current tempo
api.TimeObject(value="8nd").ms      # the same for any time value
```

## Samples: buffer~

```python
import api
import numpy as np

buf = api.get_buffer("my_buffer")       # ValueError if there is none
a = np.array(buf)                       # a copy: float32, (frames,) or (frames, channels)
a *= 0.5
buf.set_samples(a.ravel())              # float32, interleaved; resizes the buffer~
```

`buf.framecount`, `buf.channelcount` and `buf.samplerate` describe it. `api.create_empty_buffer("name", 1000)` makes a `buffer~` of 1000 ms, and `api.create_buffer("name", "file.wav")` loads a file.

`np.asarray(buf)` and `memoryview(buf)` are views: they edit the `buffer~` in place. Use them only briefly:

```python
import api

buf = api.get_buffer("my_buffer")
with memoryview(buf) as v:              # 1 channel
    v[0] = 0.0
```

Do not use a view after its `buffer~` or `py` object is deleted: it can crash Max. The console shows an error if a view was in use then.

## Jitter matrices

```python
import api
import numpy as np

m = api.Matrix("my_matrix")             # the name of a jit.matrix; ValueError if there is none
api.post(f"{m.type}, {m.width} x {m.height}, {m.planecount} planes")

a = np.array(m)                         # a copy
np.asarray(m)[:] = a[::-1]              # write in place
m.bang()                                # output the matrix
```

The first axis is x: the shape is `(width, height)`, or `(width, height, planes)` with more than 1 plane. NumPy image code expects `(height, width, planes)`, so swap the axes with `a.swapaxes(0, 1)`.

`type` is `char` (0 to 255), `long`, `float32` or `float64`. Do not keep the result of `np.asarray(m)`: it can crash Max after the `jit.matrix` is deleted.

## Dictionaries, coll and table

```python
import api

d = api.Dictionary("my_dict")           # the [dict] of this name, or a new one
d["tempo"] = 120
d["notes"] = [60, 63, 67]
d.getkeys()

d.get_long("tempo")                     # also get_float, get_sym
d.get_list("notes")
"tempo" in d
```

Read with the `get_` methods. `d[key]` works only for keys that this `Dictionary` object set itself. For a key that came from Max it raises `KeyError`. `d[key]` of a list returns an `Atom`.

```python
import api

table = api.Table("my_table")           # the [table] of this name, or a new one
table.populate([i * 2 for i in range(table.size)])
values = table.to_list()

coll = api.Coll("my_coll")
coll.set(1, 60, 100)                    # store `60 100` at 1
coll.get(1)                             # [coll] sends it from its outlet
```

Most methods of `Coll` and `Table` send a message to the object. Its answer comes from its outlets in the patch, not as a return value. `Table.to_list` is an exception.

## Patcher scripting

```python
import api

p = api.get_patcher()
p.newdefault("my_metro", 50, 50, "metro", 500)      # scripting name, x, y, object, arguments
p.newdefault("my_light", 50, 100, "button")
p.connect("my_metro", 0, "my_light", 0)
p.send("my_metro", 1)
p.delete("my_light")
```

`add_textbox` creates an object and returns its `Box`:

```python
import api

p = api.get_patcher()
box = p.add_textbox("metro 400", 100, 150)
box.set_varname("second_metro")
box.set_position(200, 150)
api.post(f"{box.classname} at {box.rect}")
```

`p.get_object_in_named_box("name")` returns the `MaxObject` of a scripting name. `call` sends it a message, and `get_attr_value` and `set_attr_value` use its attributes that hold one number or symbol:

```python
import api

p = api.get_patcher()
metro = p.get_object_in_named_box("my_metro")
metro.call("int", 1)
metro.get_attr_value("active")
```

## Databases

`Database` opens an SQLite file. If Max does not need to share it, use Python's `sqlite3`.

```python
import api

db = api.Database("my_db", "/tmp/my_db.sqlite3")
db.open()
db.query_direct("CREATE TABLE IF NOT EXISTS notes (pitch INTEGER)")
db.query_direct("INSERT INTO notes VALUES (60)")
result = db.query_direct("SELECT pitch FROM notes")
while (record := result.nextrecord()) is not None:
    api.post(record[0])                 # fields are str, or None
db.close()
```

## Files

`api.Path` finds a file in Max's search path. Use the result with Python's own file functions:

```python
import api

path = api.Path("jongly.aif").absolute      # a pathlib.Path
api.post(str(path))
```

`api.resources_dir()` is the `Resources` folder of the external, and `api.support_dir()` the `support` folder of the package.

## Console

`api.post` and `api.error` take one string. Use them in scripts, not `print`: only `[py_repl]` shows its output.

## Other classes

Most scripts do not need these. Their docstrings are in `api.pyi`.

| For | Names |
|-|-|
| state in `[preset]` and `[pattr]` | `preset_store`, `value_changed`; see the [README](../source/projects/py/README.md#presets) |
| Max's own data types | `Atom`, `AtomArray`, `Atombuf`, `Binbuf`, `Hashtab`, `List`, `Symbol`, `Array` |
| any Max object by class | `Object`, `MaxObject` |
| the version of `py.mxo` | `api.__version__` |
| the Max application, such as `api.get_max().clearmaxwindow()` | `Max` |
| threads and processes | `SysThread` and its locks, `SysProcess`; Python's `threading` and `subprocess` do the same |

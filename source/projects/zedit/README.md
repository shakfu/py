# zedit: a web-based code-editor embedded in an max external

This subproject provides an example of a python3 external whith the following features:

- Embeds a python interpreter via the mamba single header python3 c library
- Embeds [spore](https://github.com/shakfu/spore), a C webserver limited to the local machine
- Provides a web-based code-editor based on [codemirror]()
- Provides a web-based interactive terminal based on [jquery-terminal](https://terminal.jcubic.pl/#download)



This ui in this project is very powerfull using typescript/javascript-based web technologies. This is probably overkill for a python3 external, but illustratrive nonetheless of the potential achieved by embedding an small webserver in an external.

For simpler examples of user interfaces which interact with python3 externals see the `patchers/bpatchers_ui` and the `patchers/bpatcher_py` folders.

## Usage

You have to setup the project before being able to use it:

```bash
cd py-js/source/projects/zedit/web
make
```

then return to the root of the project

```bash
cd py-js
make dev
```

It is possible to build the external and embed everything into a bundle by building the project in Release mode.

This will build and deploy the javascript / typescript code to the `zedit/web/public` folder. There is folder called `zedit/webroot` which is a symlink to the above public folder.

Note that the `n4m` folder contains an alternative impplementation which can be ignored for the time being as it is a work-in-pgress

## Current Status

The current implementation uses [codemirror](https://codemirror.net), [xtermjs](https://github.com/xtermjs/xterm.js) and the [spore](https://github.com/shakfu/spore) embedded webserver library to interact with the user and the max external.

Current features are:

- Embedded webserver running in a separate thread
- Python3 web-editor with dark theme, syntax highlighting, auto-complete, and search, ..
- Basic web terminal
- Commands
  - Help: open a list of keboard commands
  - Open: open a file from the client side
  - Save: dump contents to external
  - Run: dump and run contents

See `zedit.maxhelp` for a demo of the external launching the embedded webserver and running the code-mirror web-editor.

There is also a node-for-max variation on (1) using expressjs as the webserver.

## Opening the editor

| Message | Does |
|---|---|
| `start` | Start the webserver on a free port, with a new token |
| `open` | Open the editor in the default browser, starting the webserver if needed |
| `url` | Post the editor's address, with a new login code, to the Max console |
| `cancel` | Stop the webserver, interrupting code that still runs |

| Attribute | Does |
|---|---|
| `@timeout <ms>` | Stop code that runs longer, from a message or the editor. 0, the default, is no limit |

The address works once, within 2 minutes. Send `open` again for another tab.

Each `[zedit]` has its own port, token and Python namespace.

## Security

Anyone who can call the api can run Python as you. See [docs/SECURITY.md](docs/SECURITY.md).

To call the api from another program, send `url`, trade the code in the address for the token, and pass it as a bearer token:

```bash
BASE=http://127.0.0.1:$PORT
TOKEN=$(curl -s -d "{\"code\": \"$CODE\"}" $BASE/api/login | jq -r .token)
curl -H "Authorization: Bearer $TOKEN" -d '{"content": "print(123)"}' $BASE/api/code/run
```

| Endpoint | Runs `content` as |
|---|---|
| `POST /api/code/run`, `POST /api/code/save` | a file |
| `POST /api/repl/send` | one interactive statement |

## Testing

`tests/run.sh` tests `py.h` and the webserver without Max. `make test` at the root of the repository runs it. To use the web interface without Max, see [test-server](test-server/TEST-SERVER-README.md).

## Known Issues

- `py.h` posts to the Max console from the webserver thread, so messages can appear late.
- Code runs on the webserver thread, one request at a time. `cancel`, `start` and deleting the object interrupt it with `KeyboardInterrupt`. Code that does not stop within 2 seconds, such as `time.sleep(60)` or a loop that catches `KeyboardInterrupt`, continues in the background.
- Code sent as a message runs on Max's main thread. Without `@timeout`, an endless loop there hangs Max.
- A single long operation in C that keeps the GIL, such as `10**10**8`, blocks Max until it ends, from a message or the editor. Neither `@timeout` nor `cancel` interrupts it.
- `@timeout` raises `CodeTimeout`, which `except Exception` does not catch. Code with a bare `except:` or `except BaseException:` can go on.

## Future Direction

- use [jquery.terminal](https://github.com/jcubic/jquery.terminal)

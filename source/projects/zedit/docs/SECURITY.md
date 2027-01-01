# zedit security

The webserver runs Python as the user running Max. Access to its api is access to that user's files.

## Checks

| Check | Blocks |
|---|---|
| The server listens on `127.0.0.1` only | other machines |
| Every `/api` route except `/api/login` needs `Authorization: Bearer <token>` | other programs and users on this machine |
| `Host` must be a loopback name | DNS rebinding |
| `Origin`, if present, must be a loopback origin | other web sites |

[spore](../../../thirdparty/spore) applies them before a request reaches `zedit_web.c`.

## Login code and token

- `open` and `url` make a login code: 32 bytes from the system's random source. It works once, within 2 minutes, and replaces the previous one.
- `open` passes the code to the browser in the URL fragment, which browsers do not send to servers. The page removes it from the address bar and trades it at `POST /api/login` for the token.
- The token is another 32 random bytes, new at each `start`. Only `/api/login` returns it. The page keeps it in `sessionStorage`. It is never in an address, so not in the browser's history.
- The address uses `127.0.0.1`. With `localhost`, a browser can try `::1`, where another program could serve a page that reads the fragment.

If another program uses the code first, the page reports that it was already used. `start` then makes the stolen token useless.

`GET /api/auth`, which returned the token to any client, no longer exists.

## Not covered

- A program running as the same user that reads the memory or session storage of the browser or Max, or uses the login code before the page does.
- Code sent with the token. The sandbox in `py.h` removes some builtins and limits imports, but Python code can escape it: `().__class__.__base__.__subclasses__()` reaches the `os` module. Treat it as protection against mistakes.
- Resource use: there is no limit on memory, and none on time unless `@timeout` is set.
- Forwarding the port (`ssh -L`, a proxy). Only the token then protects the api, and traffic is not encrypted by zedit.

# spore (vendored)

The core of [spore](https://github.com/shakfu/spore) (MIT), unmodified, from commit `ebfa455` (0.4.0). Used by `zedit`.

To update, from the root of this repository, with `SPORE` a spore checkout and `REV` a commit in it:

```sh
git -C $SPORE archive $REV LICENSE PROVENANCE.md include/spore.h include/spore_json.h \
    src/{buf,http,json,server,static}.c src/{internal,port}.h | tar -x -C source/thirdparty/spore
```

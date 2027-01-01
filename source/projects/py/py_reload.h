/* py_reload.h - Python code of the `reload` message. SPDX-License-Identifier: MIT
 *
 * Re-runs the imported .py files that are not part of Python, a package in
 * site-packages or py.mxo. importlib.reload() in a loop would need the modules
 * sorted: `from b import f` keeps the old f if b is reloaded later. Here the
 * modules leave sys.modules and are imported again, so each import statement
 * loads what it needs first. The loader fills the old module object, so names
 * that refer to the module see the new code.
 */
#ifndef PY_RELOAD_H
#define PY_RELOAD_H

static const char PY_RELOAD_CODE[] =
    "import importlib, os, sys\n"
    "from importlib.machinery import SourceFileLoader\n"
    "from importlib.util import spec_from_file_location\n"
    "\n"
    "STDLIB = os.path.join(os.path.dirname(getattr(os, '__file__', '') or '?'), '')\n"
    "SKIP = {'site-packages', 'dist-packages', 'py.mxo'}\n"
    "\n"
    "def is_user(module):\n"
    "    spec = getattr(module, '__dict__', {}).get('__spec__')\n"
    "    path = getattr(spec, 'origin', None)\n"
    "    return (isinstance(path, str) and path.endswith('.py') and os.path.isabs(path)\n"
    "            and not path.startswith(STDLIB) and SKIP.isdisjoint(path.split(os.sep)))\n"
    "\n"
    "class Loader(SourceFileLoader):\n"
    "    def create_module(self, spec):\n"
    "        return self.module\n"
    "\n"
    "    def path_stats(self, path):\n" // no .pyc: an edit in the same second can match it
    "        raise OSError\n"
    "\n"
    "class Finder:\n"
    "    def __init__(self, modules):\n"
    "        self.modules = modules\n"
    "\n"
    "    def find_spec(self, name, path=None, target=None):\n"
    "        module = self.modules.get(name)\n"
    "        if module is None:\n"
    "            return None\n"
    "        old = module.__spec__\n"
    "        loader = Loader(name, old.origin)\n"
    "        loader.module = module\n"
    "        return spec_from_file_location(name, old.origin, loader=loader,\n"
    "            submodule_search_locations=old.submodule_search_locations)\n"
    "\n"
    "def reload():\n"
    "    modules = {n: m for n, m in list(sys.modules.items()) if is_user(m)}\n"
    "    finder = Finder(modules)\n"
    "    sys.meta_path.insert(0, finder)\n"
    "    try:\n"
    "        for name in modules:\n"
    "            del sys.modules[name]\n"
    "        for name in modules:\n"
    "            importlib.import_module(name)\n"
    "    finally:\n"
    "        sys.meta_path.remove(finder)\n"
    "        for name, module in modules.items():\n" // a failed import left these out
    "            sys.modules.setdefault(name, module)\n"
    "    return ', '.join(modules)\n";

#endif

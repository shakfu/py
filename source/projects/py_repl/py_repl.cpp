// SPDX-License-Identifier: MIT
/* py_repl.cpp -- the Python console: mx-code's console box (mxrepl.h) linked
 * to a [py] object through the A_CANT methods of py_repl_abi.h.
 * Behaviour: docs/dev/py_repl-spec.md. */

#include "mxcode/max/repl/mxrepl.h"

#include "py_repl_abi.h"
#include "py_syntax.h"

#include <cstdint>

using namespace mxc;
using namespace mxc::repl;

namespace {

using AbiFn = void *(*)(t_object *);
using RunFn = void *(*)(t_object *, const char *, py_repl_sink *);
using CompleteFn = void *(*)(t_object *, const char *);
using NamesFn = void *(*)(t_object *, const char *, py_repl_sink *);
using InterruptFn = void *(*)(t_object *);

template <class F> F py_method(t_object *o, const char *name) { return (F)object_getmethod(o, gensym(name)); }

void run_emit(void *ctx, long kind, const char *text, long len) {
	Kind k = Kind::Traceback;
	switch (kind) {
	case PY_REPL_OUT: k = Kind::Out; break;
	case PY_REPL_ERR: k = Kind::Err; break;
	case PY_REPL_RESULT: k = Kind::Result; break;
	default: break;
	}
	static_cast<Transcript *>(ctx)->append(k, std::string(text, (size_t)len));
}

void names_emit(void *ctx, long kind, const char *text, long len) {
	static_cast<std::vector<std::string> *>(ctx)->emplace_back(text, (size_t)len);
}

bool is_word(char c) { return ident_tail(c); }

class Python : public Language {
  public:
	explicit Python(t_mxrepl *x) : Language(x) {
		std::vector<CompletionItem> vocab;
		auto add = [&](const std::vector<std::string> &names, int kind) {
			for (const std::string &n : names) {
				CompletionItem it;
				it.label = it.insert = n;
				it.kind = kind;
				vocab.push_back(it);
			}
		};
		add(pyc::python_builtins(), Words::KindFunction);
		add(pyc::python_keywords(), Words::KindKeyword); /* after: a keyword's kind wins */
		set_vocabulary(x, std::move(vocab));
	}

	std::unique_ptr<Syntax> make_syntax() override { return std::make_unique<pyc::PySyntax>(); }

	Link link() override {
		target(&mLink);
		return mLink;
	}

	std::string title_right() override {
		const Link l = link();
		std::string s = "py: " + sym_str(x->target);
		if (l == Link::NotFound)
			s += " | not found";
		else if (l == Link::Mismatch)
			s += " | abi mismatch";
		return s;
	}

	std::string unlinked(Link l) override {
		return l == Link::Mismatch ? "py '" + sym_str(x->target) + "': repl interface mismatch"
								   : "py '" + sym_str(x->target) + "' not found";
	}

	Completeness completeness(const std::string &code) override {
		t_object *o = target(nullptr);
		CompleteFn fn = o ? py_method<CompleteFn>(o, "repl_complete") : nullptr;
		if (!fn)
			return Completeness::Unknown;
		switch ((long)(intptr_t)fn(o, code.c_str())) {
		case PY_REPL_COMPLETE: return Completeness::Complete;
		case PY_REPL_INCOMPLETE: return Completeness::Incomplete;
		default: return Completeness::Invalid;
		}
	}

	RunStatus run(const std::string &code, Transcript &out) override {
		t_object *o = target(nullptr);
		RunFn fn = o ? py_method<RunFn>(o, "repl_run") : nullptr;
		if (!fn)
			return RunStatus::Refused;
		py_repl_sink sink = {(long)sizeof(py_repl_sink), &out, run_emit};
		switch ((long)(intptr_t)fn(o, code.c_str(), &sink)) {
		case PY_REPL_OK: return RunStatus::Ok;
		case PY_REPL_INTERRUPTED: return RunStatus::Interrupted;
		case PY_REPL_BUSY: return RunStatus::Busy;
		case PY_REPL_REFUSED: return RunStatus::Refused;
		default: return RunStatus::Error;
		}
	}

	std::function<void()> interrupter() override {
		t_object *o = target(nullptr);
		InterruptFn fn = o ? py_method<InterruptFn>(o, "repl_interrupt") : nullptr;
		if (!fn)
			return {};
		return [o, fn] { fn(o); }; /* o lives: frees happen on the busy main thread */
	}

	/* A dotted name: `math.fl` completes to `math.floor`. */
	int name_start(const std::string &t, int caret) override {
		int s = caret;
		while (s > 0 && (is_word(t[(size_t)s - 1]) || t[(size_t)s - 1] == '.'))
			--s;
		return s;
	}

	std::vector<CompletionItem> names(const std::string &prefix) override {
		std::vector<std::string> found;
		t_object *o = target(nullptr);
		if (NamesFn fn = o ? py_method<NamesFn>(o, "repl_names") : nullptr) {
			py_repl_sink sink = {(long)sizeof(py_repl_sink), &found, names_emit};
			fn(o, prefix.c_str(), &sink);
		}
		std::vector<CompletionItem> items;
		for (const std::string &n : found) {
			CompletionItem it;
			const size_t dot = n.rfind('.');
			it.label = dot == std::string::npos ? n : n.substr(dot + 1);
			it.insert = n;
			items.push_back(std::move(it));
		}
		return items;
	}

	/* Names typed before, which may not exist yet; not after a dot. */
	bool local_words(const std::string &prefix) override { return prefix.find('.') == std::string::npos; }
	bool trigger_char(char c) override { return c == '.'; }

	void on_target_changed() override { mAbiFor = nullptr; }

  private:
	/* Looked up on every use, never stored: a py object can be freed at any time. */
	t_object *target(Link *link) {
		t_object *o = (t_object *)object_findregistered(CLASS_BOX, x->target);
		if (!o || object_classname(o) != gensym("py")) {
			if (link)
				*link = Link::NotFound;
			return nullptr;
		}
		if (mAbiFor != x->target) {
			mAbiFor = x->target;
			AbiFn abi = py_method<AbiFn>(o, "repl_abi");
			const long v = abi ? (long)(intptr_t)abi(o) : 0;
			mAbiOk = v == PY_REPL_ABI;
			if (!mAbiOk)
				object_error((t_object *)x, "py '%s': repl abi %ld, expected %d (rebuild py)",
							 sym_str(x->target).c_str(), v, PY_REPL_ABI);
		}
		if (!mAbiOk) {
			if (link)
				*link = Link::Mismatch;
			return nullptr;
		}
		if (link)
			*link = Link::Ok;
		return o;
	}

	t_symbol *mAbiFor = nullptr; /* the repl_abi check is repeated when @py changes */
	bool mAbiOk = false;
	Link mLink = Link::NotFound;
};

} // namespace

void ext_main(void *r) {
	Spec s;
	s.name = "py_repl";
	s.create = [](t_mxrepl *x) -> Language * { return new Python(x); };
	s.target_attr = "py";
	s.target_default = "__main__";
	s.prompt = ">>>";
	s.continuation = "...";
	s.interrupt_text = "KeyboardInterrupt";
	s.chars = kIdentChars;
	/* py_code's names for the slots whose meaning is Python's */
	s.color_attrs[RoleType] = "classcolor";
	s.color_attrs[RoleMeta] = "decoratorcolor";
	s.color_attrs[RoleSpecial] = "selfcolor";
	s.color_labels[RoleType] = "Class Color";
	s.color_labels[RoleMeta] = "Decorator Color";
	s.color_labels[RoleSpecial] = "Self Color";
	register_class(s);
}

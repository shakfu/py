// SPDX-License-Identifier: MIT
/* py_code.cpp -- the Python editor for [py] on mxcode: tree-sitter-python
 * highlighting, `eval` / `exec` by statement kind, and an LSP client for
 * completion, signature help and diagnostics. */

#include "mxcode/max/mxcode.h"

#include "core/python_env.h"
#include "mxcode/core/paths.h"
#include "lsp/client.h"
#include "lsp/process.h"
#include "py_syntax.h"

#include <cstdlib>
#include <filesystem>
#include <memory>
#include <unordered_set>

using namespace mxc;

namespace lsp = pyc::lsp;

struct t_py_code {
	t_mxcode base;
	t_symbol *lsp;
};

static t_class *s_class = nullptr;
static t_qelem *s_qelem = nullptr; /* LSP wake-up, class level */

/* Ids of live py_code boxes, for the LSP wake-up. */
static std::unordered_set<long> &py_boxes() {
	static auto *s = new std::unordered_set<long>;
	return *s;
}

static std::string dirname_of(const std::string &path) {
	return std::filesystem::path(path).parent_path().generic_string();
}

/* py.mxo: where the loaded py class came from, else beside py_code.mxo. Same
 * lookup as py's py_get_path_to_external, which py_code cannot link to. */
static std::string py_bundle() {
	t_class *c = class_findbyname(CLASS_BOX, gensym("py"));
	char out[MAX_PATH_CHARS] = "";
#ifdef WIN_VERSION
	const char *name = "py.mxe64";
#else
	const char *name = "py.mxo";
#endif
	if (path_toabsolutesystempath(class_getpath(c ? c : s_class), name, out) != MAX_ERR_NONE)
		return "";
	return out;
}

namespace {

class Python : public Language {
  public:
	explicit Python(t_mxcode *x);
	~Python() override;

	Syntax &syntax() override { return mSyntax; }
	void emit(const std::string &code, const EvalSpan &span, EvalMode mode, int action) override;
	std::string title_right() override;
	std::vector<StatusPart> status() override;
	std::vector<Mark> marks() override;
	bool trigger_char(char c) override { return c == '.'; }
	bool complete(bool trigger_only) override;
	void on_ready() override { lsp_open(); }
	void on_file_changed() override { lsp_open(); }
	void on_edit() override;
	void on_move() override;
	void on_text_reset(const std::string &) override { mSig = lsp::Signature(); }

	void lsp_open();
	void lsp_check();

  private:
	t_py_code *px() const { return (t_py_code *)x; }
	bool lsp_ready() const { return mDoc && mDoc->state() == lsp::State::Ready; }
	static Python *of(t_mxcode *x) { return static_cast<Python *>(x->lang); }
	static void sync_tick(t_mxcode *x);
	static void sig_tick(t_mxcode *x);

	pyc::PySyntax mSyntax;
	std::shared_ptr<lsp::Document> mDoc;
	lsp::State mShownState = lsp::State::Stopped;
	int mShownSerial = -1;
	bool mErrorPosted = false;
	std::string mTmpPath;
	int mReqRev = -1, mReqCaret = -1; /* pending completion request */
	lsp::Signature mSig;
	t_clock *mSyncClock = nullptr; /* set_text 300 ms after the last edit */
	t_clock *mSigClock = nullptr;  /* signature help 150 ms after edit/move */
};

Python::Python(t_mxcode *x) : Language(x) {
	px()->lsp = gensym("auto");
	mSyncClock = (t_clock *)clock_new(x, (method)sync_tick);
	mSigClock = (t_clock *)clock_new(x, (method)sig_tick);
	std::error_code ec;
	std::filesystem::path dir = std::filesystem::temp_directory_path(ec);
	if (ec)
		dir = ".";
	const std::string name = std::to_string(lsp::current_pid()) + "-" + std::to_string(x->st->id) + ".py";
	mTmpPath = (dir / "py_code" / name).generic_string();
	py_boxes().insert(x->st->id);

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

Python::~Python() {
	py_boxes().erase(x->st->id);
	for (t_clock *c : {mSyncClock, mSigClock}) {
		clock_unset(c);
		object_free(c);
	}
	mDoc.reset();
}

/* ---- evaluation ---- */

void Python::emit(const std::string &code, const EvalSpan &span, EvalMode mode, int action) {
	const std::string src = dedent(code);
	const bool expr = mSyntax.is_expression(src);
	t_atom a;
	atom_setsym(&a, gensym(src.c_str()));
	outlet_anything((t_outlet *)x->outlet, gensym(expr ? "eval" : "exec"), 1, &a);
}

/* ---- title, status, diagnostics ---- */

std::string Python::title_right() {
	std::string right = "python";
	if (mDoc) {
		switch (mDoc->state()) {
		case lsp::State::Ready:
			right += " | " + mDoc->server_name();
			break;
		case lsp::State::Starting:
			right += " | lsp starting";
			break;
		case lsp::State::Failed:
			right += " | lsp failed";
			break;
		default:
			break;
		}
	}
	return right;
}

/* The signature at the caret, the active parameter highlighted. */
std::vector<StatusPart> Python::status() {
	if (mSig.label.empty() || !lsp_ready())
		return {};
	int ps = -1, pe = -1;
	if (mSig.active >= 0 && mSig.active < (int)mSig.params.size()) {
		ps = mSig.params[(size_t)mSig.active].first;
		pe = mSig.params[(size_t)mSig.active].second;
	}
	const int n = (int)mSig.label.size();
	if (ps < 0 || pe < ps || pe > n)
		ps = pe = n;
	const std::string &l = mSig.label;
	return {{l.substr(0, (size_t)ps), RoleText, 0.55},
			{l.substr((size_t)ps, (size_t)(pe - ps)), RoleBarHighlight, 1},
			{l.substr((size_t)pe), RoleText, 0.55}};
}

std::vector<Mark> Python::marks() {
	std::vector<Mark> out;
	if (!mDoc)
		return out;
	for (const lsp::Diagnostic &d : mDoc->diagnostics())
		out.push_back(Mark{d.start, d.end, d.severity == 1 ? RoleError : RoleWarning, d.message});
	return out;
}

/* ---- completion ---- */

bool Python::complete(bool trigger_only) {
	State &st = *x->st;
	st.comp.close();
	if (lsp_ready()) {
		mDoc->set_text(st.ed.text(), st.ed.revision());
		const long id = st.id;
		mReqRev = st.ed.revision();
		mReqCaret = st.ed.caret();
		const bool sent = mDoc->complete(st.ed.caret(), [id](int rev, std::vector<CompletionItem> items) {
			t_mxcode *b = find_box(id);
			if (!b)
				return;
			Python *p = of(b);
			State &s = *b->st;
			if (rev != s.ed.revision() || rev != p->mReqRev || s.ed.caret() != p->mReqCaret || s.ed.has_selection())
				return;
			p->mReqRev = p->mReqCaret = -1;
			if (!open_completion(b, std::move(items)))
				complete_local(b);
			redraw(b);
		});
		if (sent)
			return true;
		mReqRev = mReqCaret = -1;
	}
	return !trigger_only && complete_local(x);
}

/* ---- clocks ---- */

void Python::on_move() {
	if (x->statusbar && lsp_ready())
		clock_fdelay(mSigClock, 150);
}

void Python::on_edit() {
	if (mDoc)
		clock_fdelay(mSyncClock, 300);
	on_move();
}

void Python::sync_tick(t_mxcode *x) {
	Python *p = of(x);
	if (p->mDoc)
		p->mDoc->set_text(x->st->ed.text(), x->st->ed.revision());
}

void Python::sig_tick(t_mxcode *x) {
	Python *p = of(x);
	State &st = *x->st;
	if (!x->statusbar || !p->lsp_ready())
		return;
	p->mDoc->set_text(st.ed.text(), st.ed.revision());
	const long id = st.id;
	const bool sent = p->mDoc->signature(st.ed.caret(), [id](int rev, lsp::Signature sig) {
		t_mxcode *b = find_box(id);
		if (!b || rev != b->st->ed.revision())
			return;
		of(b)->mSig = std::move(sig);
		redraw(b);
	});
	if (!sent && !p->mSig.label.empty()) {
		p->mSig = lsp::Signature();
		redraw(x);
	}
}

/* ---- LSP ---- */

void Python::lsp_check() {
	if (!mDoc)
		return;
	bool dirty = false;
	const lsp::State s = mDoc->state();
	if (s != mShownState) {
		mShownState = s;
		dirty = true;
	}
	if (s == lsp::State::Failed && !mErrorPosted) {
		mErrorPosted = true;
		post_lines(x, "lsp failed: ", mDoc->error());
	}
	const int serial = mDoc->diagnostics_serial();
	if (serial != mShownSerial) {
		mShownSerial = serial;
		dirty = true;
	}
	if (dirty)
		redraw(x);
}

void Python::lsp_open() {
	mDoc.reset();
	mSig = lsp::Signature();
	mReqRev = mReqCaret = -1;
	mErrorPosted = false;
	mShownSerial = -1;
	mShownState = lsp::State::Stopped;
	const std::string cmd = unquote(sym_str(px()->lsp));
	if (!cmd.empty() && lsp::supported()) {
		const std::string file = resolve(x->file);
		const bool abs = !file.empty() && std::filesystem::path(file).is_absolute();
		mDoc = lsp::Document::open(cmd, abs ? dirname_of(file) : "", abs ? file : mTmpPath,
								   pyc::bundled_python(py_bundle()));
		mDoc->set_text(x->st->ed.text(), x->st->ed.revision());
		lsp_check();
	}
	redraw(x);
}

} // namespace

/* qelem handler: main thread. */
static void lsp_wake(void *) {
	lsp::poll();
	const std::vector<long> ids(py_boxes().begin(), py_boxes().end());
	for (long id : ids)
		if (t_mxcode *x = find_box(id))
			static_cast<Python *>(x->lang)->lsp_check();
}

static void py_code_quit(void *) {
	lsp::set_wakeup({});
	lsp::shutdown_all();
	if (s_qelem) {
		qelem_free(s_qelem);
		s_qelem = nullptr;
	}
}

static t_max_err lsp_set(t_py_code *x, void *attr, long argc, t_atom *argv) {
	x->lsp = gensym(join_atoms(argc, argv).c_str());
	if (x->base.st && x->base.st->ready)
		static_cast<Python *>(x->base.lang)->lsp_open();
	return MAX_ERR_NONE;
}

static void init(t_class *c) {
	CLASS_ATTR_SYM(c, "lsp", 0, t_py_code, lsp);
	CLASS_ATTR_LABEL(c, "lsp", 0, "Language Server");
	CLASS_ATTR_CATEGORY(c, "lsp", 0, "Behavior");
	CLASS_ATTR_ACCESSORS(c, "lsp", NULL, lsp_set);
	CLASS_ATTR_DEFAULT_SAVE(c, "lsp", 0, "auto");
}

void ext_main(void *r) {
	Spec s;
	s.name = "py_code";
	s.size = sizeof(t_py_code);
	s.create = [](t_mxcode *x) -> Language * { return new Python(x); };
	s.init = init;
	s.label = "python";
	s.ext = "py";
	s.outlet_assist = "exec / eval messages for [py]";
	s.save_label = "Save to .py";
	s.save_as_label = "Save to .py...";
	s.load_label = "Load from .py...";
	s.statusbar = true;
	s.snippets = true;
	s.color_attrs[RoleType] = "classcolor";
	s.color_attrs[RoleMeta] = "decoratorcolor";
	s.color_attrs[RoleSpecial] = "selfcolor";
	s.color_labels[RoleType] = "Class Color";
	s.color_labels[RoleMeta] = "Decorator Color";
	s.color_labels[RoleSpecial] = "Self Color";
	s_class = register_class(s);

	s_qelem = (t_qelem *)qelem_new(nullptr, (method)lsp_wake);
	lsp::set_wakeup([] {
		if (s_qelem)
			qelem_set(s_qelem);
	});
	quittask_install((method)py_code_quit, nullptr);
}

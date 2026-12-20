// SPDX-License-Identifier: MIT
/* py_syntax.cpp -- see py_syntax.h. */

#include "py_syntax.h"

#include "mxcode/core/palette.h"

#include <tree_sitter/api.h>

#include <algorithm>
#include <cstring>

extern "C" const TSLanguage *tree_sitter_python(void);

using namespace mxc;

namespace pyc {

/* Overlap rule: the smaller node wins; on equal size the later pattern wins.
 * So generic patterns go first and `(string)` loses to `(escape_sequence)`. */
static const char kHighlightQuery[] = R"scm(
((identifier) @class (#match? @class "^[A-Z]"))
((identifier) @number (#match? @number "^[A-Z][A-Z0-9_]*$"))
((identifier) @self (#any-of? @self "self" "cls"))

(decorator) @decorator

(call function: (identifier) @function)
(call function: (attribute attribute: (identifier) @function))
((call function: (identifier) @builtin)
 (#any-of? @builtin
  "abs" "aiter" "all" "anext" "any" "ascii" "bin" "bool" "breakpoint" "bytearray"
  "bytes" "callable" "chr" "classmethod" "compile" "complex" "delattr" "dict" "dir"
  "divmod" "enumerate" "eval" "exec" "filter" "float" "format" "frozenset" "getattr"
  "globals" "hasattr" "hash" "help" "hex" "id" "input" "int" "isinstance"
  "issubclass" "iter" "len" "list" "locals" "map" "max" "memoryview" "min" "next"
  "object" "oct" "open" "ord" "pow" "print" "property" "range" "repr" "reversed"
  "round" "set" "setattr" "slice" "sorted" "staticmethod" "str" "sum" "super"
  "tuple" "type" "vars" "zip" "__import__"))

(function_definition name: (identifier) @function)
(class_definition name: (identifier) @class)
(type (identifier) @class)

[(none) (true) (false)] @builtin
[(integer) (float)] @number

(string) @string
(escape_sequence) @escape
(comment) @comment

["(" ")" "[" "]" "{" "}"] @bracket
(interpolation) @default
(interpolation "{" @escape "}" @escape)

["-" "-=" "!=" "*" "**" "**=" "*=" "/" "//" "//=" "/=" "&" "&=" "%" "%=" "^" "^="
 "+" "->" "+=" "<" "<<" "<<=" "<=" "<>" "=" ":=" "==" ">" ">=" ">>" ">>=" "|" "|="
 "~" "@=" "and" "in" "is" "not" "or" "is not" "not in"] @operator

["as" "assert" "async" "await" "break" "class" "continue" "def" "del" "elif" "else"
 "except" "finally" "for" "from" "global" "if" "import" "lambda" "nonlocal" "pass"
 "raise" "return" "try" "while" "with" "yield" "match" "case"] @keyword
)scm";

static const CaptureRoles &capture_roles() {
	static const CaptureRoles roles = [] {
		CaptureRoles r = default_capture_roles();
		r.emplace_back("class", RoleType);
		r.emplace_back("decorator", RoleMeta);
		r.emplace_back("self", RoleSpecial);
		return r;
	}();
	return roles;
}

PySyntax::PySyntax() : TsSyntax(tree_sitter_python(), kHighlightQuery, capture_roles()) {}

/* --- indentation ---------------------------------------------------------- */

static char partner_of(char c) {
	switch (c) {
	case ')': return '(';
	case ']': return '[';
	case '}': return '{';
	}
	return 0;
}

static bool is_dedent_keyword(const char *t) {
	return !std::strcmp(t, "return") || !std::strcmp(t, "pass") || !std::strcmp(t, "break") ||
		   !std::strcmp(t, "continue") || !std::strcmp(t, "raise");
}

int PySyntax::indent_at(int caret, int tab) const {
	caret = std::max(0, std::min(caret, (int)mText.size()));
	const int line = line_of(caret);
	const int ls = line_start(line);
	const int own = std::min(line_indent(line), caret - ls);
	/* Blank up to the caret, or a comment line: keep the indentation. */
	if (own == caret - ls || mText[(size_t)(ls + own)] == '#' || !tree())
		return own;

	const TSNode root = ts_tree_root_node(tree());
	for (TSNode n = ts_node_descendant_for_byte_range(root, (uint32_t)caret, (uint32_t)caret); !ts_node_is_null(n);
		 n = ts_node_parent(n))
		if (!std::strcmp(ts_node_type(n), "string") && (int)ts_node_start_byte(n) < caret &&
			caret < (int)ts_node_end_byte(n))
			return own;

	struct Open {
		char c;
		int row, col;
		int follow; /* column of the first leaf after it on its row, -1 = none */
	};
	std::vector<Open> stack;
	const char *last = nullptr; /* type of the last significant leaf */
	const char *first = nullptr; /* first leaf of the current logical line */
	int stmt_row = -1, prev_row = -1;
	bool continued = false;

	TSTreeCursor cur = ts_tree_cursor_new(root);
	bool done = false;
	while (!done) {
		const TSNode n = ts_tree_cursor_current_node(&cur);
		const int a = (int)ts_node_start_byte(n);
		if (a >= caret)
			break;
		if (ts_node_child_count(n) > 0 && ts_tree_cursor_goto_first_child(&cur))
			continue;
		/* a leaf */
		const int b = (int)ts_node_end_byte(n);
		const char *t = ts_node_type(n);
		if (b <= caret && b > a && std::strcmp(t, "comment") != 0) {
			const TSPoint p = ts_node_start_point(n);
			if (!std::strcmp(t, "line_continuation")) {
				continued = true;
			} else {
				if (stack.empty() && !continued && (prev_row < 0 || (int)p.row > prev_row)) {
					stmt_row = (int)p.row;
					first = t;
				}
				continued = false;
				if (!stack.empty() && stack.back().follow < 0 && stack.back().row == (int)p.row)
					stack.back().follow = (int)p.column;
				const char c = std::strlen(t) == 1 ? t[0] : 0;
				if (c == '(' || c == '[' || c == '{')
					stack.push_back(Open{c, (int)p.row, (int)p.column, -1});
				else if ((c == ')' || c == ']' || c == '}') && !stack.empty() && stack.back().c == partner_of(c))
					stack.pop_back();
				last = t;
				prev_row = (int)ts_node_end_point(n).row;
			}
		}
		while (!ts_tree_cursor_goto_next_sibling(&cur)) {
			if (!ts_tree_cursor_goto_parent(&cur)) {
				done = true;
				break;
			}
		}
	}
	ts_tree_cursor_delete(&cur);

	if (!stack.empty()) {
		const Open &o = stack.back();
		return o.follow >= 0 ? o.follow : line_indent(o.row) + tab;
	}
	if (stmt_row < 0)
		return own;
	const int base = line_indent(stmt_row);
	if (last && !std::strcmp(last, ":"))
		return base + tab;
	if (first && is_dedent_keyword(first))
		return std::max(0, base - tab);
	return base;
}

int PySyntax::reindent_at(int caret, int tab) const {
	if (caret <= 0 || caret > (int)mText.size())
		return -1;
	const char c = mText[(size_t)caret - 1];
	const int line = line_of(caret - 1);
	const int ls = line_start(line);
	const int cur = line_indent(line);

	if (c == ')' || c == ']' || c == '}') {
		if (ls + cur != caret - 1)
			return -1; /* the closer is not the first thing on the line */
		const BracketMatch m = match_bracket(caret);
		if (!m.valid())
			return -1;
		const int want = line_indent(line_of(m.first));
		return want != cur ? want : -1;
	}

	if (c == ':' && cur > 0) {
		const int le = line_end(line);
		int k = ls + cur, e = k;
		while (e < le && ((mText[(size_t)e] >= 'a' && mText[(size_t)e] <= 'z')))
			++e;
		const std::string word = mText.substr((size_t)k, (size_t)(e - k));
		if (word != "else" && word != "elif" && word != "except" && word != "finally")
			return -1;
		/* Only when the line still sits at the indentation Return gave it: the
		 * previous non-blank line's. */
		for (int p = line - 1; p >= 0; --p) {
			const int pls = line_start(p);
			const int ple = line_end(p);
			if (pls + line_indent(p) >= ple)
				continue;
			return line_indent(p) == cur ? std::max(0, cur - tab) : -1;
		}
	}
	return -1;
}

/* --- evaluation span ------------------------------------------------------ */

EvalSpan PySyntax::eval_span(int caret, int sel_start, int sel_end, EvalMode mode) const {
	EvalSpan s;
	const int len = (int)mText.size();
	if (mode == EvalModeDocument) {
		if (len > 0) {
			s.start = 0;
			s.end = len;
		}
		return s;
	}
	if (sel_start >= 0 && sel_end > sel_start) {
		s.start = sel_start;
		s.end = std::min(sel_end, len);
		return s;
	}
	caret = std::max(0, std::min(caret, len));
	const int line = line_of(caret);

	if (mode == EvalModeBlock && tree()) {
		const TSNode root = ts_tree_root_node(tree());
		const uint32_t count = ts_node_child_count(root);
		for (uint32_t i = 0; i < count; ++i) {
			const TSNode c = ts_node_child(root, i);
			if (!std::strcmp(ts_node_type(c), "comment"))
				continue;
			const int r0 = (int)ts_node_start_point(c).row, r1 = (int)ts_node_end_point(c).row;
			if (r0 <= line && line <= r1 && ts_node_end_byte(c) > ts_node_start_byte(c)) {
				s.start = line_start(r0);
				s.end = (int)ts_node_end_byte(c);
				return s;
			}
		}
	}

	const int a = line_start(line);
	const int b = line_end(line);
	if (a + line_indent(line) < b) {
		s.start = a;
		s.end = b;
	}
	return s;
}

static bool ends_with(const char *s, const char *suffix) {
	const size_t n = std::strlen(s), m = std::strlen(suffix);
	return n >= m && !std::strcmp(s + n - m, suffix);
}

/* This grammar puts a bare expression directly under `module` (no
 * expression_statement wrapper), so a statement is recognized by its type. */
bool PySyntax::is_expression(const std::string &code) {
	TSTree *t = ts_parser_parse_string(parser(), nullptr, code.data(), (uint32_t)code.size());
	if (!t)
		return false;
	const TSNode root = ts_tree_root_node(t);
	bool ok = !ts_node_has_error(root);
	int statements = 0;
	const uint32_t count = ok ? ts_node_named_child_count(root) : 0;
	for (uint32_t i = 0; ok && i < count; ++i) {
		const char *type = ts_node_type(ts_node_named_child(root, i));
		if (!std::strcmp(type, "comment"))
			continue;
		++statements;
		if (ends_with(type, "_statement") || ends_with(type, "_definition") || !std::strcmp(type, "assignment") ||
			!std::strcmp(type, "augmented_assignment") || !std::strcmp(type, "yield"))
			ok = false;
	}
	ts_tree_delete(t);
	return ok && statements == 1;
}

/* --- vocabulary ------------------------------------------------------------ */

const std::vector<std::string> &python_keywords() {
	static const std::vector<std::string> v = {
		"False", "None",   "True",    "and",      "as",       "assert", "async",  "await",
		"break", "case",   "class",   "continue", "def",      "del",    "elif",   "else",
		"except", "finally", "for",   "from",     "global",   "if",     "import", "in",
		"is",    "lambda", "match",   "nonlocal", "not",      "or",     "pass",   "raise",
		"return", "try",   "while",   "with",     "yield"};
	return v;
}

const std::vector<std::string> &python_builtins() {
	static const std::vector<std::string> v = {
		"abs", "aiter", "all", "anext", "any", "ascii", "bin", "bool", "breakpoint", "bytearray",
		"bytes", "callable", "chr", "classmethod", "compile", "complex", "delattr", "dict", "dir",
		"divmod", "enumerate", "eval", "exec", "filter", "float", "format", "frozenset", "getattr",
		"globals", "hasattr", "hash", "help", "hex", "id", "input", "int", "isinstance",
		"issubclass", "iter", "len", "list", "locals", "map", "max", "memoryview", "min", "next",
		"object", "oct", "open", "ord", "pow", "print", "property", "range", "repr", "reversed",
		"round", "set", "setattr", "slice", "sorted", "staticmethod", "str", "sum", "super",
		"tuple", "type", "vars", "zip", "__import__",
		"Ellipsis", "NotImplemented",
		"ArithmeticError", "AssertionError", "AttributeError", "BaseException", "BlockingIOError",
		"BrokenPipeError", "BufferError", "ChildProcessError", "ConnectionError", "DeprecationWarning",
		"EOFError", "Exception", "FileExistsError", "FileNotFoundError", "FloatingPointError",
		"GeneratorExit", "ImportError", "IndentationError", "IndexError", "InterruptedError",
		"IsADirectoryError", "KeyError", "KeyboardInterrupt", "LookupError", "MemoryError",
		"ModuleNotFoundError", "NameError", "NotADirectoryError", "NotImplementedError", "OSError",
		"OverflowError", "PermissionError", "RecursionError", "ReferenceError", "RuntimeError",
		"RuntimeWarning", "StopAsyncIteration", "StopIteration", "SyntaxError", "SystemError",
		"SystemExit", "TabError", "TimeoutError", "TypeError", "UnboundLocalError",
		"UnicodeDecodeError", "UnicodeEncodeError", "UnicodeError", "UserWarning", "ValueError",
		"Warning", "ZeroDivisionError"};
	return v;
}

} // namespace pyc

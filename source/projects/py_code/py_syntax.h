// SPDX-License-Identifier: MIT
/* py_syntax.h -- tree-sitter-python analysis for `py_code`: the highlight
 * query and Python's indentation and evaluation rules over `mxc::TsSyntax`.
 *
 *   - indentation of a new line: after `:`, inside brackets (aligned to the
 *     first item, else one level in), after return/pass/break/continue/raise;
 *   - reindent when a closer or the `:` of else/elif/except/finally is typed;
 *   - Block evaluates the top-level statement on the caret line; Document
 *     evaluates everything, ignoring the selection;
 *   - whether code is one expression (`eval`) or statements (`exec`).
 *
 * Color slots: class -> RoleType, decorator -> RoleMeta, self/cls -> RoleSpecial. */

#pragma once

#include "mxcode/syntax/ts_syntax.h"

#include <string>
#include <vector>

namespace pyc {

class PySyntax : public mxc::TsSyntax {
  public:
	PySyntax();

	int indent_at(int caret, int tabwidth) const override;
	bool reindent_trigger(uint32_t cp) const override { return cp == ')' || cp == ']' || cp == '}' || cp == ':'; }
	int reindent_at(int caret, int tabwidth) const override;
	mxc::EvalSpan eval_span(int caret, int sel_start, int sel_end, mxc::EvalMode mode) const override;

	/* True when `code` parses as one expression statement with no assignment, so
	 * `eval` (which returns a value) accepts it. Parses `code` on its own. */
	bool is_expression(const std::string &code);
};

const std::vector<std::string> &python_keywords();
const std::vector<std::string> &python_builtins();

} // namespace pyc

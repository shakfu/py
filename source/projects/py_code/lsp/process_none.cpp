// SPDX-License-Identifier: MIT
/* process_none.cpp -- Process backend for builds without one (PYC_LSP=OFF):
 * every server fails at once. */
#include "lsp/process.h"

#ifdef _WIN32
#include <process.h>
#else
#include <unistd.h>
#endif

namespace pyc::lsp {

bool supported() { return false; }

int current_pid() {
#ifdef _WIN32
	return _getpid();
#else
	return int(::getpid());
#endif
}

std::vector<std::string> shell_command(const std::string &command) { return {command}; }

void Process::run() {
	mark_exited();
	report_exit("language servers are not supported in this build");
}

void Process::terminate_locked(bool) {}

} // namespace pyc::lsp

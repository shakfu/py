// SPDX-License-Identifier: MIT
/* process_posix.cpp -- Process backend: posix_spawn, pipes, poll. */
#include "lsp/process.h"

#include "lsp/framing.h"

#include <cerrno>
#include <csignal>
#include <cstdlib>
#include <cstring>
#include <thread>
#include <type_traits>

#include <fcntl.h>
#include <poll.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>

extern char **environ;

static_assert(std::is_same_v<pid_t, int>, "Process::pid_ is declared int");

namespace pyc::lsp {

namespace {

const int kDrainMs = 100; /* after exit, read until this long without data */

/* POSIX sh, run by the login shell's exec so any login shell works. No single quotes. */
const char *kAutoScript =
	"for c in pylsp basedpyright-langserver pyright-langserver jedi-language-server ty; do "
	"command -v $c >/dev/null 2>&1 || continue; "
	"case $c in pylsp|jedi-language-server) exec $c;; ty) exec ty server;; *) exec $c --stdio;; esac; "
	"done; "
	"echo \"py_code: no Python language server found "
	"(pylsp, basedpyright, pyright, jedi-language-server, ty)\" >&2; exit 127";

void close_fd(int &fd) {
	if (fd >= 0)
		::close(fd);
	fd = -1;
}

bool write_all(int fd, const std::string &s) {
	size_t done = 0;
	while (done < s.size()) {
		const ssize_t n = ::write(fd, s.data() + done, s.size() - done);
		if (n < 0) {
			if (errno == EINTR)
				continue;
			return false; /* EPIPE with F_SETNOSIGPIPE: child gone */
		}
		done += size_t(n);
	}
	return true;
}

} // namespace

std::vector<std::string> shell_command(const std::string &command) {
	const char *sh = std::getenv("SHELL");
	std::string shell = sh && sh[0] == '/' ? sh : "/bin/zsh";
	std::string inner = command == "auto" ? std::string("exec /bin/sh -c '") + kAutoScript + "'" : "exec " + command;
	return {shell, "-l", "-c", inner};
}

bool supported() { return true; }
int current_pid() { return int(::getpid()); }

/* The child leads its own process group: signal the group, else the child. */
void Process::terminate_locked(bool force) {
	if (exited_)
		return;
	if (pid_ <= 0) { /* not spawned yet */
		doomed_ = true;
		return;
	}
	const int sig = force ? SIGKILL : SIGTERM;
	if (::kill(-pid_, sig) != 0)
		::kill(pid_, sig);
}

void Process::run() {
	int in[2] = {-1, -1}, out[2] = {-1, -1}, err[2] = {-1, -1};
	std::string why;
	pid_t pid = 0;
	if (::pipe(in) != 0 || ::pipe(out) != 0 || ::pipe(err) != 0 || ::pipe(wake_) != 0) {
		why = std::string("pipe: ") + std::strerror(errno);
	} else {
		/* Our ends must not leak into children other threads spawn. */
		for (int fd : {in[0], in[1], out[0], out[1], err[0], err[1], wake_[0], wake_[1]})
			::fcntl(fd, F_SETFD, FD_CLOEXEC);
		posix_spawn_file_actions_t fa;
		posix_spawnattr_t attr;
		posix_spawn_file_actions_init(&fa);
		posix_spawnattr_init(&attr);
		posix_spawn_file_actions_adddup2(&fa, in[0], 0);
		posix_spawn_file_actions_adddup2(&fa, out[1], 1);
		posix_spawn_file_actions_adddup2(&fa, err[1], 2);
		sigset_t none, all;
		sigemptyset(&none);
		sigfillset(&all);
		sigdelset(&all, SIGKILL);
		sigdelset(&all, SIGSTOP);
		posix_spawnattr_setsigmask(&attr, &none);
		posix_spawnattr_setsigdefault(&attr, &all);
		posix_spawnattr_setpgroup(&attr, 0);
		posix_spawnattr_setflags(&attr, POSIX_SPAWN_CLOEXEC_DEFAULT | POSIX_SPAWN_SETSIGMASK |
											POSIX_SPAWN_SETSIGDEF | POSIX_SPAWN_SETPGROUP);
		std::vector<char *> cargv;
		for (std::string &a : argv_)
			cargv.push_back(&a[0]);
		cargv.push_back(nullptr);
		const int rc = argv_.empty() ? EINVAL : posix_spawn(&pid, cargv[0], &fa, &attr, cargv.data(), environ);
		if (rc != 0)
			why = "cannot start " + (argv_.empty() ? std::string("server") : argv_[0]) + ": " + std::strerror(rc);
		posix_spawn_file_actions_destroy(&fa);
		posix_spawnattr_destroy(&attr);
	}
	close_fd(in[0]);
	close_fd(out[1]);
	close_fd(err[1]);
	if (!why.empty()) {
		close_fd(in[1]);
		close_fd(out[0]);
		close_fd(err[0]);
		close_fd(wake_[0]);
		close_fd(wake_[1]);
		mark_exited();
		report_exit(why);
		return;
	}
	::fcntl(in[1], F_SETNOSIGPIPE, 1);
	{
		std::lock_guard<std::mutex> l(m_);
		pid_ = pid;
		if (doomed_)
			terminate_locked(true);
	}
	std::thread writer(&Process::write_loop, this, in[1]);
	std::thread drain(&Process::drain_loop, this, err[0]);
	std::thread reader(&Process::read_loop, this, out[0]);

	/* Wait without reaping: the pid stays reserved while kill_later may signal it. */
	siginfo_t info;
	int rc;
	while ((rc = ::waitid(P_PID, id_t(pid), &info, WEXITED | WNOWAIT)) != 0 && errno == EINTR) {
	}
	mark_exited();
	int status = 0;
	bool reaped = false;
	if (rc == 0)
		while (!(reaped = ::waitpid(pid, &status, 0) == pid) && errno == EINTR) {
		}
	close_fd(wake_[1]); /* reader and drain stop once their pipes go quiet */
	reader.join();
	drain.join();
	writer.join();
	close_fd(wake_[0]);
	std::string reason = "exited";
	if (reaped && WIFEXITED(status))
		reason = "exited with status " + std::to_string(WEXITSTATUS(status));
	else if (reaped && WIFSIGNALED(status))
		reason = "killed by signal " + std::to_string(WTERMSIG(status));
	report_exit(reason);
}

/* Blocks until fd is readable. After the child exits, gives up after kDrainMs of quiet. */
bool Process::wait_readable(int fd, bool *done) {
	for (;;) {
		pollfd p[2] = {{fd, POLLIN, 0}, {wake_[0], POLLIN, 0}};
		const int rc = ::poll(p, *done ? 1 : 2, *done ? kDrainMs : -1);
		if (rc < 0) {
			if (errno == EINTR)
				continue;
			return false;
		}
		if (rc == 0)
			return false; /* quiet after exit */
		if (p[0].revents)
			return true;
		if (!*done && p[1].revents)
			*done = true;
	}
}

void Process::read_loop(int fd) {
	Framer f;
	std::string msg;
	char buf[65536];
	bool done = false;
	while (wait_readable(fd, &done)) {
		const ssize_t n = ::read(fd, buf, sizeof buf);
		if (n < 0 && (errno == EINTR || errno == EAGAIN))
			continue;
		if (n <= 0)
			break;
		f.feed(buf, size_t(n));
		while (f.next(&msg))
			on_message_(*this, std::move(msg));
	}
	::close(fd);
}

void Process::drain_loop(int fd) {
	char buf[4096];
	bool done = false;
	while (wait_readable(fd, &done)) {
		const ssize_t n = ::read(fd, buf, sizeof buf);
		if (n < 0 && (errno == EINTR || errno == EAGAIN))
			continue;
		if (n <= 0)
			break;
		add_stderr(buf, size_t(n));
	}
	::close(fd);
}

void Process::write_loop(int fd) {
	std::string msg;
	while (next_out(&msg))
		if (!write_all(fd, msg))
			break;
	::close(fd); /* EOF tells the server to exit */
}

} // namespace pyc::lsp

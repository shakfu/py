// SPDX-License-Identifier: MIT
/* process_win.cpp -- Process backend: CreateProcessW, anonymous pipes, and a
 * job object that holds the server's process tree (cmd.exe and its child). */
#include "lsp/process.h"

#include "lsp/framing.h"

#include <filesystem>
#include <thread>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

namespace pyc::lsp {

namespace {

std::wstring widen(const std::string &s) {
	if (s.empty())
		return {};
	const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0);
	std::wstring w(size_t(n), L'\0');
	MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), &w[0], n);
	return w;
}

std::string narrow(const std::wstring &w) {
	if (w.empty())
		return {};
	const int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), nullptr, 0, nullptr, nullptr);
	std::string s(size_t(n), '\0');
	WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), &s[0], n, nullptr, nullptr);
	return s;
}

std::string error_text(DWORD e) {
	wchar_t *buf = nullptr;
	const DWORD n = FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM |
									   FORMAT_MESSAGE_IGNORE_INSERTS,
								   nullptr, e, 0, (LPWSTR)&buf, 0, nullptr);
	std::string s = n ? narrow(std::wstring(buf, n)) : "error " + std::to_string(e);
	if (buf)
		LocalFree(buf);
	while (!s.empty() && (s.back() == '\n' || s.back() == '\r' || s.back() == '.'))
		s.pop_back();
	return s;
}

std::wstring env(const wchar_t *name) {
	const DWORD n = GetEnvironmentVariableW(name, nullptr, 0);
	if (n == 0)
		return {};
	std::wstring v(n, L'\0');
	v.resize(GetEnvironmentVariableW(name, &v[0], n));
	return v;
}

std::string comspec() {
	const std::wstring c = env(L"ComSpec");
	return c.empty() ? "C:\\Windows\\System32\\cmd.exe" : narrow(c);
}

/* MSVCRT argument quoting. */
void append_quoted(std::string &out, const std::string &arg) {
	if (!arg.empty() && arg.find_first_of(" \t\n\v\"") == std::string::npos) {
		out += arg;
		return;
	}
	out += '"';
	for (size_t i = 0;; ++i) {
		size_t slashes = 0;
		for (; i < arg.size() && arg[i] == '\\'; ++i)
			++slashes;
		if (i == arg.size()) {
			out.append(slashes * 2, '\\');
			break;
		}
		out.append(arg[i] == '"' ? slashes * 2 + 1 : slashes, '\\');
		out += arg[i];
	}
	out += '"';
}

/* The argument after cmd.exe's /c goes in raw between quotes, which /s strips. */
std::string command_line(const std::vector<std::string> &argv) {
	std::string out;
	for (size_t i = 0; i < argv.size(); ++i) {
		if (i)
			out += ' ';
		if (i > 0 && argv[i - 1] == "/c")
			out += '"' + argv[i] + '"';
		else
			append_quoted(out, argv[i]);
	}
	return out;
}

/* Same servers, in the same order, as the POSIX auto script. */
struct Server {
	const char *name;
	const char *arg; /* nullptr = none */
};
const Server kServers[] = {{"pylsp", nullptr},
						   {"basedpyright-langserver", "--stdio"},
						   {"pyright-langserver", "--stdio"},
						   {"jedi-language-server", nullptr},
						   {"ty", "server"}};

/* npm installs .cmd shims, which only cmd.exe runs. */
std::vector<std::string> find_server() {
	namespace fs = std::filesystem;
	const std::wstring path = env(L"PATH");
	for (const Server &s : kServers) {
		for (size_t a = 0; a < path.size();) {
			size_t b = path.find(L';', a);
			if (b == std::wstring::npos)
				b = path.size();
			std::wstring dir = path.substr(a, b - a);
			a = b + 1;
			if (dir.size() >= 2 && dir.front() == L'"' && dir.back() == L'"')
				dir = dir.substr(1, dir.size() - 2);
			if (dir.empty())
				continue;
			for (const wchar_t *ext : {L".exe", L".cmd", L".bat"}) {
				const fs::path p = fs::path(dir) / (widen(s.name) + ext);
				std::error_code ec;
				if (!fs::is_regular_file(p, ec))
					continue;
				const std::string exe = narrow(p.wstring());
				if (ext[1] == L'e') {
					std::vector<std::string> argv{exe};
					if (s.arg)
						argv.push_back(s.arg);
					return argv;
				}
				return {comspec(), "/d", "/s", "/c", '"' + exe + '"' + (s.arg ? std::string(" ") + s.arg : "")};
			}
		}
	}
	return {};
}

void close_handle(HANDLE &h) {
	if (h)
		CloseHandle(h);
	h = nullptr;
}

} // namespace

std::vector<std::string> shell_command(const std::string &command) {
	if (command == "auto")
		return find_server();
	return {comspec(), "/d", "/s", "/c", command};
}

bool supported() { return true; }
int current_pid() { return int(GetCurrentProcessId()); }

/* No graceful signal reaches a windowless process: the first stage only waits,
 * so the server gets the same 4 s as on POSIX. */
void Process::terminate_locked(bool force) {
	if (exited_ || !force)
		return;
	if (!job_) { /* not spawned yet */
		doomed_ = true;
		return;
	}
	TerminateJobObject(job_, 1);
}

void Process::run() {
	if (argv_.empty()) {
		mark_exited();
		report_exit("no Python language server found on PATH "
					"(pylsp, basedpyright, pyright, jedi-language-server, ty)");
		return;
	}
	SECURITY_ATTRIBUTES sa{sizeof sa, nullptr, TRUE};
	HANDLE in_r = nullptr, in_w = nullptr, out_r = nullptr, out_w = nullptr, err_r = nullptr, err_w = nullptr;
	HANDLE job = nullptr;
	PROCESS_INFORMATION pi{};
	std::string why;
	JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
	limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
	SIZE_T attr_size = 0;
	InitializeProcThreadAttributeList(nullptr, 1, 0, &attr_size);
	std::vector<char> attr_buf(attr_size);
	auto attrs = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(attr_buf.data());
	bool attrs_ready = false;

	if (!CreatePipe(&in_r, &in_w, &sa, 0) || !CreatePipe(&out_r, &out_w, &sa, 0) ||
		!CreatePipe(&err_r, &err_w, &sa, 0)) {
		why = "pipe: " + error_text(GetLastError());
	} else if (!(job = CreateJobObjectW(nullptr, nullptr)) ||
			   !SetInformationJobObject(job, JobObjectExtendedLimitInformation, &limits, sizeof limits)) {
		why = "job object: " + error_text(GetLastError());
	} else {
		for (HANDLE h : {in_w, out_r, err_r})
			SetHandleInformation(h, HANDLE_FLAG_INHERIT, 0);
		/* The child inherits these three only, not handles other threads made inheritable. */
		HANDLE inherit[3] = {in_r, out_w, err_w};
		attrs_ready = InitializeProcThreadAttributeList(attrs, 1, 0, &attr_size);
		if (!attrs_ready || !UpdateProcThreadAttribute(attrs, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, inherit,
													   sizeof inherit, nullptr, nullptr)) {
			why = "process attributes: " + error_text(GetLastError());
		} else {
			STARTUPINFOEXW si{};
			si.StartupInfo.cb = sizeof si;
			si.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
			si.StartupInfo.hStdInput = in_r;
			si.StartupInfo.hStdOutput = out_w;
			si.StartupInfo.hStdError = err_w;
			si.lpAttributeList = attrs;
			const std::wstring app = widen(argv_[0]);
			std::wstring cmd = widen(command_line(argv_));
			/* Suspended until it is in the job, so no grandchild escapes it. */
			if (!CreateProcessW(app.c_str(), &cmd[0], nullptr, nullptr, TRUE,
								CREATE_SUSPENDED | CREATE_NO_WINDOW | EXTENDED_STARTUPINFO_PRESENT, nullptr, nullptr,
								&si.StartupInfo, &pi)) {
				why = "cannot start " + argv_[0] + ": " + error_text(GetLastError());
			} else if (!AssignProcessToJobObject(job, pi.hProcess)) {
				why = "job object: " + error_text(GetLastError());
				TerminateProcess(pi.hProcess, 1);
				close_handle(pi.hProcess);
			} else {
				ResumeThread(pi.hThread);
			}
			close_handle(pi.hThread);
		}
	}
	if (attrs_ready)
		DeleteProcThreadAttributeList(attrs);
	close_handle(in_r);
	close_handle(out_w);
	close_handle(err_w);
	if (!why.empty()) {
		close_handle(in_w);
		close_handle(out_r);
		close_handle(err_r);
		close_handle(job);
		mark_exited();
		report_exit(why);
		return;
	}
	{
		std::lock_guard<std::mutex> l(m_);
		proc_ = pi.hProcess;
		job_ = job;
		if (doomed_)
			terminate_locked(true);
	}
	std::thread writer(&Process::write_loop, this, (void *)in_w);
	std::thread drain(&Process::drain_loop, this, (void *)err_r);
	std::thread reader(&Process::read_loop, this, (void *)out_r);

	WaitForSingleObject(pi.hProcess, INFINITE);
	DWORD code = 0;
	const bool have_code = GetExitCodeProcess(pi.hProcess, &code);
	/* Leftover children hold the pipes open; once they are gone the reads end
	 * after the buffered output. */
	TerminateJobObject(job, 1);
	mark_exited();
	reader.join();
	drain.join();
	writer.join();
	{
		std::lock_guard<std::mutex> l(m_);
		proc_ = nullptr;
		job_ = nullptr;
	}
	close_handle(pi.hProcess);
	close_handle(job);
	report_exit(have_code ? "exited with status " + std::to_string(code) : std::string("exited"));
}

void Process::read_loop(void *h) {
	Framer f;
	std::string msg;
	char buf[65536];
	DWORD n = 0;
	while (ReadFile(h, buf, sizeof buf, &n, nullptr) && n > 0) {
		f.feed(buf, size_t(n));
		while (f.next(&msg))
			on_message_(*this, std::move(msg));
	}
	CloseHandle(h);
}

void Process::drain_loop(void *h) {
	char buf[4096];
	DWORD n = 0;
	while (ReadFile(h, buf, sizeof buf, &n, nullptr) && n > 0)
		add_stderr(buf, size_t(n));
	CloseHandle(h);
}

void Process::write_loop(void *h) {
	std::string msg;
	while (next_out(&msg)) {
		size_t done = 0;
		DWORD n = 0;
		while (done < msg.size() && WriteFile(h, msg.data() + done, DWORD(msg.size() - done), &n, nullptr))
			done += n;
		if (done < msg.size())
			break;
	}
	CloseHandle(h); /* EOF tells the server to exit */
}

} // namespace pyc::lsp

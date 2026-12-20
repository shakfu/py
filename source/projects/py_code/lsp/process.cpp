// SPDX-License-Identifier: MIT
/* process.cpp -- Process logic shared by every backend: the outbound queue,
 * the stop timer, the stderr tail. */
#include "lsp/process.h"

#include "lsp/framing.h"

#include <chrono>
#include <thread>

namespace pyc::lsp {

namespace {

std::atomic<int> g_live{0};
std::atomic<int> g_running{0};

const size_t kTailLines = 20;
const size_t kMaxLine = 1000;

} // namespace

int Process::live() { return g_live.load(); }
int Process::running() { return g_running.load(); }

std::shared_ptr<Process> Process::start(std::vector<std::string> argv, MessageFn on_message, ExitFn on_exit) {
	std::shared_ptr<Process> p(new Process);
	g_live.fetch_add(1);
	p->argv_ = std::move(argv);
	p->on_message_ = std::move(on_message);
	p->on_exit_ = std::move(on_exit);
	g_running.fetch_add(1);
	try {
		std::thread([p] { p->run(); }).detach();
	} catch (const std::exception &e) {
		p->mark_exited();
		p->report_exit(std::string("cannot start thread: ") + e.what());
	}
	return p;
}

Process::~Process() { g_live.fetch_sub(1); }

void Process::send(const std::string &json_text) {
	{
		std::lock_guard<std::mutex> l(m_);
		if (closing_)
			return;
		out_.push_back(encode(json_text));
	}
	cv_.notify_all();
}

void Process::stop(const std::vector<std::string> &last) {
	{
		std::lock_guard<std::mutex> l(m_);
		if (stopping_)
			return;
		stopping_ = true;
		if (!closing_)
			for (const std::string &m : last)
				out_.push_back(encode(m));
		closing_ = true;
	}
	cv_.notify_all();
	auto self = shared_from_this();
	try {
		std::thread([self] { self->kill_later(); }).detach();
	} catch (const std::exception &) {
		std::lock_guard<std::mutex> l(m_);
		terminate_locked(true);
	}
}

std::string Process::stderr_tail() const {
	std::lock_guard<std::mutex> l(m_);
	std::string s;
	for (const std::string &line : tail_)
		s += line + "\n";
	s += partial_;
	while (!s.empty() && s.back() == '\n')
		s.pop_back();
	return s;
}

void Process::kill_later() {
	std::unique_lock<std::mutex> l(m_);
	auto gone = [this] { return exited_.load(); };
	if (cv_.wait_for(l, std::chrono::seconds(2), gone))
		return;
	terminate_locked(false);
	if (cv_.wait_for(l, std::chrono::seconds(2), gone))
		return;
	terminate_locked(true);
}

bool Process::next_out(std::string *msg) {
	std::unique_lock<std::mutex> l(m_);
	cv_.wait(l, [this] { return !out_.empty() || closing_ || exited_; });
	if (exited_ || out_.empty())
		return false;
	*msg = std::move(out_.front());
	out_.pop_front();
	return true;
}

void Process::add_stderr(const char *p, size_t n) {
	std::lock_guard<std::mutex> l(m_);
	for (size_t i = 0; i < n; ++i) {
		if (p[i] == '\n') {
			tail_.push_back(std::move(partial_));
			partial_.clear();
			if (tail_.size() > kTailLines)
				tail_.pop_front();
		} else if (partial_.size() < kMaxLine && p[i] != '\r') {
			partial_ += p[i];
		}
	}
}

void Process::mark_exited() {
	{
		std::lock_guard<std::mutex> l(m_);
		exited_ = true;
	}
	cv_.notify_all();
}

void Process::report_exit(const std::string &reason) {
	on_exit_(reason);
	g_running.fetch_sub(1);
}

} // namespace pyc::lsp

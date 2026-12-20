// SPDX-License-Identifier: MIT
/* Client against lsp/process_none.cpp (PYC_LSP=OFF): every server fails at once. */
#include "lsp/client.h"
#include "lsp/process.h"

#include "test.h"

#include <chrono>
#include <thread>

using namespace pyc::lsp;

namespace {
template <class Pred> bool wait_for(Pred pred) {
	const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(5);
	for (;;) {
		poll();
		if (pred())
			return true;
		if (std::chrono::steady_clock::now() > end)
			return false;
		std::this_thread::sleep_for(std::chrono::milliseconds(5));
	}
}
} // namespace

TEST(lsp_none_fails) {
	CHECK(!supported());
	CHECK(current_pid() > 0);
	{
		auto doc = Document::open("auto", "", "/tmp/a.py");
		doc->set_text("x = 1\n", 1);
		CHECK(wait_for([&] { return doc->state() == State::Failed; }));
		CHECK(doc->error().find("not supported") != std::string::npos);
		CHECK(!doc->complete(0, [](int, std::vector<mxc::CompletionItem>) {}));
	}
	shutdown_all();
	CHECK(wait_for([] { return Process::running() == 0 && Process::live() == 0; }));
}

// SPDX-License-Identifier: MIT
/* python_env_test.cpp -- bundled_python against fake bundle layouts. */

#include "test.h"

#include "core/python_env.h"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>

using namespace pyc;
using std::string;
namespace fs = std::filesystem;

namespace {

/* A fresh <tmp>/py_code_env_<n>/pkg path; the package root of the fake layout. */
string fresh_package() {
	static int serial = 0;
	const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
	const fs::path dir = fs::temp_directory_path() / ("py_code_env_" + std::to_string(stamp) + "_" + std::to_string(++serial));
	fs::remove_all(dir);
	CHECK(fs::create_directories(dir));
	return (dir / "pkg").generic_string();
}

void mkdirs(const string &p) { fs::create_directories(p); }

void touch(const string &p, bool exe) {
	mkdirs(p.substr(0, p.find_last_of('/')));
	std::ofstream(p) << "#!/bin/sh\n";
	const auto x = fs::perms::owner_exec | fs::perms::group_exec | fs::perms::others_exec;
	fs::permissions(p, x, exe ? fs::perm_options::add : fs::perm_options::remove);
}

const char *kFw = "/Python.framework/Versions/Current/bin/python3";

} // namespace

TEST(python_env_missing_bundle) {
	CHECK(bundled_python("").empty());
	CHECK(bundled_python("/nonexistent/py.mxo").empty());
}

TEST(python_env_local_build) {
	const string b = fresh_package() + "/externals/py.mxo";
	mkdirs(b + "/Contents/MacOS");
	CHECK(bundled_python(b).empty());
}

TEST(python_env_stubs) {
	const string b = fresh_package() + "/externals/py.mxo";
	mkdirs(b + "/Contents/Resources/stubs");
	const PythonEnv e = bundled_python(b);
	CHECK_EQ(e.executable, string());
	CHECK_EQ(e.paths.size(), size_t(1));
	if (e.paths.size() == 1)
		CHECK_EQ(e.paths[0], b + "/Contents/Resources/stubs");
}

TEST(python_env_framework_ext) {
	const string b = fresh_package() + "/externals/py.mxo";
	const string res = b + "/Contents/Resources";
	mkdirs(res + "/stubs");
	touch(res + kFw, true);
	mkdirs(res + "/lib/python3.13/site-packages"); /* ignored: the interpreter knows its own */
	const PythonEnv e = bundled_python(b);
	CHECK_EQ(e.executable, res + kFw);
	CHECK_EQ(e.paths.size(), size_t(1));
}

/* Windows has no execute bit to clear. */
#ifndef _WIN32
TEST(python_env_framework_ext_not_executable) {
	const string b = fresh_package() + "/externals/py.mxo";
	touch(b + "/Contents/Resources" + kFw, false);
	CHECK_EQ(bundled_python(b).executable, string());
}
#endif

TEST(python_env_framework_pkg) {
	const string pkg = fresh_package();
	const string b = pkg + "/externals/py.mxo";
	mkdirs(b + "/Contents/MacOS");
	touch(pkg + "/support" + kFw, true);
	CHECK_EQ(bundled_python(b).executable, pkg + "/support" + kFw);
	CHECK_EQ(bundled_python(b + "/").executable, pkg + "/support" + kFw);
}

TEST(python_env_shared_or_static_ext) {
	const string b = fresh_package() + "/externals/py.mxo";
	const string lib = b + "/Contents/Resources/lib";
	mkdirs(lib + "/python3.14/site-packages");
	mkdirs(lib + "/python3.13/site-packages");
	mkdirs(lib + "/python3.12"); /* no site-packages */
	mkdirs(lib + "/other/site-packages");
	const PythonEnv e = bundled_python(b);
	CHECK_EQ(e.executable, string());
	CHECK_EQ(e.paths.size(), size_t(2));
	if (e.paths.size() == 2) {
		CHECK_EQ(e.paths[0], lib + "/python3.13/site-packages");
		CHECK_EQ(e.paths[1], lib + "/python3.14/site-packages");
	}
}

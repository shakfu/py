// SPDX-License-Identifier: MIT
/* python_env.cpp -- see python_env.h. */

#include "core/python_env.h"

#include <algorithm>
#include <filesystem>

namespace pyc {

namespace {

namespace fs = std::filesystem;

bool is_dir(const std::string &p) {
	std::error_code ec;
	return fs::is_directory(p, ec);
}

bool is_exe(const std::string &p) {
	std::error_code ec;
	const fs::file_status s = fs::status(p, ec);
	const auto x = fs::perms::owner_exec | fs::perms::group_exec | fs::perms::others_exec;
	return !ec && fs::is_regular_file(s) && (s.permissions() & x) != fs::perms::none;
}

std::string parent(std::string p) {
	while (p.size() > 1 && p.back() == '/')
		p.pop_back();
	const size_t i = p.find_last_of('/');
	return i == std::string::npos || i == 0 ? "/" : p.substr(0, i);
}

/* <lib>/python3.*\/site-packages, sorted so the result is stable. */
std::vector<std::string> site_packages(const std::string &lib) {
	std::vector<std::string> out;
	std::error_code ec;
	for (fs::directory_iterator it(lib, ec), end; !ec && it != end; it.increment(ec)) {
		const std::string name = it->path().filename().string();
		const std::string sp = lib + "/" + name + "/site-packages";
		if (name.rfind("python3", 0) == 0 && is_dir(sp))
			out.push_back(sp);
	}
	std::sort(out.begin(), out.end());
	return out;
}

} // namespace

PythonEnv bundled_python(const std::string &bundle) {
	PythonEnv env;
	if (bundle.empty() || !is_dir(bundle))
		return env;
	const std::string res = bundle + "/Contents/Resources";
	const std::string fw = "/Python.framework/Versions/Current/bin/python3";
	if (is_dir(res + "/stubs"))
		env.paths.push_back(res + "/stubs");
	if (is_exe(res + fw))
		env.executable = res + fw;
	else if (is_exe(parent(parent(bundle)) + "/support" + fw))
		env.executable = parent(parent(bundle)) + "/support" + fw;
	else
		for (auto &sp : site_packages(res + "/lib"))
			env.paths.push_back(sp);
	return env;
}

} // namespace pyc

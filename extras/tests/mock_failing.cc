// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <fmt/format.h>
#include <cov/app/path.hh>

// Stands in for a gcov or llvm-cov which cannot read its input: complains on
// stderr, prints nothing on stdout and fails.
int main(int argc, char* argv[]) {
	auto const progname = argc > 0 ? cov::app::get_u8path(cov::app::make_u8path(argv[0]).filename()) : "tool";
	fmt::print(stderr, "{}: simulated failure\n", progname);
	return 3;
}

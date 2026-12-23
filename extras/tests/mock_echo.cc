// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <charconv>
#include <generator>
#include <iostream>
#include <string_view>

using namespace std::literals;

std::generator<std::string_view> args(int argc, char** argv) {
	for (int arg = 1; arg < argc; ++arg) {
		co_yield std::string_view{argv[arg]};
	}
}

struct params {
	bool use_cerr{false};
	int retval{0};
};

params params_from(int argc, char** argv) {
	params result{};

	for (auto const arg : args(argc, argv)) {
		if (arg == "--stderr"sv) {
			result.use_cerr = true;
			continue;
		}
		if (arg == "--error") {
			result.retval = 2;
			continue;
		}
	}

	return result;
}

int main(int argc, char** argv) {
	auto const params = params_from(argc, argv);
	if (params.use_cerr) {
		std::cerr << std::cin.rdbuf();
	} else {
		std::cout << std::cin.rdbuf();
	}

	return params.retval;
}

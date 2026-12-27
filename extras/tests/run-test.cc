// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <gtest/gtest.h>
#include <algorithm>
#include <array>
#include <cov/app/run.hh>
#include <cstdint>
#include <dirs.hh>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#ifdef WIN32
#define EXE_EXT ".exe"
#else
#define EXE_EXT
#endif

namespace cov::app::testing {
	using namespace ::std::literals;

	namespace {
		struct arguments {
			explicit arguments(std::span<std::string> stg) {
				mem_.reserve(stg.size());
				std::transform(stg.begin(), stg.end(), std::back_inserter(mem_), [](auto& s) { return s.data(); });
			}

			operator ::args::arglist() noexcept { return {static_cast<unsigned>(mem_.size()), mem_.data()}; }

		public:
			std::vector<char*> mem_;
		};
	}  // namespace

	TEST(mocks, can_find_echo) {
		auto const echo = platform::find_program(std::array{"echo-input"s}, ::testing::dirs::mocks());
		ASSERT_TRUE(echo);

		char echoed[] = "ala ma kota";
		auto const echoed_data = reinterpret_cast<std::byte*>(echoed);
		auto const echoed_bytes = std::vector(echoed_data, echoed_data + std::size(echoed) - 1);

		std::vector args_stderr{"--stderr"s};
		std::vector args_retval{"--error"s};

		auto capture = platform::run(*echo, {}, echoed_bytes);
		ASSERT_EQ(capture.return_code, 0);
		ASSERT_TRUE(capture.error.empty());
		ASSERT_EQ(capture.output, echoed_bytes);

		capture = platform::run(*echo, arguments{args_stderr}, echoed_bytes);
		ASSERT_EQ(capture.return_code, 0);
		ASSERT_EQ(capture.error, echoed_bytes);
		ASSERT_TRUE(capture.output.empty());

		auto const retval = platform::call(*echo, arguments{args_retval}, echoed_bytes);
		ASSERT_EQ(retval, 2);
	}

	TEST(mocks, can_find_echo_cwd) {
		auto const echo = platform::find_program(std::array{"echo-input"s}, ::testing::dirs::mocks());
		ASSERT_TRUE(echo);

		char echoed[] = "ala ma kota";
		auto const echoed_data = reinterpret_cast<std::byte*>(echoed);
		auto const echoed_bytes = std::vector(echoed_data, echoed_data + std::size(echoed) - 1);

		std::vector args_stderr{"--stderr"s};
		std::vector args_retval{"--error"s};

		auto capture = platform::run(*echo, {}, ::testing::dirs::mocks(), echoed_bytes);
		ASSERT_EQ(capture.return_code, 0);
		ASSERT_TRUE(capture.error.empty());
		ASSERT_EQ(capture.output, echoed_bytes);

		capture = platform::run(*echo, arguments{args_stderr}, ::testing::dirs::mocks(), echoed_bytes);
		ASSERT_EQ(capture.return_code, 0);
		ASSERT_EQ(capture.error, echoed_bytes);
		ASSERT_TRUE(capture.output.empty());

		auto const retval = platform::call(*echo, arguments{args_retval}, ::testing::dirs::mocks(), echoed_bytes);
		ASSERT_EQ(retval, 2);
	}

	TEST(mocks, passes_arguments_unchanged) {
		auto const observable = platform::find_program(std::array{"ctest"s}, ::testing::dirs::mocks());
		ASSERT_TRUE(observable);

		std::vector args{"a b"s, ""s, R"("q")"s, R"(c:\dir\)"s, R"(a b\)"s, R"(x\"y)"s, "last"s};
		std::string expected{};
		for (auto const& arg : args)
			expected += "  - " + arg + "\n";

		auto const capture = platform::run(*observable, arguments{args});
		ASSERT_EQ(capture.return_code, 0);
		std::string text{reinterpret_cast<char const*>(capture.error.data()), capture.error.size()};
		std::erase(text, '\r');
		ASSERT_NE(std::string::npos, text.find("arguments:\n" + expected)) << text;
	}

	TEST(mocks, cannot_find_echo2) {
		auto const echo = platform::find_program(std::array{"echo-input-too"s}, ::testing::dirs::mocks());
		ASSERT_FALSE(echo);
	}

	// platform::call does not capture anything, so whatever the child prints
	// must end up in our own stderr, even when it is not a console
	class call_stderr : public ::testing::TestWithParam<std::string_view> {};

	TEST_P(call_stderr, reaches_parent) {
		auto const observable = platform::find_program(std::array{"ctest"s}, ::testing::dirs::mocks());
		ASSERT_TRUE(observable);
		// not a real ctest from the PATH
		ASSERT_EQ(observable->parent_path(), ::testing::dirs::mocks());

		auto const bytes = std::as_bytes(std::span{GetParam()});
		std::vector<std::byte> const input{bytes.begin(), bytes.end()};

		::testing::internal::CaptureStderr();
		auto const retval = platform::call(*observable, {}, input);
		auto const err = ::testing::internal::GetCapturedStderr();

		EXPECT_EQ(retval, 0);
		EXPECT_NE(err.find("Inside observable"sv), std::string::npos) << "stderr: `" << err << "`";
	}

	INSTANTIATE_TEST_SUITE_P(input, call_stderr, ::testing::Values(""sv, "ala ma kota"sv));
}  // namespace cov::app::testing

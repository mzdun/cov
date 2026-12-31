// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <gtest/gtest.h>
#include <cov/io/functions.hh>
#include <cov/io/lines.hh>
#include <cov/report.hh>
#include <limits>
#include <string>
#include <string_view>
#include <vector>
#include "setup.hh"
#include "test_stream.hh"

namespace cov::testing {
	using namespace std::literals;

	namespace {
		constexpr auto max_run = (1u << 31) - 1;
		constexpr auto max_u32 = std::numeric_limits<uint32_t>::max();
		constexpr io::v1::coverage nulls(unsigned value) { return {.value = value & max_run, .is_null = 1u}; }
		constexpr io::v1::coverage count(unsigned value) { return {.value = value & max_run, .is_null = 0u}; }

		std::string bytes(std::vector<uint32_t> const& items) {
			std::string result{};
			for (auto const item : items) {
				for (auto shift : {0, 8, 16, 24})
					result.push_back(static_cast<char>((item >> shift) & 0xFF));
			}
			return result;
		}

		template <typename Object, typename Handler>
		ref_ptr<Object> load_with(std::string_view payload) {
			std::error_code ec{};
			auto const result = Handler{}.load(git::oid{}, git::bytes{payload}, ec);
			EXPECT_EQ(!result, !!ec);
			if (!result) {
				EXPECT_EQ(ec, io::errc::bad_syntax);
				return {};
			}
			return as_a<Object>(ref_ptr{borrow(static_cast<object*>(result.get()))});
		}

		auto load_lines(std::string_view payload) { return load_with<line_coverage, io::handlers::lines>(payload); }
		auto load_functions(std::string_view payload) {
			return load_with<function_coverage, io::handlers::functions>(payload);
		}
	}  // namespace

	struct lines_test {
		std::string_view title{};
		uint32_t line_count{};
		std::vector<io::v1::coverage> lines{};
		std::vector<uint32_t> payload{};
		// if different from the lines
		std::vector<io::v1::coverage> loaded{};

		friend std::ostream& operator<<(std::ostream& out, lines_test const& test) { return out << test.title; }
	};

	class lines_payload : public ::testing::TestWithParam<lines_test> {};

	TEST_P(lines_payload, store_and_load) {
		auto const& [_, line_count, lines, items, loaded] = GetParam();
		auto const expected = bytes(items);

		std::string actual{};
		ASSERT_TRUE(io::handlers::lines{}.store(cov::line_coverage::create(line_count, std::vector{lines}), actual));
		ASSERT_EQ(expected, actual);

		auto const obj = load_lines(actual);
		ASSERT_TRUE(obj);
		ASSERT_EQ(line_count, obj->line_count());
		auto const coverage = obj->coverage();
		ASSERT_EQ(loaded.empty() ? lines : loaded, (std::vector<io::v1::coverage>{coverage.begin(), coverage.end()}));
	}

	static lines_test const lines_tests[] = {
	    {"empty file"sv, 0, {}, {0}},
	    {"nothing relevant"sv, 10, {}, {10}},
	    {"example from the docs"sv, 10, {nulls(3), count(2), count(0)}, {10, 0x8000'0003, 2, 0}},
	    {"first line"sv, 1, {count(5)}, {1, 5}},
	    {"largest count"sv, 1, {count(max_run)}, {1, 0x7FFF'FFFF}},
	    {"byte order"sv, 0x0102'0304, {count(0x0506'0708)}, {0x0102'0304, 0x0506'0708}},
	    {"long run"sv, max_u32, {nulls(max_run), nulls(7), count(1)}, {max_u32, 0xFFFF'FFFF, 0x8000'0007, 1}},
	    {"tail of nulls"sv, 10, {count(1), nulls(9)}, {10, 1}, {count(1)}},
	    {"split runs"sv,
	     10,
	     {nulls(1), nulls(0), nulls(2), count(1), nulls(0), count(2)},
	     {10, 0x8000'0003, 1, 2},
	     {nulls(3), count(1), count(2)}},
	};

	INSTANTIATE_TEST_SUITE_P(tests, lines_payload, ::testing::ValuesIn(lines_tests));

	TEST(lines_payload, exact_bytes) {
		std::string actual{};
		ASSERT_TRUE(io::handlers::lines{}.store(cov::line_coverage::create(0x0102, {nulls(3), count(2)}), actual));
		ASSERT_EQ("\x02\x01\x00\x00\x03\x00\x00\x80\x02\x00\x00\x00"sv, actual);
	}

	TEST(lines_payload, bad_data) {
		EXPECT_FALSE(load_lines({}));
		EXPECT_FALSE(load_lines("\0\0\0"sv));
		EXPECT_FALSE(load_lines("\1\0\0\0\1\0"sv));
		// past the end
		EXPECT_FALSE(load_lines(bytes({0, 1})));
		EXPECT_FALSE(load_lines(bytes({3, 0x8000'0003, 1})));
		EXPECT_FALSE(load_lines(bytes({1, 0xFFFF'FFFF, 0xFFFF'FFFF, 0x8000'0002, 1})));
		// not the shortest
		EXPECT_FALSE(load_lines(bytes({10, 0x8000'0000, 1})));
		EXPECT_FALSE(load_lines(bytes({10, 0x8000'0001, 0x8000'0002, 1})));
		EXPECT_FALSE(load_lines(bytes({10, 1, 0x8000'0009})));
	}

	TEST(lines_payload, more_lines_than_line_count) {
		std::string ignored{};
		ASSERT_FALSE(io::handlers::lines{}.store(cov::line_coverage::create(1, {count(1), count(1)}), ignored));
		ASSERT_FALSE(io::handlers::lines{}.store(cov::function_coverage::create({}), ignored));
	}

	namespace {
		constexpr auto two_functions =
		    // strings
		    "\x05\x00\x00\x00\x04\x00\x00\x00"
		    // entries
		    "\x09\x00\x00\x00\x07\x00\x00\x00\x02\x00\x00\x00"
		    // strings
		    "\x00"
		    "_Z3foov\x00"
		    "foo()\x00"
		    "\x00"
		    // _Z3foov
		    "\x01\x00\x00\x00\x09\x00\x00\x00"
		    "\x04\x03\x02\x01"
		    "\x02\x00\x00\x00\x05\x00\x00\x00"
		    "\x04\x00\x00\x00\x01\x00\x00\x00"
		    // foo(), without the demangled name and the end
		    "\x09\x00\x00\x00\x00\x00\x00\x00"
		    "\x00\x00\x00\x00"
		    "\x0A\x00\x00\x00\x00\x00\x00\x00"
		    "\x00\x00\x00\x00\x00\x00\x00\x00"sv;

		// Offsets of the names in "\0a\0b\0"
		enum : uint32_t { NO_NAME = 0, A = 1, B = 3 };

		struct layout {
			std::vector<uint32_t> header{5, 2, 7, 7, 1};
			std::string strings{"\0a\0b\0\0\0\0"s};
			std::vector<uint32_t> entries{A, B, 1, 1, 1, 2, 1};

			std::string str() const { return bytes(header) + strings + bytes(entries); }
		};
	}  // namespace

	TEST(functions_payload, store_and_load) {
		// out of order and with a duplicate
		auto const functions = cov::function_coverage::builder{}
		                           .add("foo()"sv, {}, 0, {10, 0}, {})
		                           .add("_Z3foov"sv, "foo()"sv, 0x0102'0300, {2, 5}, {4, 1})
		                           .add("_Z3foov"sv, "foo()"sv, 4, {2, 5}, {4, 1})
		                           .extract();
		std::string actual{};
		ASSERT_TRUE(io::handlers::functions{}.store(functions, actual));
		ASSERT_EQ(two_functions, actual);

		auto const loaded = load_functions(actual);
		ASSERT_TRUE(loaded);
		ASSERT_EQ(2u, loaded->entries().size());
		auto const& first = *loaded->entries()[0];
		EXPECT_EQ("_Z3foov"sv, first.name());
		EXPECT_EQ("foo()"sv, first.demangled_name());
		EXPECT_EQ(0x0102'0304u, first.count());
		EXPECT_EQ((io::v1::text_pos{2, 5}), first.start());
		EXPECT_EQ((io::v1::text_pos{4, 1}), first.end());
		auto const& second = *loaded->entries()[1];
		EXPECT_EQ("foo()"sv, second.name());
		EXPECT_EQ(""sv, second.demangled_name());
		EXPECT_EQ(0u, second.count());
		EXPECT_EQ((io::v1::text_pos{10, 0}), second.start());
		EXPECT_EQ((io::v1::text_pos{0, 0}), second.end());
	}

	TEST(functions_payload, same_position) {
		auto const functions = cov::function_coverage::builder{}
		                           .add("b"sv, {}, max_u32, {1, 1}, {1, 9})
		                           .add("a"sv, {}, 1, {1, 1}, {1, 9})
		                           .add("b"sv, {}, 2, {1, 1}, {1, 9})
		                           .extract();
		std::string actual{};
		ASSERT_TRUE(io::handlers::functions{}.store(functions, actual));
		auto const loaded = load_functions(actual);
		ASSERT_TRUE(loaded);
		ASSERT_EQ(2u, loaded->entries().size());
		EXPECT_EQ("a"sv, loaded->entries()[0]->name());
		EXPECT_EQ(1u, loaded->entries()[0]->count());
		EXPECT_EQ("b"sv, loaded->entries()[1]->name());
		EXPECT_EQ(max_u32, loaded->entries()[1]->count());
	}

	TEST(functions_payload, not_stored) {
		std::string ignored{};
		// there is no object, if there are no functions
		EXPECT_FALSE(io::handlers::functions{}.store(cov::function_coverage::create({}), ignored));
		EXPECT_FALSE(io::handlers::functions{}.store(cov::line_coverage::create(1, {}), ignored));
		EXPECT_FALSE(io::handlers::functions{}.store(
		    cov::function_coverage::builder{}.add("a"sv, {}, 1, {0, 1}, {1, 1}).extract(), ignored));
	}

	TEST(functions_payload, layouts_from_the_future) {
		ASSERT_TRUE(load_functions(layout{}.str()));

		// a longer header, longer entries and new blocks around the entries
		auto const text =
		    bytes({7, 2, 10, 9, 2, 0xAAAA'AAAA, 0xBBBB'BBBB}) + layout{}.strings +
		    bytes({0xCCCC'CCCC, A, B, 1, 1, 1, 2, 1, 77, 78, B, NO_NAME, 3, 4, 5, 6, 7, 79, 80, 0xDDDD'DDDD});
		auto const loaded = load_functions(text);
		ASSERT_TRUE(loaded);
		ASSERT_EQ(2u, loaded->entries().size());
		EXPECT_EQ("a"sv, loaded->entries()[0]->name());
		auto const& last = *loaded->entries()[1];
		EXPECT_EQ("b"sv, last.name());
		EXPECT_EQ(""sv, last.demangled_name());
		EXPECT_EQ(3u, last.count());
		EXPECT_EQ((io::v1::text_pos{4, 5}), last.start());
		EXPECT_EQ((io::v1::text_pos{6, 7}), last.end());
	}

	TEST(functions_payload, bad_data) {
		EXPECT_FALSE(load_functions({}));
		EXPECT_FALSE(load_functions(bytes({5, 0, 5, 7})));
		EXPECT_FALSE(load_functions(layout{}.str() + "\0"s));

		auto const all = layout{}.str();
		for (size_t size = 0; size < all.size(); ++size)
			EXPECT_FALSE(load_functions(std::string_view{all}.substr(0, size))) << size;

		std::vector<uint32_t> const headers[] = {
		    {4, 3, 7, 7, 1},              // strings inside of the header
		    {5, 2, 6, 7, 1},              // entries inside of the strings
		    {5, 2, 7, 6, 1},              // too small entry
		    {5, 2, 7, 0, 1},              // no entry at all
		    {5, 2, 8, 7, 1},              // entries past the end
		    {5, 2, 15, 7, 0},             // even if there are none
		    {5, 2, 7, 7, 2},              // too many entries
		    {5, 2, 7, 8, 1},              // too large entry
		    {5, max_u32, 7, 7, 1},        // strings past the end
		    {max_u32, 2, 7, 7, 1},        // here as well
		    {5, 2, 7, max_u32, max_u32},  // must not wrap around
		    {5, 2, 7, 0x8000'0000, 2},    // same here
		    {5, 0, 7, 7, 1},              // names without strings
		};
		for (auto const& header : headers)
			EXPECT_FALSE(load_functions(layout{.header = header}.str())) << ::testing::PrintToString(header);

		std::vector<uint32_t> const entries[] = {
		    {2, B, 1, 1, 1, 2, 1},  // inside of a string
		    {A, 8, 1, 1, 1, 2, 1},  // name past the end
		    {A, max_u32, 1, 1, 1, 2, 1},
		    {A, B, 1, 0, 1, 2, 1},  // no start line
		};
		for (auto const& entry : entries)
			EXPECT_FALSE(load_functions(layout{.entries = entry}.str())) << ::testing::PrintToString(entry);

		// no NUL at the end of the strings
		EXPECT_FALSE(load_functions(layout{.strings = "\0a\0b\0\0\0c"s}.str()));

		std::vector<uint32_t> const two = {5, 2, 7, 7, 2};
		EXPECT_TRUE(load_functions(layout{.header = two, .entries = {A, B, 1, 1, 1, 2, 1, B, B, 1, 1, 1, 2, 1}}.str()));
		// not sorted
		EXPECT_FALSE(
		    load_functions(layout{.header = two, .entries = {B, B, 1, 1, 1, 2, 1, A, B, 1, 1, 1, 2, 1}}.str()));
		EXPECT_FALSE(
		    load_functions(layout{.header = two, .entries = {A, B, 1, 2, 1, 2, 1, A, B, 1, 1, 1, 2, 1}}.str()));
		// not merged
		EXPECT_FALSE(
		    load_functions(layout{.header = two, .entries = {A, B, 1, 1, 1, 2, 1, A, B, 2, 1, 1, 2, 1}}.str()));
	}
}  // namespace cov::testing

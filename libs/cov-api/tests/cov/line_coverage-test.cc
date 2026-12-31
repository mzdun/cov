// Copyright (c) 2022 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <gmock/gmock.h>
#include <gtest/gtest.h>
#include <cov/git2/bytes.hh>
#include <cov/io/read_stream.hh>
#include <cov/io/v1/db_object.hh>
#include <cov/io/v1/line_coverage.hh>
#include <vector>
#include "setup.hh"

namespace cov::testing {
	using namespace std::literals;
	class memory final : public write_stream {
	public:
		std::vector<std::byte> data{};

		bool opened() const noexcept final { return true; }
		size_t write(git::bytes block) final {
			auto const size = data.size();
			data.insert(data.end(), block.begin(), block.end());
			return data.size() - size;
		}

		std::string_view view() const noexcept { return {reinterpret_cast<char const*>(data.data()), data.size()}; }
	};

	struct line_coverage_impl : counted_impl<cov::line_coverage> {
		std::vector<io::v1::coverage> lines{};
		uint32_t count{};

		uint32_t line_count() const noexcept override { return count; }
		std::span<io::v1::coverage const> coverage() const noexcept override { return lines; }
	};

	TEST(line_coverage, load) {
		static constexpr auto s =
		    "lnes\x00\x00\x01\x00"
		    "\x00\x00\x00\x00"sv;
		io::bytes_read_stream stream{git::bytes{s.data(), s.size()}};

		io::v1::db_object dbo{};
		dbo.add_handler<io::v1::OBJECT::COVERAGE, io::v1::handlers::line_coverage>();

		std::error_code ec{};
		auto const result = dbo.load(git::oid{}, stream, ec);
		ASSERT_FALSE(ec) << "   Error: " << ec.message() << " (" << ec.category().name() << ')';
		ASSERT_TRUE(result);
		ASSERT_TRUE(result->is_object());
		auto const obj = static_cast<object const*>(result.get());
		ASSERT_EQ(obj_line_coverage, obj->type());
		auto const lines = as_a<cov::line_coverage>(obj);
		ASSERT_TRUE(lines);
		ASSERT_TRUE(lines->coverage().empty());
	}

	TEST(line_coverage, load_1) {
		static constexpr auto s =
		    "lnes\x00\x00\x01\x00"
		    "\x01\x00\x00\x00"
		    "\x20\x00\x00\x80"sv;
		io::bytes_read_stream stream{git::bytes{s.data(), s.size()}};

		io::v1::db_object dbo{};
		dbo.add_handler<io::v1::OBJECT::COVERAGE, io::v1::handlers::line_coverage>();

		std::error_code ec{};
		auto const result = dbo.load(git::oid{}, stream, ec);
		ASSERT_FALSE(ec) << "   Error: " << ec.message() << " (" << ec.category().name() << ')';

		ASSERT_TRUE(result);
		ASSERT_TRUE(result->is_object());
		auto const obj = static_cast<object const*>(result.get());

		ASSERT_EQ(obj_line_coverage, obj->type());
		auto const lines = as_a<cov::line_coverage>(obj);
		ASSERT_TRUE(lines);
		ASSERT_TRUE(lines->coverage().empty());
		ASSERT_EQ(33u, lines->line_count());
	}

	TEST(line_coverage, load_partial) {
		static constexpr auto s =
		    "lnes\x00\x00\x01\x00"
		    "\x02\x00\x00\x00"
		    "\x20\x00\x00\x80"sv;
		io::bytes_read_stream stream{git::bytes{s.data(), s.size()}};

		io::v1::db_object dbo{};
		dbo.add_handler<io::v1::OBJECT::COVERAGE, io::v1::handlers::line_coverage>();

		std::error_code ec{};
		auto const result = dbo.load(git::oid{}, stream, ec);
		ASSERT_FALSE(result);
		ASSERT_EQ(ec, io::errc::bad_syntax);
	}

	TEST(line_coverage, store) {
		static constexpr auto expected =
		    "lnes\x00\x00\x01\x00"
		    "\x00\x00\x00\x00"sv;
		memory stream{};

		io::v1::db_object dbo{};
		dbo.add_handler<io::v1::OBJECT::COVERAGE, io::v1::handlers::line_coverage>();

		auto const obj = make_ref<line_coverage_impl>();
		auto const result = dbo.store(obj, stream);
		ASSERT_TRUE(result);
		ASSERT_EQ(expected, stream.view());
	}

	TEST(line_coverage, store_1) {
		static constexpr auto expected =
		    "lnes\x00\x00\x01\x00"
		    "\x01\x00\x00\x00"
		    "\x20\x00\x00\x80"sv;
		memory stream{};

		io::v1::db_object dbo{};
		dbo.add_handler<io::v1::OBJECT::COVERAGE, io::v1::handlers::line_coverage>();

		auto const obj = make_ref<line_coverage_impl>();
		obj->count = 33;
		auto const result = dbo.store(obj, stream);
		ASSERT_TRUE(result);
		ASSERT_EQ(expected, stream.view());
	}

	struct v1_lines_test {
		std::string_view title{};
		std::vector<io::v1::coverage> v1{};
		uint32_t line_count{};
		std::vector<io::v1::coverage> expected{};

		friend std::ostream& operator<<(std::ostream& out, v1_lines_test const& test) { return out << test.title; }
	};

	static constexpr auto max_u31 = (1u << 31) - 1;
	static constexpr io::v1::coverage nulls(unsigned value) { return {.value = value & max_u31, .is_null = 1u}; }
	static constexpr io::v1::coverage count(unsigned value) { return {.value = value & max_u31, .is_null = 0u}; }

	class v1_lines : public ::testing::TestWithParam<v1_lines_test> {
	protected:
		static memory v1_file(std::vector<io::v1::coverage> const& items) {
			memory result{};
			result.store(io::v1::file_header{.magic = static_cast<uint32_t>(io::v1::OBJECT::COVERAGE),
			                                 .version = io::v1::VERSION});
			result.store(static_cast<uint32_t>(items.size()));
			result.store(items);
			return result;
		}
	};

	TEST_P(v1_lines, load_and_store) {
		auto const& [_, v1, line_count, expected] = GetParam();
		auto const file = v1_file(v1);

		io::v1::db_object dbo{};
		dbo.add_handler<io::v1::OBJECT::COVERAGE, io::v1::handlers::line_coverage>();

		std::error_code ec{};
		io::bytes_read_stream stream{git::bytes{file.data.data(), file.data.size()}};
		auto const loaded = dbo.load(git::oid{}, stream, ec);
		ASSERT_FALSE(ec);
		ASSERT_TRUE(loaded);
		auto const lines = as_a<cov::line_coverage>(static_cast<object const*>(loaded.get()));
		ASSERT_TRUE(lines);

		ASSERT_EQ(line_count, lines->line_count());
		auto const actual = lines->coverage();
		ASSERT_EQ(expected, (std::vector<io::v1::coverage>{actual.begin(), actual.end()}));

		memory stored{};
		ASSERT_TRUE(dbo.store(loaded, stored));
		ASSERT_EQ(file.view(), stored.view());
	}

	static v1_lines_test const v1_lines_tests[] = {
	    {"one irrelevant line"sv, {}, 1, {}},
	    {"only irrelevant lines"sv, {nulls(9)}, 10, {}},
	    {"first line"sv, {nulls(max_u31), nulls(max_u31), nulls(1), count(5)}, 1, {count(5)}},
	    {"first two lines and a tail"sv,
	     {nulls(max_u31), nulls(max_u31), nulls(1), count(5), count(0), nulls(8)},
	     10,
	     {count(5), count(0)}},
	    {"second line"sv, {count(3)}, 2, {nulls(1), count(3)}},
	    {"lines 4 and 5 out of 10"sv, {nulls(2), count(2), count(0), nulls(5)}, 10, {nulls(3), count(2), count(0)}},
	    {"a gap"sv, {nulls(2), count(2), nulls(3), count(1)}, 8, {nulls(3), count(2), nulls(3), count(1)}},
	};

	INSTANTIATE_TEST_SUITE_P(tests, v1_lines, ::testing::ValuesIn(v1_lines_tests));
}  // namespace cov::testing

// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <gtest/gtest.h>
#include <cov/git2/global.hh>
#include <cov/io/coverage.hh>
#include <cov/io/files.hh>
#include <cov/report.hh>
#include <cov/repository.hh>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
#include "path-utils.hh"
#include "setup.hh"

namespace cov::testing {
	using namespace std::literals;
	using namespace git::literals;

	namespace {
#define ID_A "92b91e27801bbd1ee4e2cc456b81be767a03fbbf"
#define ID_B "8765432100ffeeddccbbaa998877665544332211"
#define ID_C "36109a1c35e0d5cf3e5e68d896c8b1b4be565525"
#define ID_D "0f0af157e8897ce4b29a524d9ef9fe75fc942ab4"
#define ZERO "0000000000000000000000000000000000000000"

		constexpr io::v1::coverage_stats stats{236, {120, 96}, {14, 12}, {0, 0}};
		constexpr io::v1::coverage_stats max_stats{
		    0xFFFF'FFFF,
		    {0xFFFF'FFFF, 0xFFFF'FFFF},
		    {0xFFFF'FFFF, 0xFFFF'FFFF},
		    {0xFFFF'FFFF, 0xFFFF'FFFF},
		};

		template <typename Object, typename Handler>
		ref_ptr<Object> load_with(std::string_view payload, git::oid_view id) {
			std::error_code ec{};
			auto const result = Handler{}.load(id, git::bytes{payload}, ec);
			EXPECT_EQ(!result, !!ec);
			if (!result) {
				EXPECT_EQ(ec, io::errc::bad_syntax);
				return {};
			}
			return as_a<Object>(ref_ptr{borrow(static_cast<object*>(result.get()))});
		}

		auto load_coverage(std::string_view payload, git::oid_view id = git::oid{}) {
			return load_with<file_coverage, io::handlers::coverage>(payload, id);
		}
		auto load_files(std::string_view payload, git::oid_view id = git::oid{}) {
			return load_with<files, io::handlers::files>(payload, id);
		}

		std::string str(git::oid const* id) { return id ? id->str() : std::string{}; }
	}  // namespace

	TEST(coverage_payload, all_keys) {
		static constexpr auto expected = "contents " ID_A
		                                 "\n"
		                                 "stats 236, 120 96, 14 12, 0 0\n"
		                                 "lines " ID_B
		                                 "\n"
		                                 "functions " ID_C
		                                 "\n"
		                                 "branches " ID_D "\n"sv;

		std::string actual{};
		ASSERT_TRUE(io::handlers::coverage{}.store(
		    file_coverage::create(stats, ID_A ""_oid, ID_B ""_oid, ID_C ""_oid, ID_D ""_oid), actual));
		ASSERT_EQ(expected, actual);

		auto const id = "0123456789abcdef0123456789abcdef01234567"_oid;
		auto const obj = load_coverage(actual, id);
		ASSERT_TRUE(obj);
		ASSERT_EQ(id.str(), str(obj->oid()));
		ASSERT_EQ(stats, obj->stats());
		ASSERT_EQ(ID_A, str(obj->contents_id()));
		ASSERT_EQ(ID_B, str(obj->lines_id()));
		ASSERT_EQ(ID_C, str(obj->functions_id()));
		ASSERT_EQ(ID_D, str(obj->branches_id()));
	}

	TEST(coverage_payload, only_required) {
		static constexpr auto expected =
		    "contents " ID_A
		    "\n"
		    "stats 4294967295, 4294967295 4294967295, 4294967295 4294967295, 4294967295 4294967295\n"
		    "lines " ID_B "\n"sv;

		git::oid const none{};
		std::string actual{};
		ASSERT_TRUE(io::handlers::coverage{}.store(
		    file_coverage::create(max_stats, ID_A ""_oid, ID_B ""_oid, none, none), actual));
		ASSERT_EQ(expected, actual);

		auto const obj = load_coverage(actual);
		ASSERT_TRUE(obj);
		ASSERT_EQ(max_stats, obj->stats());
		ASSERT_FALSE(obj->functions_id());
		ASSERT_FALSE(obj->branches_id());
	}

	TEST(coverage_payload, store_incomplete) {
		git::oid const none{};
		std::string ignored{};
		io::handlers::coverage const handler{};
		EXPECT_FALSE(handler.store(file_coverage::create(stats, none, ID_B ""_oid, none, none), ignored));
		EXPECT_FALSE(handler.store(file_coverage::create(stats, ID_A ""_oid, none, none, none), ignored));
	}

	TEST(coverage_payload, skip_unknown_keys) {
		auto const obj = load_coverage(
		    "first 1\n"
		    "contents " ID_A
		    "\n"
		    "stats 1, 1 1, 0 0, 0 0\n"
		    "flag\n"
		    "lines " ID_B
		    "\n"
		    "conditions and more\n"sv);
		ASSERT_TRUE(obj);
		ASSERT_EQ(ID_A, str(obj->contents_id()));
		ASSERT_EQ(ID_B, str(obj->lines_id()));
	}

	TEST(coverage_payload, bad_syntax) {
#define CONTENTS "contents " ID_A "\n"
#define STATS "stats 1, 1 1, 0 0, 0 0\n"
#define LINES "lines " ID_B "\n"
#define FUNCTIONS "functions " ID_C "\n"
#define BRANCHES "branches " ID_D "\n"
		ASSERT_TRUE(load_coverage(CONTENTS STATS LINES FUNCTIONS BRANCHES ""sv));

		static constexpr std::string_view tests[] = {
		    // missing
		    ""sv,
		    STATS LINES ""sv,
		    CONTENTS LINES ""sv,
		    CONTENTS STATS ""sv,
		    // order and repetitions
		    STATS CONTENTS LINES ""sv,
		    CONTENTS STATS LINES BRANCHES FUNCTIONS ""sv,
		    CONTENTS CONTENTS STATS LINES ""sv,
		    CONTENTS STATS LINES LINES ""sv,
		    // lines
		    CONTENTS STATS "lines " ID_B ""sv,
		    CONTENTS STATS "\n" LINES ""sv,
		    CONTENTS STATS " more\n" LINES ""sv,
		    CONTENTS STATS "lines\n"sv,
		    // ids
		    CONTENTS STATS "lines \n"sv,
		    CONTENTS STATS "lines " ZERO "\n"sv,
		    CONTENTS STATS "lines  " ID_B "\n"sv,
		    CONTENTS STATS "lines " ID_B " \n"sv,
		    CONTENTS STATS "lines " ID_B "\r\n"sv,
		    CONTENTS STATS "lines 8765432100FFEEDDCCBBAA998877665544332211\n"sv,
		    CONTENTS STATS "lines 8765432100ffeeddccbbaa99887766554433221\n"sv,
		    CONTENTS STATS "lines 8765432100ffeeddccbbaa99887766554433221g\n"sv,
		    CONTENTS STATS LINES "functions " ZERO "\n"sv,
		};
		for (auto const test : tests)
			EXPECT_FALSE(load_coverage(test)) << test;

		static constexpr std::string_view stats_tests[] = {
		    ""sv,
		    "1"sv,
		    "1, 1 1, 0 0"sv,
		    "1, 1 1, 0 0, 0"sv,
		    "1, 1 1, 0 0, 0 "sv,
		    "1, 1 1, 0 0, 0 0 "sv,
		    "1, 1 1, 0 0, 0 0, 0 0"sv,
		    " 1, 1 1, 0 0, 0 0"sv,
		    "1,1 1, 0 0, 0 0"sv,
		    "1, 1  1, 0 0, 0 0"sv,
		    "1 1 1, 0 0, 0 0"sv,
		    "01, 1 1, 0 0, 0 0"sv,
		    "1, 1 1, 00 0, 0 0"sv,
		    "+1, 1 1, 0 0, 0 0"sv,
		    "-1, 1 1, 0 0, 0 0"sv,
		    "4294967296, 1 1, 0 0, 0 0"sv,
		    "0x1, 1 1, 0 0, 0 0"sv,
		};
		for (auto const test : stats_tests)
			EXPECT_FALSE(load_coverage(CONTENTS "stats "s.append(test).append("\n" LINES))) << test;
	}

	TEST(files_payload, store_and_load) {
		static constexpr auto expected =
		    ID_B " 1, 1 0, 0 0, 0 0\tsrc/a b.cc\n" ID_A " 236, 120 96, 14 12, 0 0\tsrc/main.cc\n"sv;

		std::string actual{};
		// in a wrong order
		auto entries = files::builder{}.add("src/main.cc"sv, stats, ID_A ""_oid).release();
		for (auto& entry : files::builder{}.add("src/a b.cc"sv, {1, {1, 0}, {}, {}}, ID_B ""_oid).release())
			entries.push_back(std::move(entry));
		ASSERT_TRUE(io::handlers::files{}.store(files::create(std::move(entries)), actual));
		ASSERT_EQ(expected, actual);

		auto const id = ID_C ""_oid;
		auto const obj = load_files(actual, id);
		ASSERT_TRUE(obj);
		ASSERT_EQ(id, obj->oid());
		ASSERT_EQ(2, obj->entries().size());
		ASSERT_EQ("src/a b.cc"sv, obj->entries().front()->path());

		auto const* main = obj->by_path("src/main.cc"sv);
		ASSERT_TRUE(main);
		ASSERT_EQ(stats, main->stats());
		ASSERT_EQ(ID_A, str(main->coverage_id()));
		ASSERT_FALSE(main->recount_functions_id());

		// there is nothing to read the rest from
		repository const none{};
		std::error_code ec{};
		ASSERT_FALSE(main->coverage(none, ec));
		ASSERT_TRUE(ec);
		ec.clear();
		ASSERT_FALSE(main->load_lines(none, ec));
		ASSERT_TRUE(ec);
		ec.clear();
		ASSERT_FALSE(main->load_functions(none, ec));
		ASSERT_TRUE(ec);
		ec.clear();
		ASSERT_TRUE(main->get_contents(none, ec).empty());
		ASSERT_TRUE(ec);
	}

	TEST(files_payload, no_files) {
		std::string actual{};
		ASSERT_TRUE(io::handlers::files{}.store(files::create({}), actual));
		ASSERT_EQ(""sv, actual);

		auto const obj = load_files({});
		ASSERT_TRUE(obj);
		ASSERT_TRUE(obj->entries().empty());
	}

	TEST(files_payload, store_invalid) {
		std::string ignored{};
		io::handlers::files const handler{};
		// not written yet
		EXPECT_FALSE(handler.store(files::builder{}.add_nfo({.path = "a"sv}).extract(git::oid{}), ignored));
		EXPECT_FALSE(handler.store(files::builder{}.add({}, stats, ID_A ""_oid).extract(git::oid{}), ignored));

		auto entries = files::builder{}.add("a"sv, stats, ID_A ""_oid).release();
		entries.push_back(std::move(files::builder{}.add("a"sv, stats, ID_B ""_oid).release().front()));
		EXPECT_FALSE(handler.store(files::create(std::move(entries)), ignored));
	}

	struct name_test {
		std::string_view name{};
		std::string_view written{};

		friend std::ostream& operator<<(std::ostream& out, name_test const& test) { return out << test.written; }
	};

	class files_names : public ::testing::TestWithParam<name_test> {};

	TEST_P(files_names, store_and_load) {
		auto const& [name, written] = GetParam();

		std::string actual{};
		ASSERT_TRUE(
		    io::handlers::files{}.store(files::builder{}.add(name, stats, ID_A ""_oid).extract(git::oid{}), actual));
		ASSERT_EQ(ID_A " 236, 120 96, 14 12, 0 0\t"s.append(written).append("\n"sv), actual);

		auto const obj = load_files(actual);
		ASSERT_TRUE(obj);
		ASSERT_EQ(1, obj->entries().size());
		ASSERT_EQ(name, obj->entries().front()->path());
	}

	static name_test const names[] = {
	    {"a"sv, "a"sv},
	    {" "sv, " "sv},
	    {R"(a"b\c/d)"sv, R"(a"b\c/d)"sv},
	    {"za\xC5\xBC\xC3\xB3\xC5\x82\xC4\x87.cc"sv, "za\xC5\xBC\xC3\xB3\xC5\x82\xC4\x87.cc"sv},
	    // not UTF-8, but it is what the system gave
	    {"\xFF\x7F"sv, "\xFF\x7F"sv},
	    {R"("a")"sv, R"("\"a\"")"sv},
	    {R"(")"sv, R"("\"")"sv},
	    {"a\tb\\\"/\xC5\xBC"sv, "\"a\\tb\\\\\\\"/\xC5\xBC\""sv},
	    {"\b\f\n\r\t\0\x01\x0B\x1F\x7F"sv, "\"\\b\\f\\n\\r\\t\\u0000\\u0001\\u000b\\u001f\x7F\""sv},
	};

	INSTANTIATE_TEST_SUITE_P(tests, files_names, ::testing::ValuesIn(names));

	TEST(files_payload, order_of_bytes) {
		std::string actual{};
		ASSERT_TRUE(io::handlers::files{}.store(files::builder{}
		                                            .add("\xC5\xBC"sv, stats, ID_A ""_oid)
		                                            .add("a"sv, stats, ID_A ""_oid)
		                                            .add("a/b"sv, stats, ID_A ""_oid)
		                                            .add("a.b"sv, stats, ID_A ""_oid)
		                                            .add("B"sv, stats, ID_A ""_oid)
		                                            // written as JSON, but sorted by the name
		                                            .add("a\nb"sv, stats, ID_A ""_oid)
		                                            .extract(git::oid{}),
		                                        actual));

		auto const obj = load_files(actual);
		ASSERT_TRUE(obj);
		std::vector<std::string_view> paths{};
		for (auto const& entry : obj->entries())
			paths.push_back(entry->path());
		ASSERT_EQ((std::vector{"B"sv, "a"sv, "a\nb"sv, "a.b"sv, "a/b"sv, "\xC5\xBC"sv}), paths);

		size_t previous = 0;
		for (auto const name : {"\tB\n"sv, "\ta\n"sv, "\t\"a\\nb\"\n"sv, "\ta.b\n"sv, "\ta/b\n"sv, "\t\xC5\xBC\n"sv}) {
			auto const pos = actual.find(name);
			ASSERT_NE(std::string::npos, pos) << name;
			ASSERT_LE(previous, pos) << name;
			previous = pos;
		}
	}

	TEST(files_payload, bad_syntax) {
#define ENTRY(NAME) ID_A " 1, 1 1, 0 0, 0 0\t" NAME "\n"
		ASSERT_TRUE(load_files(ENTRY("a") ENTRY("b") ""sv));

		static constexpr std::string_view tests[] = {
		    "\n"sv,
		    ID_A " 1, 1 1, 0 0, 0 0\ta"sv,
		    ID_A " 1, 1 1, 0 0, 0 0 a\n"sv,
		    ID_A "\t1, 1 1, 0 0, 0 0\ta\n"sv,
		    ID_A "\n"sv,
		    ID_A " 1, 1 1, 0 0\ta\n"sv,
		    ID_A "  1, 1 1, 0 0, 0 0\ta\n"sv,
		    ZERO " 1, 1 1, 0 0, 0 0\ta\n"sv,
		    " 1, 1 1, 0 0, 0 0\ta\n"sv,
		    // order
		    ENTRY("b") ENTRY("a") ""sv,
		    ENTRY("a") ENTRY("a") ""sv,
		    // names
		    ENTRY("") ""sv,
		    ENTRY("a\tb") ""sv,
		    ENTRY("a\r") ""sv,
		    ENTRY("\"\"") ""sv,
		    ENTRY("\"") ""sv,
		    ENTRY("\"a\"") ""sv,
		    ENTRY("\"a\\n") ""sv,
		    ENTRY("\"\\n\\\"") ""sv,
		    ENTRY("\"\\n\"a") ""sv,
		    ENTRY("\"\\n\"a\"") ""sv,
		    ENTRY("\"\\n\t\"") ""sv,
		    ENTRY("\"\\n\\/\"") ""sv,
		    ENTRY("\"\\n\\x\"") ""sv,
		    ENTRY("\"\\u000a\"") ""sv,
		    ENTRY("\"\\u000B\"") ""sv,
		    ENTRY("\"\\u00\"") ""sv,
		    ENTRY("\"\\n\\u0041\"") ""sv,
		    ENTRY("\"\\n\\u017c\"") ""sv,
		};
		for (auto const test : tests)
			EXPECT_FALSE(load_files(test)) << test;
	}
}  // namespace cov::testing

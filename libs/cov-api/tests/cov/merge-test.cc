// Copyright (c) 2027 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <gtest/gtest.h>
#include <cov/git2/bytes.hh>
#include <cov/git2/global.hh>
#include <cov/git2/repository.hh>
#include <cov/report.hh>
#include <cov/repository.hh>
#include <filesystem>
#include <limits>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>
#include "setup.hh"

namespace cov::testing {
	using namespace std::literals;

	namespace {
		constexpr std::uint32_t max_u31 = (1u << 31) - 1;
		using items = std::vector<std::pair<std::uint32_t, bool>>;

		items from(line_coverage const& lines) {
			items result{};
			for (auto const& item : lines.coverage())
				result.emplace_back(item.value, item.is_null != 0);
			return result;
		}
	}  // namespace

	TEST(merge, lines) {
		// 1: -, 2: 5, 3: 0, 4: -, 5: max
		auto const first = line_coverage::create(5, {{1, 1}, {5, 0}, {0, 0}, {1, 1}, {max_u31, 0}});
		// 1: -, 2: 2, 3: 0, 4: 0, 5: 1, 6: -, 7: -, 8: 1
		auto const second = line_coverage::create(10, {{1, 1}, {2, 0}, {0, 0}, {0, 0}, {1, 0}, {2, 1}, {1, 0}});
		items const expected{{1, true}, {7, false}, {0, false}, {0, false}, {max_u31, false}, {2, true}, {1, false}};

		for (auto const& sources : {std::vector{first, second}, std::vector{second, first}}) {
			auto const merged = line_coverage::merge(sources);
			EXPECT_EQ(10u, merged->line_count());
			EXPECT_EQ(expected, from(*merged));
			EXPECT_EQ((io::v1::stats{5, 3}), merged->stats());
		}
	}

	TEST(merge, far_lines) {
		auto const far = line_coverage::create(max_u31 + 3, {{max_u31, 1}, {2, 1}, {1, 0}});
		items const expected{{max_u31, true}, {2, true}, {2, false}};
		EXPECT_EQ(expected, from(*line_coverage::merge(std::vector{far, far})));
	}

	TEST(merge, functions) {
		static constexpr auto max_u32 = std::numeric_limits<std::uint32_t>::max();
		io::v1::text_pos const start{1, 1}, end{3, 2}, later{5, 1}, later_end{6, 2};
		function_coverage::builder first{}, second{};
		first.add("foo<int>"sv, {}, 0, start, end).add("bar"sv, {}, max_u32, later, later_end);
		second.add("foo<char>"sv, {}, 2, start, end).add("bar"sv, {}, 1, later, later_end);

		auto const merged = function_coverage::merge(std::vector{first.extract(), second.extract()});
		std::vector<std::pair<std::string_view, std::uint32_t>> actual{};
		for (auto const& entry : merged->entries())
			actual.emplace_back(entry->name(), entry->count());
		std::vector<std::pair<std::string_view, std::uint32_t>> const expected{
		    {"foo<char>"sv, 2}, {"foo<int>"sv, 0}, {"bar"sv, max_u32}};
		EXPECT_EQ(expected, actual);
		// two names are in one position
		EXPECT_EQ((io::v1::stats{2, 2}), merged->stats());
	}

	TEST(merge, contents) {
		git::init memory{};
		auto const root = setup::test_dir() / "merge-contents"sv;
		std::error_code ec{};
		std::filesystem::remove_all(root, ec);
		git::repository::init(root, false, ec);
		ASSERT_FALSE(ec);
		auto repo =
		    cov::repository::init(setup::test_dir() / "sysroot"sv, root / ".git/.covdata"sv, root / ".git"sv, ec);
		ASSERT_FALSE(ec);

		auto const list = [&repo](std::string_view contents) {
			io::v1::coverage_stats const stats{2, {1, 1}, {0, 0}, {0, 0}};
			git::oid contents_id{}, lines{}, coverage{};
			EXPECT_TRUE(repo.write(contents_id, git::bytes{contents}));
			EXPECT_TRUE(repo.write(lines, line_coverage::create(2, {{1, 0}})));
			EXPECT_TRUE(repo.write(coverage, file_coverage::create(stats, contents_id, lines, git::oid{}, git::oid{})));
			return files::builder{}.add("main.cc"sv, stats, coverage).extract(git::oid{});
		};

		struct {
			std::string_view first;
			std::string_view second;
			bool same;
		} const tests[] = {
		    {"one\ntwo\n"sv, "one\ntwo\n"sv, true},        {"one\ntwo\n"sv, "one\r\ntwo\r\n"sv, true},
		    {"one\r\ntwo\n"sv, "one\ntwo\r\n"sv, true},    {"one\ntwo"sv, "one\r\ntwo"sv, true},
		    {"one\ntwo\n"sv, "one\rtwo\n"sv, false},       {"one\ntwo\n"sv, "one\ntwo\n\n"sv, false},
		    {"one\ntwo\n"sv, "one\n\r\r\ntwo\n"sv, false}, {"one\ntwo\n"sv, "one\nTWO\n"sv, false},
		};
		for (auto const& [first, second, same] : tests) {
			std::vector const lists{list(first), list(second)};
			std::string mismatched{};
			auto const merged = files::merge(lists, repo, ec, &mismatched);
			EXPECT_EQ(same, !ec) << second;
			EXPECT_EQ(same ? ""sv : "main.cc"sv, mismatched);
			if (!same) {
				EXPECT_EQ(errc::different_contents, ec);
			}
			if (merged) {
				EXPECT_EQ(1u, merged->entries().size());
			}
		}
	}
}  // namespace cov::testing

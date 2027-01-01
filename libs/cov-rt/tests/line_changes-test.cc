// Copyright (c) 2027 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <gtest/gtest.h>
#include <cov/core/cvg_info.hh>
#include <cov/core/line_changes.hh>
#include <cov/git2/global.hh>
#include <map>
#include <string_view>
#include <utility>
#include <vector>

namespace cov::core::testing {
	using namespace std::literals;

	TEST(line_changes, same_text) {
		git::init memory{};
		auto const text = "a\nb\nc\nd\n"sv;
		auto const actual =
		    line_changes::between({{1, 5}, {2, 0}, {3, 1}}, text, {{1, 0}, {2, 3}, {3, 7}, {4, 0}}, text);
		EXPECT_EQ(actual.lines, (std::map<unsigned, line_change>{{1, {.before = 5}}, {2, {.before = 0}}}));
		EXPECT_EQ(actual.gained, 1u);
		EXPECT_EQ(actual.lost, 1u);
		EXPECT_EQ(actual.new_uncovered, 0u);
	}

	TEST(line_changes, moved_lines) {
		git::init memory{};
		// "x" and "y" are new, "b" and "c" are gone, "f" has no end of line
		auto const older = "a\nb\nc\nd\ne\nf"sv;
		auto const newer = "x\na\nd\ny\ne\nf"sv;
		auto const actual = line_changes::between({{1, 1}, {2, 0}, {3, 0}, {4, 1}, {5, 0}, {6, 1}}, older,
		                                          {{1, 1}, {2, 1}, {3, 0}, {4, 0}, {5, 2}, {6, 1}}, newer);
		EXPECT_EQ(actual.lines,
		          (std::map<unsigned, line_change>{{1, {}}, {3, {.before = 1}}, {4, {}}, {5, {.before = 0}}}));
		EXPECT_EQ(actual.gained, 1u);
		EXPECT_EQ(actual.lost, 1u);
		EXPECT_EQ(actual.new_uncovered, 1u);

		EXPECT_FALSE(actual.is_notable(1, 1));
		EXPECT_FALSE(actual.is_notable(2, 1));
		EXPECT_TRUE(actual.is_notable(3, 0));
		EXPECT_TRUE(actual.is_notable(4, 0));
		EXPECT_TRUE(actual.is_notable(5, 2));
	}

	TEST(line_changes, from_and_to_empty) {
		git::init memory{};
		auto const actual = line_changes::between({}, {}, {{1, 0}, {2, 1}}, "a\nb\n"sv);
		EXPECT_EQ(actual.lines, (std::map<unsigned, line_change>{{1, {}}, {2, {}}}));
		EXPECT_EQ(actual.new_uncovered, 1u);
		EXPECT_TRUE(line_changes::between({{1, 0}}, "a\n"sv, {}, {}).lines.empty());
	}

	TEST(line_changes, gained_lines_have_chunks) {
		cvg_info cvg{.coverage = {{1, 1}, {20, 3}, {40, 1}}};
		cvg.changes.lines = {{1, {}}, {20, {.before = 0}}};
		cvg.find_chunks();
		EXPECT_EQ(cvg.chunks, (std::vector<std::pair<unsigned, unsigned>>{{17, 23}}));
		EXPECT_EQ(cvg.column_widths().change_width, "0x -> "sv.size());
	}
}  // namespace cov::core::testing

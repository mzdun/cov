// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <gtest/gtest.h>
#include <filesystem>
#include <set>
#include <string>
#include <string_view>
#include <toolkit.hh>
#include <utility>
#include <vector>
#include <walk.hh>
#include "temp_dir.hh"

namespace cov::app::collect {
	static std::string_view name_of(walk_type type) {
		switch (type) {
			case walk_type::directory:
				return "directory";
			case walk_type::directory_glob:
				return "directory_glob";
			case walk_type::filename:
				return "filename";
			case walk_type::filename_glob:
				return "filename_glob";
			case walk_type::recursive:
				return "recursive";
		}
		return "?";
	}

	void PrintTo(std::pair<walk_type, std::filesystem::path> const& item, std::ostream* out) {
		*out << '{' << name_of(item.first) << ", \"" << item.second.generic_string() << "\"}";
	}
}  // namespace cov::app::collect

namespace cov::app::collect::testing {
	using namespace ::std::literals;
	using split_list = std::vector<std::pair<walk_type, std::filesystem::path>>;

	struct split_test {
		std::string_view name;
		std::string_view input;
		split_list expected;

		friend std::ostream& operator<<(std::ostream& out, split_test const& test) { return out << test.name; }
	};

	class split : public ::testing::TestWithParam<split_test> {};

	TEST_P(split, path) {
		auto const& [_, input, expected] = GetParam();
		ASSERT_EQ(expected, split_path(make_u8path(input)));
	}

	static split_test const split_tests[] = {
	    {"empty"sv, ""sv, {}},
	    {"filename"sv, "file.txt"sv, {{walk_type::filename, "file.txt"}}},
	    {"filename_glob"sv, "*.gcda"sv, {{walk_type::filename_glob, "*.gcda"}}},
	    {"dirs_merge"sv, "a/b/c.txt"sv, {{walk_type::directory, "a/b"}, {walk_type::filename, "c.txt"}}},
	    {"dir_glob"sv,
	     "a/*/c.txt"sv,
	     {{walk_type::directory, "a"}, {walk_type::directory_glob, "*"}, {walk_type::filename, "c.txt"}}},
	    {"question_mark_is_glob"sv,
	     "a/b?/c?.txt"sv,
	     {{walk_type::directory, "a"}, {walk_type::directory_glob, "b?"}, {walk_type::filename_glob, "c?.txt"}}},
	    {"recursive_merge"sv,
	     "a/**/**/x/*.gcda"sv,
	     {{walk_type::directory, "a"},
	      {walk_type::recursive, "**/**"},
	      {walk_type::directory, "x"},
	      {walk_type::filename_glob, "*.gcda"}}},
	    {"globs_do_not_merge"sv,
	     "*/*/f"sv,
	     {{walk_type::directory_glob, "*"}, {walk_type::directory_glob, "*"}, {walk_type::filename, "f"}}},
	    {"trailing_recursive"sv, "a/**"sv, {{walk_type::directory, "a"}, {walk_type::recursive, "**"}}},
	};

	INSTANTIATE_TEST_SUITE_P(tests, split, ::testing::ValuesIn(split_tests));

	class walk_tree : public ::testing::Test {
	protected:
		void SetUp() override {
			dir = std::make_unique<temp_dir>("walk-" + std::string{
			                                               ::testing::UnitTest::GetInstance()->current_test_info()->name()});
			for (auto const rel : {"a.gcda"sv, "a.gcno"sv, "sub/b.gcda"sv, "sub/deep/c.gcda"sv, "other/d.gcda"sv,
			                       "other/e.txt"sv}) {
				dir->write(rel, rel);
			}
			dir->mkdir("empty"sv);
		}

		void TearDown() override { dir.reset(); }

		std::set<std::string> collect(std::string_view mask) const {
			std::set<std::string> result{};
			walk(*dir / mask, [&, this](std::filesystem::path const& path) {
				result.insert(path.lexically_relative(dir->root()).generic_string());
			});
			return result;
		}

		std::unique_ptr<temp_dir> dir{};
	};

	TEST_F(walk_tree, recursive_glob) {
		std::set<std::string> const expected{"a.gcda", "sub/b.gcda", "sub/deep/c.gcda", "other/d.gcda"};
		ASSERT_EQ(expected, collect("**/*.gcda"sv));
	}

	TEST_F(walk_tree, recursive_name) {
		std::set<std::string> const expected{"other/e.txt"};
		ASSERT_EQ(expected, collect("**/e.txt"sv));
	}

	TEST_F(walk_tree, one_level_glob) {
		std::set<std::string> const expected{"sub/b.gcda", "other/d.gcda"};
		ASSERT_EQ(expected, collect("*/*.gcda"sv));
	}

	TEST_F(walk_tree, directory_glob_then_name) {
		std::set<std::string> const expected{"sub/b.gcda"};
		ASSERT_EQ(expected, collect("s*b/b.gcda"sv));
	}

	TEST_F(walk_tree, exact_file) {
		std::set<std::string> const expected{"sub/deep/c.gcda"};
		ASSERT_EQ(expected, collect("sub/deep/c.gcda"sv));
	}

	TEST_F(walk_tree, nothing_matches) {
		ASSERT_TRUE(collect("sub/deep/missing.gcda"sv).empty());
		ASSERT_TRUE(collect("missing/*.gcda"sv).empty());
		ASSERT_TRUE(collect("*/missing/*.gcda"sv).empty());
		ASSERT_TRUE(collect("**/*.nothing"sv).empty());
	}

	TEST_F(walk_tree, directory_is_not_a_file) {
		ASSERT_TRUE(collect("sub"sv).empty());
		ASSERT_TRUE(collect("su*"sv).empty());
	}

	TEST_F(walk_tree, trailing_recursive_finds_nothing) { ASSERT_TRUE(collect("**"sv).empty()); }

	TEST_F(walk_tree, remove_all) {
		toolkit::remove_all(*dir / "**/*.gcda"sv);

		std::set<std::string> const left{"a.gcno", "other/e.txt"};
		ASSERT_EQ(left, collect("**/*"sv));
	}
}  // namespace cov::app::collect::testing

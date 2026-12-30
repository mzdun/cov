// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <gtest/gtest.h>
#include <cov/git2/oid.hh>
#include <filesystem>
#include <json/json.hpp>
#include <memory>
#include <report.hh>
#include <string>
#include <string_view>
#include <utility>
#include "temp_dir.hh"

namespace cov::app::collect::testing {
	using namespace ::std::literals;

	namespace {
		std::string to_string(json::node const& node) {
			json::string text{};
			json::write_json(text, node);
			return {reinterpret_cast<char const*>(text.data()), text.size()};
		}

		json::node parse(std::string_view text) {
			return json::read_json({reinterpret_cast<char8_t const*>(text.data()), text.size()});
		}

		config make_config(temp_dir const& dir) {
			return {
			    .src_dir = dir.root(),
			    .include = {"src", "include"},
			    .exclude = {"src/gen"},
			};
		}
	}  // namespace

	TEST(report, filters_paths) {
		temp_dir dir{"report-filters"sv};
		auto const cfg = make_config(dir);
		report cvg{cfg};

		EXPECT_TRUE(cvg.get_file_mt(native(dir / "src/a.cc"sv)));
		EXPECT_TRUE(cvg.get_file_mt(native(dir / "src/deeper/a.cc"sv)));
		EXPECT_TRUE(cvg.get_file_mt(native(dir / "include/a.hh"sv)));

		// excluded subdirectory
		EXPECT_FALSE(cvg.get_file_mt(native(dir / "src/gen/a.cc"sv)));
		// excluded name is a prefix of the directory, not the directory itself
		EXPECT_TRUE(cvg.get_file_mt(native(dir / "src/generated/a.cc"sv)));
		// included name is a prefix of the directory, not the directory itself
		EXPECT_FALSE(cvg.get_file_mt(native(dir / "srcs/a.cc"sv)));
		// not in includes
		EXPECT_FALSE(cvg.get_file_mt(native(dir / "tests/a.cc"sv)));
		// outside the source dir
		EXPECT_FALSE(cvg.get_file_mt(native(dir.root().parent_path() / "elsewhere/src/a.cc"sv)));
	}

	TEST(report, merge_and_summary) {
		temp_dir dir{"report-merge"sv};
		dir.write("src/a.cc"sv, "abc"sv);
		auto const cfg = make_config(dir);
		report cvg{cfg};

		{
			auto file = cvg.get_file_mt(native(dir / "src/a.cc"sv));
			ASSERT_TRUE(file);
			file->on_visited(1, 2);
			file->on_visited(2, 0);
			file->on_function({.line = 4, .col = 1}, {.line = 6, .col = 2}, 0, "_Z1gv", "g()");
			file->on_function({.line = 1, .col = 1}, {.line = 3}, 2, "_Z1fv", "f()");
			cvg.handover_mt(std::move(file));
		}
		{
			// same file seen in another translation unit
			auto file = cvg.get_file_mt(native(dir / "src/a.cc"sv));
			ASSERT_TRUE(file);
			file->on_visited(1, 3);
			file->on_visited(5, 1);
			cvg.handover_mt(std::move(file));
		}
		{
			// file, which is not on disk, is removed by post_process
			auto file = cvg.get_file_mt(native(dir / "src/missing.cc"sv));
			ASSERT_TRUE(file);
			file->on_visited(1, 1);
			cvg.handover_mt(std::move(file));
		}

		auto const before = cvg.summary();
		EXPECT_EQ(2u, before.lines_total);  // reused as the file count

		cvg.post_process();

		auto const stats = cvg.summary();
		EXPECT_EQ(1u, stats.lines_total);
		EXPECT_EQ(3u, stats.lines.relevant);
		EXPECT_EQ(2u, stats.lines.visited);
		EXPECT_EQ(2u, stats.functions.relevant);
		EXPECT_EQ(1u, stats.functions.visited);

		git::oid ref{};
		ASSERT_FALSE(git_oid_from_string(&ref.id, "0123456789abcdef0123456789abcdef01234567", GIT_OID_SHA1));
		auto const json = cvg.get_json(u8"main"s, ref);

		auto const git = json::cast<json::map>(json, u8"git");
		ASSERT_TRUE(git);
		auto const expected_git = parse(R"({"branch": "main", "head": "0123456789abcdef0123456789abcdef01234567"})"sv);
		EXPECT_EQ(expected_git, json::node{*git}) << to_string(*git);

		auto const files = json::cast<json::array>(json, u8"files");
		ASSERT_TRUE(files);

		// sha1("abc"); functions sorted by position
		auto const expected = parse(R"json([{
			"name": "src/a.cc",
			"digest": "sha1:a9993e364706816aba3e25717850c26c9cd0d89d",
			"line_coverage": {"1": 5, "2": 0, "5": 1},
			"functions": [
				{"name": "_Z1fv", "demangled": "f()", "count": 2, "start_line": 1, "start_column": 1, "end_line": 3},
				{"name": "_Z1gv", "demangled": "g()", "count": 0, "start_line": 4, "start_column": 1,
				 "end_line": 6, "end_column": 2}
			]
		}])json"sv);
		EXPECT_EQ(expected, json::node{*files}) << to_string(*files);
	}

	// Template instantiations share their position and differ only by name,
	// so ordering has to fall through every field of a function: start and
	// stop, each by line and then by column, count, name and demangled name.
	TEST(report, functions_sorted_by_every_field) {
		temp_dir dir{"report-function-order"sv};
		dir.write("src/a.cc"sv, "abc"sv);
		auto const cfg = make_config(dir);
		report cvg{cfg};

		{
			auto file = cvg.get_file_mt(native(dir / "src/a.cc"sv));
			ASSERT_TRUE(file);
			file->on_function({.line = 10, .col = 5}, {.line = 20, .col = 1}, 1, "_Z1hIiEvv", "void h<int>() const");
			file->on_function({.line = 10, .col = 5}, {.line = 20, .col = 1}, 1, "_Z1hIiEvv", "void h<int>()");
			file->on_function({.line = 10, .col = 5}, {.line = 20, .col = 1}, 1, "_Z1hIcEvv", "void h<char>()");
			file->on_function({.line = 10, .col = 5}, {.line = 20, .col = 1}, 0, "_Z1hIsEvv", "void h<short>()");
			file->on_function({.line = 10, .col = 5}, {.line = 18, .col = 3}, 1, "_Z1hIjEvv", "void h<unsigned>()");
			file->on_function({.line = 10, .col = 5}, {.line = 18, .col = 1}, 1, "_Z1hIlEvv", "void h<long>()");
			file->on_function({.line = 10, .col = 1}, {.line = 12, .col = 1}, 1, "_Z1fv", "f()");
			cvg.handover_mt(std::move(file));
		}
		cvg.post_process();

		auto const json = cvg.get_json(u8"main"s, git::oid{});
		auto const files = json::cast<json::array>(json, u8"files");
		ASSERT_TRUE(files);
		ASSERT_EQ(1u, files->size());
		auto const functions = json::cast<json::array>(files->front(), u8"functions");
		ASSERT_TRUE(functions);

		auto const expected = parse(R"json([
			{"name": "_Z1fv", "demangled": "f()", "count": 1,
			 "start_line": 10, "start_column": 1, "end_line": 12, "end_column": 1},
			{"name": "_Z1hIlEvv", "demangled": "void h<long>()", "count": 1,
			 "start_line": 10, "start_column": 5, "end_line": 18, "end_column": 1},
			{"name": "_Z1hIjEvv", "demangled": "void h<unsigned>()", "count": 1,
			 "start_line": 10, "start_column": 5, "end_line": 18, "end_column": 3},
			{"name": "_Z1hIsEvv", "demangled": "void h<short>()", "count": 0,
			 "start_line": 10, "start_column": 5, "end_line": 20, "end_column": 1},
			{"name": "_Z1hIcEvv", "demangled": "void h<char>()", "count": 1,
			 "start_line": 10, "start_column": 5, "end_line": 20, "end_column": 1},
			{"name": "_Z1hIiEvv", "demangled": "void h<int>()", "count": 1,
			 "start_line": 10, "start_column": 5, "end_line": 20, "end_column": 1},
			{"name": "_Z1hIiEvv", "demangled": "void h<int>() const", "count": 1,
			 "start_line": 10, "start_column": 5, "end_line": 20, "end_column": 1}
		])json"sv);
		EXPECT_EQ(expected, json::node{*functions}) << to_string(*functions);
	}

	TEST(report, file_without_functions) {
		temp_dir dir{"report-no-functions"sv};
		dir.write("include/a.hh"sv, ""sv);
		auto const cfg = make_config(dir);
		report cvg{cfg};

		auto file = cvg.get_file_mt(native(dir / "include/a.hh"sv));
		ASSERT_TRUE(file);
		file->on_visited(7, 0);
		cvg.handover_mt(std::move(file));
		cvg.post_process();

		auto const json = cvg.get_json(u8"dev"s, git::oid{});
		auto const files = json::cast<json::array>(json, u8"files");
		ASSERT_TRUE(files);

		// sha1 of an empty file
		auto const expected = parse(R"json([{
			"name": "include/a.hh",
			"digest": "sha1:da39a3ee5e6b4b0d3255bfef95601890afd80709",
			"line_coverage": {"7": 0}
		}])json"sv);
		EXPECT_EQ(expected, json::node{*files}) << to_string(*files);
	}
}  // namespace cov::app::collect::testing

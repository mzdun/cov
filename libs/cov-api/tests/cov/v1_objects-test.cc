// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include "v1_objects.hh"
#include <gtest/gtest.h>
#include <cov/build_filter.hh>
#include <cov/git2/bytes.hh>
#include <cov/git2/global.hh>
#include <cov/git2/repository.hh>
#include <cov/io/read_stream.hh>
#include <cov/io/safe_stream.hh>
#include <cov/io/v1/build.hh>
#include <cov/io/v1/db_object.hh>
#include <cov/io/v1/files.hh>
#include <cov/io/v1/function_coverage.hh>
#include <cov/io/v1/line_coverage.hh>
#include <cov/io/v1/report.hh>
#include <cov/projection.hh>
#include <cov/report_update.hh>
#include <cov/repository.hh>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
#include "setup.hh"

namespace cov::testing {
	using namespace std::literals;
	using namespace git::literals;
	using namespace v1;

	namespace {
		constexpr io::v1::coverage_stats total{130, {70, 50}, {10, 9}, {8, 7}};

		io::v1::db_object v1_objects() {
			io::v1::db_object dbo{};
			dbo.add_handler<io::v1::OBJECT::REPORT, io::v1::handlers::report>();
			dbo.add_handler<io::v1::OBJECT::BUILD, io::v1::handlers::build>();
			dbo.add_handler<io::v1::OBJECT::FILES, io::v1::handlers::files>();
			dbo.add_handler<io::v1::OBJECT::COVERAGE, io::v1::handlers::line_coverage>();
			dbo.add_handler<io::v1::OBJECT::FUNCTIONS, io::v1::handlers::function_coverage>();
			return dbo;
		}

		ref_ptr<object> load_object(std::string_view text, git::oid const& id = {}) {
			io::bytes_read_stream in{git::bytes{text.data(), text.size()}};
			std::error_code ec{};
			auto const result = v1_objects().load(id, in, ec);
			if (ec || !result || !result->is_object()) return {};
			return ref_ptr{borrow(static_cast<object*>(result.get()))};
		}

		template <typename Object>
		ref_ptr<Object> load_v1(std::string_view text, git::oid const& id = {}) {
			auto const obj = load_object(text, id);
			return obj ? as_a<Object>(obj) : ref_ptr<Object>{};
		}

		void check_commit(cov::report const& report) {
			std::error_code ec{};
			auto const git = report.git(repository{}, ec);
			ASSERT_FALSE(ec);
			ASSERT_TRUE(git);
			EXPECT_FALSE(git->oid());
			EXPECT_EQ("808182838485868788898a8b8c8d8e8f90919293"_oid, git->commit_id());
			EXPECT_EQ("feat/v1"sv, git->branch());
			EXPECT_EQ("Author Name"sv, git->author().name);
			EXPECT_EQ("author@example.com"sv, git->author().email);
			EXPECT_EQ("Committer Name"sv, git->committer().name);
			EXPECT_EQ("committer@example.com"sv, git->committer().email);
			EXPECT_EQ("Subject\n\nBody"sv, git->message());
			// there is only one date in v1
			EXPECT_EQ(sys_seconds{0x3'0000'0004s}, git->author().date);
			EXPECT_EQ(sys_seconds{0x3'0000'0004s}, git->committer().date);
		}

		void check_report(cov::report const& report) {
			ASSERT_TRUE(report.parent_id());
			EXPECT_EQ("707172737475767778797a7b7c7d7e7f80818283"_oid, *report.parent_id());
			EXPECT_FALSE(report.git_id());
			EXPECT_EQ(sys_seconds{0x2'0000'0003s}, report.add_time_utc());
			EXPECT_EQ(total, report.stats());
			check_commit(report);
		}
	}  // namespace

	TEST(v1_objects, lines) {
		auto const lines = load_v1<line_coverage>(lines_v1);
		ASSERT_TRUE(lines);
		EXPECT_EQ(9u, lines->line_count());
		std::vector<io::v1::coverage> const expected = {
		    {.value = 3, .is_null = 1}, {.value = 7, .is_null = 0}, {.value = 0, .is_null = 0},
		    {.value = 3, .is_null = 1}, {.value = 1, .is_null = 0},
		};
		auto const actual = lines->coverage();
		EXPECT_EQ(expected, (std::vector<io::v1::coverage>{actual.begin(), actual.end()}));
	}

	TEST(v1_objects, functions) {
		auto const functions = load_v1<function_coverage>(functions_v1);
		ASSERT_TRUE(functions);
		ASSERT_EQ(2u, functions->entries().size());

		// v1 counts the lines from 0
		auto const& foo = *functions->entries()[0];
		EXPECT_EQ("_Z3foov"sv, foo.name());
		EXPECT_EQ("foo()"sv, foo.demangled_name());
		EXPECT_EQ(12u, foo.count());
		EXPECT_EQ((io::v1::text_pos{2, 2}), foo.start());
		EXPECT_EQ((io::v1::text_pos{4, 4}), foo.end());

		auto const& bar = *functions->entries()[1];
		EXPECT_EQ("_Z3barv"sv, bar.name());
		EXPECT_EQ("bar()"sv, bar.demangled_name());
		EXPECT_EQ(0u, bar.count());
		EXPECT_EQ((io::v1::text_pos{21, 5}), bar.start());
		EXPECT_EQ((io::v1::text_pos{32, 6}), bar.end());
	}

	TEST(v1_objects, files) {
		auto const files = load_v1<cov::files>(files_v1, files_id);
		ASSERT_TRUE(files);
		EXPECT_EQ(files_id, files->oid());
		ASSERT_EQ(2u, files->entries().size());

		std::error_code ec{};
		auto const* lib = files->by_path("src/lib.cc"sv);
		ASSERT_TRUE(lib);
		EXPECT_EQ((io::v1::coverage_stats{100, {50, 40}, {10, 9}, {8, 7}}), lib->stats());
		EXPECT_FALSE(lib->coverage_id());
		auto const lib_coverage = lib->coverage(repository{}, ec);
		ASSERT_FALSE(ec);
		ASSERT_TRUE(lib_coverage);
		ASSERT_TRUE(lib_coverage->contents_id());
		ASSERT_TRUE(lib_coverage->lines_id());
		ASSERT_TRUE(lib_coverage->functions_id());
		ASSERT_TRUE(lib_coverage->branches_id());
		EXPECT_EQ("101112131415161718191a1b1c1d1e1f20212223"_oid, *lib_coverage->contents_id());
		EXPECT_EQ("202122232425262728292a2b2c2d2e2f30313233"_oid, *lib_coverage->lines_id());
		EXPECT_EQ("303132333435363738393a3b3c3d3e3f40414243"_oid, *lib_coverage->functions_id());
		EXPECT_EQ("404142434445464748494a4b4c4d4e4f50515253"_oid, *lib_coverage->branches_id());

		auto const* main = files->by_path("src/main.cc"sv);
		ASSERT_TRUE(main);
		EXPECT_EQ((io::v1::coverage_stats{30, {20, 10}, {0, 0}, {0, 0}}), main->stats());
		auto const main_coverage = main->coverage(repository{}, ec);
		ASSERT_FALSE(ec);
		ASSERT_TRUE(main_coverage);
		ASSERT_TRUE(main_coverage->contents_id());
		ASSERT_TRUE(main_coverage->lines_id());
		EXPECT_EQ("505152535455565758595a5b5c5d5e5f60616263"_oid, *main_coverage->contents_id());
		EXPECT_EQ("606162636465666768696a6b6c6d6e6f70717273"_oid, *main_coverage->lines_id());
		EXPECT_FALSE(main_coverage->functions_id());
		EXPECT_FALSE(main_coverage->branches_id());
	}

	TEST(v1_objects, build) {
		auto const build = load_v1<cov::build>(build_v1, build_id);
		ASSERT_TRUE(build);
		EXPECT_EQ(build_id, build->oid());
		EXPECT_FALSE(build->git_id());
		ASSERT_TRUE(build->files_id());
		EXPECT_EQ(files_id, *build->files_id());
		EXPECT_EQ(sys_seconds{0x1'0000'0002s}, build->collect_time_utc());
		EXPECT_EQ(R"("os":"linux")"sv, build->props_json());
		EXPECT_EQ(total, build->stats());
	}

	TEST(v1_objects, report) {
		auto const report = load_v1<cov::report>(report_v1);
		ASSERT_TRUE(report);
		check_report(*report);

		auto const* build = report->single_build();
		ASSERT_TRUE(build);
		EXPECT_EQ(build_id, build->build_id());
		EXPECT_EQ(R"("os":"linux")"sv, build->props_json());
		EXPECT_EQ(total, build->stats());
		ASSERT_TRUE(build->files_id());
		EXPECT_EQ(files_id, *build->files_id());
	}

	TEST(v1_objects, report_with_two_builds) {
		auto const report = load_v1<cov::report>(report_with_two_builds_v1);
		ASSERT_TRUE(report);
		check_report(*report);

		// v1 has only one list, so it does not know which list is from which build
		EXPECT_FALSE(report->single_build());
		ASSERT_EQ(2u, report->entries().size());
		auto const& linux_build = *report->entries()[0];
		EXPECT_EQ(build_id, linux_build.build_id());
		EXPECT_EQ(R"("os":"linux")"sv, linux_build.props_json());
		EXPECT_EQ(total, linux_build.stats());
		EXPECT_FALSE(linux_build.files_id());
		auto const& windows_build = *report->entries()[1];
		EXPECT_EQ("909192939495969798999a9b9c9d9e9fa0a1a2a3"_oid, windows_build.build_id());
		EXPECT_EQ(R"("os":"windows")"sv, windows_build.props_json());
		EXPECT_EQ((io::v1::coverage_stats{131, {71, 51}, {11, 10}, {9, 8}}), windows_build.stats());
		EXPECT_FALSE(windows_build.files_id());
	}

	TEST(v1_objects, files_of_reports_in_repository) {
		git::init memory{};
		auto const root = setup::test_dir() / "v1-objects"sv;
		auto const cov_dir = root / ".git/.covdata"sv;
		std::error_code ec{};
		std::filesystem::remove_all(root, ec);
		git::repository::init(root, false, ec);
		ASSERT_FALSE(ec);
		auto const repo = cov::repository::init(setup::test_dir() / "sysroot"sv, cov_dir, root / ".git"sv, ec);
		ASSERT_FALSE(ec);

		auto const write = [&](std::string_view text) {
			io::safe_z_stream out{cov_dir / "objects/coverage"sv, "object"sv};
			EXPECT_TRUE(out.opened());
			EXPECT_EQ(text.size(), out.write(git::bytes{text.data(), text.size()}));
			return out.finish();
		};

		ASSERT_EQ(files_id, write(files_v1));
		ASSERT_EQ(build_id, write(build_v1));

		for (auto const text : {report_v1, report_with_two_builds_v1}) {
			auto const report_id = write(text);
			auto const report = repo.lookup<cov::report>(report_id, ec);
			ASSERT_FALSE(ec);
			ASSERT_TRUE(report);
			EXPECT_EQ(report_id, report->oid());

			auto const files = report->files(repo, ec);
			ASSERT_FALSE(ec);
			ASSERT_TRUE(files);
			EXPECT_EQ(files_id, files->oid());
			EXPECT_EQ(2u, files->entries().size());

			auto const build = repo.lookup<cov::build>(report->entries().front()->build_id(), ec);
			ASSERT_FALSE(ec);
			ASSERT_TRUE(build);
			EXPECT_EQ(build_id, build->oid());
		}

		auto const report = repo.lookup<cov::report>(write(report_with_two_builds_v1), ec);
		ASSERT_FALSE(ec);
		std::string const linux_props[] = {"os=linux"s};
		auto const selected = build_filter{linux_props, build_filter::repeated::any}.select(report, repo, ec);
		ASSERT_FALSE(ec);
		ASSERT_TRUE(selected);
		EXPECT_EQ(report->oid(), selected->oid());
		EXPECT_EQ(total, selected->stats());
		ASSERT_TRUE(selected->single_build());
		EXPECT_EQ(files_id, *selected->single_build()->files_id());
		EXPECT_EQ(files_id, selected->files(repo, ec)->oid());
		EXPECT_EQ("feat/v1"sv, selected->git(repo, ec)->branch());
		ASSERT_FALSE(ec);

		// this one was not written
		std::string const windows_props[] = {"os=windows"s};
		EXPECT_FALSE(build_filter(windows_props, build_filter::repeated::any).select(report, repo, ec));
		EXPECT_TRUE(ec);
	}

	TEST(v1_objects, update_report) {
		git::init memory{};
		auto const root = setup::test_dir() / "v1-update"sv;
		auto const cov_dir = root / ".git/.covdata"sv;
		std::error_code ec{};
		std::filesystem::remove_all(root, ec);
		git::repository::init(root, false, ec);
		ASSERT_FALSE(ec);
		auto repo = cov::repository::init(setup::test_dir() / "sysroot"sv, cov_dir, root / ".git"sv, ec);
		ASSERT_FALSE(ec);

		// the bytes with other ids inside
		auto const with_ids = [](std::string_view text, std::vector<std::pair<git::oid, git::oid>> const& ids) {
			std::string result{text};
			auto const raw = [](git::oid const& id) {
				return std::string_view{reinterpret_cast<char const*>(id.id.id), GIT_OID_SHA1_SIZE};
			};
			for (auto const& [from, to] : ids) {
				auto const pos = result.find(raw(from));
				EXPECT_NE(std::string::npos, pos);
				if (pos != std::string::npos) result.replace(pos, GIT_OID_SHA1_SIZE, raw(to));
			}
			return result;
		};
		auto const write = [&](std::string_view text) {
			io::safe_z_stream out{cov_dir / "objects/coverage"sv, "object"sv};
			EXPECT_TRUE(out.opened());
			EXPECT_EQ(text.size(), out.write(git::bytes{text.data(), text.size()}));
			return out.finish();
		};

		auto const contents_id = "101112131415161718191a1b1c1d1e1f20212223"_oid;
		auto const old_lines = write(lines_v1);
		auto const old_files =
		    write(with_ids(files_v1, {{"202122232425262728292a2b2c2d2e2f30313233"_oid, old_lines},
		                              {"303132333435363738393a3b3c3d3e3f40414243"_oid, write(functions_v1)},
		                              {"606162636465666768696a6b6c6d6e6f70717273"_oid, old_lines}}));
		auto const old_build = write(with_ids(build_v1, {{files_id, old_files}}));
		auto const old_report = write(with_ids(report_v1, {{files_id, old_files}, {build_id, old_build}}));
		auto const current = repo.lookup<cov::report>(old_report, ec);
		ASSERT_FALSE(ec);

		// these stats could count the names, so the functions are counted again
		auto const changes = repo.diff_betwen_reports(current, current, ec);
		ASSERT_FALSE(ec) << ec.message();
		auto const shown = projection::report_filter{nullptr, {}, "src/lib.cc"s}.project(changes, &repo);
		ASSERT_EQ(1u, shown.size());
		EXPECT_EQ((io::v1::stats{10, 9}), changes.front().current.functions);
		EXPECT_EQ((io::v1::stats{2, 1}), shown.front().stats.current.functions);
		EXPECT_EQ((io::v1::stats{2, 1}), shown.front().stats.previous.functions);

		auto const new_build = [&](git::oid_view contents) {
			io::v1::coverage_stats const stats{100, {2, 1}, {0, 0}, {0, 0}};
			git::oid lines{}, coverage{};
			report::builder::info info{.hits = files_id, .props = R"("os":"windows")"sv, .stats = stats};
			EXPECT_TRUE(repo.write(lines, line_coverage::create(5, {{3, 1}, {0, 0}, {5, 0}})));
			EXPECT_TRUE(repo.write(coverage, file_coverage::create(stats, contents, lines, git::oid{}, git::oid{})));
			EXPECT_TRUE(
			    repo.write(info.files_id, files::builder{}.add("src/lib.cc"sv, stats, coverage).extract(git::oid{})));
			EXPECT_TRUE(repo.write(info.build_id, cov::build::create({.git_id = files_id,
			                                                          .files_id = info.files_id,
			                                                          .hits = info.hits,
			                                                          .props_json = info.props,
			                                                          .stats = stats})));
			return info;
		};

		auto const now = current->add_time_utc() + 1h;
		report_update adding{current, repo};
		adding.keep(*current->entries().front(), ec);
		ASSERT_FALSE(ec) << ec.message();
		adding.add(new_build(contents_id));
		auto const updated_id = adding.write(now, ec);
		ASSERT_FALSE(ec) << ec.message();
		EXPECT_EQ(2u, adding.file_count());

		auto const updated = repo.lookup<cov::report>(updated_id, ec);
		ASSERT_FALSE(ec);
		ASSERT_TRUE(updated->parent_id());
		EXPECT_EQ(*current->parent_id(), *updated->parent_id());
		EXPECT_EQ(current->add_time_utc(), updated->add_time_utc());
		EXPECT_EQ(now, updated->update_time_utc());
		// src/main.cc is only in the old build, so its stats are not calculated
		EXPECT_EQ((io::v1::coverage_stats{130, {23, 13}, {2, 1}, {0, 0}}), updated->stats());

		// there is no such commit in git, so everything is from the old report
		auto const commit = updated->git(repo, ec);
		ASSERT_FALSE(ec);
		EXPECT_EQ("808182838485868788898a8b8c8d8e8f90919293"_oid, commit->commit_id());
		EXPECT_EQ("feat/v1"sv, commit->branch());
		EXPECT_EQ("Author Name"sv, commit->author().name);

		ASSERT_EQ(2u, updated->entries().size());
		auto const& linux_build = *updated->entries()[0];
		EXPECT_EQ(R"("os":"linux")"sv, linux_build.props_json());
		EXPECT_NE(old_build, linux_build.build_id());
		EXPECT_TRUE(linux_build.hits());
		// the new stats are what is really there
		EXPECT_EQ((io::v1::coverage_stats{130, {70, 50}, {2, 1}, {8, 7}}), linux_build.stats());
		auto const rewritten = repo.lookup<cov::build>(linux_build.build_id(), ec);
		ASSERT_FALSE(ec);
		EXPECT_EQ(repo.lookup<cov::build>(old_build, ec)->collect_time_utc(), rewritten->collect_time_utc());

		auto const merged = updated->files(repo, ec);
		ASSERT_FALSE(ec);
		auto const* lib = merged->by_path("src/lib.cc"sv);
		ASSERT_TRUE(lib);
		EXPECT_EQ((io::v1::coverage_stats{100, {3, 3}, {2, 1}, {0, 0}}), lib->stats());
		EXPECT_FALSE(lib->coverage_id());
		EXPECT_EQ(contents_id, *lib->coverage(repo, ec)->contents_id());
		EXPECT_EQ(2u, lib->load_functions(repo, ec)->entries().size());

		// not merged with anything
		auto const* main_cc = merged->by_path("src/main.cc"sv);
		ASSERT_TRUE(main_cc);
		ASSERT_TRUE(main_cc->coverage_id());
		EXPECT_FALSE(main_cc->recount_functions_id());
		EXPECT_EQ("505152535455565758595a5b5c5d5e5f60616263"_oid, *main_cc->coverage(repo, ec)->contents_id());
		EXPECT_EQ((io::v1::stats{3, 2}), main_cc->load_lines(repo, ec)->stats());
		EXPECT_FALSE(main_cc->load_functions(repo, ec));
		ASSERT_FALSE(ec);
		// there is no such blob
		EXPECT_TRUE(main_cc->get_contents(repo, ec).empty());
		EXPECT_TRUE(ec);
		ec.clear();

		// only one build is left
		report_update removing{updated, repo};
		removing.keep(*updated->entries()[1], ec);
		auto const removed = repo.lookup<cov::report>(removing.write(now, ec), ec);
		ASSERT_FALSE(ec);
		ASSERT_TRUE(removed->single_build());
		EXPECT_EQ(removed->single_build()->stats(), removed->stats());
		EXPECT_EQ(*updated->git_id(), *removed->git_id());

		std::string mismatched{};
		report_update different{updated, repo};
		different.keep(linux_build, ec);
		different.add(new_build(files_id));
		different.write(now, ec, &mismatched);
		EXPECT_EQ(errc::different_contents, ec);
		EXPECT_EQ("src/lib.cc"sv, mismatched);
	}
}  // namespace cov::testing

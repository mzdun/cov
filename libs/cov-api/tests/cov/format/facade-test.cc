// Copyright (c) 2022 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <gtest/gtest.h>
#include <cov/format.hh>
#include <cov/git2/global.hh>
#include <cov/repository.hh>
#include <span>
#include <utility>
#include "../setup.hh"
#include "../write-report.hh"

using namespace std::literals;
using namespace git::literals;

namespace cov::placeholder::testing {
	using namespace cov::testing;

	class generic_facade : object_facade {
	public:
		object_facade* facade() noexcept { return this; }

	private:
		std::span<id_name const> stored_ids() const noexcept override { return {}; }
		git::oid const* id_from([[maybe_unused]] char letter) noexcept override { return nullptr; }
	};

	TEST(facade, generic) {
		generic_facade obj{};

		auto const facade = obj.facade();
		ASSERT_FALSE(facade->condition({}));
		ASSERT_FALSE(facade->condition("prop"sv));
		ASSERT_FALSE(facade->condition("floaty mcfloat face"sv));
		ASSERT_FALSE(facade->condition("pL"sv));
		ASSERT_FALSE(facade->condition("pTL"sv));
		ASSERT_FALSE(facade->condition("pTF"sv));
		ASSERT_FALSE(facade->condition("pTB"sv));
		ASSERT_FALSE(facade->id('1'));
		ASSERT_FALSE(facade->id('2'));
		ASSERT_FALSE(facade->id('3'));
		ASSERT_FALSE(facade->id('4'));
		ASSERT_FALSE(facade->git());
		ASSERT_EQ(std::chrono::sys_seconds{}, facade->added());
		ASSERT_EQ(""sv, facade->label('2'));
		ASSERT_EQ(""sv, facade->label('3'));
		ASSERT_EQ(""sv, facade->label('4'));

		ASSERT_EQ(""sv, formatter::from("%d"sv).format(facade, {}));
		ASSERT_EQ(""sv, formatter::from("%z"sv).format(facade, {}));
	}

	TEST(facade, files) {
		auto const files_id = "91ec54e2634abb436583b0e27ceda44c9ae5820c"_oid,
		           contents_id = "92b91e27801bbd1ee4e2cc456b81be767a03fbbf"_oid,
		           lines_id = "8765432100ffeeddccbbaa998877665544332211"_oid,
		           fn_id = "36109a1c35e0d5cf3e5e68d896c8b1b4be565525"_oid,
		           branches_id = "0f0af157e8897ce4b29a524d9ef9fe75fc942ab4"_oid;
		auto const files = cov::files::builder{}
		                       .add_nfo({
		                           .path = "/src/main.cc"sv,
		                           .stats{
		                               .lines_total = 1,
		                               .lines = {1, 1},
		                               .functions = {1, 1},
		                               .branches = {1, 1},
		                           },
		                           .contents = contents_id,
		                           .line_coverage = lines_id,
		                           .function_coverage = fn_id,
		                           .branch_coverage = branches_id,
		                       })
		                       .extract(files_id);
		{
			ASSERT_EQ(1, files->entries().size());
			auto const& tested = files->entries().front();
			auto const facade = object_facade::present_file(tested.get(), nullptr);
			ASSERT_FALSE(facade->condition({}));
			ASSERT_FALSE(facade->condition("prop"sv));
			ASSERT_FALSE(facade->condition("floaty mcfloat face"sv));
			// a part of v1 files, so it does not have its own id:
			ASSERT_FALSE(facade->id('1'));
			ASSERT_FALSE(facade->id('R'));
			ASSERT_TRUE(facade->id('2'));
			ASSERT_TRUE(facade->id('3'));
			ASSERT_TRUE(facade->id('4'));
			ASSERT_TRUE(facade->id('5'));
			ASSERT_EQ(contents_id, *facade->id('2'));
			ASSERT_EQ(contents_id, *facade->id('C'));
			ASSERT_EQ(lines_id, *facade->id('3'));
			ASSERT_EQ(lines_id, *facade->id('L'));
			ASSERT_EQ(fn_id, *facade->id('4'));
			ASSERT_EQ(fn_id, *facade->id('f'));
			ASSERT_EQ(branches_id, *facade->id('5'));
			ASSERT_EQ(branches_id, *facade->id('B'));
			// git commit is only attached to reports:
			ASSERT_FALSE(facade->git());
			// no repo behind, no added:
			ASSERT_EQ(std::chrono::sys_seconds{}, facade->added());

			ASSERT_TRUE(facade->condition("pL"sv));
			ASSERT_TRUE(facade->condition("pTL"sv));
			ASSERT_TRUE(facade->condition("pTF"sv));
			ASSERT_TRUE(facade->condition("pTB"sv));

			ASSERT_EQ("coverage"sv, facade->name());
			ASSERT_EQ("blob"sv, facade->label('2'));
			ASSERT_EQ("lines"sv, facade->label('3'));
			ASSERT_EQ("functions"sv, facade->label('4'));
			ASSERT_EQ("branches"sv, facade->label('5'));
		}

		auto const facade = object_facade::present_files(files, nullptr);
		ASSERT_FALSE(facade->condition({}));
		ASSERT_FALSE(facade->condition("prop"sv));
		ASSERT_FALSE(facade->condition("floaty mcfloat face"sv));
		ASSERT_FALSE(facade->condition("pL"sv));
		ASSERT_FALSE(facade->condition("pTL"sv));
		ASSERT_FALSE(facade->condition("pTF"sv));
		ASSERT_FALSE(facade->condition("pTB"sv));
		ASSERT_TRUE(facade->id('1'));
		ASSERT_EQ(files_id, *facade->id('1'));
		ASSERT_FALSE(facade->id('2'));
		ASSERT_FALSE(facade->id('3'));
		ASSERT_FALSE(facade->id('4'));
		ASSERT_FALSE(facade->git());
		ASSERT_EQ(std::chrono::sys_seconds{}, facade->added());
		ASSERT_EQ("files"sv, facade->name());
		ASSERT_EQ(""sv, facade->label('2'));
		ASSERT_EQ(""sv, facade->label('3'));
		ASSERT_EQ(""sv, facade->label('4'));
	}

	TEST(facade, builds) {
		auto const builds = cov::report::builder{}
		                        .add_nfo({.props = R"("has_stats":true)",
		                                  .stats{
		                                      .lines_total = 1,
		                                      .lines = {1, 1},
		                                      .functions = {1, 1},
		                                      .branches = {1, 1},
		                                  }})
		                        .add_nfo({.props = R"("has_stats":false)",
		                                  .stats{
		                                      .lines_total = 0,
		                                      .lines = {0, 0},
		                                      .functions = {0, 0},
		                                      .branches = {0, 0},
		                                  }})
		                        .release();
		for (auto const& tested : builds) {
			auto const has_stats =
			    cov::report::build::properties(tested->props_json())["has_stats"] == cov::report::property{true};
			auto const facade = object_facade::present_build(tested.get(), nullptr);
			ASSERT_TRUE(facade->condition({}));
			ASSERT_TRUE(facade->condition("prop"sv));
			ASSERT_FALSE(facade->condition("floaty mcfloat face"sv));
			// no repo behind, no file list:
			ASSERT_FALSE(facade->id('3'));
			// no hits in v1, and nothing after them:
			ASSERT_FALSE(facade->id('4'));
			ASSERT_FALSE(facade->id('5'));
			// git commit is only attached to reports:
			ASSERT_FALSE(facade->git());
			// no repo behind, no added:
			ASSERT_EQ(std::chrono::sys_seconds{}, facade->added());

			ASSERT_EQ(has_stats, facade->condition("pL"sv));
			ASSERT_EQ(has_stats, facade->condition("pTL"sv));
			ASSERT_EQ(has_stats, facade->condition("pTF"sv));
			ASSERT_EQ(has_stats, facade->condition("pTB"sv));

			ASSERT_EQ("build"sv, facade->name());
			ASSERT_EQ("git"sv, facade->label('2'));
			ASSERT_EQ("files"sv, facade->label('3'));
			ASSERT_EQ("hits"sv, facade->label('4'));
			ASSERT_EQ(""sv, facade->label('5'));
		}

		// and now again, with no backing this time:
		cov::report::build const* none = nullptr;
		auto const facade = object_facade::present_build(none, nullptr);
		ASSERT_FALSE(facade->condition({}));
		ASSERT_FALSE(facade->condition("prop"sv));
		ASSERT_FALSE(facade->condition("floaty mcfloat face"sv));
		ASSERT_FALSE(facade->condition("pL"sv));
		ASSERT_FALSE(facade->condition("pTL"sv));
		ASSERT_FALSE(facade->condition("pTF"sv));
		ASSERT_FALSE(facade->condition("pTB"sv));
		ASSERT_FALSE(facade->id('3'));
		ASSERT_FALSE(facade->id('4'));
		ASSERT_FALSE(facade->id('5'));
		ASSERT_FALSE(facade->git());
		ASSERT_EQ(std::chrono::sys_seconds{}, facade->added());
	}

	TEST(facade, report) {
		auto const report_id = "92b91e27801bbd1ee4e2cc456b81be767a03fbbf"_oid,
		           parent_id = "8765432100ffeeddccbbaa998877665544332211"_oid,
		           commit_id = "36109a1c35e0d5cf3e5e68d896c8b1b4be565525"_oid,
		           files_id = "0f0af157e8897ce4b29a524d9ef9fe75fc942ab4"_oid,
		           build1_id = "91ec54e2634abb436583b0e27ceda44c9ae5820c"_oid,
		           build2_id = "830c717a98fcd696771101d2ba9d76b45f3791b3"_oid;

		io::v1::coverage_stats const stats{1250, {300, 299}, {1, 1}, {0, 0}};

		using namespace std::chrono;
		static constexpr auto feb29 = sys_days{2000y / February / 29} + 12h + 34min + 56s;

		auto report = cov::report::create(
		    report_id, parent_id,
		    cov::commit_info::create(
		        commit_id, "develop"sv,
		        {.name = "Johnny Appleseed"sv, .email = "johnny@appleseed.com"sv, .date = feb29},
		        {.name = "Johnny Committer"sv, .email = "committer@appleseed.com"sv, .date = feb29}, {},
		        "Subject, isn't it?\n\nBody para 1\n\nBody para 2\n"sv),
		    feb29, stats,
		    cov::report::builder{}
		        .add_nfo({.build_id = build1_id, .files_id = files_id, .props = R"("name":"build-1")", .stats = stats})
		        .add_nfo({.build_id = build2_id, .files_id = files_id, .props = R"("name":"build-2")", .stats = stats})
		        .release());
		auto report_facade = object_facade::present_report(report, nullptr);

		ASSERT_FALSE(report_facade->condition({}));
		ASSERT_FALSE(report_facade->condition("prop"sv));
		ASSERT_FALSE(report_facade->condition("floaty mcfloat face"sv));
		ASSERT_TRUE(report_facade->condition("B"sv));
		ASSERT_TRUE(report_facade->condition("build"sv));
		ASSERT_TRUE(report_facade->condition("pL"sv));
		ASSERT_TRUE(report_facade->condition("pTL"sv));
		ASSERT_TRUE(report_facade->condition("pTF"sv));
		ASSERT_FALSE(report_facade->condition("pTB"sv));
		ASSERT_TRUE(report_facade->id('R'));
		// there is more than one build, so there is no single file list:
		ASSERT_FALSE(report_facade->id('F'));
		ASSERT_TRUE(report_facade->id('P'));
		ASSERT_TRUE(report_facade->id('G'));
		ASSERT_EQ(report_id, *report_facade->id('R'));
		ASSERT_EQ(parent_id, *report_facade->id('P'));
		ASSERT_EQ(commit_id, *report_facade->id('G'));
		ASSERT_TRUE(report_facade->git());
		auto const& git = *report_facade->git();
		ASSERT_EQ("develop"sv, git.branch);
		ASSERT_EQ(
		    "Subject, isn't it?\n"
		    "\n"
		    "Body para 1\n"
		    "\n"
		    "Body para 2\n"sv,
		    git.message);
		ASSERT_EQ("johnny@appleseed.com"sv, git.author.email);
		ASSERT_EQ("Johnny Appleseed"sv, git.author.name);
		ASSERT_EQ("committer@appleseed.com"sv, git.committer.email);
		ASSERT_EQ("Johnny Committer"sv, git.committer.name);
		ASSERT_EQ(feb29, report_facade->added());
		ASSERT_EQ("report"sv, report_facade->name());
		ASSERT_EQ("parent"sv, report_facade->label('2'));
		ASSERT_EQ("git"sv, report_facade->label('3'));
		ASSERT_EQ(""sv, report_facade->label('4'));

		auto const loop = report_facade->loop("B"sv);
		ASSERT_TRUE(loop);
		size_t count = 0;
		for (auto next = loop->next(); next; next = loop->next()) {
			++count;
			auto id = next->id('R');
			ASSERT_TRUE(id);
			// this list is known without any repo:
			ASSERT_TRUE(next->id('F'));
			ASSERT_EQ(files_id, *next->id('F'));
			// this one is from the report:
			ASSERT_TRUE(next->id('G'));
			ASSERT_EQ(commit_id, *next->id('G'));
			if (*id == build1_id) {
				ASSERT_EQ(build1_id, *id);
			} else {
				ASSERT_EQ(build2_id, *id);
			}
		}
		ASSERT_EQ(2, count);
	}

	TEST(facade, report_with_single_build) {
		auto const files_id = "0f0af157e8897ce4b29a524d9ef9fe75fc942ab4"_oid;
		git::oid zero{};

		auto const facade_for = [&](std::vector<std::unique_ptr<cov::report::build>>&& builds) {
			auto const report = cov::report::create(zero, cov::commit_info::create(zero, {}, {}, {}, {}, {}), {}, {},
			                                        std::move(builds));
			return object_facade::present_report(report, nullptr);
		};

		auto facade = facade_for(cov::report::builder{}.add_nfo({.files_id = files_id}).release());
		ASSERT_TRUE(facade->id('F'));
		ASSERT_EQ(files_id, *facade->id('F'));

		facade = facade_for(cov::report::builder{}.add_nfo({}).release());
		ASSERT_FALSE(facade->id('F'));

		facade = facade_for({});
		ASSERT_FALSE(facade->id('F'));
	}

	TEST(facade, backed_by_repo_data_broken) {
		git::init app{};
		std::error_code ignore{};
		std::filesystem::remove_all(setup::test_dir() / "clean/.git/.covdata"sv, ignore);
		{
			git::repository::init(setup::test_dir() / "clean/.git"sv, false, ignore);
		}
		auto repo = cov::repository::init(setup::test_dir(), setup::test_dir() / "clean/.git/.covdata"sv,
		                                  setup::test_dir() / "clean/.git"sv, ignore);

		auto const report_id = "92b91e27801bbd1ee4e2cc456b81be767a03fbbf"_oid,
		           build_id = "91ec54e2634abb436583b0e27ceda44c9ae5820c"_oid;
		git::oid zero{};

		io::v1::coverage_stats const stats{1250, {300, 299}, {1, 1}, {0, 0}};

		using namespace std::chrono;
		static constexpr auto feb29 = sys_days{2000y / February / 29} + 12h + 34min + 56s;

		auto report = cov::report::create(
		    report_id, zero,
		    cov::commit_info::create(
		        zero, "develop"sv, {.name = "Johnny Appleseed"sv, .email = "johnny@appleseed.com"sv, .date = feb29},
		        {.name = "Johnny Committer"sv, .email = "committer@appleseed.com"sv, .date = feb29}, {},
		        "Subject, isn't it?\n\nBody para 1\n\nBody para 2\n"sv),
		    feb29, stats, cov::report::builder{}.add_nfo({.build_id = build_id, .stats = stats}).release());
		auto report_facade = object_facade::present_report(report, &repo);

		ASSERT_TRUE(report_facade->id('R'));
		ASSERT_FALSE(report_facade->id('F'));
		ASSERT_FALSE(report_facade->id('P'));
		ASSERT_FALSE(report_facade->id('G'));
		ASSERT_EQ(report_id, *report_facade->id('R'));
		ASSERT_TRUE(report_facade->git());

		auto loop = report_facade->loop("B"sv);
		ASSERT_TRUE(loop);
		size_t count = 0;
		for (auto next = loop->next(); next; next = loop->next()) {
			++count;
			ASSERT_EQ(std::chrono::sys_seconds{}, next->added());
			auto id = next->id('R');
			ASSERT_TRUE(id);
			ASSERT_EQ(build_id, *id);
			ASSERT_FALSE(next->id('F'));
			ASSERT_FALSE(next->condition({}));
		}
		ASSERT_EQ(1, count);
	}

	TEST(facade, backed_by_repo) {
		git::init app{};
		std::error_code ec{};
		std::filesystem::remove_all(setup::test_dir() / "clean/.git/.covdata"sv, ec);
		{
			git::repository::init(setup::test_dir() / "clean/.git"sv, false, ec);
		}
		auto repo = cov::repository::init(setup::test_dir(), setup::test_dir() / "clean/.git/.covdata"sv,
		                                  setup::test_dir() / "clean/.git"sv, ec);
		ASSERT_FALSE(ec) << ec.message();

		auto const report_id = "92b91e27801bbd1ee4e2cc456b81be767a03fbbf"_oid;
		auto const files_id = "0f0af157e8897ce4b29a524d9ef9fe75fc942ab4"_oid,
		           git_id = "830c717a98fcd696771101d2ba9d76b45f3791b3"_oid;
		git::oid zero{}, build_id{};

		io::v1::coverage_stats const stats{1250, {300, 299}, {1, 1}, {0, 0}};

		using namespace std::chrono;
		static constexpr auto feb29 = sys_days{2000y / February / 29} + 12h + 34min + 56s;

		auto build_obj = cov::build::create({.git_id = git_id,
		                                     .files_id = files_id,
		                                     .hits = any_hits(),
		                                     .collect_time_utc = feb29,
		                                     .props_json = R"("has_props":true)",
		                                     .stats = stats});
		ASSERT_TRUE(repo.write(build_id, build_obj));

		auto report = cov::report::create(
		    report_id, zero,
		    cov::commit_info::create(
		        zero, "develop"sv, {.name = "Johnny Appleseed"sv, .email = "johnny@appleseed.com"sv, .date = feb29},
		        {.name = "Johnny Committer"sv, .email = "committer@appleseed.com"sv, .date = feb29}, {},
		        "Subject, isn't it?\n\nBody para 1\n\nBody para 2\n"sv),
		    feb29, stats, cov::report::builder{}.add_nfo({.build_id = build_id, .stats = stats}).release());
		auto report_facade = object_facade::present_report(report, &repo);

		ASSERT_TRUE(report_facade->id('R'));
		ASSERT_FALSE(report_facade->id('F'));
		ASSERT_FALSE(report_facade->id('P'));
		ASSERT_FALSE(report_facade->id('G'));
		ASSERT_EQ(report_id, *report_facade->id('R'));
		ASSERT_TRUE(report_facade->git());

		auto loop = report_facade->loop("B"sv);
		ASSERT_TRUE(loop);
		size_t count = 0;
		for (auto next = loop->next(); next; next = loop->next()) {
			++count;
			ASSERT_EQ(feb29, next->added());
			auto id = next->id('R');
			ASSERT_TRUE(id);
			ASSERT_EQ(build_id, *id);
			// the report does not know the list and the hits, but the build does:
			ASSERT_TRUE(next->id('F'));
			ASSERT_EQ(files_id, *next->id('F'));
			ASSERT_TRUE(next->id('g'));
			ASSERT_EQ(git_id, *next->id('g'));
			ASSERT_FALSE(next->id('h'));
			ASSERT_TRUE(next->condition({}));
		}
		ASSERT_EQ(1, count);
	}

	TEST(facade, encoding) {
		static constexpr auto person = "Pawe\xb3 <pawel@example.com> 1659528019 +0200"sv;
		auto const commit =
		    cov::commit_info::from_lines(git::oid{}, "36109a1c35e0d5cf3e5e68d896c8b1b4be565525"_oid, "main"sv, person,
		                                 person, "ISO-8859-2"sv, "Zmie\xf1\n\nTre\xb6\xe6\n"sv);
		auto const report = cov::report::create(git::oid{}, commit, {}, {}, {});
		auto const facade = object_facade::present_report(report, nullptr);
		ASSERT_TRUE(facade);
		EXPECT_EQ("Pawe\xC5\x82|Pawe\xC5\x82|Zmie\xC5\x84|Tre\xC5\x9B\xC4\x87"sv,
		          formatter::from("%an|%cn|%s|%b"sv).format(facade.get(), {}));
	}

	TEST(facade, present_oid) {
		git::init app{};
		std::error_code ec{};
		std::filesystem::remove_all(setup::test_dir() / "clean/.git/.covdata"sv, ec);
		{
			git::repository::init(setup::test_dir() / "clean/.git"sv, false, ec);
		}
		auto repo = cov::repository::init(setup::test_dir(), setup::test_dir() / "clean/.git/.covdata"sv,
		                                  setup::test_dir() / "clean/.git"sv, ec);
		ASSERT_FALSE(ec) << ec.message();

		git::oid zero{}, report_id{}, build_id{}, files_id{}, file_coverage_id{}, line_coverage_id{};

		io::v1::coverage_stats const stats{1250, {300, 299}, {1, 1}, {0, 0}};

		using namespace std::chrono;
		static constexpr auto feb29 = sys_days{2000y / February / 29} + 12h + 34min + 56s;

		auto cvg_obj = cov::line_coverage::create(0, {});
		ASSERT_TRUE(repo.write(line_coverage_id, cvg_obj));

		auto const contents_id = "92b91e27801bbd1ee4e2cc456b81be767a03fbbf"_oid;
		ASSERT_TRUE(
		    repo.write(file_coverage_id, cov::file_coverage::create(stats, contents_id, line_coverage_id, zero, zero)));

		auto files_obj = cov::files::builder{}.add("src/main.cc"sv, stats, file_coverage_id).extract(zero);
		ASSERT_TRUE(repo.write(files_id, files_obj));

		ASSERT_TRUE(
		    write_report(repo, report_id,
		                 {.commit = cov::commit_info::create(
		                      "36109a1c35e0d5cf3e5e68d896c8b1b4be565525"_oid, "develop"sv,
		                      {.name = "Johnny Appleseed"sv, .email = "johnny@appleseed.com"sv, .date = feb29},
		                      {.name = "Johnny Committer"sv, .email = "committer@appleseed.com"sv, .date = feb29}, {},
		                      "Subject, isn't it?\n\nBody para 1\n\nBody para 2\n"sv),
		                  .files_id = files_id,
		                  .added = feb29,
		                  .props = R"("has_props": true)"sv,
		                  .stats = stats}));
		auto const report_obj = repo.lookup<cov::report>(report_id, ec);
		ASSERT_FALSE(ec) << ec.message();
		auto const git_id = *report_obj->git_id();
		build_id = report_obj->entries().front()->build_id();

		auto facade = object_facade::present_oid(report_id, repo);
		ASSERT_TRUE(facade);
		ASSERT_EQ("report"sv, facade->name());
		ASSERT_EQ(git_id, *facade->id('g'));
		ASSERT_EQ("36109a1c35e0d5cf3e5e68d896c8b1b4be565525"_oid, *facade->id('G'));
		ASSERT_TRUE(facade->git());
		ASSERT_EQ("develop"sv, facade->git()->branch);
		facade = object_facade::present_oid(build_id, repo);
		ASSERT_TRUE(facade);
		ASSERT_EQ("build"sv, facade->name());
		ASSERT_EQ(git_id, *facade->id('g'));
		ASSERT_EQ(files_id, *facade->id('F'));
		ASSERT_EQ(any_hits(), *facade->id('h'));
		ASSERT_EQ("#!.*/"sv, facade->id_prefix('h'));
		ASSERT_EQ(""sv, facade->id_prefix('F'));
		facade = object_facade::present_oid(git_id, repo);
		ASSERT_TRUE(facade);
		ASSERT_EQ("git"sv, facade->name());
		ASSERT_EQ(git_id, *facade->id('1'));
		ASSERT_EQ("commit"sv, facade->label('2'));
		ASSERT_EQ("36109a1c35e0d5cf3e5e68d896c8b1b4be565525"_oid, *facade->id('2'));
		ASSERT_EQ("36109a1c35e0d5cf3e5e68d896c8b1b4be565525"_oid, *facade->id('G'));
		ASSERT_TRUE(facade->git());
		ASSERT_EQ("Johnny Committer"sv, facade->git()->committer.name);
		facade = object_facade::present_oid(files_id, repo);
		ASSERT_TRUE(facade);
		facade = object_facade::present_oid(file_coverage_id, repo);
		ASSERT_FALSE(facade);
		facade = object_facade::present_oid(line_coverage_id, repo);
		ASSERT_FALSE(facade);

		facade = object_facade::present_file(files_obj->entries().front().get(), &repo);
		ASSERT_TRUE(facade);
		ASSERT_TRUE(facade->id('1'));
		ASSERT_EQ(file_coverage_id, *facade->id('1'));
		ASSERT_EQ(file_coverage_id, *facade->id('R'));
		ASSERT_EQ(contents_id, *facade->id('C'));
		ASSERT_EQ(line_coverage_id, *facade->id('L'));
		ASSERT_FALSE(facade->id('f'));
		// there is no such id in a file
		ASSERT_FALSE(facade->id('x'));

		// the coverage cannot be read
		facade = object_facade::present_file(files_obj->entries().front().get(), nullptr);
		ASSERT_FALSE(facade->id('1'));
		ASSERT_FALSE(facade->id('C'));
		ASSERT_EQ(stats, *facade->stats());
	}
}  // namespace cov::placeholder::testing

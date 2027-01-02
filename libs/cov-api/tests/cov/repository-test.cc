// Copyright (c) 2022 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <gtest/gtest.h>
#include <algorithm>
#include <cov/branch.hh>
#include <cov/git2/blob.hh>
#include <cov/git2/config.hh>
#include <cov/git2/global.hh>
#include <cov/io/file.hh>
#include <cov/repository.hh>
#include <cov/tag.hh>
#include <cstdio>
#include <vector>
#include "db-helper.hh"
#include "path-utils.hh"
#include "setup.hh"
#include "write-report.hh"

namespace cov::testing {
	using namespace std::literals;

	static constexpr git::oid zero_id{};

	class repository : public ::testing::Test {
	public:
		void run_setup(std::vector<path_info> const& steps) {
			std::error_code ec{};
			path_info::op(steps, ec);
			ASSERT_FALSE(ec) << "   Error: " << ec.message() << " (" << ec.category().name() << ')';
		}
	};

	TEST_F(repository, bad_discovery) {
		git::init init{};

		run_setup(make_setup(remove_all("repository"sv), create_directories("repository/discover/subdir"sv)));

		std::error_code ec{};
		auto const covdir = cov::repository::discover(setup::test_dir() / "repository/discover/subdir"sv, ec);
		ASSERT_TRUE(ec);
		ASSERT_TRUE(covdir.empty());
	}

	TEST_F(repository, good_discovery) {
		git::init init{};

		run_setup(make_setup(remove_all("repository"sv), init_repo("repository/actual"sv),
		                     touch("repository/discover/.covdata"sv, "covdata: \t ../actual \t \n"sv),
		                     create_directories("repository/discover/subdir"sv)));

		std::error_code ec{};
		auto const covdir = cov::repository::discover(setup::test_dir() / "repository/discover/subdir"sv, ec);
		ASSERT_FALSE(ec);
		ASSERT_EQ(setup::get_path(canonical(setup::test_dir() / "repository/actual"sv)), setup::get_path(covdir));
	}

	TEST_F(repository, good_init) {
		git::init init{};

		run_setup(make_setup(remove_all("inside_git"sv), init_git_workspace("inside_git"sv)));

		std::error_code ec{};
		auto const repo =
		    cov::repository::init(setup::test_dir() / "sysroot"sv, setup::test_dir() / "inside_git/.git/.covdata"sv,
		                          setup::test_dir() / "inside_git/.git"sv, ec);
		ASSERT_FALSE(ec);

		auto const& common_dir = repo.common_dir();
		std::vector<entry_t> entries;
		for (auto const& entry : recursive_directory_iterator{common_dir}) {
			entries.push_back({setup::get_path(proximate(entry.path(), common_dir)), entry.status().type()});
		}
		std::sort(entries.begin(), entries.end());

		std::vector<entry_t> const expected_tree{
		    {"HEAD"s, file_type::regular},
		    {"config"s, file_type::regular},
		    {"gitdir"s, file_type::regular},
		    {"objects"s, file_type::directory},
		    {"objects/coverage"s, file_type::directory},
		    {"objects/pack"s, file_type::directory},
		    {"refs"s, file_type::directory},
		    {"refs/heads"s, file_type::directory},
		    {"refs/tags"s, file_type::directory},
		};

		ASSERT_EQ(expected_tree, entries);

		static constexpr auto gitdir = ".."sv;
		auto dir = repo.config().get_string("core.gitdir");
		ASSERT_TRUE(dir);
		ASSERT_EQ(gitdir, *dir);
	}

	TEST_F(repository, init_existing) {
		git::init init{};

		run_setup(make_setup(remove_all("inside_git"sv), init_git_workspace("inside_git"sv),
		                     init_repo("inside_git/.git/.covdata"sv, "inside_git/.git"sv)));

		std::error_code ec{};
		auto const repo =
		    cov::repository::init(setup::test_dir() / "sysroot"sv, setup::test_dir() / "inside_git/.git/.covdata"sv,
		                          setup::test_dir() / "inside_git/.git"sv, ec);
		ASSERT_TRUE(ec);
	}

	TEST_F(repository, init_unusable_git) {
		git::init init{};

		run_setup(make_setup(remove_all("unusable_git"sv), create_directories("unusable_git/.git"sv)));

		auto const cov_dir = setup::test_dir() / "unusable_git/.git/.covdata"sv;
		std::error_code ec{};
		auto const repo = cov::repository::init(setup::test_dir() / "sysroot"sv, cov_dir,
		                                        setup::test_dir() / "unusable_git/.git"sv, ec);
		ASSERT_TRUE(ec);
		ASSERT_FALSE(exists(cov_dir));
	}

	TEST_F(repository, reinit_unusable_git) {
		git::init init{};

		run_setup(make_setup(remove_all("unusable_git"sv), create_directories("unusable_git/.git"sv),
		                     init_repo("unusable_git/.git/.covdata"sv, "unusable_git/.git"sv),
		                     touch("unusable_git/.git/.covdata/objects/coverage/report"sv)));

		auto const cov_dir = setup::test_dir() / "unusable_git/.git/.covdata"sv;
		std::error_code ec{};
		auto const repo =
		    cov::repository::init(setup::test_dir() / "sysroot"sv, cov_dir, setup::test_dir() / "unusable_git/.git"sv,
		                          ec, {.flags = init_options::reinit});
		ASSERT_TRUE(ec);
		ASSERT_TRUE(exists(cov_dir / "objects/coverage/report"sv));
	}

	TEST_F(repository, open_no_git) {
		git::init init{};

		run_setup(make_setup(remove_all("inside_git"sv), init_git_workspace("inside_git"sv),
		                     init_repo("inside_git/.git/.covdata"sv, "inside_git/.git"sv)));
		{
			io::fopen(setup::test_dir() / "inside_git/.git/.covdata/config"sv, "w");
			io::fopen(setup::test_dir() / "inside_git/.git/.covdata/gitdir"sv, "w");
		}

		std::error_code ec{};
		auto const repo = cov::repository::open(setup::test_dir() / "sysroot"sv,
		                                        setup::test_dir() / "inside_git/.git/.covdata"sv, ec);
		ASSERT_TRUE(ec);
	}

	TEST_F(repository, git_missing) {
		git::init init{};

		run_setup(make_setup(remove_all("repository"sv), create_directories("repository"sv),
		                     init_repo("repository/.covdata"sv, "repository/.git"sv)));

		std::error_code ec{};
		auto const covdir = cov::repository::discover(setup::test_dir() / "repository"sv, ec);
		ASSERT_FALSE(ec);
		ASSERT_EQ(setup::get_path(canonical(setup::test_dir() / "repository/.covdata"sv)), setup::get_path(covdir));

		auto const repo = cov::repository::open(setup::test_dir() / "sysroot"sv, covdir, ec);
		ASSERT_TRUE(ec);
	}

	TEST_F(repository, no_reports) {
		git::init init{};

		run_setup(make_setup(remove_all("repository"sv), init_git_workspace("repository"sv),
		                     init_repo("repository/.covdata"sv, "repository/.git"sv)));

		std::error_code ec{};
		auto const covdir = cov::repository::discover(setup::test_dir() / "repository"sv, ec);
		ASSERT_FALSE(ec);
		ASSERT_EQ(setup::get_path(canonical(setup::test_dir() / "repository/.covdata"sv)), setup::get_path(covdir));

		auto const repo = cov::repository::open(setup::test_dir() / "sysroot"sv, covdir, ec);
		ASSERT_FALSE(ec);
		ASSERT_TRUE(repo.refs());

		auto const HEAD = repo.refs()->lookup("HEAD"sv);
		ASSERT_TRUE(HEAD);
		ASSERT_EQ(reference_type::symbolic, HEAD->reference_type());

		auto const branch = HEAD->peel_target();
		ASSERT_TRUE(branch);
		ASSERT_EQ(reference_type::undetermined, branch->reference_type());
		ASSERT_EQ("main"sv, branch->shorthand());

		auto const head = repo.current_head();
		ASSERT_EQ("main"sv, head.branch);
		ASSERT_FALSE(head.tip);
		ASSERT_TRUE(head.ref);
	}

	TEST_F(repository, detached) {
		git::init init{};

		run_setup(make_setup(remove_all("repository"sv), init_git_workspace("repository"sv),
		                     init_repo("repository/.covdata"sv, "repository/.git"sv),
		                     touch("repository/.covdata/HEAD"sv, "f8e21b2735744fa148e8c6e0bb59d7629857d2a7\n"sv)));

		static constexpr git_oid f8e21b273 = {.type = GIT_OID_SHA1,
		                                      .id = {0xf8, 0xe2, 0x1b, 0x27, 0x35, 0x74, 0x4f, 0xa1, 0x48, 0xe8,
		                                             0xc6, 0xe0, 0xbb, 0x59, 0xd7, 0x62, 0x98, 0x57, 0xd2, 0xa7}};

		std::error_code ec{};
		auto const covdir = cov::repository::discover(setup::test_dir() / "repository"sv, ec);
		ASSERT_FALSE(ec);
		ASSERT_EQ(setup::get_path(canonical(setup::test_dir() / "repository/.covdata"sv)), setup::get_path(covdir));

		auto const repo = cov::repository::open(setup::test_dir() / "sysroot"sv, covdir, ec);
		ASSERT_FALSE(ec);
		ASSERT_TRUE(repo.refs());

		auto const HEAD = repo.refs()->lookup("HEAD"sv);
		ASSERT_TRUE(HEAD);
		ASSERT_EQ(reference_type::direct, HEAD->reference_type());

		auto const head = repo.current_head();
		ASSERT_TRUE(head.branch.empty());
		ASSERT_TRUE(head.tip);
		ASSERT_EQ(f8e21b273, head.tip);
	}

	TEST_F(repository, empty_HEAD) {
		git::init init{};

		run_setup(make_setup(remove_all("repository"sv), init_git_workspace("repository"sv),
		                     init_repo("repository/.covdata"sv, "repository/.git"sv),
		                     touch("repository/.covdata/HEAD"sv, "\n"sv)));

		std::error_code ec{};
		auto const covdir = cov::repository::discover(setup::test_dir() / "repository"sv, ec);
		ASSERT_FALSE(ec);
		ASSERT_EQ(setup::get_path(canonical(setup::test_dir() / "repository/.covdata"sv)), setup::get_path(covdir));

		auto const repo = cov::repository::open(setup::test_dir() / "sysroot"sv, covdir, ec);
		ASSERT_FALSE(ec);
		ASSERT_TRUE(repo.refs());

		auto const HEAD = repo.refs()->lookup("HEAD"sv);
		ASSERT_FALSE(HEAD);

		auto const head = repo.current_head();
		ASSERT_TRUE(head.branch.empty());
		ASSERT_FALSE(head.tip);
	}

	TEST_F(repository, detached_to_tag) {
		git::init init{};

		run_setup(
		    make_setup(remove_all("repository"sv), init_git_workspace("repository"sv),
		               init_repo("repository/.covdata"sv, "repository/.git"sv),
		               touch("repository/.covdata/refs/tags/v1.0.0"sv, "f8e21b2735744fa148e8c6e0bb59d7629857d2a7\n"sv),
		               touch("repository/.covdata/HEAD"sv, "ref: refs/tags/v1.0.0\n"sv)));

		static constexpr git_oid f8e21b273 = {.type = GIT_OID_SHA1,
		                                      .id = {0xf8, 0xe2, 0x1b, 0x27, 0x35, 0x74, 0x4f, 0xa1, 0x48, 0xe8,
		                                             0xc6, 0xe0, 0xbb, 0x59, 0xd7, 0x62, 0x98, 0x57, 0xd2, 0xa7}};

		std::error_code ec{};
		auto const covdir = cov::repository::discover(setup::test_dir() / "repository"sv, ec);
		ASSERT_FALSE(ec);
		ASSERT_EQ(setup::get_path(canonical(setup::test_dir() / "repository/.covdata"sv)), setup::get_path(covdir));

		auto const repo = cov::repository::open(setup::test_dir() / "sysroot"sv, covdir, ec);
		ASSERT_FALSE(ec);
		ASSERT_TRUE(repo.refs());

		auto const HEAD = repo.refs()->lookup("HEAD"sv);
		ASSERT_TRUE(HEAD);
		ASSERT_EQ(reference_type::symbolic, HEAD->reference_type());

		auto const head = repo.current_head();
		ASSERT_TRUE(head.branch.empty());
		ASSERT_TRUE(head.tip);
		ASSERT_EQ(f8e21b273, head.tip);
	}

	TEST_F(repository, detached_to_dangling_tag) {
		git::init init{};

		run_setup(make_setup(remove_all("repository"sv), init_git_workspace("repository"sv),
		                     init_repo("repository/.covdata"sv, "repository/.git"sv),
		                     touch("repository/.covdata/HEAD"sv, "ref: refs/tags/v1.0.0\n"sv)));

		std::error_code ec{};
		auto const covdir = cov::repository::discover(setup::test_dir() / "repository"sv, ec);
		ASSERT_FALSE(ec);
		ASSERT_EQ(setup::get_path(canonical(setup::test_dir() / "repository/.covdata"sv)), setup::get_path(covdir));

		auto const repo = cov::repository::open(setup::test_dir() / "sysroot"sv, covdir, ec);
		ASSERT_FALSE(ec);
		ASSERT_TRUE(repo.refs());

		auto const HEAD = repo.refs()->lookup("HEAD"sv);
		ASSERT_TRUE(HEAD);
		ASSERT_EQ(reference_type::symbolic, HEAD->reference_type());

		auto const head = repo.current_head();
		ASSERT_TRUE(head.branch.empty());
		ASSERT_FALSE(head.tip);
	}

	TEST_F(repository, update_head) {
		git::init init{};

		run_setup(make_setup(remove_all("repository"sv), init_git_workspace("repository"sv),
		                     init_repo("repository/.covdata"sv, "repository/.git"sv),
		                     touch("repository/.covdata/HEAD"sv, "ref: refs/tags/v1.0.0\n"sv)));

		std::error_code ec{};
		auto const covdir = cov::repository::discover(setup::test_dir() / "repository"sv, ec);
		ASSERT_FALSE(ec);
		ASSERT_EQ(setup::get_path(canonical(setup::test_dir() / "repository/.covdata"sv)), setup::get_path(covdir));

		auto const repo = cov::repository::open(setup::test_dir() / "sysroot"sv, covdir, ec);
		ASSERT_FALSE(ec);
		ASSERT_TRUE(repo.refs());

		static constexpr git_oid f8e21b273 = {.type = GIT_OID_SHA1,
		                                      .id = {0xf8, 0xe2, 0x1b, 0x27, 0x35, 0x74, 0x4f, 0xa1, 0x48, 0xe8,
		                                             0xc6, 0xe0, 0xbb, 0x59, 0xd7, 0x62, 0x98, 0x57, 0xd2, 0xa7}};

		ASSERT_FALSE(repo.update_current_head(f8e21b273, {"main"s, {}}));
		ASSERT_TRUE(repo.update_current_head(f8e21b273, {{}, {}}));

		repo.refs()->create("HEAD"sv, "refs/heads/main"sv);
		ASSERT_FALSE(repo.update_current_head(f8e21b273, {{}, git::oid{f8e21b273}}));
		ASSERT_TRUE(repo.update_current_head(f8e21b273, {"main"s, {}}));
	}

	TEST_F(repository, loop_in_head) {
		git::init init{};

		run_setup(make_setup(remove_all("repository"sv), init_git_workspace("repository"sv),
		                     init_repo("repository/.covdata"sv, "repository/.git"sv),
		                     touch("repository/.covdata/HEAD"sv, "ref: refs/heads/one\n"sv),
		                     touch("repository/.covdata/refs/heads/one"sv, "ref: refs/heads/two\n"sv),
		                     touch("repository/.covdata/refs/heads/two"sv, "ref: refs/heads/one\n"sv)));

		std::error_code ec{};
		auto const covdir = cov::repository::discover(setup::test_dir() / "repository"sv, ec);
		ASSERT_FALSE(ec);
		auto const repo = cov::repository::open(setup::test_dir() / "sysroot"sv, covdir, ec);
		ASSERT_FALSE(ec);

		static constexpr git_oid f8e21b273 = {.type = GIT_OID_SHA1,
		                                      .id = {0xf8, 0xe2, 0x1b, 0x27, 0x35, 0x74, 0x4f, 0xa1, 0x48, 0xe8,
		                                             0xc6, 0xe0, 0xbb, 0x59, 0xd7, 0x62, 0x98, 0x57, 0xd2, 0xa7}};

		auto const head = repo.current_head();
		ASSERT_TRUE(head.is_loop());
		ASSERT_TRUE(head.branch.empty());
		ASSERT_FALSE(head.tip);
		ASSERT_FALSE(head == current_head_type{});

		// neither as what it is, nor as an empty repository
		ASSERT_FALSE(repo.update_current_head(f8e21b273, head));
		ASSERT_FALSE(repo.update_current_head(f8e21b273, {}));

		auto const HEAD = repo.refs()->lookup("HEAD"sv);
		ASSERT_TRUE(HEAD);
		ASSERT_EQ("refs/heads/one"sv, HEAD->symbolic_target());
		for (auto const& [name, target] :
		     {std::pair{"refs/heads/one"sv, "refs/heads/two"sv}, std::pair{"refs/heads/two"sv, "refs/heads/one"sv}}) {
			auto const ref = repo.refs()->lookup(name);
			ASSERT_TRUE(ref);
			ASSERT_EQ(target, ref->symbolic_target());
		}
	}

	TEST_F(repository, dwim) {
		git::init init{};

		run_setup(make_setup(
		    remove_all("repository"sv), init_git_workspace("repository"sv),
		    init_repo("repository/.covdata"sv, "repository/.git"sv),
		    touch("repository/.covdata/refs/heads/main"sv, "f8e21b2735744fa148e8c6e0bb59d7629857d2a7\n"sv),
		    touch("repository/.covdata/refs/tags/v1.0.0"sv, "cb62947f3ebcaf2869b0a7c1c76673db3641b72a\n"sv)));

		std::error_code ec{};
		auto const covdir = cov::repository::discover(setup::test_dir() / "repository"sv, ec);
		ASSERT_FALSE(ec);
		ASSERT_EQ(setup::get_path(canonical(setup::test_dir() / "repository/.covdata"sv)), setup::get_path(covdir));

		auto const repo = cov::repository::open(setup::test_dir() / "sysroot"sv, covdir, ec);
		ASSERT_FALSE(ec);
		ASSERT_TRUE(repo.refs());

		auto const HEAD = as_a<cov::reference>(repo.dwim("HEAD"sv));
		ASSERT_TRUE(HEAD);
		auto const peeled = HEAD->peel_target();
		ASSERT_TRUE(peeled);
		ASSERT_EQ("main"sv, peeled->shorthand());
		ASSERT_TRUE(peeled->references_branch());

		auto const tag = as_a<cov::tag>(repo.dwim("tags/v1.0.0"sv));
		ASSERT_TRUE(tag);
		ASSERT_EQ("v1.0.0"sv, tag->name());

		auto const branch = as_a<cov::branch>(repo.dwim("heads/main"sv));
		ASSERT_TRUE(branch);
		ASSERT_EQ("main"sv, branch->name());

		static constexpr git_oid f8e21b273 = {.type = GIT_OID_SHA1,
		                                      .id = {0xf8, 0xe2, 0x1b, 0x27, 0x35, 0x74, 0x4f, 0xa1, 0x48, 0xe8,
		                                             0xc6, 0xe0, 0xbb, 0x59, 0xd7, 0x62, 0x98, 0x57, 0xd2, 0xa7}};

		auto const head = repo.current_head();
		ASSERT_EQ("main"sv, head.branch);
		ASSERT_TRUE(head.tip);
		ASSERT_EQ(f8e21b273, head.tip);
	}

	TEST_F(repository, lookup_report) {
		git::init init{};
		git::oid report_id{};

		run_setup(make_setup(remove_all("repository"sv), init_git_workspace("repository"sv),
		                     init_repo("repository/.covdata"sv, "repository/.git"sv)));

		report rprt = {
		    .add_time_utc = sys_seconds{0x11223344556677s},
		    .head = {.commit = git::oid::from("36109a1c35e0d5cf3e5e68d896c8b1b4be565525"),
		             .branch = "develop"s,
		             .author_name = "Johnny Appleseed"s,
		             .author_email = "johnny@appleseed.com"s,
		             .committer_name = "Johnny Appleseed"s,
		             .committer_email = "johnny@appleseed.com"s,
		             .message = "Initial commit"s,
		             .commit_time_utc = sys_seconds{0x11223344556677s}},
		    .files = {{.name = "main.cpp"sv, .lines = {{10, 1}, {11, 1}, {12, 1}, {15, 0}, {16, 0}, {18, 0}, {19, 0}}},
		              {.name = "module.cpp"sv,
		               .lines = {{10, 15},
		                         {11, 15},
		                         {12, 10},
		                         {13, 5},
		                         {14, 15},
		                         {100, 15},
		                         {101, 15},
		                         {102, 10},
		                         {103, 5},
		                         {104, 15}},
		               .finish = 20}}};

		// write
		{
			auto backend = backend::loose_backend(setup::test_dir() / "repository/.covdata/objects/coverage"sv);
			ASSERT_TRUE(backend);

			auto total = io::v1::coverage_stats::init();
			files::builder builder{};
			for (auto const& file : rprt.files) {
				auto cvg_object = from_lines(file.lines, file.finish);
				ASSERT_TRUE(cvg_object);
				git::oid line_cvg_id{};
				ASSERT_TRUE(backend->write(line_cvg_id, cvg_object));

				auto file_stats = stats(*cvg_object);
				total += file_stats;

				ASSERT_TRUE(file.add_to(builder, *backend, file_stats, line_cvg_id, zero_id, zero_id));
			}

			auto cvg_files = builder.extract(git::oid{});
			ASSERT_TRUE(cvg_files);
			git::oid files_id{};
			ASSERT_TRUE(backend->write(files_id, cvg_files));

			ASSERT_TRUE(write_report(*backend, report_id,
			                         {.parent = rprt.parent,
			                          .commit = rprt.head.info(),
			                          .files_id = files_id,
			                          .added = rprt.add_time_utc,
			                          .stats = total}));
		}
		ASSERT_EQ("8f9915f7469b99aab7deb86de7636de87bb13617"sv, report_id.str());

		// read
		std::error_code ec{};
		auto repo =
		    cov::repository::open(setup::test_dir() / "sysroot"sv, setup::test_dir() / "repository/.covdata"sv, ec);
		ASSERT_FALSE(ec);

		auto cvg_report = repo.lookup<cov::report>(report_id, ec);
		ASSERT_FALSE(ec);
		ASSERT_TRUE(cvg_report);

		ASSERT_TRUE(cvg_report->git_id());
		auto const commit = cvg_report->git(repo, ec);
		ASSERT_FALSE(ec);
		ASSERT_TRUE(commit);
		ASSERT_TRUE(commit->oid());
		ASSERT_EQ(*cvg_report->git_id(), *commit->oid());
		ASSERT_EQ(rprt.head.commit, commit->commit_id());
		ASSERT_EQ(rprt.head.branch, commit->branch());
		ASSERT_EQ(rprt.head.author_name, commit->author().name);
		ASSERT_EQ(rprt.head.author_email, commit->author().email);
		ASSERT_EQ(rprt.head.commit_time_utc, commit->author().date);
		ASSERT_EQ(rprt.head.committer_name, commit->committer().name);
		ASSERT_EQ(rprt.head.committer_email, commit->committer().email);
		ASSERT_EQ(rprt.head.commit_time_utc, commit->committer().date);
		ASSERT_EQ(""sv, commit->encoding());
		ASSERT_EQ(rprt.head.message, commit->message());
		ASSERT_EQ(rprt.add_time_utc, cvg_report->add_time_utc());

		auto cvg_files = cvg_report->files(repo, ec);
		ASSERT_TRUE(cvg_files);
		auto const entries = cvg_files->entries();
		ASSERT_EQ(rprt.files.size(), entries.size());

		auto const count = entries.size();
		for (auto index = 0u; index < count; ++index) {
			auto& entry = entries[index];
			auto& file = rprt.files[index];
			ASSERT_EQ(file.name, entry->path());

			auto cvg_lines = entry->load_lines(repo, ec);
			ASSERT_TRUE(cvg_lines);
			ASSERT_FALSE(entry->load_functions(repo, ec));
			ASSERT_FALSE(ec);
			unsigned finish{0};
			auto const cvg = from_coverage(*cvg_lines, finish);
			ASSERT_EQ(file.finish, finish);
			ASSERT_EQ(file.lines, cvg);
		}
	}

	TEST_F(repository, write_report) {
		git::init init{};
		git::oid report_id{};

		run_setup(make_setup(remove_all("repository"sv), init_git_workspace("repository"sv),
		                     init_repo("repository/.covdata"sv, "repository/.git"sv)));

		report rprt = {
		    .add_time_utc = sys_seconds{0x11223344556677s},
		    .head = {.commit = git::oid::from("36109a1c35e0d5cf3e5e68d896c8b1b4be565525"),
		             .branch = "develop"s,
		             .author_name = "Johnny Appleseed"s,
		             .author_email = "johnny@appleseed.com"s,
		             .committer_name = "Johnny Appleseed"s,
		             .committer_email = "johnny@appleseed.com"s,
		             .message = "Initial commit"s,
		             .commit_time_utc = sys_seconds{0x11223344556677s}},
		    .files = {{.name = "main.cpp"sv, .lines = {{10, 1}, {11, 1}, {12, 1}, {15, 0}, {16, 0}, {18, 0}, {19, 0}}},
		              {.name = "module.cpp"sv,
		               .lines = {{10, 15},
		                         {11, 15},
		                         {12, 10},
		                         {13, 5},
		                         {14, 15},
		                         {100, 15},
		                         {101, 15},
		                         {102, 10},
		                         {103, 5},
		                         {104, 15}},
		               .finish = 20}}};

		std::error_code ec{};
		auto repo =
		    cov::repository::open(setup::test_dir() / "sysroot"sv, setup::test_dir() / "repository/.covdata"sv, ec);
		ASSERT_FALSE(ec);

		// write
		{
			auto total = io::v1::coverage_stats::init();
			files::builder builder{};
			for (auto const& file : rprt.files) {
				auto cvg_object = from_lines(file.lines, file.finish);
				ASSERT_TRUE(cvg_object);
				git::oid line_cvg_id{};
				ASSERT_TRUE(repo.write(line_cvg_id, cvg_object));

				auto file_stats = stats(*cvg_object);
				total += file_stats;

				ASSERT_TRUE(file.add_to(builder, repo, file_stats, line_cvg_id, zero_id, zero_id));
			}

			auto cvg_files = builder.extract(git::oid{});
			ASSERT_TRUE(cvg_files);
			git::oid files_id{};
			ASSERT_TRUE(repo.write(files_id, cvg_files));

			ASSERT_TRUE(write_report(repo, report_id,
			                         {.parent = rprt.parent,
			                          .commit = rprt.head.info(),
			                          .files_id = files_id,
			                          .added = rprt.add_time_utc,
			                          .stats = total}));
		}
		ASSERT_EQ("8f9915f7469b99aab7deb86de7636de87bb13617"sv, report_id.str());

		// read
		auto cvg_report = repo.lookup<cov::report>(report_id, ec);
		ASSERT_FALSE(ec);
		ASSERT_TRUE(cvg_report);

		ASSERT_TRUE(cvg_report->git_id());
		auto const commit = cvg_report->git(repo, ec);
		ASSERT_FALSE(ec);
		ASSERT_TRUE(commit);
		ASSERT_TRUE(commit->oid());
		ASSERT_EQ(*cvg_report->git_id(), *commit->oid());
		ASSERT_EQ(rprt.head.commit, commit->commit_id());
		ASSERT_EQ(rprt.head.branch, commit->branch());
		ASSERT_EQ(rprt.head.author_name, commit->author().name);
		ASSERT_EQ(rprt.head.author_email, commit->author().email);
		ASSERT_EQ(rprt.head.commit_time_utc, commit->author().date);
		ASSERT_EQ(rprt.head.committer_name, commit->committer().name);
		ASSERT_EQ(rprt.head.committer_email, commit->committer().email);
		ASSERT_EQ(rprt.head.commit_time_utc, commit->committer().date);
		ASSERT_EQ(""sv, commit->encoding());
		ASSERT_EQ(rprt.head.message, commit->message());
		ASSERT_EQ(rprt.add_time_utc, cvg_report->add_time_utc());

		auto cvg_files = cvg_report->files(repo, ec);
		ASSERT_TRUE(cvg_files);
		auto const entries = cvg_files->entries();
		ASSERT_EQ(rprt.files.size(), entries.size());

		auto const count = entries.size();
		for (auto index = 0u; index < count; ++index) {
			auto& entry = entries[index];
			auto& file = rprt.files[index];
			ASSERT_EQ(file.name, entry->path());

			auto cvg_lines = entry->load_lines(repo, ec);
			ASSERT_TRUE(cvg_lines);
			ASSERT_FALSE(entry->load_functions(repo, ec));
			ASSERT_FALSE(ec);
			unsigned finish{0};
			auto const cvg = from_coverage(*cvg_lines, finish);
			ASSERT_EQ(file.finish, finish);
			ASSERT_EQ(file.lines, cvg);
		}
	}

	TEST_F(repository, blob) {
		git::init init{};
		git::oid file_id{};

		run_setup(make_setup(remove_all("repository"sv), init_git_workspace("repository"sv),
		                     init_repo("repository/.covdata"sv, "repository/.git"sv)));

		std::error_code ec{};
		auto repo =
		    cov::repository::open(setup::test_dir() / "sysroot"sv, setup::test_dir() / "repository/.covdata"sv, ec);
		ASSERT_FALSE(ec);

		static constexpr auto text = R"(This is text of the file.
It has two lines.
)"sv;
		ASSERT_TRUE(repo.write(file_id, {text.data(), text.size()}));
		ASSERT_EQ("750229e9588ba0f8a2d4c15d64bb089fe135734d"sv, file_id.str());

		auto blob_obj = repo.lookup<cov::object>(file_id, ec);
		ASSERT_FALSE(ec);
		ASSERT_TRUE(blob_obj);
		ASSERT_TRUE(is_a<cov::blob>(blob_obj));
		ASSERT_EQ(obj_blob, blob_obj->type());
		auto blob = as_a<cov::blob>(blob_obj);
		ASSERT_TRUE(blob);
		ASSERT_EQ(cov::origin::cov, blob->origin());
		ASSERT_TRUE(blob->peek());

		auto data = blob->peek().raw();
		auto view = std::string_view{reinterpret_cast<char const*>(data.data()), data.size()};
		ASSERT_EQ(text, view);

		git::oid new_one{};
		ASSERT_FALSE(repo.write(new_one, blob));

		auto unlinked = blob->peel_and_unlink();
		ASSERT_TRUE(unlinked);
		ASSERT_FALSE(blob->peek());
	}

	TEST_F(repository, blob_in_git) {
		git::init init{};
		git::oid file_id{};

		run_setup(make_setup(remove_all("repository"sv), init_git_workspace("repository"sv),
		                     init_repo("repository/.covdata"sv, "repository/.git"sv)));

		std::error_code ec{};
		static constexpr auto text = R"(This is text of the file.
It has two lines.
)"sv;

		{
			auto const odb = git::odb::open(setup::test_dir() / "repository/.git/objects"sv, ec);
			ASSERT_FALSE(ec);
			ASSERT_TRUE(odb);
			ec = odb.write(file_id, {text.data(), text.size()}, GIT_OBJECT_BLOB);
			ASSERT_EQ("750229e9588ba0f8a2d4c15d64bb089fe135734d"sv, file_id.str());
		}

		auto repo =
		    cov::repository::open(setup::test_dir() / "sysroot"sv, setup::test_dir() / "repository/.covdata"sv, ec);
		ASSERT_FALSE(ec);

		auto blob = repo.lookup<cov::blob>(file_id, ec);
		ASSERT_FALSE(ec);
		ASSERT_TRUE(blob);
		ASSERT_EQ(cov::origin::git, blob->origin());
		ASSERT_TRUE(blob->peek());

		auto data = blob->peek().raw();
		auto view = std::string_view{reinterpret_cast<char const*>(data.data()), data.size()};
		ASSERT_EQ(text, view);
	}

	TEST_F(repository, nonexistent_blob) {
		git::init init{};
		auto const file_id = git::oid::from("750229e9588ba0f8a2d4c15d64bb089fe135734d"sv);

		run_setup(make_setup(remove_all("repository"sv), init_git_workspace("repository"sv),
		                     init_repo("repository/.covdata"sv, "repository/.git"sv)));

		std::error_code ec{};
		auto repo =
		    cov::repository::open(setup::test_dir() / "sysroot"sv, setup::test_dir() / "repository/.covdata"sv, ec);
		ASSERT_FALSE(ec);

		auto blob = repo.lookup<cov::blob>(file_id, ec);
		ASSERT_TRUE(ec);
		ASSERT_FALSE(blob);
	}
}  // namespace cov::testing

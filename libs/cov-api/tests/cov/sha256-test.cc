// Copyright (c) 2027 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <git2/repository.h>
#include <gtest/gtest.h>
#include <cov/db.hh>
#include <cov/git2/error.hh>
#include <cov/git2/global.hh>
#include <cov/git2/odb.hh>
#include <cov/io/safe_stream.hh>
#include <cov/report.hh>
#include <cov/repository.hh>
#include <cstdio>
#include <string>
#include <utility>
#include <vector>
#include "setup.hh"
#include "v1_objects.hh"

namespace cov::testing {
	using namespace ::std::literals;
	using namespace git::literals;

	class sha256 : public ::testing::Test {
	protected:
		void SetUp() override {
			std::error_code ec{};
			std::filesystem::remove_all(root_, ec);
			ASSERT_FALSE(ec) << ec.message();

			git_repository_init_options opts = GIT_REPOSITORY_INIT_OPTIONS_INIT;
			opts.flags = GIT_REPOSITORY_INIT_MKPATH;
			opts.oid_type = GIT_OID_SHA256;
			git_repository* created{};
			ASSERT_EQ(0, git_repository_init_ext(&created, setup::get_path(root_).c_str(), &opts));
			git_repository_free(created);

			repo_ = cov::repository::init(setup::test_dir() / "sysroot"sv, cov_dir_, root_ / ".git"sv, ec);
			ASSERT_FALSE(ec) << ec.message();
		}

		git::oid write_text(std::string_view text) {
			io::safe_z_stream out{cov_dir_ / "objects/coverage"sv, "object"sv, GIT_OID_SHA256};
			EXPECT_TRUE(out.opened());
			EXPECT_EQ(text.size(), out.write(git::bytes{text}));
			return out.finish();
		}

		static ref_ptr<files> list_of(git::oid_view coverage) {
			files::builder builder{};
			builder.add("main.cc"sv, io::v1::coverage_stats{10, {5, 4}, {3, 2}, {0, 0}}, coverage);
			return builder.extract(git::oid{});
		}

		git::init memory_{};
		std::filesystem::path root_{setup::test_dir() / "sha256"sv};
		std::filesystem::path cov_dir_{root_ / ".git/.covdata"sv};
		cov::repository repo_{};
		git::oid coverage_id_ = "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"_oid;
	};

	TEST_F(sha256, object) {
		EXPECT_EQ(GIT_OID_SHA256, repo_.oid_type());

		git::oid id{}, calculated{};
		ASSERT_TRUE(repo_.write(id, list_of(coverage_id_)));
		ASSERT_TRUE(repo_.calc_id(calculated, list_of(coverage_id_)));
		EXPECT_EQ(GIT_OID_SHA256, id.type());
		EXPECT_EQ(id, calculated);
		EXPECT_TRUE(std::filesystem::exists(cov_dir_ / "objects/coverage"sv / id.path()));

		std::error_code ec{};
		auto const list = repo_.lookup<files>(id, ec);
		ASSERT_FALSE(ec) << ec.message();
		ASSERT_TRUE(list);
		ASSERT_EQ(1u, list->entries().size());
		ASSERT_TRUE(list->entries().front()->coverage_id());
		EXPECT_EQ(coverage_id_, *list->entries().front()->coverage_id());
	}

	TEST_F(sha256, shortened) {
		git::oid id{};
		ASSERT_TRUE(repo_.write(id, list_of(coverage_id_)));
		auto const text = id.str();
		for (auto const length : {4u, 39u, 40u, 41u, 63u, 64u}) {
			auto const found = as_a<files>(repo_.find_partial(text.substr(0, length)));
			ASSERT_TRUE(found) << length;
			EXPECT_EQ(id, found->oid()) << length;
		}
		EXPECT_FALSE(repo_.find_partial(text + "0"));
	}

	TEST_F(sha256, ids_of_wrong_type) {
		static constexpr auto sha1 = "a9993e364706816aba3e25717850c26c9cd0d89d"sv;
		std::error_code ec{};

		// these two differ only by the id
		auto const write_list = [this](std::string_view coverage_id) {
			auto const payload = std::string{coverage_id} + " 10, 5 4, 3 2, 0 0\tmain.cc\n";
			return write_text("files " + std::to_string(payload.size()) + '\0' + payload);
		};
		auto const id = write_list(coverage_id_.str());
		EXPECT_TRUE(repo_.lookup<files>(id, ec));
		EXPECT_FALSE(ec) << ec.message();
		EXPECT_FALSE(repo_.lookup<files>(write_list(sha1), ec));
		EXPECT_TRUE(ec);

		ASSERT_TRUE(io::fopen(cov_dir_ / "refs/heads/main"sv, "wb").store(sha1.data(), sha1.size()));
		EXPECT_FALSE(repo_.refs()->lookup("refs/heads/main"sv));
		ASSERT_TRUE(repo_.refs()->create("refs/heads/main"sv, id));
		auto const ref = repo_.refs()->lookup("refs/heads/main"sv);
		ASSERT_TRUE(ref);
		ASSERT_TRUE(ref->direct_target());
		EXPECT_EQ(id, *ref->direct_target());
	}

	// The ids inside would be always SHA-1
	TEST_F(sha256, old_format) {
		std::error_code ec{};
		EXPECT_FALSE(repo_.lookup<cov::object>(write_text(v1::files_v1), ec));
	}

	TEST_F(sha256, blobs) {
		static constexpr auto in_git = "from git\n"sv;
		static constexpr auto in_cov = "from cov\n"sv;
		std::error_code ec{};

		git::oid git_id{}, cov_id{};
		auto const odb = git::odb::open(root_ / ".git/objects"sv, ec, GIT_OID_SHA256);
		ASSERT_FALSE(ec) << ec.message();
		ASSERT_FALSE(odb.write(git_id, git::bytes{in_git}, GIT_OBJECT_BLOB));
		ASSERT_TRUE(repo_.write(cov_id, git::bytes{in_cov}));
		EXPECT_EQ(GIT_OID_SHA256, cov_id.type());

		git::oid hashed{};
		git::odb::hash(hashed, git::bytes{in_git}, GIT_OBJECT_BLOB, GIT_OID_SHA256);
		EXPECT_EQ(git_id, hashed);

		for (auto const& [id, origin] : {std::pair{git_id, origin::git}, std::pair{cov_id, origin::cov}}) {
			auto const blob = repo_.lookup<cov::blob>(id, ec);
			ASSERT_FALSE(ec) << ec.message();
			ASSERT_TRUE(blob);
			EXPECT_EQ(origin, blob->origin());
			EXPECT_TRUE(repo_.load_raw(id, 8, ec));
			EXPECT_FALSE(ec) << ec.message();
		}
	}

	class links : public ::testing::TestWithParam<git_oid_t> {
	protected:
		using named_object = std::pair<std::string_view, ref_ptr<object>>;

		static git::oid id_of(git_oid_t type) {
			return type == GIT_OID_SHA256 ? "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"_oid
			                              : "a9993e364706816aba3e25717850c26c9cd0d89d"_oid;
		}

		// Every object has one link set to tested and all the other to good
		static std::vector<named_object> objects(git::oid const& good, git::oid const& tested) {
			static constexpr io::v1::coverage_stats stats{10, {5, 4}, {3, 2}, {0, 0}};
			auto const now = sys_seconds{1700000000s};

			auto const report = [&](git::oid const& parent, git::oid const& git, git::oid const& build,
			                        git::oid const& files, git::oid const& hits) {
				cov::report::builder builds{};
				builds.add_nfo({.build_id = build, .files_id = files, .hits = hits, .props = {}, .stats = stats});
				return cov::report::create({.parent_id = parent, .git_id = git, .add_time_utc = now, .stats = stats},
				                           builds.release());
			};
			auto const build = [&](git::oid const& git, git::oid const& files, git::oid const& hits) {
				return cov::build::create({.git_id = git,
				                           .files_id = files,
				                           .hits = hits,
				                           .collect_time_utc = now,
				                           .props_json = {},
				                           .stats = stats});
			};
			auto const list = [&](git::oid const& coverage) {
				files::builder builder{};
				builder.add("main.cc"sv, stats, coverage);
				return builder.extract(git::oid{});
			};

			return {
			    {"report: parent"sv, report(tested, good, good, good, good)},
			    {"report: git"sv, report(good, tested, good, good, good)},
			    {"report: build"sv, report(good, good, tested, good, good)},
			    {"report: files"sv, report(good, good, good, tested, good)},
			    {"report: hits"sv, report(good, good, good, good, tested)},
			    {"build: git"sv, build(tested, good, good)},
			    {"build: files"sv, build(good, tested, good)},
			    {"build: hits"sv, build(good, good, tested)},
			    {"git: commit"sv, commit_info::from_lines(git::oid{}, tested, "main"sv, "A <a@b> 1 +0000"sv,
			                                              "A <a@b> 1 +0000"sv, {}, "message\n"sv)},
			    {"files: coverage"sv, list(tested)},
			    {"coverage: blob"sv, file_coverage::create(stats, tested, good, good, good)},
			    {"coverage: lines"sv, file_coverage::create(stats, good, tested, good, good)},
			    {"coverage: functions"sv, file_coverage::create(stats, good, good, tested, good)},
			    {"coverage: branches"sv, file_coverage::create(stats, good, good, good, tested)},
			};
		}
	};

	TEST_P(links, have_the_type_of_the_database) {
		auto const type = GetParam();
		auto const good = id_of(type);
		auto const wrong = id_of(type == GIT_OID_SHA1 ? GIT_OID_SHA256 : GIT_OID_SHA1);

		auto const root = setup::test_dir() / "links"sv;
		std::error_code ec{};
		std::filesystem::remove_all(root, ec);
		ASSERT_FALSE(ec) << ec.message();
		auto const db = backend::loose_backend(root, type);

		for (auto const& [name, obj] : objects(good, wrong)) {
			git::oid id{};
			EXPECT_FALSE(db->write(id, obj)) << name;
			EXPECT_FALSE(db->calc_id(id, obj)) << name;
			EXPECT_TRUE(id.is_zero()) << name;
		}
		// not even a temporary file
		EXPECT_FALSE(std::filesystem::exists(root));

		for (auto const& [name, obj] : objects(good, good)) {
			git::oid id{}, calculated{};
			EXPECT_TRUE(db->write(id, obj)) << name;
			EXPECT_TRUE(db->calc_id(calculated, obj)) << name;
			EXPECT_EQ(type, id.type()) << name;
			EXPECT_EQ(id, calculated) << name;
			EXPECT_TRUE(db->lookup<object>(id)) << name;
		}
	}

	INSTANTIATE_TEST_SUITE_P(types, links, ::testing::Values(GIT_OID_SHA1, GIT_OID_SHA256));
}  // namespace cov::testing

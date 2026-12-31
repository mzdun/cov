// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <fmt/format.h>
#include <git2/blob.h>
#include <git2/commit.h>
#include <git2/errors.h>
#include <git2/signature.h>
#include <gtest/gtest.h>
#include <cov/git2/commit.hh>
#include <cov/git2/error.hh>
#include <cov/git2/global.hh>
#include <cov/git2/repository.hh>
#include <cov/git2/tree.hh>
#include <cov/report.hh>
#include <cov/repository.hh>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>
#include "setup.hh"

namespace cov::testing {
	using namespace ::std::literals;

	namespace {
		using renames_map = std::map<std::string, commit_file_diff>;

		struct path_stat {
			std::string_view path;
			io::v1::coverage_stats stats{};
		};

		// Not in the database: only the paths and stats are compared
		auto const coverage_id = git::oid::from("0123456789abcdef0123456789abcdef01234567"sv);

		ref_ptr<files> make_list(std::vector<path_stat> const& entries) {
			files::builder builder{};
			for (auto const& [path, stats] : entries) {
				builder.add(path, stats, coverage_id);
			}
			return files::create(builder.release());
		}

		constexpr io::v1::coverage_stats S1{10, {5, 1}, {0, 0}, {0, 0}};
		constexpr io::v1::coverage_stats S2{20, {8, 2}, {0, 0}, {0, 0}};
		constexpr io::v1::coverage_stats S3{30, {9, 3}, {0, 0}, {0, 0}};
		constexpr io::v1::coverage_stats S4{40, {7, 4}, {0, 0}, {0, 0}};
		constexpr io::v1::coverage_stats NONE{};
	}  // namespace

	// ---------------------------------------------------------------------
	// diff_file_lists: pairing of two file lists with a given rename map
	// ---------------------------------------------------------------------

	struct lists_test {
		std::string_view name;
		std::vector<path_stat> older{};
		std::vector<path_stat> newer{};
		renames_map renames{};
		std::vector<file_stats> expected{};

		friend std::ostream& operator<<(std::ostream& out, lists_test const& test) { return out << test.name; }
	};

	class diff_lists : public ::testing::TestWithParam<lists_test> {};

	TEST_P(diff_lists, pair) {
		auto const& [_, older, newer, renames, expected] = GetParam();
		auto const actual = diff_file_lists(*make_list(newer), *make_list(older), renames);
		ASSERT_EQ(expected, actual);
	}

	static lists_test const lists_tests[] = {
	    {
	        .name = "no_renames"sv,
	        .older = {{"a.cc"sv, S1}, {"b.cc"sv, S2}},
	        .newer = {{"b.cc"sv, S3}, {"c.cc"sv, S4}},
	        .expected =
	            {
	                {.filename = "a.cc"s, .current = NONE, .previous = S1, .diff_kind = file_diff::deleted},
	                {.filename = "b.cc"s, .current = S3, .previous = S2, .diff_kind = file_diff::normal},
	                {.filename = "c.cc"s, .current = S4, .previous = NONE, .diff_kind = file_diff::added},
	            },
	    },
	    {
	        // Y moved over a deleted X: the old X must still be reported
	        .name = "rename_over_deleted"sv,
	        .older = {{"x.cc"sv, S1}, {"y.cc"sv, S2}},
	        .newer = {{"x.cc"sv, S3}},
	        .renames = {{"x.cc"s, {.previous_name = "y.cc"s, .diff_kind = file_diff::renamed}}},
	        .expected =
	            {
	                {.filename = "x.cc"s, .current = NONE, .previous = S1, .diff_kind = file_diff::deleted},
	                {.filename = "x.cc"s,
	                 .current = S3,
	                 .previous = S2,
	                 .previous_name = "y.cc"s,
	                 .diff_kind = file_diff::renamed},
	            },
	    },
	    {
	        // renamed from a file the older report did not have
	        .name = "rename_from_untracked"sv,
	        .older = {},
	        .newer = {{"z.cc"sv, S3}},
	        .renames = {{"z.cc"s, {.previous_name = "y.cc"s, .diff_kind = file_diff::renamed}}},
	        .expected =
	            {
	                {.filename = "z.cc"s, .current = S3, .previous = NONE, .diff_kind = file_diff::added},
	            },
	    },
	    {
	        // Y moved to Z; a new, unrelated Y must not be compared with the old one
	        .name = "rename_source_reused"sv,
	        .older = {{"y.cc"sv, S1}},
	        .newer = {{"y.cc"sv, S2}, {"z.cc"sv, S3}},
	        .renames = {{"z.cc"s, {.previous_name = "y.cc"s, .diff_kind = file_diff::renamed}}},
	        .expected =
	            {
	                {.filename = "y.cc"s, .current = S2, .previous = NONE, .diff_kind = file_diff::added},
	                {.filename = "z.cc"s,
	                 .current = S3,
	                 .previous = S1,
	                 .previous_name = "y.cc"s,
	                 .diff_kind = file_diff::renamed},
	            },
	    },
	    {
	        // Y moved to Z, but Z is not in the newer report
	        .name = "rename_target_not_in_report"sv,
	        .older = {{"y.cc"sv, S1}},
	        .newer = {},
	        .renames = {{"z.cc"s, {.previous_name = "y.cc"s, .diff_kind = file_diff::renamed}}},
	        .expected =
	            {
	                {.filename = "y.cc"s, .current = NONE, .previous = S1, .diff_kind = file_diff::deleted},
	            },
	    },
	    {
	        // a copy leaves the source in place
	        .name = "copy"sv,
	        .older = {{"y.cc"sv, S1}},
	        .newer = {{"y.cc"sv, S2}, {"z.cc"sv, S3}},
	        .renames = {{"z.cc"s, {.previous_name = "y.cc"s, .diff_kind = file_diff::copied}}},
	        .expected =
	            {
	                {.filename = "y.cc"s, .current = S2, .previous = S1, .diff_kind = file_diff::normal},
	                {.filename = "z.cc"s,
	                 .current = S3,
	                 .previous = S1,
	                 .previous_name = "y.cc"s,
	                 .diff_kind = file_diff::copied},
	            },
	    },
	    {
	        // names swapped in one go
	        .name = "swap"sv,
	        .older = {{"a.cc"sv, S1}, {"b.cc"sv, S2}},
	        .newer = {{"a.cc"sv, S3}, {"b.cc"sv, S4}},
	        .renames = {{"a.cc"s, {.previous_name = "b.cc"s, .diff_kind = file_diff::renamed}},
	                    {"b.cc"s, {.previous_name = "a.cc"s, .diff_kind = file_diff::renamed}}},
	        .expected =
	            {
	                {.filename = "a.cc"s,
	                 .current = S3,
	                 .previous = S2,
	                 .previous_name = "b.cc"s,
	                 .diff_kind = file_diff::renamed},
	                {.filename = "b.cc"s,
	                 .current = S4,
	                 .previous = S1,
	                 .previous_name = "a.cc"s,
	                 .diff_kind = file_diff::renamed},
	            },
	    },
	};

	INSTANTIATE_TEST_SUITE_P(tests, diff_lists, ::testing::ValuesIn(lists_tests));

	// ---------------------------------------------------------------------
	// diff_betwen_commits: following renames across several commits
	// ---------------------------------------------------------------------

	namespace {
		using tree_files = std::map<std::string_view, std::string>;

		// `count` lines, unique to `tag`; similar files share lines verbatim
		std::string lines(std::string_view tag, size_t from, size_t to) {
			std::string result{};
			for (auto index = from; index < to; ++index) {
				result +=
				    fmt::format("int {}_{}(int arg) {{ return arg * {} + {}; }}\n", tag, index, index + 3, index * 7);
			}
			return result;
		}

		class history {
		public:
			std::error_code init(std::string_view name) {
				std::error_code ec{};
				auto const root = setup::test_dir() / name;
				std::filesystem::remove_all(root, ec);
				git_ = git::repository::init(root, false, ec);
				if (ec) return ec;
				cov_ = std::make_unique<cov::repository>(cov::repository::init(
				    setup::test_dir() / "sysroot"sv, root / ".git/.covdata"sv, root / ".git"sv, ec));
				return ec;
			}

			// commits `files` as the whole tree; with orphan, starts a new root
			git::oid commit(tree_files const& files, std::error_code& ec, bool orphan = false) {
				git::oid result{};
				auto builder = git::treebuilder::create(ec, git_);
				if (ec) return result;

				for (auto const& [path, text] : files) {
					git_oid blob_id{};
					ec = git::as_error(git_blob_create_from_buffer(&blob_id, git_.get(), text.data(), text.size()));
					if (ec) return result;
					ec = builder.insert(std::string{path}.c_str(), blob_id, GIT_FILEMODE_BLOB);
					if (ec) return result;
				}

				git::oid tree_id{};
				ec = builder.write(tree_id);
				if (ec) return result;
				auto const tree = git_.lookup<git::tree>(tree_id, ec);
				if (ec) return result;

				git::commit parent{};
				if (!orphan && last_) {
					parent = git_.lookup<git::commit>(*last_, ec);
					if (ec) return result;
				}
				git_commit const* parents[] = {parent.raw()};

				git_signature* sig{};
				ec = git::as_error(git_signature_new(&sig, "Johnny Appleseed", "johnny@appleseed.com", 1700000000, 0));
				if (ec) return result;

				auto const message = fmt::format("commit #{}\n", ++counter_);
				ec = git::as_error(git_commit_create(&result.id, git_.get(), nullptr, sig, sig, "UTF-8",
				                                     message.c_str(), tree.raw(), parent ? 1 : 0, parents));
				git_signature_free(sig);
				if (!ec && !orphan) last_ = result;
				return result;
			}

			cov::repository const& cov() const noexcept { return *cov_; }
			cov::repository& cov() noexcept { return *cov_; }

		private:
			git::repository git_{};
			std::unique_ptr<cov::repository> cov_{};
			std::optional<git::oid> last_{};
			unsigned counter_{};
		};

		struct message {
			std::error_code ec;
			friend std::ostream& operator<<(std::ostream& out, message const& msg) {
				if (msg.ec.category() == git::category()) {
					auto const error = git_error_last();
					if (error && error->message && *error->message) {
						return out << msg.ec.message() << ": " << error->message;
					}
				}
				return out << msg.ec.message();
			}
		};

		renames_map renamed(std::string_view from, std::string_view to) {
			return {{std::string{to}, {.previous_name = std::string{from}, .diff_kind = file_diff::renamed}}};
		}
	}  // namespace

#define COMMIT(VAR, ...)                           \
	auto const VAR = repo.commit(__VA_ARGS__, ec); \
	ASSERT_FALSE(ec) << message { ec }

	TEST(diff_commits, single_rename) {
		git::init memory{};
		history repo{};
		auto ec = repo.init("diff-commits/single-rename"sv);
		ASSERT_FALSE(ec) << message{ec};

		auto const text = lines("a"sv, 0, 30);
		COMMIT(c0, {{"a.cc"sv, text}});
		COMMIT(c1, {{"b.cc"sv, text}});

		auto const actual = repo.cov().diff_betwen_commits(c1, c0, ec);
		ASSERT_FALSE(ec) << message{ec};
		ASSERT_EQ(renamed("a.cc"sv, "b.cc"sv), actual);
	}

	TEST(diff_commits, same_commit) {
		git::init memory{};
		history repo{};
		auto ec = repo.init("diff-commits/same"sv);
		ASSERT_FALSE(ec) << message{ec};

		COMMIT(c0, {{"a.cc"sv, lines("a"sv, 0, 30)}});

		auto const actual = repo.cov().diff_betwen_commits(c0, c0, ec);
		ASSERT_FALSE(ec) << message{ec};
		ASSERT_TRUE(actual.empty());
	}

	TEST(diff_commits, gradual_chain) {
		git::init memory{};
		history repo{};
		auto ec = repo.init("diff-commits/gradual"sv);
		ASSERT_FALSE(ec) << message{ec};

		// each step keeps 60% of the previous file, first and last share 20%
		auto const v0 = lines("orig"sv, 0, 30);
		auto const v1 = lines("step1"sv, 0, 12) + lines("orig"sv, 12, 30);
		auto const v2 = lines("step1"sv, 0, 12) + lines("step2"sv, 12, 24) + lines("orig"sv, 24, 30);

		COMMIT(c0, {{"a.cc"sv, v0}});
		COMMIT(c1, {{"b.cc"sv, v1}});
		COMMIT(c2, {{"c.cc"sv, v2}});

		auto const actual = repo.cov().diff_betwen_commits(c2, c0, ec);
		ASSERT_FALSE(ec) << message{ec};
		ASSERT_EQ(renamed("a.cc"sv, "c.cc"sv), actual);

		// the same end points without history in between lose the rename
		auto const orphan = repo.commit({{"c.cc"sv, v2}}, ec, true);
		ASSERT_FALSE(ec) << message{ec};
		auto const direct = repo.cov().diff_betwen_commits(orphan, c0, ec);
		ASSERT_FALSE(ec) << message{ec};
		ASSERT_TRUE(direct.empty());
	}

	TEST(diff_commits, rename_and_recreate) {
		git::init memory{};
		history repo{};
		auto ec = repo.init("diff-commits/recreate"sv);
		ASSERT_FALSE(ec) << message{ec};

		auto const text = lines("a"sv, 0, 30);
		COMMIT(c0, {{"a.cc"sv, text}});
		COMMIT(c1, {{"b.cc"sv, text}});
		COMMIT(c2, {{"a.cc"sv, lines("other"sv, 0, 30)}, {"b.cc"sv, text}});

		auto const actual = repo.cov().diff_betwen_commits(c2, c0, ec);
		ASSERT_FALSE(ec) << message{ec};
		ASSERT_EQ(renamed("a.cc"sv, "b.cc"sv), actual);
	}

	TEST(diff_commits, renamed_back) {
		git::init memory{};
		history repo{};
		auto ec = repo.init("diff-commits/back"sv);
		ASSERT_FALSE(ec) << message{ec};

		auto const text = lines("a"sv, 0, 30);
		COMMIT(c0, {{"a.cc"sv, text}});
		COMMIT(c1, {{"b.cc"sv, text}});
		COMMIT(c2, {{"a.cc"sv, text}});

		auto const actual = repo.cov().diff_betwen_commits(c2, c0, ec);
		ASSERT_FALSE(ec) << message{ec};
		ASSERT_TRUE(actual.empty());
	}

	TEST(diff_commits, rename_chain) {
		git::init memory{};
		history repo{};
		auto ec = repo.init("diff-commits/chain"sv);
		ASSERT_FALSE(ec) << message{ec};

		auto const text = lines("a"sv, 0, 30);
		auto const keep = lines("k"sv, 0, 30);
		COMMIT(c0, {{"a.cc"sv, text}, {"keep.cc"sv, keep}});
		COMMIT(c1, {{"b.cc"sv, text}, {"keep.cc"sv, keep}});
		COMMIT(c2, {{"c.cc"sv, text}, {"keep.cc"sv, keep}});
		COMMIT(c3, {{"d.cc"sv, text}, {"keep.cc"sv, keep}});

		auto const actual = repo.cov().diff_betwen_commits(c3, c0, ec);
		ASSERT_FALSE(ec) << message{ec};
		ASSERT_EQ(renamed("a.cc"sv, "d.cc"sv), actual);
	}

	TEST(diff_commits, delete_breaks_chain) {
		git::init memory{};
		history repo{};
		auto ec = repo.init("diff-commits/delete"sv);
		ASSERT_FALSE(ec) << message{ec};

		auto const text = lines("a"sv, 0, 30);
		auto const keep = lines("k"sv, 0, 30);
		COMMIT(c0, {{"a.cc"sv, text}, {"keep.cc"sv, keep}});
		COMMIT(c1, {{"b.cc"sv, text}, {"keep.cc"sv, keep}});
		COMMIT(c2, {{"keep.cc"sv, keep}});
		COMMIT(c3, {{"b.cc"sv, lines("other"sv, 0, 30)}, {"keep.cc"sv, keep}});

		auto const actual = repo.cov().diff_betwen_commits(c3, c0, ec);
		ASSERT_FALSE(ec) << message{ec};
		ASSERT_TRUE(actual.empty());
	}

	TEST(diff_commits, missing_commit) {
		git::init memory{};
		history repo{};
		auto ec = repo.init("diff-commits/missing"sv);
		ASSERT_FALSE(ec) << message{ec};

		COMMIT(c0, {{"a.cc"sv, lines("a"sv, 0, 30)}});

		git::oid unknown{};
		ASSERT_FALSE(git_oid_from_string(&unknown.id, "0123456789abcdef0123456789abcdef01234567", GIT_OID_SHA1));

		auto const actual = repo.cov().diff_betwen_commits(c0, unknown, ec);
		ASSERT_TRUE(ec);
		ASSERT_TRUE(actual.empty());
	}

	// ---------------------------------------------------------------------
	// diff_betwen_reports: both parts together
	// ---------------------------------------------------------------------

	TEST(diff_reports, rename_and_recreate) {
		git::init memory{};
		history repo{};
		auto ec = repo.init("diff-commits/reports"sv);
		ASSERT_FALSE(ec) << message{ec};

		auto const text = lines("a"sv, 0, 30);
		COMMIT(c0, {{"a.cc"sv, text}});
		COMMIT(c1, {{"b.cc"sv, text}});
		COMMIT(c2, {{"a.cc"sv, lines("other"sv, 0, 30)}, {"b.cc"sv, text}});

		auto const make_report = [&](git::oid const& commit, std::vector<path_stat> const& entries) {
			ref_ptr<report> result{};
			git::oid list_id{}, report_id{};
			if (!repo.cov().write(list_id, make_list(entries))) return result;
			auto const obj = report::create(git::oid{}, commit_info::create(commit, {}, {}, {}, {}, {}), {}, {},
			                                report::builder{}.add_nfo({.files_id = list_id}).release());
			if (!repo.cov().write(report_id, obj)) return result;
			return obj;
		};

		auto const older = make_report(c0, {{"a.cc"sv, S1}});
		auto const newer = make_report(c2, {{"a.cc"sv, S2}, {"b.cc"sv, S3}});
		ASSERT_TRUE(older);
		ASSERT_TRUE(newer);

		auto const actual = repo.cov().diff_betwen_reports(newer, older, ec);
		ASSERT_FALSE(ec) << message{ec};

		std::vector<file_stats> const expected{
		    {.filename = "a.cc"s, .current = S2, .previous = NONE, .diff_kind = file_diff::added},
		    {.filename = "b.cc"s,
		     .current = S3,
		     .previous = S1,
		     .previous_name = "a.cc"s,
		     .diff_kind = file_diff::renamed},
		};
		ASSERT_EQ(expected, actual);
	}
}  // namespace cov::testing

// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <gtest/gtest.h>
#include <cov/format.hh>
#include <cov/git2/commit.hh>
#include <cov/git2/global.hh>
#include <cov/git2/repository.hh>
#include <cov/io/build.hh>
#include <cov/io/commit_info.hh>
#include <cov/io/report.hh>
#include <cov/report.hh>
#include <cov/repository.hh>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
#include "path-utils.hh"
#include "setup.hh"
#include "write-report.hh"

namespace cov::testing {
	using namespace std::literals;
	using namespace git::literals;

	namespace {
#define ID_A "92b91e27801bbd1ee4e2cc456b81be767a03fbbf"
#define ID_B "8765432100ffeeddccbbaa998877665544332211"
#define ID_C "36109a1c35e0d5cf3e5e68d896c8b1b4be565525"
#define ID_D "0f0af157e8897ce4b29a524d9ef9fe75fc942ab4"
#define ID_E "830c717a98fcd696771101d2ba9d76b45f3791b3"
#define ZERO "0000000000000000000000000000000000000000"

		constexpr io::v1::coverage_stats stats{236, {120, 96}, {14, 12}, {0, 0}};
		constexpr io::v1::coverage_stats other_stats{1, {2, 3}, {4, 5}, {6, 7}};
		constexpr auto feb29 = sys_seconds{951827696s};
		constexpr auto mar1 = sys_seconds{951914096s};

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

		auto load_git(std::string_view payload, git::oid_view id = git::oid{}) {
			return load_with<commit_info, io::handlers::commit_info>(payload, id);
		}
		auto load_build(std::string_view payload, git::oid_view id = git::oid{}) {
			return load_with<cov::build, io::handlers::build>(payload, id);
		}
		auto load_report(std::string_view payload, git::oid_view id = git::oid{}) {
			return load_with<cov::report, io::handlers::report>(payload, id);
		}

		std::string str(git::oid const* id) { return id ? id->str() : std::string{}; }

		std::string stored(ref_ptr<commit_info> const& obj) {
			std::string result{};
			EXPECT_TRUE(io::handlers::commit_info{}.store(obj, result));
			return result;
		}
	}  // namespace

	// ---------------------------------------------------------------------
	// git
	// ---------------------------------------------------------------------

#define PERSONS                                                \
	"author Johnny Appleseed <johnny@appleseed.com> 1 +0130\n" \
	"committer Johnny Committer <committer@appleseed.com> 2 -0800\n"

	TEST(git_payload, all_keys) {
		static constexpr auto expected = "commit " ID_A
		                                 "\n"
		                                 "branch feat/a b\n" PERSONS
		                                 "encoding ISO-8859-2\n"
		                                 "\n"
		                                 "Subject\n"
		                                 "\n"
		                                 "branch in the body\n"sv;
		auto const actual = stored(commit_info::create(ID_A ""_oid, "feat/a b"sv,
		                                               {.name = "Johnny Appleseed"sv,
		                                                .email = "johnny@appleseed.com"sv,
		                                                .date = sys_seconds{1s},
		                                                .utc_offset = 90min},
		                                               {.name = "Johnny Committer"sv,
		                                                .email = "committer@appleseed.com"sv,
		                                                .date = sys_seconds{2s},
		                                                .utc_offset = -8h},
		                                               "ISO-8859-2"sv, "Subject\n\nbranch in the body\n"sv));
		ASSERT_EQ(expected, actual);

		auto const obj = load_git(actual, ID_B ""_oid);
		ASSERT_TRUE(obj);
		ASSERT_EQ(ID_B, str(obj->oid()));
		ASSERT_EQ(ID_A, obj->commit_id().str());
		ASSERT_EQ("feat/a b"sv, obj->branch());
		ASSERT_EQ("Johnny Appleseed"sv, obj->author().name);
		ASSERT_EQ("johnny@appleseed.com"sv, obj->author().email);
		ASSERT_EQ(sys_seconds{1s}, obj->author().date);
		ASSERT_EQ(90min, obj->author().utc_offset);
		ASSERT_EQ("Johnny Committer"sv, obj->committer().name);
		ASSERT_EQ("committer@appleseed.com"sv, obj->committer().email);
		ASSERT_EQ(sys_seconds{2s}, obj->committer().date);
		ASSERT_EQ(-8h, obj->committer().utc_offset);
		ASSERT_EQ("ISO-8859-2"sv, obj->encoding());
		ASSERT_EQ("Subject\n\nbranch in the body\n"sv, obj->message());
		ASSERT_EQ(expected, stored(obj));
	}

	TEST(git_payload, only_required) {
		static constexpr auto payload = "commit " ID_A "\n" PERSONS "\n"sv;
		auto const obj = load_git(payload);
		ASSERT_TRUE(obj);
		ASSERT_FALSE(obj->oid());
		ASSERT_EQ(""sv, obj->branch());
		ASSERT_EQ(""sv, obj->encoding());
		ASSERT_EQ(""sv, obj->message());
		ASSERT_EQ(payload, stored(obj));
	}

	TEST(git_payload, skip_unknown_keys) {
		auto const obj = load_git("commit " ID_A "\nsigned yes\n" PERSONS "flag\n\ntext"sv);
		ASSERT_TRUE(obj);
		ASSERT_EQ("text"sv, obj->message());
	}

	TEST(git_payload, branch_with_a_new_line) {
		auto const payload = stored(commit_info::create(ID_A ""_oid, "one\ntwo"sv, {}, {}, {}, {}));
		ASSERT_TRUE(payload.starts_with("commit " ID_A "\nbranch \"one\\ntwo\"\nauthor "sv)) << payload;
		auto const obj = load_git(payload);
		ASSERT_TRUE(obj);
		ASSERT_EQ("one\ntwo"sv, obj->branch());
	}

	TEST(git_payload, bad_syntax) {
		ASSERT_TRUE(load_git("commit " ID_A "\nbranch main\n" PERSONS "encoding latin2\n\n"sv));

		static constexpr std::string_view tests[] = {
		    ""sv,
		    "\n\n"sv,
		    // no message, not even an empty one
		    "commit " ID_A "\n" PERSONS ""sv,
		    // missing
		    PERSONS "\n"sv,
		    "commit " ID_A "\nauthor A <a> 0 +0000\n\n"sv,
		    "commit " ID_A "\ncommitter A <a> 0 +0000\n\n"sv,
		    // order and repetitions
		    "branch main\ncommit " ID_A "\n" PERSONS "\n"sv,
		    "commit " ID_A "\n" PERSONS "branch main\n\n"sv,
		    "commit " ID_A "\ncommit " ID_A "\n" PERSONS "\n"sv,
		    // empty optional value
		    "commit " ID_A "\nbranch \n" PERSONS "\n"sv,
		    "commit " ID_A "\n" PERSONS "encoding \n\n"sv,
		    // more than one way to write the name
		    "commit " ID_A "\nbranch \"main\"\n" PERSONS "\n"sv,
		    // id
		    "commit " ZERO "\n" PERSONS "\n"sv,
		    "commit 92B91E27801BBD1EE4E2CC456B81BE767A03FBBF\n" PERSONS "\n"sv,
		};
		for (auto const test : tests)
			EXPECT_FALSE(load_git(test)) << test;
	}

	TEST(git_payload, store_invalid) {
		io::handlers::commit_info const handler{};
		git::oid const none{};
		std::string ignored{};
		EXPECT_FALSE(handler.store({}, ignored));
		EXPECT_FALSE(handler.store(commit_info::create(none, "main"sv, {}, {}, {}, {}), ignored));
		EXPECT_FALSE(handler.store(commit_info::create(ID_A ""_oid, {}, {.name = "a\nb"sv}, {}, {}, {}), ignored));
		EXPECT_FALSE(handler.store(commit_info::create(ID_A ""_oid, {}, {}, {.email = "a\nb"sv}, {}, {}), ignored));
		EXPECT_FALSE(handler.store(commit_info::create(ID_A ""_oid, {}, {}, {}, "a\nb"sv, {}), ignored));
	}

	struct person_test {
		std::string_view line{};
		commit_info::person expected{};

		friend std::ostream& operator<<(std::ostream& out, person_test const& test) { return out << test.line; }
	};

	class person_line : public ::testing::TestWithParam<person_test> {};

	TEST_P(person_line, parse) {
		auto const& [line, expected] = GetParam();
		auto const obj = commit_info::from_lines(git::oid{}, ID_A ""_oid, {}, line, line, {}, {});
		for (auto const& actual : {obj->author(), obj->committer()}) {
			EXPECT_EQ(expected.name, actual.name);
			EXPECT_EQ(expected.email, actual.email);
			EXPECT_EQ(expected.date, actual.date);
			EXPECT_EQ(expected.utc_offset, actual.utc_offset);
		}
		// the line is a copy, even if there is something wrong with it
		EXPECT_EQ(line, obj->author_line());
		EXPECT_EQ(line, obj->committer_line());
	}

	static constexpr person_test person_tests[] = {
	    {"A B <a@b> 12 +0200"sv, {"A B"sv, "a@b"sv, sys_seconds{12s}, 120min}},
	    {"A B <a@b> 12 -0330"sv, {"A B"sv, "a@b"sv, sys_seconds{12s}, -210min}},
	    {"A B <a@b> -12 +0000"sv, {"A B"sv, "a@b"sv, sys_seconds{-12s}, 0min}},
	    {" <> 0 +0000"sv, {}},
	    {"  A  < a@b >  12   +0100 "sv, {"A"sv, "a@b"sv, sys_seconds{12s}, 60min}},
	    // names are not cleaned from punctuation
	    {"A. <a@b> 12 +0000"sv, {"A."sv, "a@b"sv, sys_seconds{12s}, 0min}},
	    {"A <a@b>> 12 +0100"sv, {"A"sv, "a@b"sv, sys_seconds{12s}, 60min}},
	    // malformed
	    {""sv, {}},
	    {"A"sv, {.name = "A"sv}},
	    {"A <a@b"sv, {.name = "A"sv, .email = "a@b"sv}},
	    {"A <a@b>"sv, {.name = "A"sv, .email = "a@b"sv}},
	    {"A <a@b> 12"sv, {"A"sv, "a@b"sv, sys_seconds{12s}, 0min}},
	    {"A <a@b> today +0100"sv, {"A"sv, "a@b"sv, {}, 60min}},
	    {"A <a@b> 12 CET"sv, {"A"sv, "a@b"sv, sys_seconds{12s}, 0min}},
	    {"A <a@b> 12 +1:00"sv, {"A"sv, "a@b"sv, sys_seconds{12s}, 0min}},
	};

	INSTANTIATE_TEST_SUITE_P(tests, person_line, ::testing::ValuesIn(person_tests));

	TEST(git_payload, copy_of_a_commit) {
		git::init memory{};
		auto const root = setup::test_dir() / "commit-copy"sv;
		std::error_code ec{};
		std::filesystem::remove_all(root, ec);
		auto const repo = git::repository::init(root, false, ec);
		ASSERT_FALSE(ec);

		// b3 and ea are not UTF-8; libgit2 removes the dot from the name
		static constexpr auto text =
		    "tree 4b825dc642cb6eb9a060e54bf8d69288fbee4904\n"
		    "author Pawe\xb3 J. <pawel@example.com> 1659528019 +0200\n"
		    "committer  Pawe\xb3 J. <pawel@example.com> 1659528020 -0030\n"
		    "encoding ISO-8859-2\n"
		    "gpgsig -----BEGIN\n"
		    " author Somebody <else@example.com> 1 +0000\n"
		    " -----END\n"
		    "\n"
		    "\n"
		    "Zmie\xf1 \xea\n"
		    "\n"
		    "author Somebody <else@example.com> 1 +0000\n\n"sv;

		auto const odb = git::odb::open(root / ".git/objects"sv, ec);
		ASSERT_FALSE(ec);
		git::oid tree_id{}, commit_id{};
		ASSERT_FALSE(odb.write(tree_id, git::bytes{""sv}, GIT_OBJECT_TREE));
		ASSERT_EQ("4b825dc642cb6eb9a060e54bf8d69288fbee4904"sv, tree_id.str());
		ASSERT_FALSE(odb.write(commit_id, git::bytes{text}, GIT_OBJECT_COMMIT));

		auto const commit = git::commit::lookup(repo, commit_id, ec);
		ASSERT_FALSE(ec) << ec.message();

		auto const info = commit_info::from(commit, "main"sv);
		ASSERT_TRUE(info);
		EXPECT_FALSE(info->oid());
		EXPECT_EQ(sys_seconds{1659528019s}, info->author().date);
		EXPECT_EQ(120min, info->author().utc_offset);
		EXPECT_EQ("Pawe\xb3 J."sv, info->committer().name);
		EXPECT_EQ(sys_seconds{1659528020s}, info->committer().date);
		EXPECT_EQ(-30min, info->committer().utc_offset);
		EXPECT_EQ("commit "s + commit_id.str() +
		              "\n"
		              "branch main\n"
		              "author Pawe\xb3 J. <pawel@example.com> 1659528019 +0200\n"
		              "committer  Pawe\xb3 J. <pawel@example.com> 1659528020 -0030\n"
		              "encoding ISO-8859-2\n"
		              "\n"
		              "\n"
		              "Zmie\xf1 \xea\n"
		              "\n"
		              "author Somebody <else@example.com> 1 +0000\n\n",
		          stored(info));
		EXPECT_TRUE(info->message().ends_with("author Somebody <else@example.com> 1 +0000\n\n"sv));
	}

	TEST(git_payload, in_utf8) {
		EXPECT_FALSE(commit_info::in_utf8({}));

		static constexpr auto latin2 = "Pawe\xb3 J. <pawel@example.com> 1659528019 +0200"sv;
		static constexpr auto utf8 = "Pawe\xC5\x82 J. <pawel@example.com> 1659528019 +0200"sv;
		auto const info = commit_info::from_lines(ID_B ""_oid, ID_A ""_oid, "main"sv, latin2, latin2, "ISO-8859-2"sv,
		                                          "Zmie\xf1 \xea\n"sv);
		auto const shown = commit_info::in_utf8(info);
		ASSERT_TRUE(shown);
		ASSERT_TRUE(shown->oid());
		EXPECT_EQ(ID_B ""_oid, *shown->oid());
		EXPECT_EQ(ID_A ""_oid, shown->commit_id());
		EXPECT_EQ("main"sv, shown->branch());
		EXPECT_EQ(""sv, shown->encoding());
		EXPECT_EQ(utf8, shown->author_line());
		EXPECT_EQ(utf8, shown->committer_line());
		EXPECT_EQ("Pawe\xC5\x82 J."sv, shown->author().name);
		EXPECT_EQ("pawel@example.com"sv, shown->committer().email);
		EXPECT_EQ(sys_seconds{1659528019s}, shown->author().date);
		EXPECT_EQ(120min, shown->author().utc_offset);
		EXPECT_EQ("Zmie\xC5\x84 \xC4\x99\n"sv, shown->message());
		// the original is left alone
		EXPECT_EQ(latin2, info->author_line());

		// nothing to convert
		EXPECT_EQ(shown.get(), commit_info::in_utf8(shown).get());

		// not written yet, no encoding and the bytes are not in UTF-8
		auto const broken =
		    commit_info::in_utf8(commit_info::from_lines(git::oid{}, ID_A ""_oid, {}, latin2, utf8, {}, "text\n"sv));
		EXPECT_FALSE(broken->oid());
		EXPECT_EQ("Pawe\xEF\xBF\xBD J."sv, broken->author().name);
		EXPECT_EQ("Pawe\xC5\x82 J."sv, broken->committer().name);
	}

	// ---------------------------------------------------------------------
	// build
	// ---------------------------------------------------------------------

#define GIT "git " ID_A "\n"
#define STATS "stats 236, 120 96, 14 12, 0 0\n"
#define PROPS "props \"flag\":true, \"os\":\"linux\"\n"
#define COLLECTED "collected 951827696\n"
#define VISITS "visits " ID_B "\n"
#define HITS "hits #!.*/" ID_C "\n"

	TEST(build_payload, store_and_load) {
		static constexpr auto expected = GIT STATS PROPS COLLECTED VISITS HITS ""sv;
		cov::build::info info{
		    .git_id = ID_A ""_oid,
		    .files_id = ID_B ""_oid,
		    .hits = ID_C ""_oid,
		    .collect_time_utc = feb29,
		    .props_json = R"("flag":true, "os":"linux")"sv,
		    .stats = stats,
		};
		std::string actual{};
		ASSERT_TRUE(io::handlers::build{}.store(cov::build::create(info), actual));
		ASSERT_EQ(expected, actual);

		auto const obj = load_build(actual, ID_D ""_oid);
		ASSERT_TRUE(obj);
		ASSERT_EQ(ID_D, obj->oid().str());
		ASSERT_EQ(ID_A, str(obj->git_id()));
		ASSERT_EQ(ID_B, str(obj->files_id()));
		ASSERT_EQ(ID_C, str(obj->hits()));
		ASSERT_EQ(feb29, obj->collect_time_utc());
		ASSERT_EQ(info.props_json, obj->props_json());
		ASSERT_EQ(stats, obj->stats());

		info.props_json = {};
		actual.clear();
		ASSERT_TRUE(io::handlers::build{}.store(cov::build::create(info), actual));
		ASSERT_EQ(GIT STATS COLLECTED VISITS HITS ""sv, actual);
		ASSERT_TRUE(load_build(actual));
		ASSERT_EQ(""sv, load_build(actual)->props_json());
	}

	TEST(build_payload, bad_syntax) {
		ASSERT_TRUE(load_build(GIT "new key\n" STATS PROPS COLLECTED VISITS HITS "last\n"sv));

		static constexpr std::string_view tests[] = {
		    ""sv,
		    // missing
		    STATS PROPS COLLECTED VISITS HITS ""sv,
		    GIT PROPS COLLECTED VISITS HITS ""sv,
		    GIT STATS PROPS VISITS HITS ""sv,
		    GIT STATS PROPS COLLECTED HITS ""sv,
		    GIT STATS PROPS COLLECTED VISITS ""sv,
		    // order and repetitions
		    STATS GIT PROPS COLLECTED VISITS HITS ""sv,
		    GIT STATS PROPS COLLECTED HITS VISITS ""sv,
		    GIT STATS PROPS PROPS COLLECTED VISITS HITS ""sv,
		    // values
		    "git " ZERO "\n" STATS COLLECTED VISITS HITS ""sv,
		    GIT "stats 1\n" COLLECTED VISITS HITS ""sv,
		    GIT STATS COLLECTED "visits " ZERO "\n" HITS ""sv,
		    GIT STATS "collected 01\n" VISITS HITS ""sv,
		    GIT STATS "collected -1\n" VISITS HITS ""sv,
		    GIT STATS "collected 9223372036854775808\n" VISITS HITS ""sv,
		    GIT STATS "collected 1 \n" VISITS HITS ""sv,
		    // hits is not an id
		    GIT STATS COLLECTED VISITS "hits " ID_C "\n"sv,
		    GIT STATS COLLECTED VISITS "hits #!.*/" ZERO "\n"sv,
		    GIT STATS COLLECTED VISITS "hits #!.*" ID_C "\n"sv,
		    GIT STATS COLLECTED VISITS "hits #!.*/\n"sv,
		    GIT STATS COLLECTED "visits #!.*/" ID_B "\n" HITS ""sv,
		};
		for (auto const test : tests)
			EXPECT_FALSE(load_build(test)) << test;

		static constexpr std::string_view props_tests[] = {
		    ""sv,
		    " "sv,
		    R"({"a":1})"sv,
		    R"("a":1,"b":2)"sv,
		    R"("a": 1)"sv,
		    R"("a":1 )"sv,
		    R"("a":1, )"sv,
		    R"("b":1, "a":2)"sv,
		    R"("a":1, "a":2)"sv,
		    R"("a":01)"sv,
		    R"("a":null)"sv,
		    R"("a":"\u0062")"sv,
		    R"(a:1)"sv,
		    R"(text)"sv,
		};
		for (auto const test : props_tests)
			EXPECT_FALSE(load_build(GIT STATS "props "s.append(test).append("\n" COLLECTED VISITS HITS))) << test;
	}

	TEST(build_payload, store_invalid) {
		cov::build::info const valid{.git_id = ID_A ""_oid, .files_id = ID_B ""_oid, .hits = ID_C ""_oid};
		io::handlers::build const handler{};
		auto const stores = [&](auto&& change) {
			auto info = valid;
			change(info);
			std::string ignored{};
			return handler.store(cov::build::create(info), ignored);
		};
		std::string ignored{};
		EXPECT_FALSE(handler.store({}, ignored));
		EXPECT_TRUE(stores([](auto&) {}));
		EXPECT_FALSE(stores([](auto& info) { info.git_id = {}; }));
		EXPECT_FALSE(stores([](auto& info) { info.files_id = {}; }));
		EXPECT_FALSE(stores([](auto& info) { info.hits = {}; }));
		EXPECT_FALSE(stores([](auto& info) { info.collect_time_utc = sys_seconds{-1s}; }));
	}

	// ---------------------------------------------------------------------
	// report
	// ---------------------------------------------------------------------

#define PARENT "parent " ID_D "\n"
#define ADDED "added 951827696\n"
#define UPDATED "updated 951914096\n"
#define BUILD_1 "- build " ID_D "\n  " STATS "  " VISITS "  " HITS
#define BUILD_2                                            \
	"- build " ID_E                                        \
	"\n  stats 1, 2 3, 4 5, 6 7\n  props \"os\":\"qnx\"\n" \
	"  visits " ID_C "\n  hits #!.*/" ID_B "\n"

	TEST(report_payload, store_and_load) {
		static constexpr auto expected = PARENT GIT STATS ADDED UPDATED BUILD_1 BUILD_2 ""sv;

		cov::report::builder::info const first{
		    .build_id = ID_D ""_oid, .files_id = ID_B ""_oid, .hits = ID_C ""_oid, .stats = stats};
		cov::report::builder::info const second{.build_id = ID_E ""_oid,
		                                        .files_id = ID_C ""_oid,
		                                        .hits = ID_B ""_oid,
		                                        .props = R"("os":"qnx")"sv,
		                                        .stats = other_stats};
		// the order of builds does not matter
		std::vector<std::unique_ptr<cov::report::build>> builds{};
		for (auto const& info : {second, first})
			builds.push_back(std::move(cov::report::builder{}.add_nfo(info).release().front()));

		std::string actual{};
		ASSERT_TRUE(io::handlers::report{}.store(cov::report::create({.parent_id = ID_D ""_oid,
		                                                              .git_id = ID_A ""_oid,
		                                                              .add_time_utc = feb29,
		                                                              .update_time_utc = mar1,
		                                                              .stats = stats},
		                                                             std::move(builds)),
		                                         actual));
		ASSERT_EQ(expected, actual);

		auto const obj = load_report(actual, ID_E ""_oid);
		ASSERT_TRUE(obj);
		ASSERT_EQ(ID_E, obj->oid().str());
		ASSERT_EQ(ID_D, str(obj->parent_id()));
		ASSERT_EQ(ID_A, str(obj->git_id()));
		ASSERT_EQ(feb29, obj->add_time_utc());
		ASSERT_TRUE(obj->update_time_utc());
		ASSERT_EQ(mar1, *obj->update_time_utc());
		ASSERT_EQ(stats, obj->stats());
		ASSERT_FALSE(obj->single_build());
		ASSERT_EQ(2u, obj->entries().size());

		auto const& no_props = *obj->entries()[0];
		ASSERT_EQ(ID_D, no_props.build_id().str());
		ASSERT_EQ(ID_B, str(no_props.files_id()));
		ASSERT_EQ(ID_C, str(no_props.hits()));
		ASSERT_EQ(""sv, no_props.props_json());
		ASSERT_EQ(stats, no_props.stats());

		auto const& qnx = *obj->entries()[1];
		ASSERT_EQ(ID_E, qnx.build_id().str());
		ASSERT_EQ(ID_C, str(qnx.files_id()));
		ASSERT_EQ(ID_B, str(qnx.hits()));
		ASSERT_EQ(R"("os":"qnx")"sv, qnx.props_json());
		ASSERT_EQ(other_stats, qnx.stats());

		std::string again{};
		ASSERT_TRUE(io::handlers::report{}.store(obj, again));
		ASSERT_EQ(expected, again);
	}

	TEST(report_payload, only_required) {
		static constexpr auto payload = GIT STATS ADDED ""sv;
		auto const obj = load_report(payload);
		ASSERT_TRUE(obj);
		ASSERT_FALSE(obj->parent_id());
		ASSERT_FALSE(obj->update_time_utc());
		ASSERT_TRUE(obj->entries().empty());

		std::string actual{};
		ASSERT_TRUE(io::handlers::report{}.store(obj, actual));
		ASSERT_EQ(payload, actual);
	}

	TEST(report_payload, skip_unknown_keys) {
		auto const obj = load_report("first 1\n" GIT STATS ADDED "last\n" BUILD_1 "  new key\n" BUILD_2 "  flag\n"sv);
		ASSERT_TRUE(obj);
		ASSERT_EQ(2u, obj->entries().size());
	}

	TEST(report_payload, bad_syntax) {
		ASSERT_TRUE(load_report(GIT STATS ADDED BUILD_1 BUILD_2 ""sv));

		static constexpr std::string_view tests[] = {
		    ""sv,
		    // missing
		    STATS ADDED BUILD_1 ""sv,
		    GIT ADDED BUILD_1 ""sv,
		    GIT STATS BUILD_1 ""sv,
		    // order and repetitions
		    GIT PARENT STATS ADDED BUILD_1 ""sv,
		    GIT STATS UPDATED ADDED BUILD_1 ""sv,
		    GIT GIT STATS ADDED BUILD_1 ""sv,
		    GIT STATS ADDED BUILD_1 UPDATED ""sv,
		    BUILD_1 GIT STATS ADDED ""sv,
		    // values
		    "parent " ZERO "\n" GIT STATS ADDED ""sv,
		    "parent \n" GIT STATS ADDED ""sv,
		    GIT STATS "added now\n"sv,
		    GIT STATS ADDED "updated \n"sv,
		    // builds must be sorted by props, which cannot repeat
		    GIT STATS ADDED BUILD_2 BUILD_1 ""sv,
		    GIT STATS ADDED BUILD_1 BUILD_1 ""sv,
		    GIT STATS ADDED BUILD_2 BUILD_2 ""sv,
		    // layout of builds
		    GIT STATS ADDED "  " STATS ""sv,
		    GIT STATS ADDED "- " STATS "  " VISITS "  " HITS ""sv,
		    GIT STATS ADDED "- build\n  " STATS "  " VISITS "  " HITS ""sv,
		    GIT STATS ADDED "- build " ZERO "\n  " STATS "  " VISITS "  " HITS ""sv,
		    GIT STATS ADDED "-  build " ID_D "\n  " STATS "  " VISITS "  " HITS ""sv,
		    GIT STATS ADDED "- build " ID_D "\n   " STATS "  " VISITS "  " HITS ""sv,
		    GIT STATS ADDED "- build " ID_D "\n  " VISITS "  " HITS ""sv,
		    GIT STATS ADDED "- build " ID_D "\n  " STATS "  " HITS ""sv,
		    GIT STATS ADDED "- build " ID_D "\n  " STATS "  " VISITS ""sv,
		    GIT STATS ADDED "- build " ID_D "\n  " STATS "  " HITS "  " VISITS ""sv,
		    GIT STATS ADDED "- build " ID_D "\n  " STATS "  props \n  " VISITS "  " HITS ""sv,
		    GIT STATS ADDED "- build " ID_D "\n  " STATS "  " VISITS "  hits " ID_C "\n"sv,
		    GIT STATS ADDED "- build " ID_D "\n  " STATS "  " VISITS "  hits #!.*/" ID_C ""sv,
		    GIT STATS ADDED "\n"sv,
		};
		for (auto const test : tests)
			EXPECT_FALSE(load_report(test)) << test;
	}

	TEST(report_payload, store_invalid) {
		io::handlers::report const handler{};
		std::string ignored{};
		EXPECT_FALSE(handler.store({}, ignored));
		// the commit inside of the report is only in the old format
		EXPECT_FALSE(handler.store(
		    cov::report::create(git::oid{}, commit_info::create(ID_A ""_oid, {}, {}, {}, {}, {}), feb29, stats, {}),
		    ignored));

		cov::report::info const info{.git_id = ID_A ""_oid};
		EXPECT_TRUE(handler.store(cov::report::create(info, {}), ignored));

		auto late = info;
		late.add_time_utc = sys_seconds{-1s};
		EXPECT_FALSE(handler.store(cov::report::create(late, {}), ignored));
		late = info;
		late.update_time_utc = sys_seconds{-1s};
		EXPECT_FALSE(handler.store(cov::report::create(late, {}), ignored));

		cov::report::builder::info const build{
		    .build_id = ID_D ""_oid, .files_id = ID_B ""_oid, .hits = ID_C ""_oid, .stats = stats};
		auto const stores = [&](std::vector<cov::report::builder::info> const& infos) {
			std::vector<std::unique_ptr<cov::report::build>> builds{};
			for (auto const& nfo : infos)
				builds.push_back(std::move(cov::report::builder{}.add_nfo(nfo).release().front()));
			return handler.store(cov::report::create(info, std::move(builds)), ignored);
		};
		EXPECT_TRUE(stores({build}));
		EXPECT_FALSE(stores({build, build}));
		auto changed = build;
		changed.build_id = {};
		EXPECT_FALSE(stores({changed}));
		changed = build;
		changed.files_id = {};
		EXPECT_FALSE(stores({changed}));
		changed = build;
		changed.hits = {};
		EXPECT_FALSE(stores({changed}));
	}

	// ---------------------------------------------------------------------
	// hits
	// ---------------------------------------------------------------------

	TEST(hits, lines) {
		std::vector<io::v1::coverage> const visits{{.value = 3, .is_null = 1}, {.value = 0, .is_null = 0},
		                                           {.value = 1, .is_null = 0}, {.value = 2, .is_null = 0},
		                                           {.value = 2, .is_null = 1}, {.value = 0x7FFF'FFFF, .is_null = 0}};
		std::vector<io::v1::coverage> const expected{{.value = 3, .is_null = 1}, {.value = 0, .is_null = 0},
		                                             {.value = 1, .is_null = 0}, {.value = 1, .is_null = 0},
		                                             {.value = 2, .is_null = 1}, {.value = 1, .is_null = 0}};
		auto copy = visits;
		auto const lines = line_coverage::create(20, std::move(copy));
		auto const actual = lines->hits();
		ASSERT_TRUE(actual);
		EXPECT_EQ(20u, actual->line_count());
		EXPECT_EQ(expected, (std::vector<io::v1::coverage>{actual->coverage().begin(), actual->coverage().end()}));
		// the source does not change
		EXPECT_EQ(visits, (std::vector<io::v1::coverage>{lines->coverage().begin(), lines->coverage().end()}));
	}

	TEST(hits, functions) {
		auto const functions = function_coverage::builder{}
		                           .add_nfo({.name = "a"sv, .count = 3, .start = {1, 0}, .end = {2, 0}})
		                           .add_nfo({.name = "b"sv, .count = 0, .start = {1, 0}, .end = {2, 0}})
		                           // merged first, changed later
		                           .add_nfo({.name = "c"sv, .count = 1, .start = {3, 0}, .end = {4, 0}})
		                           .add_nfo({.name = "c"sv, .count = 1, .start = {3, 0}, .end = {4, 0}})
		                           .extract();
		auto const actual = functions->hits();
		ASSERT_TRUE(actual);
		std::vector<std::pair<std::string_view, unsigned>> const expected{{"a"sv, 1u}, {"b"sv, 0u}, {"c"sv, 1u}};
		std::vector<std::pair<std::string_view, unsigned>> names{};
		for (auto const& entry : actual->entries())
			names.emplace_back(entry->name(), entry->count());
		EXPECT_EQ(expected, names);
	}

	TEST(hits, id_without_writing) {
		git::init memory{};
		auto const root = setup::test_dir() / "calc-id"sv;
		std::error_code ec{};
		std::filesystem::remove_all(root, ec);
		git::repository::init(root, false, ec);
		ASSERT_FALSE(ec);
		auto const cov_dir = root / ".git/.covdata"sv;
		auto repo = cov::repository::init(setup::test_dir() / "sysroot"sv, cov_dir, root / ".git"sv, ec);
		ASSERT_FALSE(ec);

		auto const lines = line_coverage::create(2, {{.value = 1, .is_null = 0}});
		git::oid calculated{}, written{};
		ASSERT_TRUE(repo.calc_id(calculated, lines));
		ASSERT_FALSE(repo.lookup<line_coverage>(calculated, ec));
		ASSERT_TRUE(repo.write(written, lines));
		ASSERT_EQ(written, calculated);
		ASSERT_TRUE(repo.lookup<line_coverage>(calculated, ec));

		// there is no way to write it
		ASSERT_FALSE(repo.calc_id(calculated, cov::build::create({})));
		ASSERT_FALSE(repo.calc_id(calculated, {}));
	}

	TEST(hits, formatted_with_prefix) {
		auto const build = cov::build::create(
		    ID_D ""_oid, {.git_id = ID_A ""_oid, .files_id = ID_B ""_oid, .hits = ID_C ""_oid, .stats = stats});
		auto const facade = placeholder::object_facade::present_build(build, nullptr);
		placeholder::environment env{.hash_length = 9};
		auto const text = [&](std::string_view fmt) { return formatter::from(fmt).format(facade.get(), env); };
		EXPECT_EQ("#!.*/" ID_C, text("%Hh"sv));
		EXPECT_EQ("#!.*/36109a1c3", text("%hh"sv));
		EXPECT_EQ("hits #!.*/" ID_C, text("%L4 %H4"sv));
		EXPECT_EQ(ID_B, text("%HF"sv));
	}
}  // namespace cov::testing

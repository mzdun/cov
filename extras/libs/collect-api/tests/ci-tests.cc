// Copyright (c) 2027 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <fmt/format.h>
#include <gtest/gtest.h>
#include <ci.hh>
#include <cov/app/run.hh>
#include <cov/git2/global.hh>
#include <cov/git2/repository.hh>
#include <filesystem>
#include <map>
#include <string>
#include <string_view>
#include <toolkit.hh>
#include <vector>
#include "temp_dir.hh"

namespace cov::app::collect::testing {
	using namespace std::literals;

	namespace {
		using variables = std::map<std::string, std::string>;

		environment from(variables const& vars) {
			return [vars](char const* name) {
				auto const it = vars.find(name);
				return it == vars.end() ? std::string{} : it->second;
			};
		}
	}  // namespace

	// "origin" has a pull request from "feature" to "main" and the clone is, what
	// a runner would have: a detached merge of both and nothing else
	class ci_head : public ::testing::Test {
	protected:
		explicit ci_head(git_oid_t type = GIT_OID_SHA1) : type_{type} {}

		void SetUp() override {
			dir_.mkdir("origin"sv);
			git("origin"sv,
			    {"init", "-q", type_ == GIT_OID_SHA256 ? "--object-format=sha256" : "--object-format=sha1"});
			commit("base");
			git("origin"sv, {"branch", "-M", "main"});
			git("origin"sv, {"checkout", "-q", "-b", "feature"});
			head_ = commit("change");
			git("origin"sv, {"checkout", "-q", "main"});
			commit("other");
			git("origin"sv, {"checkout", "-q", "-b", "merged"});
			git("origin"sv, {"merge", "-q", "--no-ff", "-m", "merge", "feature"});
			merge_ = git("origin"sv, {"rev-parse", "HEAD"});
			git("origin"sv, {"config", "uploadpack.allowAnySHA1InWant", "true"});

			auto const url = "file://" + std::string{has_drive() ? "/" : ""} + (dir_ / "origin"sv).generic_string();
			git(""sv, {"clone", "-q", "--depth=1", "--branch", "merged", url, "clone"});
			git("clone"sv, {"checkout", "-q", "--detach"});

			std::error_code ec{};
			repo_ = git::repository::open(dir_ / "clone/.git"sv, ec);
			ASSERT_FALSE(ec) << ec.message();
		}

		std::string git(std::string_view where, std::vector<std::string> args) {
			static std::string const names[] = {"git"s};
			auto const program = platform::find_program(names);
			EXPECT_TRUE(program);
			if (!program) return {};
			args.insert(args.begin(), {"-c", "user.name=Test", "-c", "user.email=test@example.com"});
			auto const proc = platform::run(*program, arguments{args}, dir_ / where, {});
			EXPECT_EQ(0, proc.return_code)
			    << std::string_view{reinterpret_cast<char const*>(proc.error.data()), proc.error.size()};
			std::string result{reinterpret_cast<char const*>(proc.output.data()), proc.output.size()};
			while (!result.empty() && (result.back() == '\n' || result.back() == '\r'))
				result.pop_back();
			return result;
		}

		std::string commit(std::string const& name) {
			dir_.write("origin/" + name, name);
			git("origin"sv, {"add", "."});
			git("origin"sv, {"commit", "-q", "-m", name});
			return git("origin"sv, {"rev-parse", "HEAD"});
		}

		std::string event(std::string_view head) {
			auto const text = fmt::format(R"({{"pull_request": {{"head": {{"sha": "{}"}}}}}})", head);
			return get_u8path(dir_.write("event.json"sv, text));
		}

		void expect(std::string_view branch, std::string_view commit, variables const& vars) {
			expect_from(merge_, branch, commit, vars);
		}

		void expect_from(std::string_view local,
		                 std::string_view branch,
		                 std::string_view commit,
		                 variables const& vars) {
			auto const actual =
			    find_ci_head(repo_, {.branch = "HEAD"s, .commit = git::oid::from(local, type_)}, from(vars));
			EXPECT_EQ(branch, actual.branch);
			EXPECT_EQ(commit, actual.commit.str());
		}

		bool has_drive() const { return dir_.root().has_root_name(); }

		git_oid_t type_;
		git::init memory_{};
		temp_dir dir_{"ci-head"sv};
		git::repository repo_{};
		std::string head_{};
		std::string merge_{};
	};

	class ci_head_sha256 : public ci_head {
	protected:
		ci_head_sha256() : ci_head{GIT_OID_SHA256} {}
	};

	TEST_F(ci_head_sha256, pull_request) {
		ASSERT_EQ(64u, head_.size());
		variables vars{{"GITHUB_SHA", merge_},
		               {"GITHUB_EVENT_NAME", "pull_request"},
		               {"GITHUB_EVENT_PATH", event(head_)},
		               {"GITHUB_HEAD_REF", "feature"}};
		expect("feature"sv, head_, vars);
		// it is not an id in this repository
		vars["GITHUB_EVENT_PATH"] = event(head_.substr(0, 40));
		expect("feature"sv, merge_, vars);
		vars["GITHUB_SHA"] = merge_.substr(0, 40);
		expect("HEAD"sv, merge_, vars);
	}

	TEST_F(ci_head, not_on_ci) { expect("HEAD"sv, merge_, {}); }

	TEST_F(ci_head, push) {
		expect("main"sv, merge_, {{"GITHUB_SHA", merge_}, {"GITHUB_EVENT_NAME", "push"}, {"GITHUB_REF_NAME", "main"}});
		expect("HEAD"sv, merge_, {{"GITHUB_SHA", merge_}, {"GITHUB_EVENT_NAME", "push"}});
	}

	TEST_F(ci_head, another_repository) {
		expect("HEAD"sv, merge_, {{"GITHUB_SHA", head_}, {"GITHUB_EVENT_NAME", "push"}, {"GITHUB_REF_NAME", "main"}});
		expect("HEAD"sv, merge_, {{"GITHUB_SHA", "main"}, {"GITHUB_REF_NAME", "main"}});
	}

	TEST_F(ci_head, pull_request) {
		variables const vars{{"GITHUB_SHA", merge_},
		                     {"GITHUB_EVENT_NAME", "pull_request"},
		                     {"GITHUB_EVENT_PATH", event(head_)},
		                     {"GITHUB_HEAD_REF", "feature"},
		                     {"GITHUB_REF_NAME", "5/merge"}};
		expect("feature"sv, head_, vars);
		EXPECT_EQ("commit"sv, git("clone"sv, {"cat-file", "-t", head_}));
		// nothing to fetch
		expect("feature"sv, head_, vars);
		// the workflow could check out the head instead of the merge
		expect_from(head_, "feature"sv, head_, vars);
	}

	TEST_F(ci_head, pull_request_in_full_clone) {
		git("clone"sv, {"fetch", "-q", "--unshallow", "origin", "merged"});
		git("origin"sv, {"checkout", "-q", "feature"});
		auto const newer = commit("newer");
		std::error_code ec{};
		repo_ = git::repository::open(dir_ / "clone/.git"sv, ec);
		ASSERT_FALSE(ec);
		expect("feature"sv, newer,
		       {{"GITHUB_SHA", merge_},
		        {"GITHUB_EVENT_NAME", "pull_request"},
		        {"GITHUB_EVENT_PATH", event(newer)},
		        {"GITHUB_HEAD_REF", "feature"}});
		EXPECT_EQ("false"sv, git("clone"sv, {"rev-parse", "--is-shallow-repository"}));
	}

	TEST_F(ci_head, pull_request_without_head) {
		variables vars{{"GITHUB_SHA", merge_}, {"GITHUB_EVENT_NAME", "pull_request"}, {"GITHUB_HEAD_REF", "feature"}};
		expect("feature"sv, merge_, vars);
		vars["GITHUB_EVENT_PATH"] = get_u8path(dir_ / "missing.json"sv);
		expect("feature"sv, merge_, vars);
		for (auto const text : {"[]"sv, "{}"sv, R"({"pull_request": {}})"sv, R"({"pull_request": {"head": {}}})"sv}) {
			vars["GITHUB_EVENT_PATH"] = get_u8path(dir_.write("event.json"sv, text));
			expect("feature"sv, merge_, vars);
		}
		vars["GITHUB_EVENT_PATH"] = event("not a commit"sv);
		expect("feature"sv, merge_, vars);
		vars["GITHUB_EVENT_PATH"] = event(std::string(40, 'z'));
		expect("feature"sv, merge_, vars);
		// there is no such commit in origin
		vars["GITHUB_EVENT_PATH"] = event(std::string(40, '1'));
		expect("feature"sv, merge_, vars);
	}

	TEST_F(ci_head, pull_request_target) {
		expect("main"sv, merge_,
		       {{"GITHUB_SHA", merge_},
		        {"GITHUB_EVENT_NAME", "pull_request_target"},
		        {"GITHUB_EVENT_PATH", event(head_)},
		        {"GITHUB_HEAD_REF", "feature"},
		        {"GITHUB_REF_NAME", "main"}});
	}

	TEST(ci, system_environment) {
		EXPECT_FALSE(system_environment("PATH").empty());
		EXPECT_EQ(""sv, system_environment("COV_THERE_IS_NO_SUCH_VARIABLE"));
	}
}  // namespace cov::app::collect::testing

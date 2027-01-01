// Copyright (c) 2027 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include "ci.hh"
#include <fmt/format.h>
#include <cov/app/path.hh>
#include <cov/app/run.hh>
#include <cov/git2/commit.hh>
#include <cov/io/file.hh>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <json/json.hpp>
#include <native/str.hh>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>
#include "toolkit.hh"

using namespace std::literals;

namespace cov::app::collect {
	namespace {
		git::oid oid_from(std::string_view text) {
			git::oid result{};
			if (text.size() != GIT_OID_SHA1_HEXSIZE) return result;
			if (git_oid_from_prefix(&result.id, text.data(), text.size(), GIT_OID_SHA1)) return {};
			return result;
		}

		// Zero, if the workflow was not started for a pull request
		git::oid pull_request_head(environment const& env) {
			auto const path = env("GITHUB_EVENT_PATH");
			if (path.empty()) return {};

			auto file = io::fopen(make_u8path(path), "rb");
			if (!file) return {};
			auto const data = file.read();
			auto const event = json::read_json({reinterpret_cast<char8_t const*>(data.data()), data.size()});
			auto const* root = json::cast<json::map>(event);
			auto const* pull_request = root ? json::cast<json::map>(*root, u8"pull_request"s) : nullptr;
			auto const* head = pull_request ? json::cast<json::map>(*pull_request, u8"head"s) : nullptr;
			auto const* sha = head ? json::cast<json::string>(*head, u8"sha"s) : nullptr;
			return sha ? oid_from(from_u8(*sha)) : git::oid{};
		}

		bool has_commit(git::repository const& repo, git::oid_view id) {
			std::error_code ec{};
			auto const commit = git::commit::lookup(repo, id, ec);
			return commit && !ec;
		}

		// The runners usually fetch only the merge commit
		bool fetch_commit(git::repository const& repo, git::oid_view id) {
			if (has_commit(repo, id)) return true;

			std::string const names[] = {"git"s};
			auto const git = platform::find_program(names);
			if (!git) return false;  // GCOV_EXCL_LINE

			std::vector args{"fetch"s, "--quiet"s, "--no-tags"s};
			// this would turn a full clone into a shallow one
			if (git_repository_is_shallow(repo.get())) args.push_back("--depth=1"s);
			args.push_back("origin"s);
			args.push_back(id.str());

			auto const dir = repo.work_dir();
			auto const proc = platform::run(*git, arguments{args}, make_u8path(dir ? *dir : repo.git_dir()), {});
			return !proc.return_code && has_commit(repo, id);
		}
	}  // namespace

	std::string system_environment(char const* name) {
#ifdef _WIN32
		auto const* value = _wgetenv(std::filesystem::path{name}.c_str());
		if (!value) return {};
		return from_u8s(std::filesystem::path{value}.u8string());
#else
		auto const* value = std::getenv(name);
		return value ? value : std::string{};
#endif
	}

	git_head find_ci_head(git::repository const& repo, git_head const& local, environment const& env) {
		auto const or_local = [&local](std::string branch) { return branch.empty() ? local.branch : branch; };

		// There are also other repositories on a runner, eg. created by tests, and
		// the variables do not describe them
		auto const is_workflow_commit = oid_from(env("GITHUB_SHA")) == local.commit;

		auto const head = pull_request_head(env);
		if (!head.is_zero() && head == local.commit) {
			return {.branch = or_local(env("GITHUB_HEAD_REF")), .commit = local.commit};
		}
		if (!is_workflow_commit) return local;

		// Other events of a pull request, eg. pull_request_target, run on the
		// base branch and there is nothing from the pull request in the sources
		if (env("GITHUB_EVENT_NAME") != "pull_request"sv) {
			return {.branch = or_local(env("GITHUB_REF_NAME")), .commit = local.commit};
		}

		git_head result{.branch = or_local(env("GITHUB_HEAD_REF")), .commit = local.commit};
		if (head.is_zero()) return result;
		if (fetch_commit(repo, head)) {
			result.commit = head;
		} else {
			fmt::print(stderr, "[git] cannot fetch {}, using HEAD\n", head.str());
		}
		return result;
	}
}  // namespace cov::app::collect

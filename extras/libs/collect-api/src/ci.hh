// Copyright (c) 2027 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <cov/git2/oid.hh>
#include <cov/git2/repository.hh>
#include <functional>
#include <string>

namespace cov::app::collect {
	struct git_head {
		std::string branch{};
		git::oid commit{};
	};

	// Value of an environment variable in UTF-8; empty, if there is none
	using environment = std::function<std::string(char const* name)>;
	std::string system_environment(char const* name);

	// The checkout on a CI runner is often detached, and for a pull request it is
	// a temporary merge commit. This looks for the branch and the commit the
	// workflow was really started for. Returns the local HEAD, if it is not the
	// one the workflow is about.
	git_head find_ci_head(git::repository const& repo, git_head const& local, environment const& env);
}  // namespace cov::app::collect

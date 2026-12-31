// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <cov/io/db_object.hh>
#include <cov/report.hh>
#include <string>

namespace cov::io::handlers {
	// Objects of type "git"
	struct commit_info : db_handler_for<cov::commit_info> {
		ref_ptr<counted> load(git::oid_view id, git::bytes payload, std::error_code& ec) const override;
		bool store(ref_ptr<counted> const& obj, std::string& payload) const override;
	};
}  // namespace cov::io::handlers

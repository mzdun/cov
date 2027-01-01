// Copyright (c) 2024 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <c++filt/expression.hh>
#include <cov/core/report_stats.hh>
#include <cov/format.hh>
#include <cov/projection.hh>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
#include <web/link_service.hh>
#include <web/mstch_cache.hh>

namespace cov::app::web {
	std::vector<std::pair<std::string, std::string>> make_breadcrumbs(std::string_view crumbs,
	                                                                  projection::entry_type type,
	                                                                  link_service const& links);

	std::pair<mstch::node, mstch::node> add_build_info(cov::repository& repo,
	                                                   git::oid_view oid,
	                                                   git::oid_view from,
	                                                   std::error_code& ec);
	// The same, but with nothing but the builds already in the report
	std::pair<mstch::node, mstch::node> add_build_info(cov::repository& repo,
	                                                   ref_ptr<cov::report> const& report,
	                                                   git::oid_view from,
	                                                   std::error_code& ec);
	void add_mark(mstch::map& ctx, translatable mark);
	void add_navigation(mstch::map& ctx,
	                    bool is_root,
	                    bool is_module,
	                    bool is_file,
	                    std::string_view path,
	                    link_service const& links);
	void add_table(mstch::map& ctx, core::projected_entries const& projection, link_service const& links);
	void add_file_source(mstch::map& ctx,
	                     cov::repository& repo,
	                     ref_ptr<cov::files> const& files,
	                     std::string_view path,
	                     cxx_filt::Replacements const& replacements,
	                     std::error_code& ec,
	                     int debug_level);

	bool add_page_context(mstch::map& ctx,
	                      projection::report_filter const& view,
	                      std::vector<projection::entry> const& entries,
	                      ref_ptr<cov::files> const& files,
	                      placeholder::rating const& marks,
	                      cov::repository& repo,
	                      mstch::node const& commit_ctx,
	                      mstch::node const& report_ctx,
	                      mstch::node const& octicons,
	                      cxx_filt::Replacements const& replacements,
	                      bool with_json_context,
	                      link_service const& links,
	                      std::error_code& ec,
	                      int debug_level);
}  // namespace cov::app::web

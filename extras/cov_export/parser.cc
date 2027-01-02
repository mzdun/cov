// Copyright (c) 2024 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include "parser.hh"

using namespace std::literals;

namespace cov::app::report_export {
	namespace {
		constexpr auto prop_meta = "<property>=<value>"sv;
	}  // namespace

	parser::parser(::args::args_view const& arguments, str::translator_open_info const& langs)
	    : base_parser<covlng, errlng>{langs, arguments} {
		using namespace str;

		parser_.usage(fmt::format("cov export [-h] [{}] [-p {} ...] (--json {} | --html {})", tr_(covlng::REPORT_META),
		                          prop_meta, tr_(str::args::lng::FILE_META), tr_(str::args::lng::DIR_META)));
		parser_
		    .arg(rev)  // GCOV_EXCL_LINE[GCC]
		    .meta(tr_(covlng::REPORT_META))
		    .help(
		        "shows either changes between given report and the report "
		        "directly preceeding (if only one reference is given), or "
		        "between two reports (when there are two refs separated by a "
		        "'..'); defaults to HEAD if missing");
		parser_.arg(props, "p", "prop")
		    .meta(prop_meta)
		    .help(
		        "selects only the builds with this property; with more "
		        "properties, a build needs to have all of them, but the same "
		        "property given again adds another value to choose from; "
		        "properties are written the same as in 'cov report --prop', so "
		        "the file with them can be used here, too, as in 'cov export "
		        "@report_answers.txt'")
		    .opt();
		parser_
		    .custom(
		        [&](std::string_view arg) {
			        path.assign(arg);
			        oper = op::json;
		        },
		        "json")
		    .meta(tr_(str::args::lng::FILE_META))
		    .help(
		        "writes the builds of the report in the format used by 'cov "
		        "report', each to its own file, and the list of them to this "
		        "file; with 'dir/name.json' here, the builds are in "
		        "'dir/name-001.json', 'dir/name-002.json' and so on")
		    .opt();
		parser_
		    .custom(
		        [&](std::string_view arg) {
			        path.assign(arg);
			        oper = op::html;
		        },
		        "html")
		    .meta(tr_(str::args::lng::DIR_META))
		    .help("writes the report as a static site to this directory")
		    .opt();
		parser_.custom([&]() { ++verbose; }, "v").opt();
	}

	parser::response parser::parse() {
		using namespace str;

		parser_.parse();

		if (oper == op::none) {
			parser_.error("format (either --html or --json) is required");
		}

		response result{};

		result.repo = open_here();

		if (!rev) rev = "HEAD"s;
		result.path = path;
		result.only_json = oper == op::json;
		result.verbose = verbose;

		auto ec = revs::parse(result.repo, *rev, result.range);
		if (ec) error(ec, tr_);

		if (result.only_json && !result.range.single) {
			parser_.error("--json exports a single report and not the changes between two of them");
		}

		if (!props.empty()) {
			result.select({props, build_filter::repeated::any}, result.repo, ec);
			if (ec) error(ec, tr_);
			if (!result.newer) {
				simple_error(
				    tr_, parser_.program(),
				    "no build in this report has these properties; the report has:" + result.list_builds(result.repo));
			}
		}

		return result;
	}

}  // namespace cov::app::report_export

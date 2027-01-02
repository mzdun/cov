// Copyright (c) 2022 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <algorithm>
#include <cov/app/path.hh>
#include <cov/app/report_command.hh>
#include <cov/app/rt_path.hh>
#include <cov/app/tools.hh>
#include <cov/build_filter.hh>
#include <cov/format.hh>
#include <cov/io/file.hh>
#include <cstdio>
#include <json/json.hpp>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace cov::app::builtin::report {
	using namespace std::literals;
	using namespace std::filesystem;

	namespace {
		std::string quoted(std::string_view item) { return fmt::format("\xE2\x80\x98{}\xE2\x80\x99", item); }

		// Neither the visits, nor the times are compared. Reports in v1 do not
		// know their hits, so they are always different.
		bool same_report(git::oid_view git_id, cov::report::builder::info const& build, cov::report const& report) {
			auto const* report_git_id = report.git_id();
			auto const* report_build = report.single_build();
			if (!report_git_id || !report_build || !report_build->hits()) return false;
			return git_id == *report_git_id && build.hits == *report_build->hits() &&
			       cov::report::builder::normalize(build.props) == report_build->props_json();
		}

		cov::report::build const* find_build(cov::report const& report, std::string_view props) {
			for (auto const& build : report.entries()) {
				if (build->props_json() == props) return build.get();
			}
			return nullptr;
		}

		// An id can be shortened, but only as long as there is no other build in
		// this report it could be
		cov::report::build const* find_build_by_id(cov::report const& report, std::string_view prefix) {
			if (prefix.size() < GIT_OID_MINPREFIXLEN) return nullptr;
			auto const matches = [prefix](auto const& build) { return build->build_id().str().starts_with(prefix); };
			auto const builds = report.entries();
			auto const it = std::find_if(builds.begin(), builds.end(), matches);
			if (it == builds.end() || std::any_of(std::next(it), builds.end(), matches)) return nullptr;
			return it->get();
		}

		// The name of the branch is used as a part of a format
		std::string escaped(std::string_view branch) {
			std::string result{};
			result.reserve(branch.size());
			for (auto const c : branch) {
				if (c == '%') result.push_back('%');
				result.push_back(c);
			}
			return result;
		}
	}  // namespace

	parser::parser(::args::args_view const& arguments, str::translator_open_info const& langs)
	    : base_parser<errlng, replng>{langs, arguments} {
		static constexpr std::string_view filters[] = {"cobertura"sv, "coveralls"sv, "strip-excludes"sv};

		parser_.arg(report_).meta(tr_(replng::REPORT_FILE_META)).help(tr_(replng::REPORT_FILE_DESCRIPTION)).opt();
		parser_.arg(filter_, "f", "filter")
		    .meta(tr_(replng::FILTER_META))
		    .help(tr_.format(replng::FILTER_DESCRIPTION, quoted_list(filters)));
		parser_.arg(props_, "p", "prop").meta(tr_(replng::PROP_META)).help(tr_(replng::PROP_DESCRIPTION)).opt();
		parser_.set<std::true_type>(amend_, "amend").help(tr_(replng::AMEND_DESCRIPTION)).opt();
		parser_.set<std::true_type>(add_, "add").help(tr_(replng::ADD_DESCRIPTION)).opt();
		parser_.set<std::true_type>(remove_, "remove").help(tr_(replng::REMOVE_DESCRIPTION)).opt();
		parser_.arg(output_, "o", "out").opt();
	}

	void parser::check_arguments(::args::arglist rest) const {
		using enum str::args::lng;

		auto const exclusive = [this](std::string_view arg, std::string_view other) {
			error(tr_.format(ARGUMENT_MSG, arg, tr_.format(EXCLUSIVE, other)));
		};

		if (add_ && output_) exclusive("--add"sv, "--out"sv);

		if (!remove_) {
			if (report_.empty()) error(tr_.format(REQUIRED, tr_(replng::REPORT_FILE_META)));
			return;
		}

		if (add_) exclusive("--remove"sv, "--add"sv);
		if (amend_) exclusive("--remove"sv, "--amend"sv);
		if (filter_) exclusive("--remove"sv, "--filter"sv);
		if (output_) exclusive("--remove"sv, "--out"sv);
		if (!rest.empty()) error(tr_.format(UNRECOGNIZED, rest[0]));
		auto const build = tr_(replng::BUILD_META);
		if (props_.empty() && report_.empty()) error(tr_.format(REQUIRED, fmt::format("{} | --prop", build)));
		if (!props_.empty() && !report_.empty()) exclusive("--prop"sv, build);
	}

	parser::parse_results parser::parse() {
		using namespace str;

		auto rest = parser_.parse(::args::parser::allow_subcommands);

		if (!rest.empty()) {
			if (rest[0] != "--"sv) {
				error(fmt::format(fmt::runtime(tr_(args::lng::UNRECOGNIZED)), rest[0]));
			}
			rest = rest.shift();
		}

		check_arguments(rest);
		parse_results result{open_here(*this, tr_)};
		if (remove_) return result;

		if (output_) {
			if (!filter_) error("--out requires --filter");
			if (amend_) error("--out cannot be used with --amend");

			auto const text = report_contents(result.repo.git(), rest);
			if (*output_ == "-") {
				fputs(text.c_str(), stdout);
			} else {
				auto filename = make_u8path(*output_);
				auto dirname = filename.parent_path();
				std::error_code ec{};
				std::filesystem::create_directories(dirname.empty() ? "."sv : dirname, ec);
				if (ec) error(ec, tr_);
				auto file = io::fopen(filename, "wb");
				if (file) file.store(text.data(), text.size());
			}
			std::exit(0);
		}

		// Do not run the filter, if there is nowhere to put the results
		current_head(result.repo);

		if (!result.report.load_from_text(report_contents(result.repo.git(), rest))) {
			if (filter_) {
				simple_error(tr_, parser_.program(),
				             tr_.format(replng::ERROR_FILTERED_REPORT_ISSUES, report_, *filter_));
			} else {  // GCOV_EXCL_LINE[WIN32]
				simple_error(tr_, parser_.program(), tr_.format(replng::ERROR_REPORT_ISSUES, report_));
			}
		}
		result.props = cov::report::builder::properties(props_);
		return result;
	}

	std::string parser::report_contents(git::repository_handle repo, ::args::arglist args) const {
		auto source = io::fopen(make_u8path(report_));
		if (!source) error(tr_.format(str::args::lng::FILE_NOT_FOUND, report_));

		auto content = source.read();
		if (filter_) {
			auto dir = repo.work_dir();
			if (!dir) dir = repo.common_dir();
			content = filter(content, *filter_, args, make_u8path(*dir));
		}

		return {reinterpret_cast<char const*>(content.data()), content.size()};
	}

	std::vector<std::byte> parser::filter(std::vector<std::byte> const& contents,
	                                      std::string_view filter,
	                                      ::args::arglist args,
	                                      std::filesystem::path const& cwd) const {
		auto output = platform::run_filter(platform::sys_root() / directory_info::share / "filters"sv, cwd, filter,
		                                   args, contents);

		if (!output.error.empty()) fwrite(output.error.data(), 1, output.error.size(), stderr);

		if (!output.output.empty()) {
			const auto value =
			    json::read_json({reinterpret_cast<char8_t const*>(output.output.data()), output.output.size()}, {},
			                    json::read_mode::ECMA);
			if (std::holds_alternative<std::monostate>(value)) {
				fwrite(output.output.data(), 1, output.output.size(), stdout);
				output.output.clear();
			}
		}

		if (output.return_code) {
			if (output.return_code == -ENOENT) data_error(replng::ERROR_FILTER_NOENT, filter);
			if (output.return_code == -EACCES) data_error(replng::ERROR_FILTER_ACCESS, filter);
			data_error(replng::ERROR_FILTER_FAILED, filter, output.return_code);
		}

		return std::move(output.output);
	}

	bool parser::store_build(cov::repository& repo,
	                         git::oid_view git_id,
	                         std::chrono::sys_seconds collect_time_utc,
	                         cov::report::builder::info& build) {
		return repo.write(build.build_id, cov::build::create({
		                                      .git_id = git_id.oid(),
		                                      .files_id = build.files_id,
		                                      .hits = build.hits,
		                                      .collect_time_utc = collect_time_utc,
		                                      .props_json = build.props,
		                                      .stats = build.stats,
		                                  }));
	}

	current_head_type parser::current_head(cov::repository const& repo) const {
		auto result = repo.current_head();
		// No update of such HEAD would ever succeed
		if (result.is_loop()) error(cov::make_error_code(cov::errc::reference_loop), tr_);
		return result;
	}

	new_head parser::update_current_branch(cov::repository& repo,
	                                       git::oid_view git_id,
	                                       std::chrono::sys_seconds add_time_utc,
	                                       cov::report::builder::info const& build) {
		new_head result{};

		while (true) {
			std::error_code ec{};
			auto const HEAD = current_head(repo);
			git::oid parent_id{};
			if (HEAD.tip) parent_id = *HEAD.tip;
			if (amend_) {
				auto current = HEAD.tip ? repo.lookup<cov::report>(parent_id, ec) : ref_ptr<cov::report>{};
				if (!current) {
					auto const msg = tr_(replng::ERROR_AMEND_IN_FRESH_REPO);
					error({msg.data(), msg.size()});
				}
				auto const* current_parent = current->parent_id();
				parent_id = current_parent ? *current_parent : git::oid{};
			}

			auto parent = repo.lookup<cov::report>(parent_id, ec);
			if (parent) {
				if (same_report(git_id, build, *parent)) {
					auto HEAD_2 = repo.current_head();
					result.branch = std::move(HEAD_2.branch);
					if (HEAD_2.tip) result.tip = *HEAD_2.tip;
					result.same_report = true;
					break;
				}
			}

			auto const report_obj = cov::report::create(
			    {
			        .parent_id = parent_id,
			        .git_id = git_id.oid(),
			        .add_time_utc = add_time_utc,
			        .stats = build.stats,
			    },
			    cov::report::builder{}.add_nfo(build).release());

			if (!repo.write(result.tip, report_obj)) {
				// GCOV_EXCL_START
				[[unlikely]];
				data_error(replng::ERROR_CANNOT_WRITE_TO_DB);
			}  // GCOV_EXCL_STOP

			if (repo.update_current_head(result.tip, HEAD)) {
				result.branch = escaped(HEAD.branch);
				break;
			}
		}

		return result;
	}

	git::oid parser::write_update(report_update& update, std::chrono::sys_seconds update_time_utc) const {
		std::error_code ec{};
		std::string mismatched{};
		auto const result = update.write(update_time_utc, ec, &mismatched);
		if (ec == cov::errc::different_contents) data_error(replng::ERROR_DIFFERENT_CONTENTS, mismatched);
		if (ec) data_error(replng::ERROR_CANNOT_WRITE_TO_DB);  // GCOV_EXCL_LINE
		return result;
	}

	new_head parser::add_to_current_report(cov::repository& repo,
	                                       git::oid_view git_id,
	                                       std::chrono::sys_seconds update_time_utc,
	                                       cov::report::builder::info const& build) {
		auto const props = cov::report::builder::normalize(build.props);

		while (true) {
			std::error_code ec{};
			auto const HEAD = current_head(repo);
			auto const current = HEAD.tip ? repo.lookup<cov::report>(*HEAD.tip, ec) : ref_ptr<cov::report>{};
			if (!current) data_error(replng::ERROR_NO_CURRENT_REPORT);

			// The branch is a part of this object, so builds from two branches
			// are never mixed, even if it is the same commit
			report_update update{current, repo};
			if (update.git_id(ec) != git_id || ec) data_error(replng::ERROR_DIFFERENT_COMMIT);

			// Same as with the entire report: --amend is free to replace anything
			// in the current one, so the new build is compared with the parent
			auto previous = current;
			if (amend_) {
				auto const* parent_id = current->parent_id();
				previous = parent_id ? repo.lookup<cov::report>(*parent_id, ec) : ref_ptr<cov::report>{};
				if (previous && (!previous->git_id() || *previous->git_id() != git_id)) previous.reset();
			}

			auto const* same_props = previous ? find_build(*previous, props) : nullptr;
			if (same_props && same_props->hits() && *same_props->hits() == build.hits) {
				return {.branch = escaped(HEAD.branch), .tip = *HEAD.tip, .same_report = true};
			}

			for (auto const& entry : current->entries()) {
				if (entry->props_json() == props) continue;
				ec.clear();
				update.keep(*entry, ec);
				if (ec) data_error(replng::ERROR_CANNOT_READ_FROM_DB);  // GCOV_EXCL_LINE
			}
			update.add(build);

			auto const tip = write_update(update, update_time_utc);
			if (repo.update_current_head(tip, HEAD)) {
				return {.branch = escaped(HEAD.branch), .tip = tip, .files = update.file_count()};
			}
		}
	}

	int parser::remove_from_current_report(cov::repository& repo) {
		build_filter const filter{props_, build_filter::repeated::all};

		while (true) {
			std::error_code ec{};
			auto const HEAD = current_head(repo);
			auto const current = HEAD.tip ? repo.lookup<cov::report>(*HEAD.tip, ec) : ref_ptr<cov::report>{};

			auto const by_id = !report_.empty();
			auto const* named = by_id && current ? find_build_by_id(*current, report_) : nullptr;
			if (by_id && !named) data_error(replng::ERROR_NO_SUCH_BUILD, report_);

			std::vector<cov::report::build const*> kept{}, removed{};
			if (current) {
				for (auto const& entry : current->entries()) {
					auto const selected = by_id ? entry.get() == named : filter.matches(*entry);
					(selected ? removed : kept).push_back(entry.get());
				}
			}

			if (removed.empty()) {
				fmt::print("{}\n", tr_(replng::MESSAGE_NO_MATCHING_BUILDS));
				return 0;
			}
			if (kept.empty()) data_error(replng::ERROR_CANNOT_REMOVE_ALL);

			report_update update{current, repo};
			for (auto const* entry : kept) {
				update.keep(*entry, ec);
				if (ec) data_error(replng::ERROR_CANNOT_READ_FROM_DB);  // GCOV_EXCL_LINE
			}

			auto const now = std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now());
			auto const tip = write_update(update, now);
			if (!repo.update_current_head(tip, HEAD)) continue;

			auto const env = placeholder::environment::from(repo, use_feature::yes, use_feature::yes);
			auto const format = formatter::from("%mZ%n"sv);
			for (auto const* entry : removed) {
				auto const facade = placeholder::object_facade::present_build(entry, &repo);
				std::fputs(format.format(facade.get(), env).c_str(), stdout);
			}
			return 0;
		}
	}

	void parser::print_report(std::string_view local_branch,
	                          size_t files,
	                          ref_ptr<cov::report> const& report,
	                          str::cov_report::Strings const& tr,
	                          repository const& repo) {
		static constexpr auto message_chunk1 = "%C(red)["sv;
		static constexpr auto message_chunk2 = " %hR]%Creset %s%n "sv;
		static constexpr auto message_chunk3 = ", %C(rating:L)%pPL%Creset (%pVL/%pTL"sv;
		static constexpr auto message_chunk4 =
		    ")"
		    "%{?pTF[, Fn%C(rating:F)%pPF%Creset (%pVF/%pTF)%]}"
		    "%{?pTB[, Br%C(rating:B)%pPB%Creset (%pVB/%pTB)%]}"
		    "%n"
		    " %C(faint normal)"sv;
		static constexpr auto message_chunk5 = "%Creset %C(faint yellow)%hG@%rD%Creset%n"sv;
		static constexpr auto message_chunk6 = "%{B[ %C(faint normal)"sv;
		static constexpr auto message_chunk7 = " %hR:%Creset %C(rating)%pPL%Creset%mz%n%]}"sv;

		using str::cov_report::counted;

		auto const& stats = report->stats();

		std::string change{}, parent{};
		std::string file_count =
		    fmt::format(fmt::runtime(tr(counted::MESSAGE_FILE_COUNT, static_cast<intmax_t>(files))), files);

		if (stats.lines.visited < stats.lines.relevant) {
			change = fmt::format(", -{}"sv, stats.lines.relevant - stats.lines.visited);
		}

		if (report->parent_id()) {
			parent = fmt::format(" {} %hP%n"sv, tr(replng::MESSAGE_FIELD_PARENT_REPORT));
		}

		std::string_view chunks[] = {
		    message_chunk1, local_branch.empty() ? tr(replng::MESSAGE_DETACHED_HEAD) : local_branch,
		    message_chunk2, file_count,
		    message_chunk3, change,
		    message_chunk4, tr(replng::MESSAGE_FIELD_GIT_COMMIT),
		    message_chunk5, parent,
		    message_chunk6, tr(replng::MESSAGE_FIELD_CONTAINS_BUILD),
		    message_chunk7,
		};

		std::string format{};
		size_t length = 0;
		for (auto chunk : chunks)
			length += chunk.size();
		format.reserve(length);
		for (auto chunk : chunks)
			format.append(chunk);

		auto facade = placeholder::object_facade::present_report(report, &repo);
		auto env = placeholder::environment::from(repo, use_feature::yes, use_feature::yes);
		env.prop_names = false;
		auto const message = formatter::from(format).format(facade.get(), env);

		std::fputs(message.c_str(), stdout);
	}

	std::string parser::quoted_list(std::span<std::string_view const> names) {
		auto begin = std::begin(names);
		auto end = std::next(std::end(names), -1);
		std::string result{};
		bool first = true;
		for (auto it = begin; it != end; ++it) {
			if (first)
				first = false;
			else                        // GCOV_EXCL_LINE
				result.append(", "sv);  // GCOV_EXCL_LINE
			result.append(quoted(*it));
		}

		auto last = quoted(*end);
		return tr_.format(replng::FILTER_DESCRIPTION_LIST_END, result, last);
	}

	std::vector<stored_file> stored_file::from(git_commit const& commit,
	                                           std::vector<file_info> const& info,
	                                           parser const& p) {
		std::vector<stored_file> result{};
		result.reserve(info.size());

		for (auto const& file : info) {
			result.push_back(from(commit, file));

			if (result.back().stg.flags == text::missing) p.data_error(replng::ERROR_CANNOT_FIND_FILE, file.name);

			if ((result.back().stg.flags & text::mismatched) == text::mismatched)
				p.data_warning(replng::WARNING_FILE_MODIFIED, file.name);
		}

		return result;
	}

	void stored_file::store(cov::repository& repo, file_info const& info, parser const& p) {
		if (!store_coverage(repo, info)) {
			// GCOV_EXCL_START
			[[unlikely]];
			p.data_error(replng::ERROR_CANNOT_WRITE_TO_DB);
		}  // GCOV_EXCL_STOP

		if ((stg.flags & text::in_repo) != text::in_repo || (stg.flags & text::mismatched) == text::mismatched) {
			auto const work_dir = repo.git_work_dir();
			if (!work_dir) {
				// GCOV_EXCL_START
				// we got here through either in_repo | in_fs |
				// mismatched, or in_fs | mismatched; this means we got
				// here with at least in_fs; making a test, which would
				// allow this to happen and yet failed here seems
				// infeasible
				[[unlikely]];
				p.data_error(replng::ERROR_BARE_GIT);
			}  // GCOV_EXCL_STOP

			auto const opened = io::fopen(make_u8path(*work_dir) / make_u8path(info.name), "r");
			if (!opened) {
				// GCOV_EXCL_START
				// same here: we read this file once already...
				[[unlikely]];
				p.data_error(replng::ERROR_CANNOT_OPEN_FILE, info.name);
			}  // GCOV_EXCL_STOP

			auto bytes = opened.read();
			if (!store_contents(repo, {bytes.data(), bytes.size()})) {
				// GCOV_EXCL_START
				[[unlikely]];
				p.data_error(replng::ERROR_CANNOT_WRITE_TO_DB);
			}  // GCOV_EXCL_STOP
		}
	}

	bool stored_file::store_coverage(cov::repository& repo, file_info const& info) {
		std::vector<io::v1::coverage> cvg{};
		std::tie(cvg, stats) = info.expand_coverage(stg.lines);
		auto const obj_cvg = cov::line_coverage::create(stats.lines_total, std::move(cvg));

		cov::function_coverage::builder builder{};
		builder.reserve(info.function_coverage.size());
		for (auto const& fun : info.function_coverage) {
			builder.add(fun.name, fun.demangled_name, fun.count, fun.start, fun.end);
		}

		auto const obj_functions = builder.extract();
		auto const aliases = obj_functions->merge_aliases();

		for (auto const& fun : aliases) {
			++stats.functions.relevant;
			if (fun.count) ++stats.functions.visited;
		}

		if (!repo.write(lines_id, obj_cvg) || !repo.calc_id(lines_hits, obj_cvg->hits())) return false;
		// a file without functions does not have this object
		if (obj_functions->entries().empty()) return true;
		return repo.write(functions_id, obj_functions) && repo.calc_id(functions_hits, obj_functions->hits());
	}

	bool stored_file::store_contents(cov::repository& repo, git::bytes const& contents) {
		return repo.write(stg.existing, contents);
	}

	bool stored_file::store_tree(git::oid& id,
	                             git::oid& hits,
	                             cov::repository& repo,
	                             std::vector<file_info> const& file_infos,
	                             std::vector<stored_file> const& files) {
		cov::files::builder builder{};
		cov::files::builder hits_builder{};
		auto it = files.begin();
		for (auto const& file : file_infos) {
			auto& compiled = *it++;
			git::oid coverage_id{};
			if (!repo.write(coverage_id,
			                cov::file_coverage::create(compiled.stats, compiled.stg.existing, compiled.lines_id,
			                                           compiled.functions_id, compiled.branches_id)))
				return false;  // GCOV_EXCL_LINE
			builder.add(file.name, compiled.stats, coverage_id);

			// there is no data on branches yet
			git::oid coverage_hits{};
			if (!repo.calc_id(coverage_hits,
			                  cov::file_coverage::create(compiled.stats, compiled.stg.existing, compiled.lines_hits,
			                                             compiled.functions_hits, compiled.branches_id)))
				return false;  // GCOV_EXCL_LINE
			hits_builder.add(file.name, compiled.stats, coverage_hits);
		}

		return repo.write(id, builder.extract(git::oid{})) && repo.calc_id(hits, hits_builder.extract(git::oid{}));
	}

}  // namespace cov::app::builtin::report

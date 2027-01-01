// Copyright (c) 2027 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <fmt/format.h>
#include <cov/app/cat_file.hh>
#include <cov/app/raw_object.hh>
#include <cov/app/rt_path.hh>
#include <cov/repository.hh>
#include <cstdio>
#include <string>
#include <utility>

using namespace std::literals;

namespace cov::app::cat_file {
	namespace {
		using str::args::lng;

		// in order of the command enum
		static constexpr parser::args_description items[] = {
		    {catlng::TYPE_META, catlng::TYPE_DESCRIPTION},
		    {"-t"sv, catlng::SHOW_TYPE_DESCRIPTION},
		    {"-s"sv, catlng::SHOW_SIZE_DESCRIPTION},
		    {"-e"sv, catlng::EXISTS_DESCRIPTION},
		};

		constexpr parser::args_description const& info(command cmd) noexcept { return items[std::to_underlying(cmd)]; }

		[[noreturn]] void show_help(::args::parser& p) {
			auto prn = args::printer{stdout};
			auto& _ = parser::base::tr(p);

			prn.format_paragraph(to_string(_(lng::USAGE)), 7);
			for (auto synopsis : {
			         " cov cat-file [-h] {0} {1}"sv,
			         " cov cat-file [-h] (-t | -s | -e) {1}"sv,
			     }) {
				prn.format_paragraph(fmt::format(fmt::runtime(synopsis), _(catlng::TYPE_META), _(catlng::OBJECT_META)),
				                     7);
			}

			static const parser::args_description positionals[] = {
			    info(command::contents),
			    {catlng::OBJECT_META, catlng::OBJECT_DESCRIPTION},
			};

			static const parser::args_description optionals[] = {
			    {"-h, --help"sv, lng::HELP_DESCRIPTION},
			    info(command::type),
			    info(command::size),
			    info(command::exists),
			};

			args::fmt_list args(2);
			parser::args_description::group(_, lng::POSITIONALS, positionals, args[0]);
			parser::args_description::group(_, lng::OPTIONALS, optionals, args[1]);

			prn.format_list(args);
			std::exit(0);
		}
	}  // namespace

	parser::parser(::args::args_view const& arguments, str::translator_open_info const& langs)
	    : base{langs, arguments} {
		using enum command;
		parser_.usage(fmt::format("[-h] ({0} | -t | -s | -e) {1}"sv, tr_(catlng::TYPE_META), tr_(catlng::OBJECT_META)));
		parser_.provide_help(false);
		parser_.custom(show_help, "h", "help").opt();
		parser_.custom(set_command<type>(), "t").opt();
		parser_.custom(set_command<size>(), "s").opt();
		parser_.custom(set_command<exists>(), "e").opt();
		parser_.custom([this](std::string const& val) { names_.push_back(val); }).opt();
	}

	void parser::handle_command(command arg) {
		if (cmd_ != command::contents) {
			str_visitor visitor{tr_};
			error(tr_.format(lng::ARGUMENT_MSG, visitor.visit(info(cmd_).args),
			                 tr_.format(lng::EXCLUSIVE, visitor.visit(info(arg).args))));
		}

		cmd_ = arg;
	}

	void parser::parse() {
		parser_.parse();

		auto const expected = cmd_ == command::contents ? 2u : 1u;
		if (names_.size() == expected) return;

		if (cmd_ == command::contents && names_.size() < expected) {
			error(to_string(tr_(catlng::ERROR_NEEDS_TYPE_OR_OPTION)));
		}

		str_visitor visitor{tr_};
		error(fmt::format(fmt::runtime(tr_(modcnt::ERROR_OPTS_NEEDS_EXACTLY, 1)), visitor.visit(info(cmd_).args), 1));
	}

	cov::repository parser::open_here() const { return cov::app::open_here(*this, tr_); }

	int parser::run(cov::repository const& repo) const {
		std::error_code ec{};
		auto const type = cmd_ == command::contents ? std::string_view{names_.front()} : std::string_view{};
		auto const object = find_raw_object(repo, names_.back(), type, ec);

		// This is an answer and not an error
		if (cmd_ == command::exists && ec == git::errc::notfound) return 1;
		if (ec) error(ec, tr_);

		switch (cmd_) {
			case command::exists:
				return 0;
			case command::type:
				fmt::print("{}\n", object->type);
				return 0;
			case command::size:
				fmt::print("{}\n", object->contents.size());
				return 0;
			case command::contents:
				if (object->type != type) {
					error(fmt::format(fmt::runtime(tr_(catlng::ERROR_WRONG_TYPE)), names_.back(), object->type, type));
				}
				break;
		}

		if (!write_raw_object(*object, stdout)) {
			error(std::make_error_code(std::errc::io_error), tr_);  // GCOV_EXCL_LINE
		}
		return 0;
	}
}  // namespace cov::app::cat_file

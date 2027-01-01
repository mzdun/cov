// Copyright (c) 2027 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <cov/app/args.hh>
#include <cov/app/cov_cat_file_tr.hh>
#include <cov/app/cov_module_tr.hh>
#include <cov/app/errors_tr.hh>
#include <string>
#include <vector>

namespace cov {
	struct repository;
}

namespace cov::app::cat_file {
	enum class command {
		contents,
		type,
		size,
		exists,
	};

	struct parser : base_parser<errlng, modlng, catlng> {
		using base = base_parser<errlng, modlng, catlng>;
		parser(::args::args_view const& arguments, str::translator_open_info const& langs);

		void parse();
		cov::repository open_here() const;
		int run(cov::repository const&) const;

	private:
		template <command Arg>
		auto set_command() {
			return [this]() { handle_command(Arg); };
		}
		void handle_command(command arg);

		std::vector<std::string> names_{};
		command cmd_{command::contents};
	};
}  // namespace cov::app::cat_file

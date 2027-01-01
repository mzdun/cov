// Copyright (c) 2027 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <cov/app/cat_file.hh>
#include <cov/app/rt_path.hh>

namespace cov::app::builtin::cat_file {
	int handle(std::string_view tool, args::arglist args) {
		app::cat_file::parser p{{tool, args}, {platform::locale_dir(), ::lngs::system_locales()}};
		p.parse();
		return p.run(p.open_here());
	}
}  // namespace cov::app::builtin::cat_file

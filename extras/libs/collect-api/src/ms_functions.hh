// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <filesystem>
#include <functional>
#include <memory>
#include <symbols.hh>
#include <toolkit.hh>
#include <vector>

namespace cov::app::collect::ms_coverage {
	using open_symbols_fn = std::function<std::unique_ptr<symbols>(std::filesystem::path const&)>;

	// Reads the functions from the `xml` format of Microsoft.CodeCoverage.Console. Unlike Cobertura, it
	// has their addresses, so the ones with a public symbol in one of the programs get the mangled name
	// and the parameters. The others have the same name, as they would have in Cobertura.
	//
	// Does not report anything, if the file is missing or broken.
	bool load_functions(std::filesystem::path const& filename,
	                    std::vector<std::filesystem::path> const& programs,
	                    coverage& cvg,
	                    open_symbols_fn const& open = open_symbols);
}  // namespace cov::app::collect::ms_coverage

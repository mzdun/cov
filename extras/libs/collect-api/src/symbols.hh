// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <filesystem>
#include <memory>
#include <optional>
#include <string>

namespace cov::app::collect {
	struct symbol {
		std::string name{};         // as seen by the linker
		std::string undecorated{};  // with the parameters, still in the MSVC spelling
	};

	struct symbols {
		virtual ~symbols();
		// Finds the symbol starting exactly at the address, relative to the start of the program.
		virtual std::optional<symbol> find(unsigned address) const = 0;
	};

	// Reads public symbols of a program from its PDB. There are none for anything with internal
	// linkage, such as lambdas and contents of anonymous namespaces. Returns nullptr, if the program
	// cannot be loaded and on anything other than Windows.
	std::unique_ptr<symbols> open_symbols(std::filesystem::path const& program);
}  // namespace cov::app::collect

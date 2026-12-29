// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include "ms_functions.hh"

#include <algorithm>
#include <cov/app/path.hh>
#include <cov/io/file.hh>
#include <cstddef>
#include <cstdio>
#include <map>
#include <memory>
#include <native/expat.hh>
#include <occ_xml.hh>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using namespace std::literals;

namespace cov::app::collect::ms_coverage {
	namespace {
		struct extent {
			unsigned first_line{};
			unsigned last_line{};
			bool visited{};
		};

		struct function {
			std::optional<unsigned> address{};
			std::string name{};
			// a function may have lines from more than one file
			std::map<std::string, extent> extents{};
		};

		struct program_module {
			std::string filename{};
			std::vector<function> functions{};
			std::map<std::string, std::string> sources{};
		};

		class parser : public xml::ExpatBase<parser> {
		public:
			std::vector<program_module> modules{};

			bool load(std::filesystem::path const& filename) {
				auto file = io::fopen(filename, "rb");
				if (!file || !create()) return false;
				enableElementHandler();

				char buffer[8192];
				while (auto const byte_count = file.load(buffer, sizeof(buffer))) {
					if (!parse(buffer, static_cast<int>(byte_count), false)) return false;
				}
				return parse(buffer, 0, true);
			}

			void onStartElement(char const* name, char const** attrs) {
				auto const tag = std::string_view{name};
				if (tag == "module"sv) {
					modules.push_back({.filename = std::string{find(attrs, "name"sv)}});
				} else if (modules.empty()) {
					return;
				} else if (tag == "function"sv) {
					modules.back().functions.push_back(
					    {.address = parse_uint(find(attrs, "id"sv)), .name = function_name(attrs)});
				} else if (tag == "range"sv) {
					on_range(attrs);
				} else if (tag == "source_file"sv) {
					modules.back().sources[std::string{find(attrs, "id"sv)}] = find(attrs, "path"sv);
				}
			}

			void onEndElement(char const*) {}

		private:
			static std::string_view find(char const** attrs, std::string_view name) {
				for (auto attr = attrs; *attr; attr += 2) {
					if (attr[0] == name) return attr[1];
				}
				return {};
			}

			static std::string function_name(char const** attrs) {
				std::string scope{find(attrs, "namespace"sv)};
				auto const type_name = find(attrs, "type_name"sv);
				// the separator used by Cobertura
				if (!type_name.empty()) scope.append("."sv).append(type_name);
				auto const name = find(attrs, "name"sv);
				if (name.empty()) return {};
				return msvc_function_name(scope, name);
			}

			void on_range(char const** attrs) {
				auto& functions = modules.back().functions;
				auto const first = parse_uint(find(attrs, "start_line"sv));
				auto const last = parse_uint(find(attrs, "end_line"sv));
				if (functions.empty() || !first || !last || !*first) return;

				auto& extent = functions.back().extents[std::string{find(attrs, "source_id"sv)}];
				if (!extent.first_line || *first < extent.first_line) extent.first_line = *first;
				extent.last_line = std::max(extent.last_line, *last);
				// the other two are "yes" and "partial"
				if (find(attrs, "covered"sv) != "no"sv) extent.visited = true;
			}
		};

		// The module is known only by its filename, which does not have to be unique, and the program
		// could be built again since the tests. In both cases, there may be another function at the
		// same address, so the symbol is used only if it has the right name.
		std::optional<symbol> find_symbol(std::vector<std::unique_ptr<symbols>> const& candidates, function const& fn) {
			if (!fn.address) return std::nullopt;
			for (auto const& candidate : candidates) {
				auto result = candidate->find(*fn.address);
				if (!result) continue;
				result->undecorated = msvc_signature(result->undecorated, fn.name);
				if (!result->undecorated.empty()) return result;
			}
			return std::nullopt;
		}

		void report(program_module const& mod, std::vector<std::unique_ptr<symbols>> const& candidates, coverage& cvg) {
			std::map<std::string, std::unique_ptr<coverage_file>> files{};
			for (auto const& [id, path] : mod.sources)
				files[id] = cvg.get_file_mt(get_u8path(make_u8path(path)));

			for (auto const& fn : mod.functions) {
				if (fn.name.empty()) continue;

				std::optional<symbol> public_symbol{};
				auto looked_up = false;
				for (auto const& [id, extent] : fn.extents) {
					auto const it = files.find(id);
					if (it == files.end() || !it->second) continue;

					if (!looked_up) {
						looked_up = true;
						public_symbol = find_symbol(candidates, fn);
					}
					// there is no count of calls, only the information if the lines were visited
					it->second->on_function({.line = extent.first_line}, {.line = extent.last_line},
					                        extent.visited ? 1u : 0u, public_symbol ? public_symbol->name : fn.name,
					                        public_symbol ? public_symbol->undecorated : std::string{});
				}
			}

			for (auto& [_, file] : files) {
				if (file) cvg.handover_mt(std::move(file));
			}
		}
	}  // namespace

	bool load_functions(std::filesystem::path const& filename,
	                    std::vector<std::filesystem::path> const& programs,
	                    coverage& cvg,
	                    open_symbols_fn const& open) {
		parser xml{};
		if (!xml.load(filename)) return false;

		for (auto const& mod : xml.modules) {
			std::vector<std::unique_ptr<symbols>> candidates{};
			for (auto const& program : programs) {
				if (program.filename() != make_u8path(mod.filename)) continue;
				if (auto symbols = open(program)) candidates.push_back(std::move(symbols));
			}
			report(mod, candidates, cvg);
		}
		return true;
	}
}  // namespace cov::app::collect::ms_coverage

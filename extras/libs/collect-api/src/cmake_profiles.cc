// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <cmake_profiles.hh>
#include <cov/app/path.hh>
#include <cov/io/file.hh>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <functional>
#include <json/json.hpp>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

using namespace std::literals;

namespace cov::app::cmake {
	namespace {
		struct configure_preset {
			std::string name{};
			std::vector<std::string> inherits{};
			std::optional<std::string> generator{};
			std::optional<std::string> binary_dir{};
			// own "environment" block only; nullopt value: variable explicitly unset by the preset (JSON null)
			std::map<std::string, std::optional<std::string>, std::less<>> environment{};
			std::filesystem::path file_dir{};  // for ${fileDir} expansion

			// filled in by resolve()
			std::vector<configure_preset const*> parents{};
			configure_preset const* binary_dir_origin{nullptr};  // preset, which declared binary_dir
			bool resolved{false};
		};

		using preset_map = std::map<std::string, configure_preset, std::less<>>;

		struct preset_file {
			unsigned version{};
			std::vector<std::filesystem::path> includes{};
			preset_map configure_presets{};
		};

		std::string as_str(std::u8string_view view) {
			return {reinterpret_cast<char const*>(view.data()), view.size()};
		}

		std::optional<std::string> opt_str(std::u8string const* u8s) {
			if (!u8s) return std::nullopt;
			return as_str(*u8s);
		}

		std::optional<preset_file> load_one_file(std::filesystem::path const& filename) {
			auto file = io::fopen(filename, "rb");
			if (!file) return std::nullopt;
			auto const bytes = file.read();

			auto const root = json::read_json({reinterpret_cast<char8_t const*>(bytes.data()), bytes.size()});
			auto const obj = json::cast<json::map>(root);
			if (!obj) return std::nullopt;

			auto const version = json::cast<long long>(obj, u8"version");
			auto const includes = json::cast<json::array>(obj, u8"include");
			auto const configure_presets = json::cast<json::array>(obj, u8"configurePresets");

			if (!version || *version < 1) return std::nullopt;

			auto const base = filename.parent_path();
			preset_file result{.version = static_cast<unsigned>(*version)};

			if (includes) {
				result.includes.reserve(includes->size());

				for (auto const& node : *includes) {
					auto const str = json::cast<json::string>(node);
					if (!str) return std::nullopt;

					auto const ref = std::filesystem::path{*str};
					result.includes.push_back(ref.is_absolute() ? ref : base / ref);
				}
			}

			if (configure_presets) {
				for (auto const& node : *configure_presets) {
					auto const map = json::cast<json::map>(node);
					if (!map) return std::nullopt;

					auto const name = json::cast<json::string>(map, u8"name");
					if (!name) return std::nullopt;

					configure_preset dst{
					    .name = as_str(*name),
					    .generator = opt_str(json::cast<json::string>(map, u8"generator")),
					    .binary_dir = opt_str(json::cast<json::string>(map, u8"binaryDir")),
					    .file_dir = base,
					};

					if (auto const inherits = json::cast<json::string>(map, u8"inherits"); inherits) {
						dst.inherits.push_back(as_str(*inherits));
					} else if (auto const inherits_list = json::cast<json::array>(map, u8"inherits"); inherits_list) {
						dst.inherits.reserve(inherits_list->size());
						for (auto const& parent : *inherits_list) {
							auto const parent_name = json::cast<json::string>(parent);
							if (!parent_name) return std::nullopt;
							dst.inherits.push_back(as_str(*parent_name));
						}
					}

					if (auto const environment = json::cast<json::map>(map, u8"environment"); environment) {
						for (auto const& [key, value] : environment->items()) {
							if (std::holds_alternative<std::nullptr_t>(value)) {
								dst.environment[as_str(key)] = std::nullopt;
								continue;
							}
							auto const str = json::cast<json::string>(value);
							if (!str) return std::nullopt;
							dst.environment[as_str(key)] = as_str(*str);
						}
					}

					// preset names must be unique across all files
					auto hint = result.configure_presets.lower_bound(dst.name);
					if (hint != result.configure_presets.end() && hint->first == dst.name) {
						return std::nullopt;
					}
					result.configure_presets.insert(hint, {dst.name, dst});
				}
			}

			return result;
		}

		std::optional<preset_file> load_deep(std::deque<std::filesystem::path> remaining) {
			preset_file result{};

			std::set<std::filesystem::path> seen{};
			while (!remaining.empty()) {
				std::error_code ec{};
				auto const current = std::filesystem::canonical(remaining.front(), ec);
				remaining.pop_front();
				if (ec) return std::nullopt;

				// diamond includes are fine, just do not read the same file twice
				if (!seen.insert(current).second) continue;

				auto part = load_one_file(current);
				if (!part) return std::nullopt;

				if (!result.version) result.version = part->version;

				for (auto& [name, preset] : part->configure_presets) {
					if (!result.configure_presets.emplace(name, std::move(preset)).second) return std::nullopt;
				}

				for (auto const& include : part->includes) {
					remaining.push_back(include);
				}
			}

			return result;
		}

		// Applies inheritance of single-valued fields: own values win, then parents in the order they are listed.
		// Environment blocks are not merged here, $env{} and $penv{} need to see them separately.
		bool resolve(preset_map& presets, configure_preset& preset, std::set<std::string, std::less<>>& visiting) {
			if (preset.resolved) return true;
			if (!visiting.insert(preset.name).second) return false;  // inheritance cycle

			if (preset.binary_dir) preset.binary_dir_origin = &preset;

			preset.parents.reserve(preset.inherits.size());
			for (auto const& parent_name : preset.inherits) {
				auto it = presets.find(parent_name);
				if (it == presets.end()) return false;
				auto& parent = it->second;
				if (!resolve(presets, parent, visiting)) return false;
				preset.parents.push_back(&parent);

				if (!preset.generator) preset.generator = parent.generator;
				if (!preset.binary_dir) {
					preset.binary_dir = parent.binary_dir;
					preset.binary_dir_origin = parent.binary_dir_origin;
				}
			}

			visiting.erase(preset.name);
			preset.resolved = true;
			return true;
		}

		struct env_entry {
			configure_preset const* owner;  // preset, in context of which the value is expanded
			std::optional<std::string> const* value;
		};

		std::optional<env_entry> find_in_ancestors(configure_preset const& preset, std::string_view name);

		// own environment block, then combined blocks of the ancestors
		std::optional<env_entry> find_env(configure_preset const& preset, std::string_view name) {
			if (auto it = preset.environment.find(name); it != preset.environment.end()) {
				return env_entry{&preset, &it->second};
			}
			return find_in_ancestors(preset, name);
		}

		// combined environment blocks of the ancestors; earlier parents win
		std::optional<env_entry> find_in_ancestors(configure_preset const& preset, std::string_view name) {
			for (auto const* parent : preset.parents) {
				if (auto entry = find_env(*parent, name); entry) {
					return entry;
				}
			}
			return std::nullopt;
		}

		std::optional<std::string> process_env(std::string const& name) {
			if (auto const value = std::getenv(name.c_str()); value) {
				return value;
			}
			return std::nullopt;
		}

		std::string_view host_system_name() {
#if defined(_WIN32)
			return "Windows"sv;
#elif defined(__APPLE__)
			return "Darwin"sv;
#else
			return "Linux"sv;
#endif
		}

		std::string_view path_list_sep() {
#if defined(_WIN32)
			return ";"sv;
#else
			return ":"sv;
#endif
		}

		struct expander {
			configure_preset const& selected;  // for ${presetName} and ${generator}
			std::filesystem::path const& source_dir;
			std::set<std::pair<configure_preset const*, std::string>> visiting_env{};
			bool failed{false};

			// $env{}: own environment block, then $penv{}
			// $penv{}: combined environment blocks of the ancestors, then the process environment
			std::optional<std::string> env(configure_preset const& context, std::string const& name, bool parent) {
				auto const entry = parent ? find_in_ancestors(context, name) : find_env(context, name);
				if (!entry) return process_env(name);
				if (!*entry->value) return std::nullopt;  // unset by the preset

				// a value may reference other variables, but not in a cycle; inherited values are expanded in the
				// context of the preset, which declared them
				auto key = std::pair{entry->owner, name};
				if (!visiting_env.insert(key).second) {
					failed = true;
					return std::nullopt;
				}
				auto result = expand(*entry->owner, **entry->value);
				visiting_env.erase(key);
				return result;
			}

			std::optional<std::string> macro(configure_preset const& context, std::string_view name) {
				if (name == "sourceDir"sv) return get_u8path(source_dir);
				if (name == "sourceParentDir"sv) return get_u8path(source_dir.parent_path());
				if (name == "sourceDirName"sv) return get_u8path(source_dir.filename());
				if (name == "presetName"sv) return selected.name;
				if (name == "configurePresetName"sv) return selected.name;
				if (name == "generator"sv) return selected.generator.value_or(std::string{});
				if (name == "hostSystemName"sv) return std::string{host_system_name()};
				if (name == "fileDir"sv) return get_u8path(context.file_dir);
				if (name == "dollar"sv) return "$"s;
				if (name == "pathListSep"sv) return std::string{path_list_sep()};
				return std::nullopt;
			}

			std::optional<std::string> expand(configure_preset const& context, std::string_view text) {
				std::string result{};
				result.reserve(text.size());

				while (!text.empty()) {
					auto const dollar = text.find('$');
					result.append(text.substr(0, dollar));
					if (dollar == std::string_view::npos) break;
					text = text.substr(dollar + 1);

					auto const open = text.find('{');
					auto const close = text.find('}');
					auto const ns = text.substr(0, open);
					if (open == std::string_view::npos || close == std::string_view::npos || close < open ||
					    (ns != ""sv && ns != "env"sv && ns != "penv"sv)) {
						// not a macro we know; $vendor{...} is left for vendors, CMake refuses it here
						return std::nullopt;
					}

					auto const name = std::string{text.substr(open + 1, close - open - 1)};
					text = text.substr(close + 1);

					if (ns.empty()) {
						auto value = macro(context, name);
						if (!value) return std::nullopt;
						result.append(*value);
					} else {
						// undefined environment variables expand to empty string
						auto value = env(context, name, ns == "penv"sv);
						if (failed) return std::nullopt;
						if (value) result.append(*value);
					}
				}

				return result;
			}
		};
	}  // namespace

	std::optional<std::string> get_binary_dir(std::filesystem::path const& source_dir, std::string_view config_preset) {
		// CMakeUserPresets.json implicitly includes CMakePresets.json; any preset name repeated between the two is
		// an error, same as in CMake
		auto const user_presets = source_dir / "CMakeUserPresets.json"sv;
		auto const project_presets = source_dir / "CMakePresets.json"sv;
		auto file = std::filesystem::is_regular_file(user_presets) ? load_deep({user_presets, project_presets})
		                                                           : load_deep({project_presets});
		if (!file) return std::nullopt;

		auto it = file->configure_presets.find(config_preset);
		if (it == file->configure_presets.end()) return std::nullopt;

		auto& preset = it->second;
		std::set<std::string, std::less<>> visiting{};
		if (!resolve(file->configure_presets, preset, visiting)) return std::nullopt;

		if (!preset.binary_dir) return std::nullopt;

		auto expanded = expander{preset, source_dir}.expand(*preset.binary_dir_origin, *preset.binary_dir);
		if (!expanded) return std::nullopt;

		// since version 3, relative binaryDir is resolved against source directory
		auto binary_dir = make_u8path(*expanded);
		if (binary_dir.is_relative()) binary_dir = source_dir / binary_dir;
		return get_u8path(binary_dir.lexically_normal());
	}
}  // namespace cov::app::cmake

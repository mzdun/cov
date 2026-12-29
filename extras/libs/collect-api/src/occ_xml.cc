// Copyright (c) 2023 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include "occ_xml.hh"
#include <fmt/format.h>
#include <algorithm>
#include <charconv>
#include <cov/app/path.hh>
#include <cov/io/file.hh>
#include <cstddef>
#include <cstdio>
#include <iterator>
#include <memory>
#include <optional>
#include <stack>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

// define DEBUG_IGNORE

#define SIMPLE_PARENT(PARENT, ...)                                      \
	struct PARENT##_handler : handler_impl<__VA_ARGS__> {               \
		using handler_impl<__VA_ARGS__>::handler_impl;                  \
		static std::string_view name() noexcept { return #PARENT##sv; } \
	};

using namespace std::literals;

namespace cov::app::collect {
	std::optional<unsigned> parse_uint(std::string_view text) {
		unsigned value{};
		auto first = text.data();
		auto last = first + text.size();
		auto [end, err] = std::from_chars(first, last, value);
		if (end != last || err != std::errc{}) return std::nullopt;
		return value;
	}

	namespace {
		bool is_word(char c) noexcept {
			return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
		}

		bool is_number(std::string_view text) noexcept {
			return !text.empty() && std::all_of(text.begin(), text.end(), [](char c) { return c >= '0' && c <= '9'; });
		}

		// numbered scope inside a function: __l2
		bool is_local_scope(std::string_view word) noexcept {
			return word.starts_with("__l"sv) && is_number(word.substr(3));
		}

		void drop_scope(std::string& result, std::string_view& text) {
			if (text.starts_with("::"sv)) {
				text.remove_prefix(2);
			} else if (result.ends_with("::"sv)) {
				result.resize(result.size() - 2);
			}
		}

		// used only in front of a name of a type
		bool is_type_kind(std::string_view word) noexcept {
			static constexpr std::string_view kinds[] = {"class"sv, "enum"sv, "struct"sv, "union"sv};
			return std::find(std::begin(kinds), std::end(kinds), word) != std::end(kinds);
		}

		bool is_msvc_keyword(std::string_view word) noexcept {
			static constexpr std::string_view keywords[] = {
			    "__cdecl"sv, "__fastcall"sv, "__ptr64"sv, "__stdcall"sv, "__thiscall"sv, "__vectorcall"sv,
			};
			return std::find(std::begin(keywords), std::end(keywords), word) != std::end(keywords);
		}

		// position after the name in the signature; they may differ in spaces
		std::optional<size_t> skip_name(std::string_view signature, std::string_view name) noexcept {
			size_t pos = 0;
			for (auto const c : name) {
				if (c == ' ') continue;
				while (pos < signature.size() && signature[pos] == ' ')
					++pos;
				if (pos == signature.size() || signature[pos] != c) return std::nullopt;
				++pos;
			}
			return pos;
		}

		std::string without_msvc_spelling(std::string_view text) {
			static constexpr std::string_view anonymous[] = {"`anonymous namespace'"sv, "`anonymous-namespace'"sv};

			std::string result{};
			result.reserve(text.size());

			while (!text.empty()) {
				if (is_word(text.front())) {
					auto const length = static_cast<size_t>(
					    std::distance(text.begin(), std::find_if_not(text.begin(), text.end(), is_word)));
					auto const word = text.substr(0, length);
					text.remove_prefix(length);

					if (is_type_kind(word) && text.starts_with(' ')) {
						text.remove_prefix(1);
					} else if (word == "__int64"sv) {
						result.append("long long"sv);
					} else if (is_local_scope(word)) {
						drop_scope(result, text);
					} else if (!is_msvc_keyword(word)) {
						result.append(word);
					}
					continue;
				}

				auto const unnamed = std::find_if(std::begin(anonymous), std::end(anonymous),
				                                  [text](auto name) { return text.starts_with(name); });
				if (unnamed != std::end(anonymous)) {
					result.append("(anonymous namespace)"sv);
					text.remove_prefix(unnamed->size());
					continue;
				}

				if (text.front() == '`') {
					// another spelling of a numbered scope: `2'
					auto const end = text.find('\'');
					if (end != std::string_view::npos && is_number(text.substr(1, end - 1))) {
						text.remove_prefix(end + 1);
						drop_scope(result, text);
						continue;
					}
				}

				// a function with a local scope is quoted: `ns::function'::`2'::type
				if (text.front() != '`' && text.front() != '\'') result.push_back(text.front());
				text.remove_prefix(1);
			}

			return result;
		}

		struct line_info {
			unsigned number;
			unsigned hits;
		};

		std::optional<line_info> parse_line(char const** attrs) {
			std::optional<unsigned> number, hits;

			for (auto attr = attrs; *attr; attr += 2) {
				auto const name = std::string_view{attr[0]};
				if (name == "number"sv) {
					number = parse_uint(attr[1]);
				} else if (name == "hits"sv) {
					hits = parse_uint(attr[1]);
				}
				if (number && hits) return line_info{.number = *number, .hits = *hits};
			}

			return std::nullopt;
		}
	}  // namespace

	std::string msvc_function_name(std::string_view class_name, std::string_view method_name) {
		std::string full_name{};
		full_name.reserve(class_name.size() + method_name.size() + 4);

		// the class is separated from its namespace with a dot; both can be empty
		auto const dot = class_name.find('.');
		if (dot < class_name.find('<')) {
			full_name.append(class_name.substr(0, dot));
			class_name.remove_prefix(dot + 1);
			if (!full_name.empty() && !class_name.empty()) full_name.append("::"sv);
		}
		full_name.append(class_name);
		if (!full_name.empty()) full_name.append("::"sv);
		full_name.append(method_name);

		return without_msvc_spelling(full_name);
	}

	std::string msvc_signature(std::string_view undecorated, std::string_view function_name) {
		auto const text = without_msvc_spelling(undecorated);
		auto const parameters = skip_name(text, function_name);
		if (function_name.empty() || !parameters || *parameters == text.size() || text[*parameters] != '(') return {};

		// some of the spaces were around the keywords
		std::string result{function_name};
		auto rest = std::string_view{text}.substr(*parameters);
		while (!rest.empty()) {
			if (rest.starts_with("(void)"sv)) {
				result.append("()"sv);
				rest.remove_prefix(6);
				continue;
			}
			auto const c = rest.front();
			rest.remove_prefix(1);
			if (c == ' ') {
				auto const next = rest.empty() ? ' ' : rest.front();
				if (next == ' ' || next == ')' || next == ',') continue;
			} else if (is_word(c) && result.back() == ')') {
				result.push_back(' ');
			}
			result.push_back(c);
		}
		return result;
	}

	struct line_handler : handler_interface {
		using handler_interface::handler_interface;
		static std::string_view name() noexcept { return "line"sv; }
		void onElement(char const** attrs) override {
			if (!ctx->sink) return;
			if (auto const line = parse_line(attrs)) ctx->sink->on_visited(line->number, line->hits);
		}
	};

	// The lines of a method are repeated in the lines of its class, so here they only give the position.
	struct method_line_handler : handler_interface {
		using handler_interface::handler_interface;
		static std::string_view name() noexcept { return "line"sv; }
		void onElement(char const** attrs) override {
			auto const line = parse_line(attrs);
			if (!line || !line->number) return;

			auto& method = ctx->method;
			if (!method.first_line || line->number < method.first_line) method.first_line = line->number;
			method.last_line = std::max(method.last_line, line->number);
			if (line->hits) method.visited = true;
		}
	};

	struct method_lines_handler : handler_impl<method_line_handler> {
		using handler_impl<method_line_handler>::handler_impl;
		static std::string_view name() noexcept { return "lines"sv; }
	};

	struct method_handler : handler_impl<method_lines_handler> {
		using handler_impl<method_lines_handler>::handler_impl;
		static std::string_view name() noexcept { return "method"sv; }
		void onElement(char const** attrs) override {
			std::string_view method_name{}, signature{};
			for (auto attr = attrs; *attr; attr += 2) {
				auto const name = std::string_view{attr[0]};
				if (name == "name"sv) {
					method_name = attr[1];
				} else if (name == "signature"sv) {
					signature = attr[1];
				}
			}

			ctx->method = {};
			// the signature is the rest of the name, starting with the first parenthesis
			auto const full_name = fmt::format("{}{}", method_name, signature);
			if (!full_name.empty()) ctx->method.name = msvc_function_name(ctx->class_name, full_name);
		}

		void onStop() override {
			auto const& method = ctx->method;
			if (method.name.empty() || !method.first_line) return;
			// there is no count of calls, only the information if the lines were visited
			ctx->sink->on_function({.line = method.first_line}, {.line = method.last_line}, method.visited ? 1u : 0u,
			                       method.name, {});
		}
	};

	SIMPLE_PARENT(lines, line_handler);
	SIMPLE_PARENT(methods, method_handler);

	struct class_handler : handler_interface {
		using handler_interface::handler_interface;
		static std::string_view name() noexcept { return "class"sv; }
		void onElement(char const** attrs) override {
			ctx->class_name.clear();
			for (auto attr = attrs; *attr; attr += 2) {
				auto const name = std::string_view{attr[0]};
				if (name == "filename"sv) {
					auto path = get_u8path(make_u8path(ctx->source) / make_u8path(attr[1]));
					ctx->sink = ctx->cvg.get_file_mt(path);
				} else if (name == "name"sv) {
					ctx->class_name = attr[1];
				}
			}
		}

		void onStop() override {
			if (ctx->sink) ctx->cvg.handover_mt(std::move(ctx->sink));
			ctx->sink.reset();
		}

		std::unique_ptr<handler_interface> onChild(std::string_view name) override {
			if (!ctx->sink) return {};
			if (!ctx->with_functions) return find_helper<lines_handler>::find(name, ctx);
			return find_helper<lines_handler, methods_handler>::find(name, ctx);
		}
	};

	struct source_handler : handler_interface {
		using handler_interface::handler_interface;
		static std::string_view name() noexcept { return "source"sv; }
		void onElement(char const**) override { ctx->source.clear(); }

		void onCharacter(std::string_view chunk) override { ctx->source.append(chunk); }

		void onStop() override {
			if (ctx->source.empty() || ctx->source.back() != '/') ctx->source.push_back('/');
		}
	};

	SIMPLE_PARENT(classes, class_handler);
	SIMPLE_PARENT(package, classes_handler);
	SIMPLE_PARENT(packages, package_handler);
	SIMPLE_PARENT(sources, source_handler)
	SIMPLE_PARENT(coverage, packages_handler, sources_handler);
	SIMPLE_PARENT(document, coverage_handler);

	class parser : public xml::ExpatBase<parser> {
		std::stack<std::unique_ptr<handler_interface>> handlers_{};
		int ignore_depth_{0};

	public:
		parser(msvc_context* ctx) { handlers_.push(std::make_unique<document_handler>(ctx)); }

		static bool load(std::filesystem::path const& filename, config const& cfg, coverage& cvg, bool with_functions) {
			auto file = io::fopen(filename);
			if (!file) return false;

			msvc_context ctx{.cfg = cfg, .cvg = cvg, .with_functions = with_functions};
			parser ldr{&ctx};

			if (!ldr.create()) return false;
			ldr.enableElementHandler();
			ldr.enableCdataSectionHandler();
			ldr.enableCharacterDataHandler();

			char buffer[8196];
			while (auto const byte_count = file.load(buffer, sizeof(buffer))) {
				ldr.parse(buffer, static_cast<int>(byte_count), false);
			}
			ldr.parse(buffer, 0, true);

			return true;
		}

		void onStartElement(char const* name, char const** attrs) {
			if (!ignore_depth_) {
				auto const tag = std::string_view{name};
				auto current = handlers_.top().get();
				auto next = current->onChild(tag);
				if (next) {
					next->onElement(attrs);
					handlers_.push(std::move(next));
					return;
				}
			}
#if defined(DEBUG_IGNORE)
			if (!ignore_depth_) {
				fmt::print(stderr, "[{}] >>> {}", ignore_depth_, name);
				for (auto attr = attrs; *attr; attr += 2) {
					fmt::print(stderr, " {}=\"{}\"", attr[0], attr[1]);
				}
				fmt::print(stderr, "\n");
			}
#endif

			++ignore_depth_;
		}

		void onEndElement([[maybe_unused]] char const* name) {
			if (ignore_depth_) {
				--ignore_depth_;
#if defined(DEBUG_IGNORE)
				if (!ignore_depth_) fmt::print(stderr, "[{}] <<< {}\n", ignore_depth_, name);
#endif
				return;
			}

			auto current = std::move(handlers_.top());
			handlers_.pop();
			current->onStop();
		}

		void onCharacterData(char const* data, int length) {
			if (ignore_depth_) return;
			auto current = handlers_.top().get();
			current->onCharacter(std::string_view{data, static_cast<size_t>(length)});
		}
	};

	handler_interface::~handler_interface() = default;
	void handler_interface::onElement(char const**) {}
	std::unique_ptr<handler_interface> handler_interface::onChild(std::string_view) { return {}; }
	void handler_interface::onCharacter(std::string_view) {}
	void handler_interface::onStop() {}

	bool occ_load(std::filesystem::path const& filename, config const& cfg, coverage& cvg, bool with_functions) {
		return parser::load(filename, cfg, cvg, with_functions);
	}

}  // namespace cov::app::collect

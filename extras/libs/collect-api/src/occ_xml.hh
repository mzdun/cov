// Copyright (c) 2023 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <filesystem>
#include <memory>
#include <native/expat.hh>
#include <optional>
#include <string>
#include <string_view>
#include <toolkit.hh>
#include <utility>

namespace cov::app::collect {
	struct msvc_method {
		std::string name{};
		unsigned first_line{};
		unsigned last_line{};
		bool visited{};
	};

	struct msvc_context {
		config const& cfg;
		coverage& cvg;
		bool with_functions{true};
		std::string source{};
		std::unique_ptr<coverage_file> sink{};
		std::string class_name{};
		msvc_method method{};
	};

	struct handler_interface {
		msvc_context* ctx{};
		handler_interface(msvc_context* ctx) : ctx{ctx} {}
		virtual ~handler_interface();
		virtual void onElement(char const** attrs);
		virtual std::unique_ptr<handler_interface> onChild(std::string_view);
		virtual void onCharacter(std::string_view);
		virtual void onStop();
	};

	template <typename... Children>
	struct find_helper;

	template <>
	struct find_helper<> {
		static std::unique_ptr<handler_interface> find(std::string_view, msvc_context*) { return {}; }
	};

	template <typename First, typename... Children>
	struct find_helper<First, Children...> {
		static std::unique_ptr<handler_interface> find(std::string_view name, msvc_context* ctx) {
			if (name == First::name()) return std::make_unique<First>(ctx);
			return find_helper<Children...>::find(name, ctx);
		}
	};

	template <typename... Children>
	struct handler_impl : handler_interface {
		using handler_interface::handler_interface;
		std::unique_ptr<handler_interface> onChild(std::string_view name) override {
			return find_helper<Children...>::find(name, this->ctx);
		}
	};

	std::optional<unsigned> parse_uint(std::string_view text);

	// Joins names of a class and its method, as written by Microsoft.CodeCoverage.Console, and replaces
	// the spelling used only by MSVC with the one known from other compilers.
	std::string msvc_function_name(std::string_view class_name, std::string_view method_name);

	// Replaces the spelling used only by MSVC in an undecorated symbol. Returns an empty string, if this
	// is not a symbol of a function called `function_name`, as returned by msvc_function_name.
	std::string msvc_signature(std::string_view undecorated, std::string_view function_name);

	// The functions can be left out, if they are already known from a better source.
	bool occ_load(std::filesystem::path const& filename, config const& cfg, coverage& cvg, bool with_functions = true);
}  // namespace cov::app::collect

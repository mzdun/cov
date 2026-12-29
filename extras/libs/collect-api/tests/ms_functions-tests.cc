// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <fmt/format.h>
#include <gtest/gtest.h>
#include <filesystem>
#include <map>
#include <memory>
#include <ms_functions.hh>
#include <optional>
#include <string>
#include <string_view>
#include <symbols.hh>
#include <utility>
#include <vector>
#include "temp_dir.hh"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#endif

namespace cov::app::collect::testing {
	using namespace ::std::literals;

	// the only function here with a public symbol
	int function_with_symbol(int value, std::string const& text);
	int function_with_symbol(int value, std::string const& text) { return value + static_cast<int>(text.size()); }

	namespace {
		using symbol_map = std::map<unsigned, symbol>;

		struct fake_symbols : symbols {
			symbol_map items;
			explicit fake_symbols(symbol_map items) : items{std::move(items)} {}
			std::optional<symbol> find(unsigned address) const override {
				auto const it = items.find(address);
				if (it == items.end()) return std::nullopt;
				return it->second;
			}
		};

		// ignores files with "ignored" in the name
		struct recorder : coverage {
			struct file : coverage_file {
				std::string name;
				std::vector<std::string>& functions;
				file(std::string name, std::vector<std::string>& functions)
				    : name{std::move(name)}, functions{functions} {}

				void on_visited(unsigned, unsigned) override { FAIL() << "only functions are expected"; }
				void on_function(text_pos const& start,
				                 text_pos const& stop,
				                 unsigned count,
				                 std::string const& mangled,
				                 std::string const& demangled) override {
					functions.push_back(
					    fmt::format("{}:{}-{} x{} [{}] [{}]", name, start.line, stop.line, count, mangled, demangled));
				}
			};

			std::vector<std::string> functions{};
			unsigned returned{};

			std::unique_ptr<coverage_file> get_file_mt(std::string_view path) override {
				if (path.find("ignored"sv) != std::string_view::npos) return {};
				return std::make_unique<file>(std::filesystem::path{path}.filename().string(), functions);
			}
			void handover_mt(std::unique_ptr<coverage_file>&&) override { ++returned; }
		};

		constexpr auto results = R"xml(<?xml version="1.0" encoding="utf-8" standalone="yes"?>
<results>
  <function id="1" name="outside" />
  <modules>
    <module id="800BD26F" name="app.exe" path="app.exe">
      <functions>
        <function id="4096" name="get" namespace="ns" type_name="box&lt;int&gt;">
          <ranges>
            <range source_id="0" start_line="12" end_line="12" covered="no" />
            <range source_id="0" start_line="10" end_line="11" covered="partial" />
            <range source_id="1" start_line="3" end_line="3" covered="no" />
            <range source_id="2" start_line="3" end_line="3" covered="yes" />
            <range source_id="77" start_line="3" end_line="3" covered="yes" />
          </ranges>
        </function>
        <function id="8192" name="operator()" namespace="main::__l2" type_name="&lt;lambda_1&gt;">
          <ranges><range source_id="0" start_line="20" end_line="20" covered="yes" /></ranges>
        </function>
        <function id="12288" name="changed">
          <ranges><range source_id="0" start_line="30" end_line="30" covered="no" /></ranges>
        </function>
        <function name="no_address" type_name="type">
          <ranges><range source_id="0" start_line="40" end_line="40" covered="yes" /></ranges>
        </function>
        <function id="4096">
          <ranges><range source_id="0" start_line="50" end_line="50" covered="yes" /></ranges>
        </function>
        <function id="4096" name="no_lines">
          <ranges><range source_id="0" start_line="0" end_line="0" covered="yes" /><range /></ranges>
        </function>
      </functions>
      <skipped_functions><skipped_function id="4096" name="skipped" /></skipped_functions>
      <source_files>
        <source_file id="0" path="C:/src/a.cc" />
        <source_file id="1" path="C:/src/b.hh" />
        <source_file id="2" path="C:/src/ignored.hh" />
      </source_files>
    </module>
    <module name="empty.exe"><ranges><range source_id="0" start_line="1" end_line="1" /></ranges></module>
  </modules>
</results>
)xml"sv;
	}  // namespace

	TEST(ms_functions, symbols_of_programs) {
		temp_dir dir{"ms-functions"sv};
		auto const filename = dir.write("results.xml"sv, results);

		std::vector<std::string> opened{};
		auto const open = [&](std::filesystem::path const& program) -> std::unique_ptr<symbols> {
			opened.push_back(program.generic_string());
			if (opened.back() == "a/app.exe"sv) return nullptr;
			if (opened.back() == "b/app.exe"sv) {
				// another program with the same filename
				return std::make_unique<fake_symbols>(symbol_map{{4096, {"?x@@YAXXZ", "__cdecl x(void)"}}});
			}
			return std::make_unique<fake_symbols>(symbol_map{
			    {4096, {"?get@?$box@H@ns@@QEBAHXZ", "__cdecl ns::box<int>::get(void)const __ptr64"}},
			    {12288, {"?after@@YAXXZ", "__cdecl after(void)"}},
			});
		};

		recorder cvg{};
		ASSERT_TRUE(
		    ms_coverage::load_functions(filename, {"a/app.exe", "b/app.exe", "c/app.exe", "c/other.exe"}, cvg, open));

		std::vector<std::string> const programs{"a/app.exe", "b/app.exe", "c/app.exe"};
		EXPECT_EQ(programs, opened);
		std::vector<std::string> const functions{
		    "a.cc:10-12 x1 [?get@?$box@H@ns@@QEBAHXZ] [ns::box<int>::get() const]",
		    "b.hh:3-3 x0 [?get@?$box@H@ns@@QEBAHXZ] [ns::box<int>::get() const]",
		    "a.cc:20-20 x1 [main::<lambda_1>::operator()] []",
		    "a.cc:30-30 x0 [changed] []",
		    "a.cc:40-40 x1 [type::no_address] []",
		};
		EXPECT_EQ(functions, cvg.functions);
		EXPECT_EQ(2u, cvg.returned);
	}

	TEST(ms_functions, broken_file) {
		temp_dir dir{"ms-functions-broken"sv};
		recorder cvg{};
		EXPECT_FALSE(ms_coverage::load_functions(dir / "missing.xml"sv, {}, cvg));

		// everything up to the last tag was fine
		auto const text = results.substr(0, results.find("</results>"sv));
		EXPECT_FALSE(ms_coverage::load_functions(dir.write("short.xml"sv, text), {}, cvg));

		auto const long_text = "<results><!--" + std::string(10'000, '-');
		EXPECT_FALSE(ms_coverage::load_functions(dir.write("long.xml"sv, long_text), {}, cvg));
		EXPECT_TRUE(cvg.functions.empty());
	}

	TEST(symbols, missing_program) { EXPECT_FALSE(open_symbols("there/is/no-such-program.exe")); }

#ifdef _WIN32
	TEST(symbols, this_program) {
		wchar_t filename[MAX_PATH]{};
		ASSERT_NE(0u, GetModuleFileNameW(nullptr, filename, MAX_PATH));
		std::filesystem::path const program{filename};
		auto pdb = program;
		if (!std::filesystem::exists(pdb.replace_extension(".pdb"sv))) GTEST_SKIP() << "built without PDB";

		auto code = reinterpret_cast<unsigned char const*>(&function_with_symbol);
		// with incremental linking, this is a jump to the function
		if (*code == 0xE9) code += 5 + *reinterpret_cast<int const*>(code + 1);
		auto const address =
		    static_cast<unsigned>(code - reinterpret_cast<unsigned char const*>(GetModuleHandleW(nullptr)));

		auto const symbols = open_symbols(program);
		ASSERT_TRUE(symbols);
		auto const found = symbols->find(address);
		ASSERT_TRUE(found);
		EXPECT_TRUE(found->name.starts_with("?function_with_symbol@testing@collect@app@cov@@"sv)) << found->name;
		EXPECT_NE(std::string::npos, found->undecorated.find("cov::app::collect::testing::function_with_symbol(int,"sv))
		    << found->undecorated;
		// inside of the function
		EXPECT_FALSE(symbols->find(address + 1));
	}
#endif
}  // namespace cov::app::collect::testing

// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <fmt/format.h>
#include <gtest/gtest.h>
#include <cov/git2/oid.hh>
#include <filesystem>
#include <json/json.hpp>
#include <map>
#include <memory>
#include <mutex>
#include <occ_xml.hh>
#include <ostream>
#include <report.hh>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
#include "temp_dir.hh"

namespace cov::app::collect::testing {
	using namespace ::std::literals;

	namespace {
		// remembers everything handed over, accepts only paths under `accepted`
		struct recorder : coverage {
			struct file : coverage_file {
				std::string path;
				std::map<unsigned, unsigned> lines{};
				explicit file(std::string_view path) : path{path} {}

				void on_visited(unsigned line, unsigned count) override { lines[line] += count; }
				void on_function(text_pos const& start,
				                 text_pos const& stop,
				                 unsigned count,
				                 std::string const& name,
				                 std::string const& demangled) override {
					functions.push_back(fmt::format("{}:{}-{}:{} x{} [{}] [{}]", start.line, start.col, stop.line,
					                                stop.col, count, name, demangled));
				}
				std::vector<std::string> functions{};
			};

			std::string accepted{};
			std::vector<std::string> asked{};
			std::map<std::string, std::map<unsigned, unsigned>> files{};
			std::vector<std::string> functions{};

			std::unique_ptr<coverage_file> get_file_mt(std::string_view path) override {
				asked.emplace_back(path);
				if (!path.starts_with(accepted)) return {};
				return std::make_unique<file>(path);
			}

			void handover_mt(std::unique_ptr<coverage_file>&& returned) override {
				auto const* src = static_cast<file const*>(returned.get());
				auto& dst = files[src->path];
				for (auto const& [line, count] : src->lines)
					dst[line] += count;
				functions.insert(functions.end(), src->functions.begin(), src->functions.end());
			}
		};

		struct name_test {
			std::string_view class_name;
			std::string_view method_name;
			std::string_view expected;

			friend std::ostream& operator<<(std::ostream& out, name_test const& test) {
				return out << test.class_name << " / " << test.method_name;
			}
		};

		class msvc_name : public ::testing::TestWithParam<name_test> {};
	}  // namespace

	TEST_P(msvc_name, normalize) {
		auto const& [class_name, method_name, expected] = GetParam();
		ASSERT_EQ(expected, msvc_function_name(class_name, method_name));
	}

	static constexpr name_test names[] = {
	    {"lighter.span"sv, "~span"sv, "lighter::span::~span"sv},
	    {"lighter"sv, "operator<<"sv, "lighter::operator<<"sv},
	    {""sv, "main"sv, "main"sv},
	    {".visitor"sv, "visit"sv, "visitor::visit"sv},
	    {"cov::io."sv, "load"sv, "cov::io::load"sv},
	    {"box<void (int,...)>"sv, "get"sv, "box<void (int,...)>::get"sv},
	    {"lighter::`anonymous namespace'"sv, "tokenize"sv, "lighter::(anonymous namespace)::tokenize"sv},
	    {"cov.ref<cov::`anonymous-namespace'::impl>"sv, "get"sv, "cov::ref<cov::(anonymous namespace)::impl>::get"sv},
	    {"lighter.span::cleanup::__l2::<lambda_1>"sv, "operator()<lighter::span>"sv,
	     "lighter::span::cleanup::<lambda_1>::operator()<lighter::span>"sv},
	    {"lighter::tokenize::__l2.callback"sv, "on_line"sv, "lighter::tokenize::callback::on_line"sv},
	    {"cov"sv, "call<`cov::split'::`2'::<lambda_1> >"sv, "cov::call<cov::split::<lambda_1> >"sv},
	    {"cov"sv, "call<cov::split::__l2>"sv, "cov::call<cov::split>"sv},
	    {"cov"sv, "__l2x"sv, "cov::__l2x"sv},
	    {"cov.my_enum"sv, "enumerate<enum cov::origin &>"sv, "cov::my_enum::enumerate<cov::origin &>"sv},
	    {"cov::io"sv, "to_long<unsigned __int64>"sv, "cov::io::to_long<unsigned long long>"sv},
	    {"git"sv, "create<int (__cdecl&)(git_object *)>"sv, "git::create<int (&)(git_object *)>"sv},
	    {""sv, "??@24882580ee2d52f9bf8135f5daa29884@"sv, "??@24882580ee2d52f9bf8135f5daa29884@"sv},
	    {"cov"sv, "unfinished<`cov"sv, "cov::unfinished<cov"sv},
	};

	INSTANTIATE_TEST_SUITE_P(names, msvc_name, ::testing::ValuesIn(names));

	struct signature_test {
		std::string_view undecorated;
		std::string_view function_name;
		std::string_view expected;

		friend std::ostream& operator<<(std::ostream& out, signature_test const& test) {
			return out << test.undecorated;
		}
	};

	class msvc_signature_of : public ::testing::TestWithParam<signature_test> {};

	TEST_P(msvc_signature_of, normalize) {
		auto const& [undecorated, function_name, expected] = GetParam();
		ASSERT_EQ(expected, msvc_signature(undecorated, function_name));
	}

	static constexpr signature_test signatures[] = {
	    {"__cdecl over(int)"sv, "over"sv, "over(int)"sv},
	    {"__cdecl ns::box<int>::as<char>(void)const __ptr64"sv, "ns::box<int>::as<char>"sv,
	     "ns::box<int>::as<char>() const"sv},
	    {"__cdecl m(int)& __ptr64"sv, "m"sv, "m(int)&"sv},
	    {"__cdecl call(class std::function<int __cdecl(int,char const * __ptr64)>)"sv, "call"sv,
	     "call(std::function<int (int,char const *)>)"sv},
	    {"__cdecl call(int (__cdecl*)(void),enum ns::kind,struct A,union B)"sv, "call"sv,
	     "call(int (*)(),ns::kind,A,B)"sv},
	    {"__cdecl box<class std::vector<int> >::operator()(unsigned __int64)"sv, "box<std::vector<int> >::operator()"sv,
	     "box<std::vector<int> >::operator()(unsigned long long)"sv},
	    // the tool and the symbols do not agree on spaces
	    {"__cdecl pair<int, long>::get(void)"sv, "pair<int,long>::get"sv, "pair<int,long>::get()"sv},
	    // not this function
	    {"__cdecl other(int)"sv, "over"sv, ""sv},
	    {"__cdecl overload(int)"sv, "over"sv, ""sv},
	    {"__cdecl ov"sv, "over"sv, ""sv},
	    {"__cdecl (int)"sv, ""sv, ""sv},
	    // no parameters to show
	    {"main"sv, "main"sv, ""sv},
	    {"??@24882580ee2d52f9bf8135f5daa29884@"sv, "??@24882580ee2d52f9bf8135f5daa29884@"sv, ""sv},
	};

	INSTANTIATE_TEST_SUITE_P(signatures, msvc_signature_of, ::testing::ValuesIn(signatures));

	TEST(occ_xml, methods) {
		temp_dir dir{"occ-methods"sv};
		auto const xml = fmt::format(
		    R"xml(<coverage><sources><source>{}</source></sources><packages><package><classes>
<class name="ns.type" filename="a.cc">
  <methods>
    <method name="visited" signature="">
      <lines><line number="12" hits="1" /><line number="10" hits="0" /><line number="11" hits="1" /></lines>
    </method>
    <method name="missed" signature=""><lines><line number="20" hits="0" /></lines></method>
    <method name="operator" signature="()&lt;int&gt;"><lines><line number="30" hits="1" /></lines></method>
    <method name="no_lines" signature="" />
    <method name="bad_lines"><lines><line number="0" hits="1" /><line number="x" hits="1" /></lines></method>
    <method><lines><line number="40" hits="1" /></lines></method>
  </methods>
  <lines><line number="10" hits="0" /><line number="11" hits="1" /></lines>
</class>
<class filename="a.cc">
  <methods><method name="main"><lines><line number="50" hits="1" /></lines></method></methods>
</class>
</classes></package></packages></coverage>)xml",
		    dir.root().generic_string());
		auto const filename = dir.write("coverage.xml"sv, xml);

		config const cfg{};
		recorder cvg{};
		ASSERT_TRUE(occ_load(filename, cfg, cvg));

		std::vector<std::string> const functions{
		    "10:0-12:0 x1 [ns::type::visited] []",
		    "20:0-20:0 x0 [ns::type::missed] []",
		    "30:0-30:0 x1 [ns::type::operator()<int>] []",
		    "50:0-50:0 x1 [main] []",
		};
		EXPECT_EQ(functions, cvg.functions);

		// lines of the methods are not counted for the second time
		std::map<std::string, std::map<unsigned, unsigned>> const lines{
		    {native(dir / "a.cc"sv), {{10, 0}, {11, 1}}},
		};
		EXPECT_EQ(lines, cvg.files);

		recorder only_lines{};
		ASSERT_TRUE(occ_load(filename, cfg, only_lines, false));
		EXPECT_TRUE(only_lines.functions.empty());
		EXPECT_EQ(lines, only_lines.files);
	}

	TEST(occ_xml, methods_of_ignored_file) {
		temp_dir dir{"occ-methods-ignored"sv};
		auto const filename = dir.write(
		    "coverage.xml"sv,
		    R"(<coverage><packages><package><classes><class name="ns" filename="a.cc"><methods><method name="f">)"
		    R"(<lines><line number="1" hits="1" /></lines></method></methods></class></classes></package></packages></coverage>)"sv);

		config const cfg{};
		recorder cvg{};
		cvg.accepted = "nothing is accepted"s;
		ASSERT_TRUE(occ_load(filename, cfg, cvg));
		EXPECT_EQ(1u, cvg.asked.size());
		EXPECT_TRUE(cvg.functions.empty());
	}

	TEST(occ_xml, load) {
		temp_dir dir{"occ-load"sv};
		auto const source = dir.root().generic_string();

		auto const xml = fmt::format(R"(<?xml version="1.0" encoding="utf-8"?>
<coverage line-rate="0.5" version="1.9">
  <sources>
    <source>{}</source>
  </sources>
  <packages>
    <package name="app.exe">
      <classes>
        <class name="a_cc" filename="src/a.cc" line-rate="0.5">
          <methods />
          <lines>
            <line number="1" hits="3" />
            <line hits="0" number="2" />
            <line number="not-a-number" hits="1" />
            <line number="4" />
            <unknown><line number="99" hits="99" /></unknown>
          </lines>
        </class>
        <class name="b_cc" filename="ext/b.cc">
          <lines>
            <line number="1" hits="1" />
          </lines>
        </class>
        <class name="a_cc_again" filename="src/a.cc">
          <lines>
            <line number="1" hits="2" />
          </lines>
        </class>
      </classes>
    </package>
  </packages>
</coverage>
)",
		                             source);
		auto const filename = dir.write("coverage.xml"sv, xml);

		config const cfg{};
		recorder cvg{};
		cvg.accepted = native(dir / "src"sv);
		ASSERT_TRUE(occ_load(filename, cfg, cvg));

		auto const a_cc = native(dir / "src/a.cc"sv);
		auto const b_cc = native(dir / "ext/b.cc"sv);

		std::vector<std::string> const asked{a_cc, b_cc, a_cc};
		EXPECT_EQ(asked, cvg.asked);

		std::map<std::string, std::map<unsigned, unsigned>> const expected{
		    {a_cc, {{1, 5}, {2, 0}}},
		};
		EXPECT_EQ(expected, cvg.files);
	}

	TEST(occ_xml, source_with_trailing_slash) {
		temp_dir dir{"occ-slash"sv};
		auto const xml = fmt::format(R"(<coverage><sources><source>{}/</source></sources><packages><package><classes>)"
		                             R"(<class filename="a.cc"><lines><line number="10" hits="1"/></lines></class>)"
		                             R"(</classes></package></packages></coverage>)",
		                             dir.root().generic_string());
		auto const filename = dir.write("coverage.xml"sv, xml);

		config const cfg{};
		recorder cvg{};
		ASSERT_TRUE(occ_load(filename, cfg, cvg));

		std::vector<std::string> const asked{native(dir / "a.cc"sv)};
		EXPECT_EQ(asked, cvg.asked);
	}

	// OpenCppCoverage puts a file shared between executables under each
	// executable's package, marking each visited line with hits="1". The
	// report must merge the copies: a line is visited if any executable
	// visited it, and its count is the number of executables visiting it.
	TEST(occ_xml, same_file_in_three_executables) {
		temp_dir dir{"occ-three-exes"sv};
		dir.write("src/shared.cc"sv, "shared\n"sv);

		static constexpr auto package = R"(
    <package name="{exe}">
      <classes>
        <class name="shared_cc" filename="src/shared.cc">
          <methods />
          <lines>
            <line number="1" hits="{hits}" />
            <line number="2" hits="0" />
            <line number="3" hits="1" />
          </lines>
        </class>
      </classes>
    </package>)"sv;

		// line 1: not visited by first.exe, visited by the other two
		auto const xml = fmt::format(
		    R"(<?xml version="1.0" encoding="utf-8"?>
<coverage line-rate="0.5" version="1.9">
  <sources>
    <source>{}</source>
  </sources>
  <packages>{}{}{}
  </packages>
</coverage>
)",
		    dir.root().generic_string(), fmt::format(package, fmt::arg("exe", "first.exe"), fmt::arg("hits", 0)),
		    fmt::format(package, fmt::arg("exe", "second.exe"), fmt::arg("hits", 1)),
		    fmt::format(package, fmt::arg("exe", "third.exe"), fmt::arg("hits", 1)));
		auto const filename = dir.write("coverage.xml"sv, xml);

		config const cfg{.src_dir = dir.root(), .include = {"src"}};
		report cvg{cfg};
		ASSERT_TRUE(occ_load(filename, cfg, cvg));
		cvg.post_process();

		auto const stats = cvg.summary();
		EXPECT_EQ(1u, stats.lines_total);  // reused as the file count
		EXPECT_EQ(3u, stats.lines.relevant);
		EXPECT_EQ(2u, stats.lines.visited);

		auto const json = cvg.get_json(u8"main"s, git::oid{});
		auto const files = json::cast<json::array>(json, u8"files");
		ASSERT_TRUE(files);
		ASSERT_EQ(1u, files->size());

		auto const lines = json::cast<json::map>(files->front(), u8"line_coverage");
		ASSERT_TRUE(lines);
		auto const line_1 = json::cast<long long>(*lines, u8"1"s);
		auto const line_2 = json::cast<long long>(*lines, u8"2"s);
		auto const line_3 = json::cast<long long>(*lines, u8"3"s);
		ASSERT_TRUE(line_1);
		ASSERT_TRUE(line_2);
		ASSERT_TRUE(line_3);
		EXPECT_EQ(2, *line_1);
		EXPECT_EQ(0, *line_2);
		EXPECT_EQ(3, *line_3);
	}

	// <line> and <source> take no children of their own; anything nested in
	// them, like Cobertura's branch <conditions>, is skipped without losing
	// the element itself
	TEST(occ_xml, children_of_leaf_elements) {
		temp_dir dir{"occ-leaf-children"sv};
		auto const xml =
		    fmt::format(R"(<coverage><sources><source>{}<unexpected /></source></sources><packages><package><classes>)"
		                R"(<class filename="a.cc"><lines>)"
		                R"xml(<line number="5" hits="2" branch="true" condition-coverage="50% (1/2)">)xml"
		                R"(<conditions><condition number="0" type="jump" coverage="50%" /></conditions>)"
		                R"(</line>)"
		                R"(<line number="6" hits="1" />)"
		                R"(</lines></class>)"
		                R"(</classes></package></packages></coverage>)",
		                dir.root().generic_string());
		auto const filename = dir.write("coverage.xml"sv, xml);

		config const cfg{};
		recorder cvg{};
		ASSERT_TRUE(occ_load(filename, cfg, cvg));

		auto const a_cc = native(dir / "a.cc"sv);
		std::vector<std::string> const asked{a_cc};
		EXPECT_EQ(asked, cvg.asked);

		std::map<std::string, std::map<unsigned, unsigned>> const expected{
		    {a_cc, {{5, 2}, {6, 1}}},
		};
		EXPECT_EQ(expected, cvg.files);
	}

	TEST(occ_xml, missing_file) {
		temp_dir dir{"occ-missing"sv};
		config const cfg{};
		recorder cvg{};
		ASSERT_FALSE(occ_load(dir / "missing.xml"sv, cfg, cvg));
		ASSERT_TRUE(cvg.asked.empty());
	}
}  // namespace cov::app::collect::testing

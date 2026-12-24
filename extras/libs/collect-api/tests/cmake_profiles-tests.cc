// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <gtest/gtest.h>
#include <cmake_profiles.hh>
#include <cstdlib>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>
#include "temp_dir.hh"

namespace cov::app::cmake::testing {
	using namespace ::std::literals;
	using collect::testing::temp_dir;

	namespace {
		struct file_spec {
			std::string_view path;
			std::string_view contents;
		};

		struct preset_test {
			std::string_view name;
			std::vector<file_spec> files;
			std::string_view preset;
			// relative to the source dir; nullopt: expected to fail
			std::optional<std::string_view> expected;

			friend std::ostream& operator<<(std::ostream& out, preset_test const& test) { return out << test.name; }
		};

// what CMake itself gives for ${hostSystemName} and ${pathListSep}
#if defined(_WIN32)
#define HOST_SYSTEM_NAME "Windows"
#define PATH_LIST_SEP ";"
#elif defined(__APPLE__)
#define HOST_SYSTEM_NAME "Darwin"
#define PATH_LIST_SEP ":"
#else
#define HOST_SYSTEM_NAME "Linux"
#define PATH_LIST_SEP ":"
#endif

		void set_env(char const* name, char const* value) {
#ifdef _WIN32
			_putenv_s(name, value ? value : "");
#else
			if (value)
				setenv(name, value, 1);
			else
				unsetenv(name);
#endif
		}
	}  // namespace

	class presets : public ::testing::TestWithParam<preset_test> {
	protected:
		static void SetUpTestSuite() {
			set_env("COV_COLLECT_TEST_VAR", "from-process");
			set_env("COV_COLLECT_TEST_UNSET", nullptr);
		}
		static void TearDownTestSuite() { set_env("COV_COLLECT_TEST_VAR", nullptr); }
	};

	TEST_P(presets, binary_dir) {
		auto const& [name, files, preset, expected] = GetParam();

		temp_dir dir{"presets-" + std::string{name}};
		dir.mkdir("project/source"sv);
		auto const source_dir = dir / "project/source"sv;
		for (auto const& [path, contents] : files) {
			dir.write("project/source/" + std::string{path}, contents);
		}

		auto const actual = get_binary_dir(source_dir, preset);
		if (!expected) {
			ASSERT_FALSE(actual) << *actual;
			return;
		}

		ASSERT_TRUE(actual);
		auto const expected_path = (source_dir / make_u8path(*expected)).lexically_normal();
		ASSERT_EQ(get_u8path(expected_path), *actual);
	}

	static preset_test const tests[] = {
	    {
	        .name = "source_dir_macro"sv,
	        .files = {{"CMakePresets.json"sv,
	                   R"({"version": 6, "configurePresets": [
	                       {"name": "debug", "binaryDir": "${sourceDir}/build/debug"}]})"sv}},
	        .preset = "debug"sv,
	        .expected = "build/debug"sv,
	    },
	    {
	        .name = "relative"sv,
	        .files = {{"CMakePresets.json"sv,
	                   R"({"version": 3, "configurePresets": [{"name": "rel", "binaryDir": "out/./rel/../rel"}]})"sv}},
	        .preset = "rel"sv,
	        .expected = "out/rel"sv,
	    },
	    {
	        .name = "inherited_with_preset_name"sv,
	        .files = {{"CMakePresets.json"sv,
	                   R"({"version": 6, "configurePresets": [
	                       {"name": "base", "hidden": true, "binaryDir": "${sourceDir}/build/${presetName}"},
	                       {"name": "release", "inherits": "base"}]})"sv}},
	        .preset = "release"sv,
	        .expected = "build/release"sv,
	    },
	    {
	        .name = "first_parent_wins"sv,
	        .files = {{"CMakePresets.json"sv,
	                   R"({"version": 6, "configurePresets": [
	                       {"name": "a", "binaryDir": "from-a"},
	                       {"name": "b", "binaryDir": "from-b"},
	                       {"name": "c", "inherits": ["a", "b"]}]})"sv}},
	        .preset = "c"sv,
	        .expected = "from-a"sv,
	    },
	    {
	        .name = "own_value_wins"sv,
	        .files = {{"CMakePresets.json"sv,
	                   R"({"version": 6, "configurePresets": [
	                       {"name": "a", "binaryDir": "from-a"},
	                       {"name": "c", "inherits": ["a"], "binaryDir": "from-c"}]})"sv}},
	        .preset = "c"sv,
	        .expected = "from-c"sv,
	    },
	    {
	        .name = "grandparent"sv,
	        .files = {{"CMakePresets.json"sv,
	                   R"({"version": 6, "configurePresets": [
	                       {"name": "a", "binaryDir": "${sourceDir}/${presetName}-${generator}"},
	                       {"name": "b", "inherits": "a", "generator": "Ninja"},
	                       {"name": "c", "inherits": "b"}]})"sv}},
	        .preset = "c"sv,
	        .expected = "c-Ninja"sv,
	    },
	    {
	        .name = "source_parent_and_name"sv,
	        .files = {{"CMakePresets.json"sv,
	                   R"({"version": 6, "configurePresets": [
	                       {"name": "p", "binaryDir": "${sourceParentDir}/${sourceDirName}-build"}]})"sv}},
	        .preset = "p"sv,
	        .expected = "../source-build"sv,
	    },
	    {
	        .name = "dollar"sv,
	        .files = {{"CMakePresets.json"sv,
	                   R"({"version": 6, "configurePresets": [{"name": "p", "binaryDir": "a${dollar}b"}]})"sv}},
	        .preset = "p"sv,
	        .expected = "a$b"sv,
	    },
	    {
	        .name = "host_system_name"sv,
	        .files = {{"CMakePresets.json"sv,
	                   R"({"version": 6, "configurePresets": [
	                       {"name": "p", "binaryDir": "${sourceDir}/build/${hostSystemName}"}]})"sv}},
	        .preset = "p"sv,
	        .expected = "build/" HOST_SYSTEM_NAME ""sv,
	    },
	    {
	        .name = "path_list_sep"sv,
	        .files = {{"CMakePresets.json"sv,
	                   R"({"version": 6, "configurePresets": [{"name": "p", "binaryDir": "a${pathListSep}b"}]})"sv}},
	        .preset = "p"sv,
	        .expected = "a" PATH_LIST_SEP "b"sv,
	    },
	    {
	        .name = "own_env"sv,
	        .files = {{"CMakePresets.json"sv,
	                   R"({"version": 6, "configurePresets": [
	                       {"name": "p", "environment": {"OUT": "out-$env{SUFFIX}", "SUFFIX": "dir"},
	                        "binaryDir": "$env{OUT}"}]})"sv}},
	        .preset = "p"sv,
	        .expected = "out-dir"sv,
	    },
	    {
	        .name = "parent_env"sv,
	        .files = {{"CMakePresets.json"sv,
	                   R"({"version": 6, "configurePresets": [
	                       {"name": "base", "environment": {"OUT": "parent"}},
	                       {"name": "p", "inherits": "base", "environment": {"OUT": "child-$penv{OUT}"},
	                        "binaryDir": "$env{OUT}"}]})"sv}},
	        .preset = "p"sv,
	        .expected = "child-parent"sv,
	    },
	    {
	        .name = "inherited_env_in_parent_context"sv,
	        .files = {{"CMakePresets.json"sv,
	                   R"({"version": 6, "configurePresets": [
	                       {"name": "base", "environment": {"OUT": "$env{NAME}", "NAME": "base-name"},
	                        "binaryDir": "$env{OUT}"},
	                       {"name": "p", "inherits": "base", "environment": {"NAME": "child-name"}}]})"sv}},
	        .preset = "p"sv,
	        .expected = "base-name"sv,
	    },
	    {
	        .name = "process_env"sv,
	        .files = {{"CMakePresets.json"sv,
	                   R"({"version": 6, "configurePresets": [
	                       {"name": "p", "binaryDir": "$env{COV_COLLECT_TEST_VAR}/$penv{COV_COLLECT_TEST_VAR}"}]})"sv}},
	        .preset = "p"sv,
	        .expected = "from-process/from-process"sv,
	    },
	    {
	        .name = "undefined_env_is_empty"sv,
	        .files = {{"CMakePresets.json"sv,
	                   R"({"version": 6, "configurePresets": [
	                       {"name": "p", "binaryDir": "x$env{COV_COLLECT_TEST_UNSET}y"}]})"sv}},
	        .preset = "p"sv,
	        .expected = "xy"sv,
	    },
	    {
	        .name = "null_env_unsets"sv,
	        .files = {{"CMakePresets.json"sv,
	                   R"({"version": 6, "configurePresets": [
	                       {"name": "p", "environment": {"COV_COLLECT_TEST_VAR": null},
	                        "binaryDir": "x$env{COV_COLLECT_TEST_VAR}y"}]})"sv}},
	        .preset = "p"sv,
	        .expected = "xy"sv,
	    },
	    {
	        .name = "user_presets_include_project"sv,
	        .files = {{"CMakePresets.json"sv,
	                   R"({"version": 6, "configurePresets": [{"name": "base", "binaryDir": "build/${presetName}"}]})"sv},
	                  {"CMakeUserPresets.json"sv,
	                   R"({"version": 6, "configurePresets": [{"name": "mine", "inherits": "base"}]})"sv}},
	        .preset = "mine"sv,
	        .expected = "build/mine"sv,
	    },
	    {
	        .name = "include_and_file_dir"sv,
	        .files = {{"CMakePresets.json"sv, R"({"version": 6, "include": ["cmake/more.json"]})"sv},
	                  {"cmake/more.json"sv,
	                   R"({"version": 6, "configurePresets": [{"name": "inc", "binaryDir": "${fileDir}/out"}]})"sv}},
	        .preset = "inc"sv,
	        .expected = "cmake/out"sv,
	    },
	    {
	        .name = "diamond_include"sv,
	        .files = {{"CMakePresets.json"sv, R"({"version": 6, "include": ["a.json", "b.json"]})"sv},
	                  {"a.json"sv, R"({"version": 6, "include": ["common.json"]})"sv},
	                  {"b.json"sv, R"({"version": 6, "include": ["common.json"]})"sv},
	                  {"common.json"sv,
	                   R"({"version": 6, "configurePresets": [{"name": "common", "binaryDir": "common"}]})"sv}},
	        .preset = "common"sv,
	        .expected = "common"sv,
	    },

	    // failures
	    {
	        .name = "no_presets"sv,
	        .files = {},
	        .preset = "debug"sv,
	        .expected = std::nullopt,
	    },
	    {
	        .name = "not_json"sv,
	        .files = {{"CMakePresets.json"sv, "not json"sv}},
	        .preset = "debug"sv,
	        .expected = std::nullopt,
	    },
	    {
	        .name = "no_version"sv,
	        .files = {{"CMakePresets.json"sv,
	                   R"({"configurePresets": [{"name": "debug", "binaryDir": "build"}]})"sv}},
	        .preset = "debug"sv,
	        .expected = std::nullopt,
	    },
	    {
	        .name = "unknown_preset"sv,
	        .files = {{"CMakePresets.json"sv,
	                   R"({"version": 6, "configurePresets": [{"name": "debug", "binaryDir": "build"}]})"sv}},
	        .preset = "release"sv,
	        .expected = std::nullopt,
	    },
	    {
	        .name = "no_binary_dir"sv,
	        .files = {{"CMakePresets.json"sv, R"({"version": 6, "configurePresets": [{"name": "debug"}]})"sv}},
	        .preset = "debug"sv,
	        .expected = std::nullopt,
	    },
	    {
	        .name = "missing_parent"sv,
	        .files = {{"CMakePresets.json"sv,
	                   R"({"version": 6, "configurePresets": [{"name": "p", "inherits": "nobody", "binaryDir": "x"}]})"sv}},
	        .preset = "p"sv,
	        .expected = std::nullopt,
	    },
	    {
	        .name = "inheritance_cycle"sv,
	        .files = {{"CMakePresets.json"sv,
	                   R"({"version": 6, "configurePresets": [
	                       {"name": "a", "inherits": "b", "binaryDir": "x"},
	                       {"name": "b", "inherits": "a"}]})"sv}},
	        .preset = "a"sv,
	        .expected = std::nullopt,
	    },
	    {
	        .name = "duplicate_name"sv,
	        .files = {{"CMakePresets.json"sv,
	                   R"({"version": 6, "configurePresets": [
	                       {"name": "a", "binaryDir": "x"}, {"name": "a", "binaryDir": "y"}]})"sv}},
	        .preset = "a"sv,
	        .expected = std::nullopt,
	    },
	    {
	        .name = "duplicate_name_in_user_presets"sv,
	        .files = {{"CMakePresets.json"sv,
	                   R"({"version": 6, "configurePresets": [{"name": "a", "binaryDir": "x"}]})"sv},
	                  {"CMakeUserPresets.json"sv,
	                   R"({"version": 6, "configurePresets": [{"name": "a", "binaryDir": "y"}]})"sv}},
	        .preset = "a"sv,
	        .expected = std::nullopt,
	    },
	    {
	        .name = "missing_include"sv,
	        .files = {{"CMakePresets.json"sv,
	                   R"({"version": 6, "include": ["missing.json"],
	                       "configurePresets": [{"name": "a", "binaryDir": "x"}]})"sv}},
	        .preset = "a"sv,
	        .expected = std::nullopt,
	    },
	    {
	        .name = "unknown_macro"sv,
	        .files = {{"CMakePresets.json"sv,
	                   R"({"version": 6, "configurePresets": [{"name": "a", "binaryDir": "${nope}"}]})"sv}},
	        .preset = "a"sv,
	        .expected = std::nullopt,
	    },
	    {
	        .name = "vendor_macro"sv,
	        .files = {{"CMakePresets.json"sv,
	                   R"({"version": 6, "configurePresets": [{"name": "a", "binaryDir": "$vendor{x}"}]})"sv}},
	        .preset = "a"sv,
	        .expected = std::nullopt,
	    },
	    {
	        .name = "unterminated_macro"sv,
	        .files = {{"CMakePresets.json"sv,
	                   R"({"version": 6, "configurePresets": [{"name": "a", "binaryDir": "${sourceDir"}]})"sv}},
	        .preset = "a"sv,
	        .expected = std::nullopt,
	    },
	    {
	        .name = "env_cycle"sv,
	        .files = {{"CMakePresets.json"sv,
	                   R"({"version": 6, "configurePresets": [
	                       {"name": "a", "environment": {"A": "$env{B}", "B": "$env{A}"}, "binaryDir": "$env{A}"}]})"sv}},
	        .preset = "a"sv,
	        .expected = std::nullopt,
	    },
	    {
	        .name = "env_not_a_string"sv,
	        .files = {{"CMakePresets.json"sv,
	                   R"({"version": 6, "configurePresets": [
	                       {"name": "a", "environment": {"A": 1}, "binaryDir": "x"}]})"sv}},
	        .preset = "a"sv,
	        .expected = std::nullopt,
	    },
	};

	INSTANTIATE_TEST_SUITE_P(tests, presets, ::testing::ValuesIn(tests));
}  // namespace cov::app::cmake::testing

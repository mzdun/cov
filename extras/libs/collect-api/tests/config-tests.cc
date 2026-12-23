// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <gtest/gtest.h>
#include <cov/git2/global.hh>
#include <filesystem>
#include <toolkit.hh>
#include <vector>
#include "temp_dir.hh"

namespace cov::app::collect::testing {
	using namespace ::std::literals;
	using std::filesystem::path;
	using std::filesystem::weakly_canonical;

	TEST(config, load_all_keys) {
		git::init memory{};
		temp_dir dir{"config-all"sv};
		auto const filename = dir.write("project/.covcollect"sv,
		                                "[collect]\n"
		                                "\tcompiler = /usr/bin/g++\n"
		                                "\tbin-dir = build/debug\n"
		                                "\tsrc-dir = ..\n"
		                                "\toutput = out/cov.json\n"
		                                "\tinclude = src\n"
		                                "\tinclude = include\n"
		                                "\texclude = src/gen\n"
		                                "\tunknown = ignored\n"
		                                "[other]\n"
		                                "\tcompiler = ignored\n"sv);

		config cfg{};
		cfg.load(filename);

		auto const cfg_dir = weakly_canonical(dir / "project"sv);
		EXPECT_EQ(cfg_dir, cfg.cfg_dir);
		EXPECT_EQ(path{"/usr/bin/g++"}, cfg.compiler);
		EXPECT_EQ(weakly_canonical(cfg_dir / "build/debug"), cfg.bin_dir);
		EXPECT_EQ(weakly_canonical(cfg_dir / ".."), cfg.src_dir);
		EXPECT_EQ(path{"out/cov.json"}, cfg.output);
		EXPECT_EQ((std::vector<path>{"src", "include"}), cfg.include);
		EXPECT_EQ((std::vector<path>{"src/gen"}), cfg.exclude);
	}

	TEST(config, defaults) {
		git::init memory{};
		temp_dir dir{"config-defaults"sv};
		auto const filename = dir.write("project/.covcollect"sv, "[collect]\n"sv);

		config cfg{};
		cfg.load(filename);

		auto const cfg_dir = weakly_canonical(dir / "project"sv);
		EXPECT_EQ(cfg_dir, cfg.cfg_dir);
		EXPECT_TRUE(cfg.compiler.empty());
		EXPECT_EQ(cfg_dir, cfg.src_dir);
		EXPECT_EQ(cfg_dir, cfg.bin_dir);
		EXPECT_EQ(path{"cov-collect.json"}, cfg.output);
		EXPECT_TRUE(cfg.include.empty());
		EXPECT_TRUE(cfg.exclude.empty());
	}

	TEST(config, bin_dir_defaults_to_src_dir) {
		git::init memory{};
		temp_dir dir{"config-bin-dir"sv};
		auto const filename = dir.write("project/.covcollect"sv, "[collect]\n\tsrc-dir = sources\n"sv);

		config cfg{};
		cfg.load(filename);

		auto const src_dir = weakly_canonical(dir / "project/sources"sv);
		EXPECT_EQ(src_dir, cfg.src_dir);
		EXPECT_EQ(src_dir, cfg.bin_dir);
	}

	TEST(config, reload_clears_previous_values) {
		git::init memory{};
		temp_dir dir{"config-reload"sv};
		auto const first = dir.write("first/.covcollect"sv,
		                             "[collect]\n\tcompiler = cc\n\tinclude = src\n\texclude = gen\n\toutput = a.json\n"sv);
		auto const second = dir.write("second/.covcollect"sv, "[collect]\n"sv);

		config cfg{};
		cfg.load(first);
		cfg.load(second);

		EXPECT_TRUE(cfg.compiler.empty());
		EXPECT_TRUE(cfg.include.empty());
		EXPECT_TRUE(cfg.exclude.empty());
		EXPECT_EQ(path{"cov-collect.json"}, cfg.output);
		EXPECT_EQ(weakly_canonical(dir / "second"sv), cfg.src_dir);
	}
}  // namespace cov::app::collect::testing

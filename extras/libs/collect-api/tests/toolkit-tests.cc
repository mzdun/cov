// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <gtest/gtest.h>
#include <cov/app/path.hh>
#include <cov/git2/global.hh>
#include <cstdlib>
#include <dirs.hh>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <ms_coverage.hh>
#include <optional>
#include <report.hh>
#include <span>
#include <string>
#include <string_view>
#include <toolkit.hh>
#include <utility>
#include <vector>
#include "temp_dir.hh"

#ifdef _WIN32
#define EXE_EXT ".exe"
#else
#define EXE_EXT ""
#endif

namespace cov::app::collect {
	// toolkit factories, defined next to their toolkits; recognize_toolkit()
	// is the only public entry point, but the version-line tables below are
	// easier to drive through the factories directly
	std::unique_ptr<toolkit> llvm(config const& cfg, std::span<std::string_view const> lines);
	std::unique_ptr<toolkit> gnu(config const& cfg, std::span<std::string_view const> lines);
	std::unique_ptr<toolkit> msvc(config const& cfg);
	std::filesystem::path default_occ_install_dir();
}  // namespace cov::app::collect

namespace cov::app::collect::testing {
	using namespace ::std::literals;
	namespace fs = std::filesystem;

	namespace {
		// Mock executables built by extras/tests into <build>/mocks. Each test
		// copies only the ones it needs, under the names it needs, into its
		// own directory.
		using ::testing::dirs::mocks;

		std::string exe(std::string_view name) {
			if (name.ends_with(".exe"sv)) return std::string{name};
			return std::string{name} + EXE_EXT;
		}

		// Toolkits look for their helper tools next to the compiler first and
		// then on the PATH. Pointing PATH at an empty directory keeps
		// whatever is installed on the machine running the tests out of
		// the picture.
		class path_override {
		public:
			explicit path_override(fs::path const& dir) : saved_{get()} { set(get_u8path(dir)); }
			~path_override() {
				if (saved_)
					set(*saved_);
				else
					unset();
			}

			path_override(path_override const&) = delete;
			path_override& operator=(path_override const&) = delete;

		private:
			static std::optional<std::string> get() {
#ifdef _WIN32
				char* value{};
				size_t length{};
				if (_dupenv_s(&value, &length, "PATH") || !value) return std::nullopt;
				std::string result{value};
				free(value);
				return result;
#else
				auto const value = std::getenv("PATH");
				if (!value) return std::nullopt;
				return std::string{value};
#endif
			}

			static void set(std::string const& value) {
#ifdef _WIN32
				_putenv_s("PATH", value.c_str());
#else
				setenv("PATH", value.c_str(), 1);
#endif
			}

			static void unset() {
#ifdef _WIN32
				_putenv_s("PATH", "");
#else
				unsetenv("PATH");
#endif
			}

			std::optional<std::string> saved_;
		};

		// Without msvc.occ-dir, the MSVC toolkit checks the default install
		// directory before the PATH, so path_override cannot hide a copy
		// installed there.
		fs::path const& installed_occ() {
			static auto const path = (default_occ_install_dir() / "OpenCppCoverage.exe"sv).make_preferred();
			return path;
		}

		std::string without_cr(std::string text) {
			std::erase(text, '\r');
			return text;
		}

		struct recognized {
			std::unique_ptr<toolkit> tk;
			std::string err;
		};
	}  // namespace

	class toolkit_test : public ::testing::Test {
	protected:
		toolkit_test()
		    : dir_{::testing::UnitTest::GetInstance()->current_test_info()->name()}
		    , empty_{(dir_.mkdir("empty-path"sv), dir_ / "empty-path"sv)}
		    , path_{empty_} {
			dir_.mkdir("bin"sv);
			dir_.mkdir("project/build"sv);
		}

		// copies <build>/mocks/<mock> as bin/<as>, keeping it executable
		fs::path stage(std::string_view mock, std::string_view as) const {
			auto const src = mocks() / make_u8path(exe(mock));
			auto const dst = bin() / make_u8path(exe(as));
			std::error_code ec{};
			fs::copy_file(src, dst, fs::copy_options::overwrite_existing, ec);
			EXPECT_FALSE(ec) << get_u8path(src) << ": " << ec.message();
			fs::permissions(dst, fs::status(src).permissions(), ec);
			return dst;
		}

		fs::path bin() const { return dir_ / "bin"sv; }
		// the OpenCppCoverage picked without msvc.occ-dir: installed or, without one, staged
		fs::path expected_occ() const {
			return fs::exists(installed_occ()) ? installed_occ() : bin() / exe("OpenCppCoverage"sv);
		}
		fs::path compiler(std::string_view name) const { return bin() / make_u8path(exe(name)); }

		config make_config(fs::path const& compiler) const {
			config cfg{};
			cfg.cfg_dir = dir_ / "project"sv;
			cfg.src_dir = cfg.cfg_dir;
			cfg.bin_dir = cfg.cfg_dir / "build"sv;
			cfg.compiler = compiler;
			cfg.output = "cov-collect.json"sv;
			return cfg;
		}

		static recognized recognize(config const& cfg) {
			::testing::internal::CaptureStderr();
			auto tk = recognize_toolkit(cfg);
			return {std::move(tk), ::testing::internal::GetCapturedStderr()};
		}

		static std::string hello(toolkit const& tk, config const& cfg) {
			::testing::internal::CaptureStderr();
			tk.hello(cfg);
			return ::testing::internal::GetCapturedStderr();
		}

		git::init memory_{};
		temp_dir dir_;
		fs::path empty_;
		path_override path_;
	};

	// ---------------------------------------------------------------------
	// Selecting the toolkit for a working compiler
	// ---------------------------------------------------------------------

	TEST_F(toolkit_test, recognizes_gnu) {
		stage("hal9000-lcars-GLaDOS-g++-17"sv, "g++"sv);
		stage("hal9000-lcars-GLaDOS-gcov-17"sv, "gcov"sv);
		auto const cfg = make_config(compiler("g++"sv));

		auto const [tk, err] = recognize(cfg);
		ASSERT_TRUE(tk) << err;
		EXPECT_EQ("GNU"sv, tk->label());
		EXPECT_EQ("17.0.1"sv, tk->version());
		EXPECT_FALSE(tk->needs_preprocess());
		EXPECT_NE(std::string::npos, hello(*tk, cfg).find("[gcov] "s + get_u8path(bin() / exe("gcov"sv))));
	}

	TEST_F(toolkit_test, gnu_prefers_most_specific_gcov) {
		stage("hal9000-lcars-GLaDOS-g++-17"sv, "g++"sv);
		stage("hal9000-lcars-GLaDOS-gcov-17"sv, "gcov"sv);
		stage("hal9000-lcars-GLaDOS-gcov-17"sv, "gcov-17"sv);
		stage("hal9000-lcars-GLaDOS-gcov-17"sv, "gcov-17.0"sv);
		auto const cfg = make_config(compiler("g++"sv));

		auto const [tk, err] = recognize(cfg);
		ASSERT_TRUE(tk) << err;
		EXPECT_NE(std::string::npos, hello(*tk, cfg).find("[gcov] "s + get_u8path(bin() / exe("gcov-17.0"sv))));
	}

	TEST_F(toolkit_test, recognizes_gnu_with_triplet) {
		stage("hal9000-lcars-GLaDOS-g++-17"sv, "hal9000-lcars-GLaDOS-g++-17"sv);
		stage("hal9000-lcars-GLaDOS-gcov-17"sv, "hal9000-lcars-GLaDOS-gcov-17"sv);
		// a plain gcov must not be picked for a cross compiler
		stage("hal9000-lcars-GLaDOS-gcov-17"sv, "gcov"sv);
		auto const cfg = make_config(compiler("hal9000-lcars-GLaDOS-g++-17"sv));

		auto const [tk, err] = recognize(cfg);
		ASSERT_TRUE(tk) << err;
		EXPECT_EQ("GNU"sv, tk->label());
		EXPECT_EQ("17.0.1"sv, tk->version());
		EXPECT_NE(std::string::npos,
		          hello(*tk, cfg).find("[gcov] "s + get_u8path(bin() / exe("hal9000-lcars-GLaDOS-gcov-17"sv))));
	}

	TEST_F(toolkit_test, recognizes_llvm) {
		stage("clang++-17"sv, "clang++-17"sv);
		stage("llvm-profdata-17"sv, "llvm-profdata-17"sv);
		stage("llvm-cov-17"sv, "llvm-cov-17"sv);
		auto const cfg = make_config(compiler("clang++-17"sv));

		auto const [tk, err] = recognize(cfg);
		ASSERT_TRUE(tk) << err;
		EXPECT_EQ("LLVM"sv, tk->label());
		EXPECT_EQ("17.0.1"sv, tk->version());
		EXPECT_TRUE(tk->needs_preprocess());

		auto const out = hello(*tk, cfg);
		EXPECT_NE(std::string::npos, out.find("[merge] "s + get_u8path(bin() / exe("llvm-profdata-17"sv)))) << out;
		EXPECT_NE(std::string::npos, out.find("[cov]   "s + get_u8path(bin() / exe("llvm-cov-17"sv)))) << out;
	}

	TEST_F(toolkit_test, does_not_recognize_llvm_18) {
		stage("clang++-18"sv, "clang++-18"sv);
		stage("llvm-profdata-17"sv, "llvm-profdata-18"sv);
		stage("llvm-cov-17"sv, "llvm-cov-18"sv);
		auto const cfg = make_config(compiler("clang++-18"sv));

		auto const [tk, err] = recognize(cfg);
		ASSERT_FALSE(tk) << err;
	}

	TEST_F(toolkit_test, recognizes_msvc) {
		stage("cl.exe"sv, "cl.exe"sv);
		stage("OpenCppCoverage"sv, "OpenCppCoverage"sv);
		// OpenCppCoverage is looked up in its install directory and on the
		// PATH, never next to cl.exe
		path_override path{bin()};
		auto const cfg = make_config(compiler("cl.exe"sv));

		auto const [tk, err] = recognize(cfg);
		ASSERT_TRUE(tk) << err;
		EXPECT_EQ("MSVC"sv, tk->label());
		// mock prints _MSC_VER=1701 and _MSC_FULL_VER=170174656
		EXPECT_EQ("17.01.74656"sv, tk->version());
		EXPECT_FALSE(tk->needs_preprocess());
		EXPECT_TRUE(fs::is_regular_file(cfg.bin_dir / "OpenCppCoverage"sv / "msc_ver.c"sv));
	}

	// ---------------------------------------------------------------------
	// Toolkit sections of .covcollect
	// ---------------------------------------------------------------------

	TEST_F(toolkit_test, llvm_config_without_clang_section) {
		stage("clang++-17"sv, "clang++-17"sv);
		stage("llvm-profdata-17"sv, "llvm-profdata-17"sv);
		stage("llvm-cov-17"sv, "llvm-cov-17"sv);
		dir_.write("project/.covcollect"sv, "[collect]\n\toutput = report.json\n\tinclude = src\n"sv);
		auto const cfg = make_config(compiler("clang++-17"sv));

		auto const [tk, err] = recognize(cfg);
		ASSERT_TRUE(tk) << err;

		auto const out = hello(*tk, cfg);
		EXPECT_NE(std::string::npos, out.find("[data]  "s + get_u8path(cfg.bin_dir / "llvm"sv))) << out;
		EXPECT_NE(std::string::npos, out.find("[raw]   .profraw\n"sv)) << out;
		EXPECT_EQ(std::string::npos, out.find("[exe]"sv)) << out;
	}

	TEST_F(toolkit_test, llvm_config_with_clang_section) {
		stage("clang++-17"sv, "clang++-17"sv);
		stage("llvm-profdata-17"sv, "llvm-profdata-17"sv);
		stage("llvm-cov-17"sv, "llvm-cov-17"sv);
		dir_.write("project/.covcollect"sv,
		           "[collect]\n"
		           "\toutput = report.json\n"
		           "[clang]\n"
		           "\tprofdata = profiles\n"
		           "\traw = .profraw\n"
		           "\texec = apps/*\n"
		           "\tunknown = ignored\n"sv);
		auto const app = dir_.write("project/build/apps/app" EXE_EXT,
		                            "\x7f"
		                            "ELF"sv);
		// shorter than a hash-bang: still an executable
		auto const tiny = dir_.write("project/build/apps/tiny" EXE_EXT, "x"sv);
		// scripts are not instrumented, so are never reported
		dir_.write("project/build/apps/script" EXE_EXT, "#!/bin/sh\n"sv);
		auto const cfg = make_config(compiler("clang++-17"sv));

		auto const [tk, err] = recognize(cfg);
		ASSERT_TRUE(tk) << err;

		auto const out = hello(*tk, cfg);
		EXPECT_NE(std::string::npos, out.find("[raw]   .profraw"sv)) << out;
		EXPECT_NE(std::string::npos, out.find("[data]  "s + get_u8path(cfg.bin_dir / "profiles"sv))) << out;
		EXPECT_NE(std::string::npos, out.find("[exe]"sv)) << out;
		EXPECT_NE(std::string::npos, out.find("   - "s + get_u8path(fs::weakly_canonical(app)))) << out;
		EXPECT_NE(std::string::npos, out.find("   - "s + get_u8path(fs::weakly_canonical(tiny)))) << out;
		EXPECT_EQ(std::string::npos, out.find("script"sv)) << out;
	}

	TEST_F(toolkit_test, msvc_config_without_msvc_section) {
		stage("cl.exe"sv, "cl.exe"sv);
		stage("OpenCppCoverage"sv, "OpenCppCoverage"sv);
		path_override path{bin()};
		dir_.write("project/.covcollect"sv, "[collect]\n\toutput = report.json\n\tinclude = src\n"sv);
		auto const cfg = make_config(compiler("cl.exe"sv));

		auto const [tk, err] = recognize(cfg);
		ASSERT_TRUE(tk) << err;
		EXPECT_TRUE(fs::is_regular_file(cfg.bin_dir / "OpenCppCoverage"sv / "msc_ver.c"sv));

		auto const out = hello(*tk, cfg);
		EXPECT_NE(std::string::npos, out.find("[occ] "s + get_u8path(expected_occ()))) << out;
		EXPECT_NE(std::string::npos, out.find("[filter] cobertura\n"sv)) << out;
		EXPECT_NE(std::string::npos,
		          out.find("[outfile] "s + get_u8path(fs::path{"<bin>"sv} / "OpenCppCoverage"sv / "cobertura.xml"sv)))
		    << out;
	}

	TEST_F(toolkit_test, msvc_config_with_msvc_section) {
		stage("cl.exe"sv, "cl.exe"sv);
		stage("OpenCppCoverage"sv, "OpenCppCoverage"sv);
		// PATH stays empty: only occ-dir leads to the staged copy
		dir_.write("project/.covcollect"sv,
		           "[collect]\n"
		           "\toutput = report.json\n"
		           "[msvc]\n"
		           "\tocc-dir = ../bin\n"
		           "\toutput-dir = occ\n"
		           "\tfilter = html\n"
		           "\toutput = report.xml\n"
		           "\tunknown = ignored\n"sv);
		auto const cfg = make_config(compiler("cl.exe"sv));

		auto const [tk, err] = recognize(cfg);
		ASSERT_TRUE(tk) << err;
		EXPECT_TRUE(fs::is_regular_file(cfg.bin_dir / "occ"sv / "msc_ver.c"sv));

		auto const out = hello(*tk, cfg);
		EXPECT_NE(std::string::npos, out.find("[occ] "s + get_u8path(bin() / exe("OpenCppCoverage"sv)))) << out;
		EXPECT_NE(std::string::npos, out.find("[filter] html\n"sv)) << out;
		EXPECT_NE(std::string::npos,
		          out.find("[outfile] "s + get_u8path(fs::path{"<bin>"sv} / "occ"sv / "report.xml"sv)))
		    << out;
	}

	TEST_F(toolkit_test, msvc_config_with_empty_values) {
		stage("cl.exe"sv, "cl.exe"sv);
		stage("OpenCppCoverage"sv, "OpenCppCoverage"sv);
		path_override path{bin()};
		dir_.write("project/.covcollect"sv,
		           "[msvc]\n"
		           "\tocc-dir =\n"
		           "\toutput-dir =\n"
		           "\tfilter =\n"
		           "\toutput =\n"sv);
		auto const cfg = make_config(compiler("cl.exe"sv));

		auto const [tk, err] = recognize(cfg);
		ASSERT_TRUE(tk) << err;
		// empty values fall back to the defaults
		EXPECT_TRUE(fs::is_regular_file(cfg.bin_dir / "OpenCppCoverage"sv / "msc_ver.c"sv));

		auto const out = hello(*tk, cfg);
		EXPECT_NE(std::string::npos, out.find("[occ] "s + get_u8path(expected_occ()))) << out;
		EXPECT_NE(std::string::npos, out.find("[filter] cobertura\n"sv)) << out;
		EXPECT_NE(std::string::npos,
		          out.find("[outfile] "s + get_u8path(fs::path{"<bin>"sv} / "OpenCppCoverage"sv / "cobertura.xml"sv)))
		    << out;
	}

	// ---------------------------------------------------------------------
	// Cleaning up after previous runs
	// ---------------------------------------------------------------------

	TEST_F(toolkit_test, gnu_clean) {
		stage("hal9000-lcars-GLaDOS-g++-17"sv, "g++"sv);
		stage("hal9000-lcars-GLaDOS-gcov-17"sv, "gcov"sv);
		auto const cfg = make_config(compiler("g++"sv));
		auto const [tk, err] = recognize(cfg);
		ASSERT_TRUE(tk) << err;

		static constexpr std::string_view removed[] = {
		    "project/build/main.gcda"sv,
		    "project/build/lib/src/deep/file.gcda"sv,
		};
		static constexpr std::string_view kept[] = {
		    "project/build/main.gcno"sv,         "project/build/main.o"sv, "project/build/lib/src/deep/file.gcno"sv,
		    "project/build/dir.gcda/keep.txt"sv, "project/outside.gcda"sv, "bin/outside.gcda"sv,
		};
		for (auto const rel : removed)
			dir_.write(rel);
		for (auto const rel : kept)
			dir_.write(rel);

		ASSERT_NO_THROW(tk->clean(cfg));

		for (auto const rel : removed)
			EXPECT_FALSE(fs::exists(dir_ / rel)) << rel;
		for (auto const rel : kept)
			EXPECT_TRUE(fs::exists(dir_ / rel)) << rel;
		// a directory named like a data file is not a data file
		EXPECT_TRUE(fs::is_directory(dir_ / "project/build/dir.gcda"sv));
	}

	TEST_F(toolkit_test, gnu_clean_without_bin_dir) {
		stage("hal9000-lcars-GLaDOS-g++-17"sv, "g++"sv);
		stage("hal9000-lcars-GLaDOS-gcov-17"sv, "gcov"sv);
		auto cfg = make_config(compiler("g++"sv));
		cfg.bin_dir = dir_ / "project/missing"sv;
		auto const [tk, err] = recognize(cfg);
		ASSERT_TRUE(tk) << err;

		ASSERT_NO_THROW(tk->clean(cfg));
		EXPECT_FALSE(fs::exists(cfg.bin_dir));
	}

	TEST_F(toolkit_test, llvm_clean) {
		stage("clang++-17"sv, "clang++-17"sv);
		stage("llvm-profdata-17"sv, "llvm-profdata-17"sv);
		stage("llvm-cov-17"sv, "llvm-cov-17"sv);
		dir_.write("project/.covcollect"sv, "[clang]\n\tprofdata = profiles\n\traw = .profraw\n"sv);
		auto const cfg = make_config(compiler("clang++-17"sv));
		auto const [tk, err] = recognize(cfg);
		ASSERT_TRUE(tk) << err;

		static constexpr std::string_view removed[] = {
		    "project/build/default.profraw"sv,       "project/build/tests/deep/1701.profraw"sv,
		    "project/build/profiles/merged.db"sv,    "project/build/profiles/raw/1701.profraw"sv,
		    "project/build/profiles/leftover.txt"sv,
		};
		static constexpr std::string_view kept[] = {
		    "project/build/default.profdata"sv, "project/build/app"sv,   "project/build/tests/deep/test.o"sv,
		    "project/outside.profraw"sv,        "bin/outside.profraw"sv,
		};
		for (auto const rel : removed)
			dir_.write(rel);
		for (auto const rel : kept)
			dir_.write(rel);

		ASSERT_NO_THROW(tk->clean(cfg));

		for (auto const rel : removed)
			EXPECT_FALSE(fs::exists(dir_ / rel)) << rel;
		for (auto const rel : kept)
			EXPECT_TRUE(fs::exists(dir_ / rel)) << rel;
		// the profile directory is emptied, but stays ready for the next run
		auto const profiles = cfg.bin_dir / "profiles"sv;
		EXPECT_TRUE(fs::is_directory(profiles));
		EXPECT_TRUE(fs::is_empty(profiles));
	}

	// clean() removes "**/*" + raw extension, so without a default for the
	// extension it would remove every single file under bin_dir
	struct default_raw {
		std::string_view name;
		std::string_view covcollect;

		friend std::ostream& operator<<(std::ostream& out, default_raw const& param) { return out << param.name; }
	};

	class toolkit_llvm_default_raw : public toolkit_test, public ::testing::WithParamInterface<default_raw> {};

	TEST_P(toolkit_llvm_default_raw, clean) {
		stage("clang++-17"sv, "clang++-17"sv);
		stage("llvm-profdata-17"sv, "llvm-profdata-17"sv);
		stage("llvm-cov-17"sv, "llvm-cov-17"sv);
		dir_.write("project/.covcollect"sv, GetParam().covcollect);
		auto const cfg = make_config(compiler("clang++-17"sv));
		auto const [tk, err] = recognize(cfg);
		ASSERT_TRUE(tk) << err;
		EXPECT_NE(std::string::npos, hello(*tk, cfg).find("[raw]   .profraw\n"sv));

		static constexpr std::string_view removed[] = {
		    "project/build/default.profraw"sv,
		    "project/build/tests/deep/1701.profraw"sv,
		    "project/build/llvm/merged.db"sv,
		};
		static constexpr std::string_view kept[] = {
		    "project/build/CMakeCache.txt"sv,
		    "project/build/app"sv,
		    "project/build/tests/deep/test.o"sv,
		    "project/build/tests/deep/1701.raw"sv,
		};
		for (auto const rel : removed)
			dir_.write(rel);
		for (auto const rel : kept)
			dir_.write(rel);

		ASSERT_NO_THROW(tk->clean(cfg));

		for (auto const rel : removed)
			EXPECT_FALSE(fs::exists(dir_ / rel)) << rel;
		for (auto const rel : kept)
			EXPECT_TRUE(fs::exists(dir_ / rel)) << rel;
	}

	static default_raw const default_raw_configs[] = {
	    {"no_clang_section"sv, "[collect]\n\toutput = report.json\n"sv},
	    {"no_raw"sv, "[clang]\n\tprofdata = llvm\n"sv},
	    {"empty_raw"sv, "[clang]\n\traw =\n"sv},
	};

	INSTANTIATE_TEST_SUITE_P(configs,
	                         toolkit_llvm_default_raw,
	                         ::testing::ValuesIn(default_raw_configs),
	                         [](auto const& info) { return std::string{info.param.name}; });

	TEST_F(toolkit_test, llvm_clean_without_bin_dir) {
		stage("clang++-17"sv, "clang++-17"sv);
		stage("llvm-profdata-17"sv, "llvm-profdata-17"sv);
		stage("llvm-cov-17"sv, "llvm-cov-17"sv);
		dir_.write("project/.covcollect"sv, "[clang]\n\traw = .profraw\n"sv);
		auto cfg = make_config(compiler("clang++-17"sv));
		cfg.bin_dir = dir_ / "project/missing"sv;
		auto const [tk, err] = recognize(cfg);
		ASSERT_TRUE(tk) << err;

		ASSERT_NO_THROW(tk->clean(cfg));
		EXPECT_TRUE(fs::is_directory(cfg.bin_dir / "llvm"sv));
	}

	TEST_F(toolkit_test, msvc_clean) {
		stage("cl.exe"sv, "cl.exe"sv);
		stage("OpenCppCoverage"sv, "OpenCppCoverage"sv);
		path_override path{bin()};
		auto const cfg = make_config(compiler("cl.exe"sv));
		auto const [tk, err] = recognize(cfg);
		ASSERT_TRUE(tk) << err;

		dir_.write("project/build/OpenCppCoverage/cobertura.xml"sv, "<coverage/>"sv);
		dir_.write("project/build/OpenCppCoverage/other.xml"sv, "<coverage/>"sv);
		dir_.write("project/build/cobertura.xml"sv, "<coverage/>"sv);

		ASSERT_NO_THROW(tk->clean(cfg));

		EXPECT_FALSE(fs::exists(cfg.bin_dir / "OpenCppCoverage/cobertura.xml"sv));
		EXPECT_TRUE(fs::exists(cfg.bin_dir / "OpenCppCoverage/other.xml"sv));
		EXPECT_TRUE(fs::exists(cfg.bin_dir / "OpenCppCoverage/msc_ver.c"sv));
		EXPECT_TRUE(fs::exists(cfg.bin_dir / "cobertura.xml"sv));
	}

	TEST_F(toolkit_test, msvc_clean_configured_output) {
		stage("cl.exe"sv, "cl.exe"sv);
		stage("OpenCppCoverage"sv, "OpenCppCoverage"sv);
		path_override path{bin()};
		dir_.write("project/.covcollect"sv, "[msvc]\n\toutput-dir = occ\n\toutput = other.xml\n"sv);
		auto const cfg = make_config(compiler("cl.exe"sv));
		auto const [tk, err] = recognize(cfg);
		ASSERT_TRUE(tk) << err;

		dir_.write("project/build/occ/cobertura.xml"sv, "<coverage/>"sv);
		dir_.write("project/build/occ/other.xml"sv, "<coverage/>"sv);
		dir_.write("project/build/OpenCppCoverage/other.xml"sv, "<coverage/>"sv);

		ASSERT_NO_THROW(tk->clean(cfg));

		EXPECT_FALSE(fs::exists(cfg.bin_dir / "occ/other.xml"sv));
		EXPECT_TRUE(fs::exists(cfg.bin_dir / "occ/cobertura.xml"sv));
		EXPECT_TRUE(fs::exists(cfg.bin_dir / "OpenCppCoverage/other.xml"sv));
	}

	TEST_F(toolkit_test, msvc_clean_html_output) {
		stage("cl.exe"sv, "cl.exe"sv);
		stage("OpenCppCoverage"sv, "OpenCppCoverage"sv);
		path_override path{bin()};
		dir_.write("project/.covcollect"sv, "[msvc]\n\tfilter = html\n\toutput = html\n"sv);
		auto const cfg = make_config(compiler("cl.exe"sv));
		auto const [tk, err] = recognize(cfg);
		ASSERT_TRUE(tk) << err;

		// the html export is a directory, not a single file
		dir_.write("project/build/OpenCppCoverage/html/index.html"sv, "<html/>"sv);
		dir_.write("project/build/OpenCppCoverage/html/Modules/app.html"sv, "<html/>"sv);
		dir_.write("project/build/OpenCppCoverage/cobertura.xml"sv, "<coverage/>"sv);

		ASSERT_NO_THROW(tk->clean(cfg));

		EXPECT_FALSE(fs::exists(cfg.bin_dir / "OpenCppCoverage/html"sv));
		EXPECT_TRUE(fs::exists(cfg.bin_dir / "OpenCppCoverage/cobertura.xml"sv));
	}

	TEST_F(toolkit_test, msvc_clean_without_output_dir) {
		stage("cl.exe"sv, "cl.exe"sv);
		stage("OpenCppCoverage"sv, "OpenCppCoverage"sv);
		path_override path{bin()};
		auto const cfg = make_config(compiler("cl.exe"sv));
		auto const [tk, err] = recognize(cfg);
		ASSERT_TRUE(tk) << err;

		// recognition left msc_ver.c behind; start from no OpenCppCoverage dir at all
		std::error_code ec{};
		fs::remove_all(cfg.bin_dir / "OpenCppCoverage"sv, ec);
		ASSERT_FALSE(ec) << ec.message();

		ASSERT_NO_THROW(tk->clean(cfg));
		EXPECT_FALSE(fs::exists(cfg.bin_dir / "OpenCppCoverage"sv));
		EXPECT_TRUE(fs::is_directory(cfg.bin_dir));
	}

	TEST_F(toolkit_test, msvc_clean_without_bin_dir) {
		stage("cl.exe"sv, "cl.exe"sv);
		stage("OpenCppCoverage"sv, "OpenCppCoverage"sv);
		path_override path{bin()};
		auto const cfg = make_config(compiler("cl.exe"sv));
		auto const [tk, err] = recognize(cfg);
		ASSERT_TRUE(tk) << err;

		std::error_code ec{};
		fs::remove_all(cfg.bin_dir, ec);
		ASSERT_FALSE(ec) << ec.message();

		ASSERT_NO_THROW(tk->clean(cfg));
		EXPECT_FALSE(fs::exists(cfg.bin_dir));
	}

	// ---------------------------------------------------------------------
	// Microsoft.CodeCoverage.Console
	// ---------------------------------------------------------------------

	class toolkit_ms_coverage : public toolkit_test {
	protected:
		static constexpr auto config_text =
		    "[msvc]\n"
		    "\tcoverage-tool = ../bin/coverage-tool.exe\n"
		    "\tocc-dir = ../empty-path\n"
		    "\texec = app\n"
		    "\texec = test/*\n"sv;

		config prepare(bool with_tool = true, std::string_view text = config_text) {
			stage("cl.exe"sv, "cl.exe"sv);
			dir_.write("project/.covcollect"sv, text);
			if (with_tool) stage("Microsoft.CodeCoverage.Console.exe"sv, "coverage-tool.exe"sv);
			auto cfg = make_config(compiler("cl.exe"sv));
			cfg.include.push_back("src"sv);
			return cfg;
		}

		fs::path program(std::string_view name, std::string_view contents = "original"sv) const {
			return dir_.write("project/build/" + exe(name), contents);
		}

		static std::pair<int, std::string> observe(toolkit const& tk, config const& cfg) {
			char arg[] = "a \"b\" c\\";
			char* args[] = {arg, nullptr};
			::testing::internal::CaptureStderr();
			auto const ret = tk.observe(cfg, "observed-app"sv, {1, args});
			return {ret, ::testing::internal::GetCapturedStderr()};
		}

		static config with_output(config cfg, temp_dir const& dir, std::string_view output) {
			dir.write("project/.covcollect"sv, fmt::format("{}\toutput = {}\n", config_text, output));
			return cfg;
		}

		static std::pair<int, std::string> load(toolkit& tk, config const& cfg) {
			::testing::internal::CaptureStderr();
			report cvg{cfg};
			auto const ret = tk.report(cfg, cvg);
			return {ret, ::testing::internal::GetCapturedStderr()};
		}

		static std::string contents(fs::path const& path) {
			std::ifstream in{path, std::ios::binary};
			return {std::istreambuf_iterator<char>{in}, std::istreambuf_iterator<char>{}};
		}
	};

	TEST_F(toolkit_ms_coverage, hello) {
		auto const cfg = prepare();
		auto const [tk, err] = recognize(cfg);
		ASSERT_TRUE(tk) << err;

		auto const out = hello(*tk, cfg);
		EXPECT_NE(std::string::npos, out.find("[coverage] "s + get_u8path(bin() / "coverage-tool.exe"sv))) << out;
		EXPECT_NE(std::string::npos,
		          out.find("[outfile] "s + get_u8path(fs::path{"<bin>"sv} / "CodeCoverage"sv / "cobertura.xml"sv)))
		    << out;
		EXPECT_EQ(std::string::npos, out.find("[occ]"sv)) << out;
	}

	TEST_F(toolkit_ms_coverage, observe) {
		auto const cfg = prepare();
		auto const app = program("app"sv);
		auto const test = program("test/app-test"sv);
		program("other"sv);
		auto const output = dir_.write("project/build/CodeCoverage/cobertura.xml"sv, "<coverage/>"sv);
		auto const [tk, err] = recognize(cfg);
		ASSERT_TRUE(tk) << err;

		auto const functions = dir_.write("project/build/CodeCoverage/cobertura.functions.xml"sv, "old"sv);
		auto const settings = cfg.bin_dir / "CodeCoverage"sv / "coverage.config"sv;
		auto const [ret, out] = observe(*tk, cfg);
		// the exit code of the tool
		EXPECT_EQ(7, ret);
		EXPECT_EQ(
		    "Inside Microsoft.CodeCoverage.Console mock\n"
		    "telemetry opt-out: 1\n"
		    "arguments:\n"
		    "  - collect\n"
		    "  - --nologo\n"
		    "  - --settings\n"
		    "  - "s +
		        get_u8path(settings) +
		        "\n"
		        "  - --output-format\n"
		        "  - xml\n"
		        "  - --output\n"
		        "  - " +
		        get_u8path(functions) +
		        "\n"
		        "  - --include-files\n"
		        "  - " +
		        get_u8path(app) +
		        "\n"
		        "  - --include-files\n"
		        "  - " +
		        get_u8path(test) +
		        "\n"
		        "  - --\n"
		        "  - observed-app\n"
		        "  - a \\\"b\\\" c\\\\\n"
		        "Inside Microsoft.CodeCoverage.Console mock\n"
		        "telemetry opt-out: 1\n"
		        "arguments:\n"
		        "  - merge\n"
		        "  - --nologo\n"
		        "  - --disable-console-output\n"
		        "  - --output-format\n"
		        "  - cobertura\n"
		        "  - --output\n"
		        "  - " +
		        get_u8path(output) +
		        "\n"
		        "  - " +
		        get_u8path(functions) + "\n",
		    without_cr(out));
		EXPECT_EQ("<results/>"sv, contents(functions));
		EXPECT_EQ("<coverage/>"sv, contents(output));
		EXPECT_EQ(ms_coverage::settings(cfg), contents(settings));
	}

	TEST_F(toolkit_ms_coverage, observe_without_output) {
		auto const cfg = with_output(prepare(), dir_, "no-output.xml"sv);
		program("app"sv);
		// must not be taken for the current one
		auto const output = dir_.write("project/build/CodeCoverage/no-output.xml"sv, "<coverage/>"sv);
		auto const functions = dir_.write("project/build/CodeCoverage/no-output.functions.xml"sv, "<results/>"sv);
		auto const [tk, err] = recognize(cfg);
		ASSERT_TRUE(tk) << err;

		auto const [ret, out] = observe(*tk, cfg);
		EXPECT_EQ(7, ret);
		EXPECT_EQ(std::string::npos, out.find("  - merge"sv)) << out;
		EXPECT_FALSE(fs::exists(output));
		EXPECT_FALSE(fs::exists(functions));
	}

	TEST_F(toolkit_ms_coverage, observe_with_failed_merge) {
		auto const cfg = with_output(prepare(), dir_, "no-merge.xml"sv);
		program("app"sv);
		auto const [tk, err] = recognize(cfg);
		ASSERT_TRUE(tk) << err;

		auto const [ret, out] = observe(*tk, cfg);
		// the exit code of the observed command is more important
		EXPECT_EQ(7, ret);
		EXPECT_NE(std::string::npos, out.find("[msvc] cannot convert "sv)) << out;
	}

	TEST_F(toolkit_ms_coverage, observe_known_extensions) {
		auto const cfg = prepare(true,
		                         "[msvc]\n"
		                         "\tcoverage-tool = ../bin/coverage-tool.exe\n"
		                         "\texec = app\n"
		                         "\texec = lib.dll\n"
		                         "\texec = pkg/*.pyd\n"
		                         "\texec = pkg/*.so\n"
		                         "\texec = pkg/*.node\n"
		                         "\tknown-extension = pyd\n"
		                         "\tknown-extension = .SO\n"
		                         "\tknown-extension = dll\n"sv);
		auto const app = program("app"sv);
		auto const mod = dir_.write("project/build/pkg/__init__.cp314-win_amd64.pyd"sv, "original"sv);
		auto const plain = dir_.write("project/build/pkg/no-profile.so"sv, "original"sv);
		auto const lib = dir_.write("project/build/lib.dll"sv, "original"sv);
#ifdef _WIN32
		// not a known extension, so the pattern is for *.node.exe
		auto const unknown = dir_.write("project/build/pkg/addon.node"sv, "original"sv);
#endif
		auto const [tk, err] = recognize(cfg);
		ASSERT_TRUE(tk) << err;

		auto const [ret, raw] = observe(*tk, cfg);
		auto const out = without_cr(raw);
		EXPECT_EQ(7, ret);

		// instrumented first, one by one...
		auto const collect = out.find("  - collect\n"sv);
		ASSERT_NE(std::string::npos, collect) << out;
		for (auto const& path : {mod, plain}) {
			auto const pos = out.find("\n  - "s + get_u8path(path) + "\n"s);
			EXPECT_LT(pos, collect) << out;
			// ...and still listed for the report
			EXPECT_NE(std::string::npos, out.find("  - --include-files\n  - "s + get_u8path(path) + "\n"s, collect))
			    << out;
		}
		// `collect` takes care of these
		for (auto const& path : {app, lib}) {
			EXPECT_EQ(std::string::npos, out.substr(0, collect).find(get_u8path(path))) << out;
			EXPECT_NE(std::string::npos, out.find("  - --include-files\n  - "s + get_u8path(path) + "\n"s, collect))
			    << out;
		}
#ifdef _WIN32
		EXPECT_EQ(std::string::npos, out.find(get_u8path(unknown))) << out;
#endif

		// all in the same session
		constexpr auto option = "  - --session-id\n"sv;
		std::vector<std::string> sessions{};
		for (auto pos = out.find(option); pos != std::string::npos; pos = out.find(option, pos + 1)) {
			auto const start = pos + option.size();
			sessions.push_back(out.substr(start, out.find('\n', start) - start));
		}
		ASSERT_EQ(3u, sessions.size()) << out;
		EXPECT_EQ(sessions[0], sessions[1]);
		EXPECT_EQ(sessions[0], sessions[2]);

		EXPECT_EQ(std::string::npos, out.find("cannot instrument "s + get_u8path(mod))) << out;
		EXPECT_NE(std::string::npos, out.find("[msvc] cannot instrument "s + get_u8path(plain))) << out;

		// the tool does not bring them back
		EXPECT_EQ("original"sv, contents(mod));
		EXPECT_EQ("original"sv, contents(plain));
		auto orig = mod;
		EXPECT_FALSE(fs::exists(orig += ".orig"sv));
	}

	TEST_F(toolkit_ms_coverage, observe_without_programs) {
		auto const cfg = prepare();
		program("other"sv);
		auto const [tk, err] = recognize(cfg);
		ASSERT_TRUE(tk) << err;

		auto const [ret, out] = observe(*tk, cfg);
		EXPECT_EQ(1, ret);
		EXPECT_EQ("[msvc] nothing to observe, no program matches msvc.exec\n"sv, without_cr(out));
	}

	TEST_F(toolkit_ms_coverage, observe_without_tool) {
		auto const cfg = prepare(false);
		program("app"sv);
		stage("ctest"sv, "observed-app"sv);
		path_override path{bin()};
		auto const [tk, err] = recognize(cfg);
		ASSERT_TRUE(tk) << err;

		auto const [ret, out] = observe(*tk, cfg);
		EXPECT_EQ(0, ret);
		EXPECT_TRUE(without_cr(out).starts_with("[msvc] "s + get_u8path(bin() / "coverage-tool.exe"sv) +
		                                        " not found, trying OpenCppCoverage\n"
		                                        "[msvc] OpenCppCoverage not found, running without coverage\n"
		                                        "Inside observable"))
		    << out;
		EXPECT_TRUE(fs::exists(cfg.bin_dir / "OpenCppCoverage"sv / "msc_ver.c"sv));
	}

	TEST_F(toolkit_ms_coverage, observe_with_unwritable_settings) {
		auto const cfg = prepare();
		program("app"sv);
		dir_.mkdir("project/build/CodeCoverage/coverage.config"sv);
		auto const [tk, err] = recognize(cfg);
		ASSERT_TRUE(tk) << err;

		auto const [ret, out] = observe(*tk, cfg);
		EXPECT_EQ(1, ret);
		EXPECT_NE(std::string::npos, out.find("[msvc] cannot write "sv)) << out;
	}

	TEST_F(toolkit_ms_coverage, clean_restores_programs) {
		auto const cfg = prepare();
		auto const instrumented = "uses " + ms_coverage::runtime_name("64"sv);
		auto const killed = program("app"sv, instrumented);
		auto const rebuilt = program("test/rebuilt"sv, "new version"sv);
		auto const untouched = program("test/untouched"sv, instrumented);
		// killed before the original was put aside
		auto const early = program("test/early"sv);
		auto early_pdb = early;
		std::ofstream{early_pdb.replace_extension(".instr.pdb"sv), std::ios::binary} << "pdb";
		auto const orig = [](fs::path path) { return path += ".orig"sv; };
		for (auto const& path : {killed, rebuilt}) {
			std::ofstream{orig(path), std::ios::binary} << "original";
			auto pdb = path;
			std::ofstream{pdb.replace_extension(".instr.pdb"sv), std::ios::binary} << "pdb";
			std::ofstream{path.parent_path() / ms_coverage::runtime_name("64"sv), std::ios::binary} << "dll";
		}
		auto const output = dir_.write("project/build/CodeCoverage/cobertura.xml"sv, "<coverage/>"sv);
		auto const functions = dir_.write("project/build/CodeCoverage/cobertura.functions.xml"sv, "<results/>"sv);
		auto const [tk, err] = recognize(cfg);
		ASSERT_TRUE(tk) << err;

		tk->clean(cfg);

		EXPECT_FALSE(fs::exists(output));
		EXPECT_FALSE(fs::exists(functions));
		EXPECT_EQ("original"sv, contents(killed));
		EXPECT_EQ("new version"sv, contents(rebuilt));
		EXPECT_EQ(instrumented, contents(untouched));
		EXPECT_EQ("original"sv, contents(early));
		EXPECT_FALSE(fs::exists(early_pdb));
		for (auto const& path : {killed, rebuilt}) {
			EXPECT_FALSE(fs::exists(orig(path)));
			auto pdb = path;
			EXPECT_FALSE(fs::exists(pdb.replace_extension(".instr.pdb"sv)));
			EXPECT_FALSE(fs::exists(path.parent_path() / ms_coverage::runtime_name("64"sv)));
		}
	}

	TEST_F(toolkit_ms_coverage, report) {
		auto const cfg = prepare();
		auto const [tk, err] = recognize(cfg);
		ASSERT_TRUE(tk) << err;

		auto const [missing_ret, missing_out] = load(*tk, cfg);
		EXPECT_EQ(1, missing_ret);
		EXPECT_NE(std::string::npos, missing_out.find("[msvc] cannot read "sv)) << missing_out;

		dir_.write("project/build/CodeCoverage/cobertura.xml"sv, "<coverage><packages/></coverage>"sv);
		auto const [empty_ret, empty_out] = load(*tk, cfg);
		EXPECT_EQ(1, empty_ret);
		EXPECT_NE(std::string::npos, empty_out.find("linked with /PROFILE?"sv)) << empty_out;

		// this tool uses absolute paths and has no <sources>
		auto const source = get_u8path(dir_.write("project/src/a.cc"sv, "int main() {}\n"sv));
		dir_.write("project/build/CodeCoverage/cobertura.xml"sv,
		           "<coverage><packages><package><classes><class filename=\"" + source +
		               "\"><methods/><lines><line number=\"1\" hits=\"1\" branch=\"False\"/></lines>"
		               "</class></classes></package></packages></coverage>");
		auto const [ret, out] = load(*tk, cfg);
		EXPECT_EQ(0, ret);
		EXPECT_EQ(""sv, out);
	}

	TEST_F(toolkit_ms_coverage, report_functions_once) {
		auto const cfg = prepare();
		auto const [tk, err] = recognize(cfg);
		ASSERT_TRUE(tk) << err;

		auto const source = get_u8path(dir_.write("project/src/a.cc"sv, "int main() {}\n"sv));
		dir_.write("project/build/CodeCoverage/cobertura.xml"sv,
		           "<coverage><packages><package><classes><class filename=\"" + source +
		               "\"><methods><method name=\"main\"><lines><line number=\"1\" hits=\"1\"/></lines></method>"
		               "</methods><lines><line number=\"1\" hits=\"1\"/></lines>"
		               "</class></classes></package></packages></coverage>");

		auto const count = [&, &tk = tk] {
			report cvg{cfg};
			EXPECT_EQ(0, tk->report(cfg, cvg));
			cvg.post_process();
			auto const stats = cvg.summary();
			EXPECT_EQ(1u, stats.lines.relevant);
			EXPECT_EQ(1u, stats.lines.visited);
			return stats.functions.relevant;
		};
		EXPECT_EQ(1u, count());

		dir_.write("project/build/CodeCoverage/cobertura.functions.xml"sv,
		           "<results><modules><module name=\"app.exe\"><functions><function id=\"4096\" name=\"main\"><ranges>"
		           "<range source_id=\"0\" start_line=\"1\" end_line=\"1\" covered=\"yes\"/></ranges></function>"
		           "</functions><source_files><source_file id=\"0\" path=\"" +
		               source + "\"/></source_files></module></modules></results>");
		EXPECT_EQ(1u, count());

		// broken, so back to Cobertura
		dir_.write("project/build/CodeCoverage/cobertura.functions.xml"sv, "<results><modules>"sv);
		EXPECT_EQ(1u, count());
	}

	TEST(ms_coverage, escape_argument) {
		EXPECT_EQ(""sv, ms_coverage::escape_argument(""sv));
		EXPECT_EQ("a b"sv, ms_coverage::escape_argument("a b"sv));
		EXPECT_EQ(R"(c:\dir\name)"sv, ms_coverage::escape_argument(R"(c:\dir\name)"sv));
		EXPECT_EQ(R"(c:\dir\\)"sv, ms_coverage::escape_argument(R"(c:\dir\)"sv));
		EXPECT_EQ(R"(\"q\")"sv, ms_coverage::escape_argument(R"("q")"sv));
		EXPECT_EQ(R"(a\\\"b)"sv, ms_coverage::escape_argument(R"(a\"b)"sv));
	}

	TEST(ms_coverage, settings) {
		config cfg{};
		cfg.src_dir = "/root <&>"sv;
		EXPECT_EQ(std::string::npos, ms_coverage::settings(cfg).find("<Include>"sv));

		cfg.include = {"libs/c++filt"sv, "."sv};
		auto const text = ms_coverage::settings(cfg);
		EXPECT_NE(std::string::npos, text.find(R"(root\ &lt;&amp;&gt;)"sv)) << text;
		EXPECT_NE(std::string::npos, text.find(R"(c\+\+filt([\\/].*)?$</Source>)"sv)) << text;
	}

	// ---------------------------------------------------------------------
	// Compilers no toolkit understands
	// ---------------------------------------------------------------------

	TEST_F(toolkit_test, unknown_compiler) {
		// prints "1701", which is neither a GCC nor a Clang banner
		stage("cl.exe"sv, "cc"sv);
		stage("hal9000-lcars-GLaDOS-gcov-17"sv, "gcov"sv);
		stage("llvm-profdata-17"sv, "llvm-profdata"sv);
		stage("llvm-cov-17"sv, "llvm-cov"sv);

		auto const [tk, err] = recognize(make_config(compiler("cc"sv)));
		EXPECT_FALSE(tk);
		EXPECT_NE(std::string::npos, err.find("could not find toolkit compatible with the compiler"sv)) << err;
		EXPECT_NE(std::string::npos, err.find("first line: `1701`"sv)) << err;
	}

	TEST_F(toolkit_test, silent_compiler) {
		// echoes its (empty) stdin, so --version prints nothing at all
		stage("echo-input"sv, "c++"sv);

		auto const [tk, err] = recognize(make_config(compiler("c++"sv)));
		EXPECT_FALSE(tk);
		EXPECT_NE(std::string::npos, err.find("could not find toolkit compatible with the compiler"sv)) << err;
		EXPECT_EQ(std::string::npos, err.find("first line:"sv)) << err;
	}

	TEST_F(toolkit_test, missing_compiler) {
		auto const [tk, err] = recognize(make_config(compiler("g++"sv)));
		EXPECT_FALSE(tk) << tk->label();
	}

	// ---------------------------------------------------------------------
	// Recognized compiler, broken installation
	// ---------------------------------------------------------------------

	TEST_F(toolkit_test, gnu_without_gcov) {
		stage("hal9000-lcars-GLaDOS-g++-17"sv, "g++"sv);

		auto const [tk, err] = recognize(make_config(compiler("g++"sv)));
		EXPECT_FALSE(tk);
		EXPECT_NE(std::string::npos, err.find("[gcc] cannot configure the toolkit"sv)) << err;
	}

	TEST_F(toolkit_test, gnu_triplet_without_triplet_gcov) {
		stage("hal9000-lcars-GLaDOS-g++-17"sv, "hal9000-lcars-GLaDOS-g++-17"sv);
		stage("hal9000-lcars-GLaDOS-gcov-17"sv, "gcov"sv);

		auto const [tk, err] = recognize(make_config(compiler("hal9000-lcars-GLaDOS-g++-17"sv)));
		EXPECT_FALSE(tk);
		EXPECT_NE(std::string::npos, err.find("[gcc] cannot configure the toolkit"sv)) << err;
	}

	TEST_F(toolkit_test, llvm_without_profdata) {
		stage("clang++-17"sv, "clang++-17"sv);
		stage("llvm-cov-17"sv, "llvm-cov-17"sv);

		auto const [tk, err] = recognize(make_config(compiler("clang++-17"sv)));
		EXPECT_FALSE(tk);
		EXPECT_NE(std::string::npos, err.find("[clang] cannot configure the toolkit"sv)) << err;
	}

	TEST_F(toolkit_test, llvm_without_cov) {
		stage("clang++-17"sv, "clang++-17"sv);
		stage("llvm-profdata-17"sv, "llvm-profdata-17"sv);

		auto const [tk, err] = recognize(make_config(compiler("clang++-17"sv)));
		EXPECT_FALSE(tk);
		EXPECT_NE(std::string::npos, err.find("[clang] cannot configure the toolkit"sv)) << err;
	}

	TEST_F(toolkit_test, msvc_without_occ) {
		stage("cl.exe"sv, "cl.exe"sv);
		// keeps a copy installed on this machine out of the picture
		dir_.write("project/.covcollect"sv, "[msvc]\n\tocc-dir = ../empty-path\n"sv);

		// without OpenCppCoverage, observe() runs the app as-is and report() still reads the XML
		auto const cfg = make_config(compiler("cl.exe"sv));
		auto const [tk, err] = recognize(cfg);
		ASSERT_TRUE(tk) << err;
		EXPECT_EQ("MSVC"sv, tk->label());
		EXPECT_EQ(std::string::npos, err.find("[msvc] cannot configure the toolkit"sv)) << err;
		auto const out = hello(*tk, cfg);
		EXPECT_NE(std::string::npos, out.find("  [occ] <not found>\n"sv)) << out;
	}

	TEST_F(toolkit_test, msvc_missing_cl) {
		// cl.exe is matched by name alone, before anything runs it
		stage("OpenCppCoverage"sv, "OpenCppCoverage"sv);
		path_override path{bin()};

		auto const [tk, err] = recognize(make_config(compiler("cl.exe"sv)));
		EXPECT_FALSE(tk);
		EXPECT_NE(std::string::npos, err.find("[msvc] cannot configure the toolkit"sv)) << err;
	}

	TEST_F(toolkit_test, msvc_silent_cl) {
		// a cl.exe that succeeds, but does not report any _MSC_VER
		stage("echo-input"sv, "cl.exe"sv);
		stage("OpenCppCoverage"sv, "OpenCppCoverage"sv);
		path_override path{bin()};

		auto const [tk, err] = recognize(make_config(compiler("cl.exe"sv)));
		EXPECT_FALSE(tk) << tk->version();
		EXPECT_NE(std::string::npos, err.find("[msvc] cannot configure the toolkit"sv)) << err;
	}

	TEST_F(toolkit_test, msvc_unwritable_bin_dir) {
		stage("cl.exe"sv, "cl.exe"sv);
		stage("OpenCppCoverage"sv, "OpenCppCoverage"sv);
		path_override path{bin()};
		auto cfg = make_config(compiler("cl.exe"sv));
		// a file where a directory is expected: nothing can be created below it
		cfg.bin_dir = dir_.write("project/blocker"sv, "not a directory"sv) / "build"sv;

		auto const [tk, err] = recognize(cfg);
		EXPECT_FALSE(tk);
		EXPECT_NE(std::string::npos, err.find("[msvc] cannot configure the toolkit"sv)) << err;
	}

	// ---------------------------------------------------------------------
	// Version banners, as printed by real compilers
	// ---------------------------------------------------------------------

	struct banner {
		std::string_view name;
		std::string_view first_line;
		std::string_view label{};
		std::string_view version{};

		friend std::ostream& operator<<(std::ostream& out, banner const& param) { return out << param.name; }
	};

	class toolkit_banner : public toolkit_test, public ::testing::WithParamInterface<banner> {};

	TEST_P(toolkit_banner, select) {
		auto const& param = GetParam();
		for (auto const tool :
		     {"gcov"sv, "x86_64-linux-gnu-gcov"sv, "x86_64-w64-mingw32-gcov"sv, "llvm-profdata"sv, "llvm-cov"sv}) {
			stage("hal9000-lcars-GLaDOS-gcov-17"sv, tool);
		}
		// never started: the banner is given; the toolkits only need the
		// compiler's directory to look for their tools in
		auto const cfg = make_config(compiler("compiler"sv));
		std::string_view const lines[] = {param.first_line, "second line"sv};

		::testing::internal::CaptureStderr();
		std::unique_ptr<toolkit> tk{};
		for (auto factory : {gnu, llvm}) {
			tk = factory(cfg, std::span<std::string_view const>{lines});
			if (tk) break;
		}
		auto const err = ::testing::internal::GetCapturedStderr();

		if (param.label.empty()) {
			EXPECT_FALSE(tk) << tk->label() << ' ' << tk->version();
			return;
		}
		ASSERT_TRUE(tk) << err;
		EXPECT_EQ(param.label, tk->label());
		EXPECT_EQ(param.version, tk->version());
	}

	static banner const banners[] = {
	    {"gcc_alpine"sv, "g++ (GCC) 13.1.1 20230429"sv, "GNU"sv, "13.1.1"sv},
	    {"gcc_ubuntu"sv, "g++ (Ubuntu 12.1.0-2ubuntu1~22.04) 12.1.0"sv, "GNU"sv, "12.1.0"sv},
	    {"gcc_msys2"sv, "g++.exe (Rev7, Built by MSYS2 project) 13.1.0"sv, "GNU"sv, "13.1.0"sv},
	    {"gcc_versioned"sv, "g++-13 (Ubuntu 13.2.0-23ubuntu4) 13.2.0"sv, "GNU"sv, "13.2.0"sv},
	    {"gcc_triplet"sv, "x86_64-linux-gnu-g++-13 (Ubuntu 13.2.0-23ubuntu4) 13.2.0"sv, "GNU"sv, "13.2.0"sv},
	    {"gcc_triplet_exe"sv, "x86_64-w64-mingw32-g++.exe (Rev2, Built by MSYS2 project) 13.2.0"sv, "GNU"sv,
	     "13.2.0"sv},
	    {"clang"sv, "clang version 17.0.1"sv, "LLVM"sv, "17.0.1"sv},
	    {"clang_ubuntu"sv, "Ubuntu clang version 18.1.3 (1ubuntu1)"sv, "LLVM"sv, "18.1.3"sv},
	    {"clang_apple"sv, "Apple clang version 15.0.0 (clang-1500.3.9.4)"sv, "LLVM"sv, "15.0.0"sv},
	    {"clang_homebrew"sv, "Homebrew clang version 17.0.6"sv, "LLVM"sv, "17.0.6"sv},
	    {"empty"sv, ""sv},
	    {"c_compiler"sv, "gcc (GCC) 13.1.1 20230429"sv},
	    {"msvc_banner"sv, "Microsoft (R) C/C++ Optimizing Compiler Version 19.38.33133 for x64"sv},
	    {"not_a_banner"sv, "1701"sv},
	};

	INSTANTIATE_TEST_SUITE_P(banners, toolkit_banner, ::testing::ValuesIn(banners), [](auto const& info) {
		return std::string{info.param.name};
	});

	// ---------------------------------------------------------------------
	// Reporting through tools that fail, or that print nonsense
	// ---------------------------------------------------------------------

	namespace {
		struct report_run {
			int ret;
			std::string err;
			unsigned files;
		};

		report_run run_report(toolkit& tk, config const& cfg) {
			report cvg{cfg};
			::testing::internal::CaptureStderr();
			auto const ret = tk.report(cfg, cvg);
			auto err = ::testing::internal::GetCapturedStderr();
			cvg.post_process();
			return {ret, std::move(err), cvg.summary().lines_total};
		}
	}  // namespace

	TEST_F(toolkit_test, gnu_report_gcov_fails) {
		stage("hal9000-lcars-GLaDOS-g++-17"sv, "g++"sv);
		stage("failing-tool"sv, "gcov"sv);
		dir_.write("project/build/main.gcno"sv);
		auto const cfg = make_config(compiler("g++"sv));
		auto const [tk, err] = recognize(cfg);
		ASSERT_TRUE(tk) << err;

		auto const [ret, out, files] = run_report(*tk, cfg);
		EXPECT_EQ(3, ret);
		// gcov's stderr is shown only when it fails
		EXPECT_NE(std::string::npos, out.find("simulated failure"sv)) << out;
	}

	TEST_F(toolkit_test, llvm_report_llvm_cov_fails) {
		stage("clang++-17"sv, "clang++-17"sv);
		stage("llvm-profdata-17"sv, "llvm-profdata-17"sv);
		stage("failing-tool"sv, "llvm-cov-17"sv);
		dir_.write("project/.covcollect"sv, "[clang]\n\texec = app\n"sv);
		dir_.write("project/build/" + exe("app"sv));
		auto const cfg = make_config(compiler("clang++-17"sv));
		auto const [tk, err] = recognize(cfg);
		ASSERT_TRUE(tk) << err;

		auto const [ret, out, files] = run_report(*tk, cfg);
		EXPECT_EQ(3, ret);
		EXPECT_NE(std::string::npos, out.find("simulated failure"sv)) << out;
	}

	struct llvm_export {
		std::string_view name;
		// what the llvm-cov mock prints for the executable, see extras/tests/mock_replay.hh
		std::string_view json;
		int expected;
		// files with coverage the report keeps
		unsigned files{0};
	};

	class toolkit_llvm_export : public toolkit_test, public ::testing::WithParamInterface<llvm_export> {};

	TEST_P(toolkit_llvm_export, report) {
		auto const& [_, json, expected, expected_files] = GetParam();
		stage("clang++-17"sv, "clang++-17"sv);
		stage("llvm-profdata-17"sv, "llvm-profdata-17"sv);
		stage("llvm-cov-17"sv, "llvm-cov-17"sv);
		dir_.write("project/.covcollect"sv, "[clang]\n\texec = app\n"sv);
		dir_.write("project/build/" + exe("app"sv), json);
		dir_.write("project/src/a.cc"sv, "int main() {}\n"sv);
		auto cfg = make_config(compiler("clang++-17"sv));
		cfg.include.push_back("src"sv);
		auto const [tk, err] = recognize(cfg);
		ASSERT_TRUE(tk) << err;

		auto const [ret, out, files] = run_report(*tk, cfg);
		EXPECT_EQ(expected, ret) << out;
		EXPECT_EQ(expected_files, files);
	}

	static llvm_export const exports[] = {
	    {"not_json"sv, "this is not JSON"sv, 1},
	    {"not_an_object"sv, R"([{"version": "2.0.1"}])"sv, 1},
	    {"no_version"sv, R"({"data": []})"sv, 1},
	    {"version_not_a_string"sv, R"({"version": 2, "data": []})"sv, 1},
	    {"empty_version"sv, R"({"version": "", "data": []})"sv, 1},
	    {"wrong_major"sv, R"({"version": "3.0.0", "data": []})"sv, 1},
	    {"segment_not_an_array"sv,
	     R"({"version": "2.0.1", "data": [{"files": [
	         {"filename": "$DIR/../src/a.cc", "segments": [42]}]}]})"sv,
	     1},
	    {"segment_too_short"sv,
	     R"({"version": "2.0.1", "data": [{"files": [
	         {"filename": "$DIR/../src/a.cc", "segments": [[1, 1, 1, true, true]]}]}]})"sv,
	     1},
	    {"segment_wrong_type"sv,
	     R"({"version": "2.0.1", "data": [{"files": [
	         {"filename": "$DIR/../src/a.cc", "segments": [[1, 1, 1, true, "yes", false]]}]}]})"sv,
	     1},
	    // everything below is skipped, not reported as an error
	    {"tolerated"sv,
	     R"({"version": "2.0.1", "data": [
	         "not a map",
	         {"files": "not an array", "functions": "not an array"},
	         {"files": [
	             "not a map",
	             {"segments": []},
	             {"filename": "$DIR/../src/a.cc"},
	             {"filename": "$DIR/../outside.cc", "segments": [[1, 1, 1, true, true, false]]},
	             {"filename": "$DIR/../src/a.cc", "branches": []}
	         ]},
	         {"functions": [
	             "not a map",
	             {"name": "no_filenames", "count": 1, "regions": [[1, 1, 1, 13, 1, 0, 0, 0]]},
	             {"name": "empty_filenames", "count": 1, "filenames": [], "regions": [[1, 1, 1, 13, 1, 0, 0, 0]]},
	             {"name": "no_regions", "count": 1, "filenames": ["$DIR/../src/a.cc"]},
	             {"name": "short_region", "count": 1, "filenames": ["$DIR/../src/a.cc"], "regions": [[1, 1, 1]]},
	             {"name": "other_file_only", "count": 1, "filenames": ["$DIR/../src/a.cc"], "regions": [[1, 1, 1, 13, 1, 1, 0, 0]]},
	             {"name": "outside", "count": 1, "filenames": ["$DIR/../outside.cc"], "regions": [[1, 1, 1, 13, 1, 0, 0, 0]]},
	             {"count": 1, "filenames": ["$DIR/../src/a.cc"], "regions": [[1, 1, 1, 13, 1, 0, 0, 0]]}
	         ]}
	     ]})"sv,
	     0,
	     // a.cc, from the entry with branches and no segments: a file without lines
	     1},
	};

	INSTANTIATE_TEST_SUITE_P(exports, toolkit_llvm_export, ::testing::ValuesIn(exports), [](auto const& info) {
		return std::string{info.param.name};
	});
}  // namespace cov::app::collect::testing

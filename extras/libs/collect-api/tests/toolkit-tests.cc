// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <gtest/gtest.h>
#include <cov/app/dirs.hh>
#include <cov/app/path.hh>
#include <cov/git2/global.hh>
#include <cstdlib>
#include <filesystem>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <toolkit.hh>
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
}  // namespace cov::app::collect

namespace cov::app::collect::testing {
	using namespace ::std::literals;
	namespace fs = std::filesystem;

	namespace {
		// Mock executables built by extras/tests into <build>/mocks. Each test
		// copies only the ones it needs, under the names it needs, into its
		// own directory.
		fs::path const& mocks_dir() {
			static auto const dir = make_u8path(std::string{directory_info::build}) / "mocks"sv;
			return dir;
		}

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
			auto const src = mocks_dir() / make_u8path(exe(mock));
			auto const dst = bin() / make_u8path(exe(as));
			std::error_code ec{};
			fs::copy_file(src, dst, fs::copy_options::overwrite_existing, ec);
			EXPECT_FALSE(ec) << get_u8path(src) << ": " << ec.message();
			fs::permissions(dst, fs::status(src).permissions(), ec);
			return dst;
		}

		fs::path bin() const { return dir_ / "bin"sv; }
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
		if (fs::exists("C:/Program Files/OpenCppCoverage/OpenCppCoverage.exe"sv)) {
			GTEST_SKIP() << "OpenCppCoverage is installed on this machine";
		}
		stage("cl.exe"sv, "cl.exe"sv);
		path_override path{bin()};

		auto const [tk, err] = recognize(make_config(compiler("cl.exe"sv)));
		EXPECT_FALSE(tk);
		EXPECT_NE(std::string::npos, err.find("[msvc] cannot configure the toolkit"sv)) << err;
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
}  // namespace cov::app::collect::testing

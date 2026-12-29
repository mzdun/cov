// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include "symbols.hh"

#include <filesystem>
#include <memory>
#include <optional>
#include <string>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
// must come after Windows.h
#include <DbgHelp.h>

#include <cstddef>
#include <string_view>
#include <vector>
#endif

namespace cov::app::collect {
	symbols::~symbols() = default;

#ifdef _WIN32
	namespace {
		// the compiler replaces anything longer than 4096 characters with a hash
		constexpr size_t max_decorated = 4096;
		constexpr size_t max_undecorated = 32 * 1024;

		std::string to_utf8(std::wstring_view text) {
			auto const length = static_cast<int>(text.size());
			auto const size = WideCharToMultiByte(CP_UTF8, 0, text.data(), length, nullptr, 0, nullptr, nullptr);
			std::string result(static_cast<size_t>(size), '\0');
			WideCharToMultiByte(CP_UTF8, 0, text.data(), length, result.data(), size, nullptr, nullptr);
			return result;
		}

		// No UNDNAME_NO_MS_KEYWORDS: together with __cdecl, it removes parameters of function types.
		std::string undecorate(std::wstring const& name) {
			static constexpr DWORD flags = UNDNAME_NO_FUNCTION_RETURNS | UNDNAME_NO_ALLOCATION_MODEL |
			                               UNDNAME_NO_ACCESS_SPECIFIERS | UNDNAME_NO_THROW_SIGNATURES |
			                               UNDNAME_NO_MEMBER_TYPE;
			std::wstring buffer(max_undecorated, L'\0');
			auto const length =
			    UnDecorateSymbolNameW(name.c_str(), buffer.data(), static_cast<DWORD>(buffer.size()), flags);
			return to_utf8(std::wstring_view{buffer}.substr(0, length));
		}

		// DbgHelp is not thread-safe
		class dbghelp_symbols : public symbols {
		public:
			explicit dbghelp_symbols(std::filesystem::path const& program) {
				SymSetOptions(SYMOPT_PUBLICS_ONLY | SYMOPT_EXACT_SYMBOLS | SYMOPT_FAIL_CRITICAL_ERRORS |
				              SYMOPT_NO_PROMPTS);
				// without the path, it would use _NT_SYMBOL_PATH, which may point to a symbol server
				initialized_ = SymInitializeW(session(), program.parent_path().c_str(), FALSE) != FALSE;
				if (initialized_)
					base_ = SymLoadModuleExW(session(), nullptr, program.c_str(), nullptr, 0, 0, nullptr, 0);
			}
			dbghelp_symbols(dbghelp_symbols const&) = delete;
			dbghelp_symbols& operator=(dbghelp_symbols const&) = delete;
			~dbghelp_symbols() override {
				if (initialized_) SymCleanup(session());
			}

			bool loaded() const noexcept { return base_ != 0; }

			std::optional<symbol> find(unsigned address) const override {
				std::vector<std::byte> buffer(sizeof(SYMBOL_INFOW) + max_decorated * sizeof(wchar_t));
				auto const info = reinterpret_cast<SYMBOL_INFOW*>(buffer.data());
				info->SizeOfStruct = sizeof(SYMBOL_INFOW);
				info->MaxNameLen = static_cast<ULONG>(max_decorated);

				DWORD64 offset{};
				if (!SymFromAddrW(session(), base_ + address, &offset, info) || offset) return std::nullopt;

				std::wstring const name{info->Name};
				return symbol{.name = to_utf8(name), .undecorated = undecorate(name)};
			}

		private:
			// any unique value will do, as there is no process to inspect
			HANDLE session() const noexcept { return const_cast<dbghelp_symbols*>(this); }

			bool initialized_{false};
			DWORD64 base_{0};
		};
	}  // namespace

	std::unique_ptr<symbols> open_symbols(std::filesystem::path const& program) {
		auto result = std::make_unique<dbghelp_symbols>(program);
		if (!result->loaded()) return nullptr;
		return result;
	}
#else
	std::unique_ptr<symbols> open_symbols(std::filesystem::path const&) { return nullptr; }
#endif
}  // namespace cov::app::collect

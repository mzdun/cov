// Copyright (c) 2022 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <cov/io/strings.hh>
#include <cov/io/types.hh>
#include <cov/io/v1/files.hh>
#include <cov/repository.hh>
#include <limits>
#include <utility>
#include <vector>

namespace cov::io::v1::handlers {
	namespace {
		constexpr uint32_t uint_32(size_t value) {
			return static_cast<uint32_t>(value & std::numeric_limits<uint32_t>::max());
		}
		static_assert(sizeof(1ull) > 4);
		static_assert(uint_32(std::numeric_limits<size_t>::max()) == 0xFFFF'FFFF);
	}  // namespace

	ref_ptr<counted> files::load(uint32_t, uint32_t, git::oid_view oid, read_stream& in, std::error_code& ec) const {
		ec = make_error_code(errc::bad_syntax);
		v1::files header{};
		if (!in.load(header)) {
			return {};
		}

		if (!io::header_valid(header)) {
			return {};
		}

		if (!in.skip((header.strings.offset * sizeof(uint32_t)) - sizeof(header))) {
			return {};
		}
		strings_view strings{};
		if (!strings.load_from(in, header.strings)) {
			return {};
		}

		if (!in.skip((header.entries.offset - (header.strings.offset + header.strings.size)) * sizeof(uint32_t))) {
			return {};
		}

		cov::files::builder builder{};
		std::vector<std::byte> buffer{};

		static const git::oid zero_id{};

		auto const entry_size = header.entries.size * sizeof(uint32_t);
		for (uint32_t index = 0; index < header.entries.count; ++index) {
			if (!in.load(buffer, entry_size)) {
				return {};
			}
			auto const& entry_v0 = *reinterpret_cast<v1::files::basic const*>(buffer.data());

			if (!strings.is_valid(entry_v0.path)) {
				return {};
			}

			if (entry_size < sizeof(v1::files::ext)) {
				builder.add(
				    strings.at(entry_v0.path),
				    {entry_v0.lines_total, entry_v0.lines.summary, io::v1::stats::init(), io::v1::stats::init()},
				    entry_v0.contents.sha1(), entry_v0.lines.details.sha1(), zero_id, zero_id);
			} else {
				auto const& entry_v1 = *reinterpret_cast<v1::files::ext const*>(buffer.data());
				builder.add(strings.at(entry_v1.path),
				            {entry_v1.lines_total, entry_v1.lines.summary, entry_v1.functions.summary,
				             entry_v1.branches.summary},
				            entry_v1.contents.sha1(), entry_v1.lines.details.sha1(), entry_v1.functions.details.sha1(),
				            entry_v1.branches.details.sha1());
			}
		}

		ec.clear();
		return builder.extract(oid);
	}

	static git_oid id_or_zero(git::oid const* id) { return id ? id->id : git::oid{}.id; }

	template <typename EntryType>
	struct init_entry;
	template <>
	struct init_entry<v1::files::basic> {
		static v1::files::basic get(file_coverage const& in, str path32) {
			auto const& stats = in.stats();
			return {
			    .path = path32,
			    .contents = id_or_zero(in.contents_id()),
			    .lines_total = stats.lines_total,
			    .lines = {.summary = stats.lines, .details = id_or_zero(in.lines_id())},
			};
		}
	};
	template <>
	struct init_entry<v1::files::ext> {
		static v1::files::ext get(file_coverage const& in, str path32) {
			auto const& stats = in.stats();
			return {
			    .path = path32,
			    .contents = id_or_zero(in.contents_id()),
			    .lines_total = stats.lines_total,
			    .lines = {.summary = stats.lines, .details = id_or_zero(in.lines_id())},
			    .functions = {.summary = stats.functions, .details = id_or_zero(in.functions_id())},
			    .branches = {.summary = stats.branches, .details = id_or_zero(in.branches_id())},
			};
		}
	};

	template <typename EntryType>
	bool store_entry(file_coverage const& in, str path32, write_stream& out) {
		auto const entry = init_entry<EntryType>::get(in, path32);
		return out.store(entry);
	}

	bool files::store(ref_ptr<counted> const& value, write_stream& out) const {
		auto const obj = as_a<cov::files>(static_cast<object const*>(value.get()));
		if (!obj) return false;
		auto entries = obj->entries();

		// Coverage inside of the v1 files does not need any repository
		repository const no_repo{};
		std::vector<ref_ptr<file_coverage>> coverage{};
		coverage.reserve(entries.size());

		auto only_lines = true;
		for (auto const& entry_ptr : entries) {
			std::error_code ec{};
			coverage.push_back(entry_ptr->coverage(no_repo, ec));
			auto const& item = coverage.back();
			if (!item || ec) return false;
			if (item->functions_id() || item->branches_id()) only_lines = false;
		}

		auto stg = [&] {
			strings_builder strings{};
			for (auto const& entry_ptr : entries) {
				auto& entry = *entry_ptr;
				strings.insert(entry.path());
			}

			return strings.build();
		}();

		v1::files hdr{
		    .strings = stg.after<v1::files>(),
		    .entries = only_lines ? stg.align_array<v1::files, v1::files::basic>(entries.size())
		                          : stg.align_array<v1::files, v1::files::ext>(entries.size()),
		};

		if (!out.store(hdr)) {
			return false;
		}
		if (!out.store({stg.data(), stg.size()})) {
			return false;
		}

		for (size_t index = 0; index < entries.size(); ++index) {
			auto const& in = *coverage[index];

			auto const path = stg.locate_or(entries[index]->path(), stg.size() + 1);
			auto const path32 = uint_32(path);
			if (path != path32 || path32 > stg.size()) {
				return false;  // GCOV_EXCL_LINE
			}
			auto const str32 = static_cast<str>(path32);

			if (only_lines) {
				if (!store_entry<v1::files::basic>(in, str32, out)) {
					return false;
				}
			} else {
				if (!store_entry<v1::files::ext>(in, str32, out)) {
					return false;
				}
			}
		}

		return true;
	}
}  // namespace cov::io::v1::handlers

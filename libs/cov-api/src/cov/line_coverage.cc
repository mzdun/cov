// Copyright (c) 2022 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <cov/report.hh>
#include <utility>
#include <vector>

namespace cov {
	namespace {
		struct impl : counted_impl<cov::line_coverage> {
			explicit impl(uint32_t line_count, std::vector<io::v1::coverage>&& lines)
			    : line_count_{line_count}, lines_{std::move(lines)} {}

			uint32_t line_count() const noexcept override { return line_count_; }
			std::span<io::v1::coverage const> coverage() const noexcept override { return lines_; }

		private:
			uint32_t line_count_{};
			std::vector<io::v1::coverage> lines_{};
		};
	}  // namespace

	ref_ptr<line_coverage> line_coverage::hits() const {
		auto const lines = coverage();
		std::vector<io::v1::coverage> result{lines.begin(), lines.end()};
		for (auto& line : result) {
			if (!line.is_null && line.value) line.value = 1;
		}
		return create(line_count(), std::move(result));
	}

	ref_ptr<line_coverage> line_coverage::create(uint32_t line_count, std::vector<io::v1::coverage>&& lines) {
		return make_ref<impl>(line_count, std::move(lines));
	}
}  // namespace cov

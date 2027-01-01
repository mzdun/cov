// Copyright (c) 2027 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <cov/app/strings/cov_cat_file.hh>
#include <cov/app/tr.hh>

namespace cov::app {
	using catlng = str::cov_cat_file::lng;
	using CatFileStrings = str::cov_cat_file::Strings;

	template <>
	struct lngs_traits<catlng> : base_lngs_traits<catlng, "cov_cat_file", CatFileStrings> {};
}  // namespace cov::app

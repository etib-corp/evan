/*
 Copyright (c) 2026 ETIB Corporation

 Permission is hereby granted, free of charge, to any person obtaining a copy of
 this software and associated documentation files (the "Software"), to deal in
 the Software without restriction, including without limitation the rights to
 use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies
 of the Software, and to permit persons to whom the Software is furnished to do
 so, subject to the following conditions:

 The above copyright notice and this permission notice shall be included in all
 copies or substantial portions of the Software.

 THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 SOFTWARE.
 */

#ifdef __OPENXR__

	#include <evan/openxr/InteractionProfile.hpp>

	#include <gtest/gtest.h>

	#include <algorithm>
	#include <cstddef>
	#include <iterator>
	#include <set>
	#include <string>
	#include <vector>

namespace xider::tests
{
	namespace
	{
		constexpr const char *kMetaTouchPlusPromoted =
			"/interaction_profiles/meta/touch_plus_controller";
		constexpr const char *kMetaTouchPlusExtension =
			"/interaction_profiles/meta/touch_controller_plus";
		constexpr const char *kOculusTouch =
			"/interaction_profiles/oculus/touch_controller";

		std::size_t indexOf(const std::vector<std::string> &profiles,
							 const std::string &profile)
		{
			const auto it =
				std::find(profiles.begin(), profiles.end(), profile);
			return static_cast<std::size_t>(
				std::distance(profiles.begin(), it));
		}
	}	 // namespace

	TEST(InteractionProfileTest, PrefersMetaTouchPlusFirst)
	{
		const auto &profiles =
			evan::InteractionProfile::getDefaultProfileCandidates();

		ASSERT_FALSE(profiles.empty());
		EXPECT_EQ(profiles.front(), kMetaTouchPlusPromoted);
	}

	TEST(InteractionProfileTest, ListsBothMetaTouchPlusSpellings)
	{
		const auto &profiles =
			evan::InteractionProfile::getDefaultProfileCandidates();

		EXPECT_NE(indexOf(profiles, kMetaTouchPlusPromoted), profiles.size());
		EXPECT_NE(indexOf(profiles, kMetaTouchPlusExtension), profiles.size());
	}

	TEST(InteractionProfileTest, PrefersMetaTouchPlusOverOculusTouch)
	{
		const auto &profiles =
			evan::InteractionProfile::getDefaultProfileCandidates();

		const std::size_t meta = indexOf(profiles, kMetaTouchPlusPromoted);
		const std::size_t oculus = indexOf(profiles, kOculusTouch);

		ASSERT_NE(meta, profiles.size());
		ASSERT_NE(oculus, profiles.size());
		EXPECT_LT(meta, oculus);
	}

	TEST(InteractionProfileTest, HasNoDuplicateCandidate)
	{
		const auto &profiles =
			evan::InteractionProfile::getDefaultProfileCandidates();
		const std::set<std::string> unique(profiles.begin(), profiles.end());

		EXPECT_EQ(unique.size(), profiles.size());
	}

	TEST(InteractionProfileTest, ReturnsFallbackWithoutInstance)
	{
		const auto &profiles =
			evan::InteractionProfile::getDefaultProfileCandidates();

		EXPECT_EQ(evan::InteractionProfile::getPreferredInteractionProfilePath(
					  XR_NULL_HANDLE, profiles, kOculusTouch),
				  kOculusTouch);
	}
}	 // namespace xider::tests

#endif

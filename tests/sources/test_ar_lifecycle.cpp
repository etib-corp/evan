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

	#include <evan/openxr/ARLifecycle.hpp>

	#include <gtest/gtest.h>

namespace xider::tests
{
	TEST(ARLifecycleTest, DefaultsToNothing)
	{
		evan::ARLifecycle lifecycle;

		EXPECT_FALSE(lifecycle.preferred());
		EXPECT_FALSE(lifecycle.passthroughRunning());
		EXPECT_EQ(lifecycle.nextStep(false), evan::ARLifecycle::Step::None);
		EXPECT_EQ(lifecycle.nextStep(true), evan::ARLifecycle::Step::None);
	}

	TEST(ARLifecycleTest, RequestBeforeSessionIsAppliedOnBegin)
	{
		evan::ARLifecycle lifecycle;
		lifecycle.request(true);

		EXPECT_EQ(lifecycle.nextStep(false), evan::ARLifecycle::Step::None);

		EXPECT_EQ(lifecycle.nextStep(true), evan::ARLifecycle::Step::Start);
	}

	TEST(ARLifecycleTest, StartIsNotRepeatedWhileRunning)
	{
		evan::ARLifecycle lifecycle;
		lifecycle.request(true);
		lifecycle.setPassthroughRunning(true);

		EXPECT_EQ(lifecycle.nextStep(true), evan::ARLifecycle::Step::None);
	}

	TEST(ARLifecycleTest, SessionEndingStopsButKeepsPreference)
	{
		evan::ARLifecycle lifecycle;
		lifecycle.request(true);
		lifecycle.setPassthroughRunning(true);

		EXPECT_EQ(lifecycle.nextStep(false), evan::ARLifecycle::Step::Stop);

		lifecycle.setPassthroughRunning(false);
		EXPECT_TRUE(lifecycle.preferred());
	}

	TEST(ARLifecycleTest, ResumeRestoresThePreference)
	{
		evan::ARLifecycle lifecycle;
		lifecycle.request(true);
		lifecycle.setPassthroughRunning(true);

		// Session stops, passthrough is stopped, preference is kept.
		EXPECT_EQ(lifecycle.nextStep(false), evan::ARLifecycle::Step::Stop);
		lifecycle.setPassthroughRunning(false);

		// Next session start restores AR.
		EXPECT_EQ(lifecycle.nextStep(true), evan::ARLifecycle::Step::Start);
	}

	TEST(ARLifecycleTest, DisableStopsRunningPassthrough)
	{
		evan::ARLifecycle lifecycle;
		lifecycle.request(true);
		lifecycle.setPassthroughRunning(true);
		lifecycle.request(false);

		EXPECT_EQ(lifecycle.nextStep(true), evan::ARLifecycle::Step::Stop);

		lifecycle.setPassthroughRunning(false);
		EXPECT_EQ(lifecycle.nextStep(true), evan::ARLifecycle::Step::None);
	}

	TEST(ARLifecycleTest, DisableWhileStoppedDoesNothing)
	{
		evan::ARLifecycle lifecycle;
		lifecycle.request(false);

		EXPECT_EQ(lifecycle.nextStep(false), evan::ARLifecycle::Step::None);
		EXPECT_EQ(lifecycle.nextStep(true), evan::ARLifecycle::Step::None);
	}
}	 // namespace xider::tests

#endif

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

#include <evan/EvanPlatform.hpp>
#include <evan/RenderTarget.hpp>

#include <gtest/gtest.h>

namespace xider::tests
{
	TEST(RenderTargetExtentTest, KeepsExtentWithinDeviceLimit)
	{
		const VkExtent2D result =
			::clampRenderTargetExtent({ 256, 256 }, { 4096, 4096 });

		EXPECT_EQ(result.width, 256u);
		EXPECT_EQ(result.height, 256u);
	}

	TEST(RenderTargetExtentTest, ClampsOversizedDimensions)
	{
		const VkExtent2D result =
			::clampRenderTargetExtent({ 8192, 100 }, { 4096, 4096 });

		EXPECT_EQ(result.width, 4096u);
		EXPECT_EQ(result.height, 100u);
	}

	TEST(RenderTargetExtentTest, ReplacesZeroWithOnePixel)
	{
		const VkExtent2D result =
			::clampRenderTargetExtent({ 0, 0 }, { 4096, 4096 });

		EXPECT_EQ(result.width, 1u);
		EXPECT_EQ(result.height, 1u);
	}

	TEST(RenderTargetExtentTest, ZeroMaximumNeverProducesZeroExtent)
	{
		const VkExtent2D result =
			::clampRenderTargetExtent({ 256, 256 }, { 0, 0 });

		EXPECT_EQ(result.width, 1u);
		EXPECT_EQ(result.height, 1u);
	}
}	 // namespace xider::tests

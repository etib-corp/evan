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

#include <evan/MovementEvent.hpp>

#include <utility/event/event.hpp>

#include <gtest/gtest.h>

#include <memory>

namespace xider::tests
{
	TEST(MovementEventTest, StartsNeutral)
	{
		evan::MovementEvent event;

		EXPECT_TRUE(event.isNeutral());
		EXPECT_FLOAT_EQ(event.getForward(), 0.0f);
		EXPECT_FLOAT_EQ(event.getRight(), 0.0f);
		EXPECT_FLOAT_EQ(event.getUp(), 0.0f);
	}

	TEST(MovementEventTest, AnyNonZeroAxisIsNotNeutral)
	{
		evan::MovementEvent event;

		event.setForward(1.0f);
		EXPECT_FALSE(event.isNeutral());

		event.setForward(0.0f).setRight(-1.0f);
		EXPECT_FALSE(event.isNeutral());

		event.setRight(0.0f).setUp(1.0f);
		EXPECT_FALSE(event.isNeutral());

		event.setUp(0.0f);
		EXPECT_TRUE(event.isNeutral());
	}

	TEST(MovementEventTest, TravelsThroughTheEventStream)
	{
		std::shared_ptr<utility::event::Event> event =
			std::make_shared<evan::MovementEvent>();

		EXPECT_NE(std::dynamic_pointer_cast<evan::MovementEvent>(event),
				  nullptr);
	}
}	 // namespace xider::tests

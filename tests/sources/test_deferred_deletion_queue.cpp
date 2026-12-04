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

#include <evan/DeferredDeletionQueue.hpp>

#include <cstddef>
#include <vector>

#include <gtest/gtest.h>

namespace xider::tests
{
	/**
	 * @brief An enqueued release must not run before the frames that may
	 * still reference its resources have completed.
	 */
	TEST(DeferredDeletionQueue, DoesNotReleaseOnEnqueue)
	{
		evan::DeferredDeletionQueue queue(2);
		int releases = 0;

		queue.enqueue([&releases]() {
			++releases;
		});

		EXPECT_EQ(releases, 0);
		EXPECT_EQ(queue.size(), 1u);
	}

	/**
	 * @brief An entry waits until every frame slot completed a frame after it
	 * was enqueued.
	 */
	TEST(DeferredDeletionQueue, ReleasesOnlyAfterEverySlotCompleted)
	{
		evan::DeferredDeletionQueue queue(2);
		int releases = 0;

		queue.enqueue([&releases]() {
			++releases;
		});

		queue.onSlotCompleted(0);
		EXPECT_EQ(releases, 0);
		EXPECT_EQ(queue.size(), 1u);

		queue.onSlotCompleted(1);
		EXPECT_EQ(releases, 1);
		EXPECT_EQ(queue.size(), 0u);
	}

	/**
	 * @brief Waiting the same slot twice, for instance after an early return
	 * between two draw calls, does not stand in for the other slot.
	 */
	TEST(DeferredDeletionQueue, SameSlotCompletionDoesNotCountTwice)
	{
		evan::DeferredDeletionQueue queue(2);
		int releases = 0;

		queue.enqueue([&releases]() {
			++releases;
		});

		queue.onSlotCompleted(0);
		queue.onSlotCompleted(0);
		EXPECT_EQ(releases, 0);

		queue.onSlotCompleted(1);
		EXPECT_EQ(releases, 1);
	}

	/**
	 * @brief Completions that happened before the enqueue say nothing about
	 * the frames in flight at that moment.
	 */
	TEST(DeferredDeletionQueue, CompletionsBeforeEnqueueDoNotCount)
	{
		evan::DeferredDeletionQueue queue(2);
		int releases = 0;

		queue.onSlotCompleted(0);
		queue.onSlotCompleted(1);
		queue.enqueue([&releases]() {
			++releases;
		});

		queue.onSlotCompleted(0);
		EXPECT_EQ(releases, 0);

		queue.onSlotCompleted(1);
		EXPECT_EQ(releases, 1);
	}

	/**
	 * @brief Entries enqueued at different times keep their own progress.
	 */
	TEST(DeferredDeletionQueue, TracksEntriesIndependently)
	{
		evan::DeferredDeletionQueue queue(2);
		std::vector<int> released;

		queue.enqueue([&released]() {
			released.push_back(1);
		});
		queue.onSlotCompleted(0);
		queue.onSlotCompleted(1);
		ASSERT_EQ(released, (std::vector<int> { 1 }));

		queue.enqueue([&released]() {
			released.push_back(2);
		});
		queue.onSlotCompleted(0);
		EXPECT_EQ(released, (std::vector<int> { 1 }));

		queue.onSlotCompleted(1);
		EXPECT_EQ(released, (std::vector<int> { 1, 2 }));
	}

	/**
	 * @brief Releases run in enqueue order, which frees descriptor sets before
	 * the later textures of the same update.
	 */
	TEST(DeferredDeletionQueue, ReleasesInEnqueueOrder)
	{
		evan::DeferredDeletionQueue queue(1);
		std::vector<int> released;

		queue.enqueue([&released]() {
			released.push_back(1);
		});
		queue.enqueue([&released]() {
			released.push_back(2);
		});
		queue.enqueue([&released]() {
			released.push_back(3);
		});

		queue.onSlotCompleted(0);

		EXPECT_EQ(released, (std::vector<int> { 1, 2, 3 }));
		EXPECT_EQ(queue.size(), 0u);
	}

	/**
	 * @brief flushAll() is the shutdown path: it releases without waiting.
	 */
	TEST(DeferredDeletionQueue, FlushAllReleasesEverything)
	{
		evan::DeferredDeletionQueue queue(2);
		int releases = 0;

		queue.enqueue([&releases]() {
			++releases;
		});
		queue.enqueue([&releases]() {
			++releases;
		});

		queue.flushAll();

		EXPECT_EQ(releases, 2);
		EXPECT_EQ(queue.size(), 0u);
	}

	/**
	 * @brief An empty callable carries no resource and is not kept.
	 */
	TEST(DeferredDeletionQueue, IgnoresEmptyRelease)
	{
		evan::DeferredDeletionQueue queue(2);

		queue.enqueue({});

		EXPECT_EQ(queue.size(), 0u);
	}
}	 // namespace xider::tests

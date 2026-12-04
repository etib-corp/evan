/*
** ETIB PROJECT, 2026
** evan
** File description:
** DeferredDeletionQueue
*/

#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <utility>
#include <vector>

namespace evan
{
	/**
	 * @brief Defers destructive GPU work until the frames using it completed.
	 *
	 * A descriptor set or a texture replaced by a material update may still be
	 * referenced by command buffers that are in flight, so it cannot be
	 * destroyed or freed right away. Resources are handed to this queue
	 * instead: an entry is released once every frame slot has completed a
	 * frame after it was enqueued, which guarantees that the candidate
	 * command buffer of each slot (the one in flight when the entry was
	 * enqueued) has finished.
	 *
	 * @note Not thread-safe. The renderer drives it from the thread that
	 * records and submits frames.
	 */
	class DeferredDeletionQueue
	{
		public:
		/**
		 * @brief Callable performing the actual release of one entry.
		 */
		using ReleaseFunction = std::function<void()>;

		/**
		 * @brief Constructs a queue for a given number of frame slots.
		 *
		 * @param slotCount Number of frame slots the renderer cycles through.
		 */
		explicit DeferredDeletionQueue(uint32_t slotCount);

		/**
		 * @brief Queues a release until the frames using it have completed.
		 *
		 * A default-constructed (empty) callable is ignored.
		 *
		 * @param release Callable releasing the resources of one entry.
		 */
		void enqueue(ReleaseFunction release);

		/**
		 * @brief Records that a frame slot's in-flight fence has signalled.
		 *
		 * The slot is one step closer to the point where every command buffer
		 * that could reference the pending entries has completed. Entries
		 * whose slots all completed since they were enqueued are released, in
		 * enqueue order.
		 *
		 * @param slot Index of the frame slot whose fence was waited on.
		 */
		void onSlotCompleted(uint32_t slot);

		/**
		 * @brief Runs every pending release immediately.
		 *
		 * Only valid once no frame is in flight anymore, for instance after
		 * vkDeviceWaitIdle() at shutdown.
		 */
		void flushAll();

		/**
		 * @brief Retrieves the number of entries not released yet.
		 *
		 * @return The number of pending entries.
		 */
		[[nodiscard]] std::size_t size() const noexcept;

		private:
		/**
		 * @brief One callable and the slot completion counts it waits for.
		 */
		struct Entry {
			ReleaseFunction release;
			std::vector<uint64_t> observedCompletions;
		};

		/**
		 * @brief Number of fence waits recorded per frame slot so far.
		 */
		std::vector<uint64_t> _slotCompletions;

		/**
		 * @brief Pending entries, released in enqueue order.
		 */
		std::vector<Entry> _entries;
	};
}	 // namespace evan

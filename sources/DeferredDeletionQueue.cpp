/*
** ETIB PROJECT, 2026
** evan
** File description:
** DeferredDeletionQueue
*/

#include "evan/DeferredDeletionQueue.hpp"

namespace evan
{
	DeferredDeletionQueue::DeferredDeletionQueue(uint32_t slotCount)
		: _slotCompletions(slotCount, 0)
	{
	}

	void DeferredDeletionQueue::enqueue(ReleaseFunction release)
	{
		if (!release) {
			return;
		}
		_entries.push_back({ std::move(release), _slotCompletions });
	}

	void DeferredDeletionQueue::onSlotCompleted(uint32_t slot)
	{
		if (slot >= _slotCompletions.size()) {
			return;
		}
		++_slotCompletions[slot];

		const auto isReleased = [this](const Entry &entry) {
			for (std::size_t i = 0; i < _slotCompletions.size(); ++i) {
				if (_slotCompletions[i] <= entry.observedCompletions[i]) {
					return false;
				}
			}
			return true;
		};

		// Collect first, release after the loop: a release callable must not
		// be able to invalidate the iteration if it enqueues again.
		std::vector<Entry> due;
		auto it = _entries.begin();

		while (it != _entries.end()) {
			if (!isReleased(*it)) {
				++it;
				continue;
			}
			due.push_back(std::move(*it));
			it = _entries.erase(it);
		}

		for (auto &entry: due) {
			if (entry.release) {
				entry.release();
			}
		}
	}

	void DeferredDeletionQueue::flushAll()
	{
		std::vector<Entry> entries = std::move(_entries);

		_entries.clear();
		for (auto &entry: entries) {
			if (entry.release) {
				entry.release();
			}
		}
	}

	std::size_t DeferredDeletionQueue::size() const noexcept
	{
		return _entries.size();
	}
}	 // namespace evan

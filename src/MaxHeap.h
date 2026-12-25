#ifndef MAXHEAP_H
#define MAXHEAP_H

#include "Models.h"
#include <vector>
#include <stdexcept>

/**
 * Custom Max-Heap for Participant* ranking.
 * Replaces std::priority_queue so we can support O(log N) updateKey (siftUp & siftDown).
 *
 * Keeps each Participant's `heapIndex` synchronized on every insert, swap, and removal
 * when `trackIndices` is true (live heap).
 * In `getTopK(k)`, we copy the heap with `trackIndices = false` so extracting
 * top K does NOT touch the original heap or corrupt live `heapIndex` values.
 */
class MaxHeap {
private:
    std::vector<Participant*> heap;
    bool trackIndices;

    void swapNodes(int i, int j) {
        Participant* temp = heap[i];
        heap[i] = heap[j];
        heap[j] = temp;
        if (trackIndices) {
            heap[i]->heapIndex = i;
            heap[j]->heapIndex = j;
        }
    }

    /**
     * Moves element at idx up until heap property is restored.
     * Time Complexity: O(log N)
     */
    void siftUp(int idx) {
        while (idx > 0) {
            int parent = (idx - 1) / 2;
            if (isBetterParticipant(*heap[idx], *heap[parent])) {
                swapNodes(idx, parent);
                idx = parent;
            } else {
                break;
            }
        }
    }

    /**
     * Moves element at idx down until heap property is restored.
     * Time Complexity: O(log N)
     */
    void siftDown(int idx) {
        int n = static_cast<int>(heap.size());
        while (true) {
            int left = 2 * idx + 1;
            int right = 2 * idx + 2;
            int best = idx;

            if (left < n && isBetterParticipant(*heap[left], *heap[best])) {
                best = left;
            }
            if (right < n && isBetterParticipant(*heap[right], *heap[best])) {
                best = right;
            }
            if (best != idx) {
                swapNodes(idx, best);
                idx = best;
            } else {
                break;
            }
        }
    }

public:
    explicit MaxHeap(bool track = true) : trackIndices(track) {}

    /**
     * Inserts a participant into the heap.
     * Time Complexity: O(log N)
     */
    void insert(Participant* p) {
        if (p == nullptr) return;
        int idx = static_cast<int>(heap.size());
        heap.push_back(p);
        if (trackIndices) {
            p->heapIndex = idx;
        }
        siftUp(idx);
    }

    /**
     * Returns the top-ranked participant without removing them.
     * Time Complexity: O(1)
     */
    Participant* peek() const {
        if (heap.empty()) return nullptr;
        return heap[0];
    }

    /**
     * Removes and returns the top-ranked participant.
     * Time Complexity: O(log N)
     */
    Participant* extractMax() {
        if (heap.empty()) return nullptr;
        Participant* top = heap[0];
        if (trackIndices) {
            top->heapIndex = -1;
        }
        if (heap.size() == 1) {
            heap.pop_back();
            return top;
        }
        heap[0] = heap.back();
        heap.pop_back();
        if (trackIndices) {
            heap[0]->heapIndex = 0;
        }
        siftDown(0);
        return top;
    }

    /**
     * Updates the position of the participant at `heapIdx` after their score changed.
     * Handles both score increases (siftUp) and score decreases/resets (siftDown).
     * Time Complexity: O(log N)
     */
    void updateKey(int heapIdx) {
        int n = static_cast<int>(heap.size());
        if (heapIdx < 0 || heapIdx >= n) return;
        siftUp(heapIdx);
        // If siftUp didn't move it (or after it moved), siftDown checks children
        // Note: if it moved up, it's already better than its new children, so siftDown is a quick O(1) check.
        // If it didn't move up, siftDown moves it down as needed.
        // Re-fetch current index if trackIndices is true:
        if (trackIndices) {
            // siftUp may have changed the element's index, but only if it moved up;
            // if it moved up, it cannot violate heap property downwards.
            // Still, checking heapIdx directly when it didn't move up is exact.
            siftDown(heapIdx);
        } else {
            siftDown(heapIdx);
        }
    }

    /**
     * Convenience overload: updates a participant's position using their stored heapIndex.
     * Time Complexity: O(log N)
     */
    void updateKey(Participant* p) {
        if (p == nullptr || p->heapIndex < 0) return;
        updateKey(p->heapIndex);
    }

    /**
     * Removes a participant at a given heap index (e.g., when admin deletes a user).
     * Time Complexity: O(log N)
     */
    void removeAt(int heapIdx) {
        int n = static_cast<int>(heap.size());
        if (heapIdx < 0 || heapIdx >= n) return;
        Participant* target = heap[heapIdx];
        if (trackIndices) {
            target->heapIndex = -1;
        }
        if (heapIdx == n - 1) {
            heap.pop_back();
            return;
        }
        heap[heapIdx] = heap.back();
        heap.pop_back();
        if (trackIndices) {
            heap[heapIdx]->heapIndex = heapIdx;
        }
        siftUp(heapIdx);
        siftDown(heapIdx);
    }

    /**
     * Returns the top K participants in ranked order without modifying the original heap.
     * Complexity: O(N) to copy the heap array + O(K log N) to extract K elements.
     */
    std::vector<Participant*> getTopK(int k) const {
        std::vector<Participant*> result;
        if (k <= 0 || heap.empty()) return result;

        // Create a non-tracking copy so original heap and live heapIndex values are untouched
        MaxHeap copyHeap(false);
        copyHeap.heap = this->heap; // O(N) copy

        int limit = k;
        if (limit > static_cast<int>(copyHeap.heap.size())) {
            limit = static_cast<int>(copyHeap.heap.size());
        }
        result.reserve(limit);
        for (int i = 0; i < limit; ++i) {
            result.push_back(copyHeap.extractMax()); // O(log N) each
        }
        return result;
    }

    /**
     * Clears the heap and resets heapIndex on all elements if tracking.
     * Time Complexity: O(N)
     */
    void clear() {
        if (trackIndices) {
            for (Participant* p : heap) {
                if (p) p->heapIndex = -1;
            }
        }
        heap.clear();
    }

    /**
     * Returns current number of participants in the heap.
     * Time Complexity: O(1)
     */
    size_t size() const { return heap.size(); }

    bool empty() const { return heap.empty(); }
};

#endif // MAXHEAP_H

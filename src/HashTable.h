#ifndef HASHTABLE_H
#define HASHTABLE_H

#include <cstddef>
#include <functional>
#include <string>
#include <vector>

/**
 * Custom Hash Table using Separate Chaining.
 * Replaces std::unordered_map and std::map.
 *
 * Key type K is expected to be std::string (or convertible).
 * Uses djb2 string hashing and automatically resizes when load factor > 0.75.
 *
 * Note on pointer stability:
 * Each entry is heap-allocated as a linked-list Node. On resize/rehash,
 * nodes are relinked without moving the Value objects in memory, so
 * pointers to stored values remain valid until the key is removed.
 */
template <typename K, typename V>
class HashTable {
private:
    struct Node {
        K key;
        V value;
        Node* next;
        Node(const K& k, const V& v) : key(k), value(v), next(nullptr) {}
    };

    std::vector<Node*> buckets;
    size_t numElements;
    const double maxLoadFactor = 0.75;

    /**
     * djb2 string hash function.
     * Time Complexity: O(L) where L is the length of the key string.
     */
    size_t hashString(const std::string& key) const {
        unsigned long hash = 5381;
        for (unsigned char c : key) {
            hash = ((hash << 5) + hash) + c; // hash * 33 + c
        }
        return static_cast<size_t>(hash);
    }

    size_t getBucketIndex(const K& key, size_t cap) const {
        return hashString(key) % cap;
    }

    /**
     * Doubles the bucket array and rehashes all existing nodes.
     * Time Complexity: O(N + B) where N is elements and B is bucket count.
     */
    void resize() {
        size_t newCap = buckets.size() * 2;
        if (newCap < 16) newCap = 16;
        std::vector<Node*> newBuckets(newCap, nullptr);

        for (size_t i = 0; i < buckets.size(); ++i) {
            Node* curr = buckets[i];
            while (curr != nullptr) {
                Node* nextNode = curr->next;
                size_t idx = getBucketIndex(curr->key, newCap);
                curr->next = newBuckets[idx];
                newBuckets[idx] = curr;
                curr = nextNode;
            }
        }
        buckets.swap(newBuckets);
    }

public:
    /**
     * Constructor.
     * Time Complexity: O(B) where B is initialCapacity.
     */
    explicit HashTable(size_t initialCapacity = 16) : numElements(0) {
        if (initialCapacity < 8) initialCapacity = 8;
        buckets.assign(initialCapacity, nullptr);
    }

    /**
     * Destructor: frees all allocated nodes.
     * Time Complexity: O(N + B)
     */
    ~HashTable() {
        clear();
    }

    // Disable accidental shallow copy; implement deep copy if ever needed
    HashTable(const HashTable& other) : numElements(0) {
        buckets.assign(other.buckets.size(), nullptr);
        for (size_t i = 0; i < other.buckets.size(); ++i) {
            Node* curr = other.buckets[i];
            while (curr != nullptr) {
                insert(curr->key, curr->value);
                curr = curr->next;
            }
        }
    }

    HashTable& operator=(const HashTable& other) {
        if (this == &other) return *this;
        clear();
        buckets.assign(other.buckets.size(), nullptr);
        for (size_t i = 0; i < other.buckets.size(); ++i) {
            Node* curr = other.buckets[i];
            while (curr != nullptr) {
                insert(curr->key, curr->value);
                curr = curr->next;
            }
        }
        return *this;
    }

    /**
     * Inserts a new key-value pair. If key already exists, updates its value.
     * Automatically resizes if load factor exceeds 0.75.
     * Time Complexity: O(1) average, O(N) worst-case (on resize or all-collision).
     */
    void insert(const K& key, const V& value) {
        if (static_cast<double>(numElements + 1) / buckets.size() > maxLoadFactor) {
            resize();
        }
        size_t idx = getBucketIndex(key, buckets.size());
        Node* curr = buckets[idx];
        while (curr != nullptr) {
            if (curr->key == key) {
                curr->value = value;
                return;
            }
            curr = curr->next;
        }
        Node* newNode = new Node(key, value);
        newNode->next = buckets[idx];
        buckets[idx] = newNode;
        ++numElements;
    }

    /**
     * Finds a value by key and returns a pointer to it (or nullptr if not found).
     * Time Complexity: O(1) average, O(N) worst-case.
     */
    V* find(const K& key) {
        size_t idx = getBucketIndex(key, buckets.size());
        Node* curr = buckets[idx];
        while (curr != nullptr) {
            if (curr->key == key) {
                return &(curr->value);
            }
            curr = curr->next;
        }
        return nullptr;
    }

    /**
     * Const version of find.
     * Time Complexity: O(1) average, O(N) worst-case.
     */
    const V* find(const K& key) const {
        size_t idx = getBucketIndex(key, buckets.size());
        Node* curr = buckets[idx];
        while (curr != nullptr) {
            if (curr->key == key) {
                return &(curr->value);
            }
            curr = curr->next;
        }
        return nullptr;
    }

    /**
     * Checks if a key exists in the table.
     * Time Complexity: O(1) average, O(N) worst-case.
     */
    bool contains(const K& key) const {
        return find(key) != nullptr;
    }

    /**
     * Updates an existing key's value. Returns true if found and updated, false otherwise.
     * Time Complexity: O(1) average, O(N) worst-case.
     */
    bool update(const K& key, const V& value) {
        V* ptr = find(key);
        if (ptr == nullptr) return false;
        *ptr = value;
        return true;
    }

    /**
     * Removes a key from the table. Returns true if removed, false if not found.
     * Time Complexity: O(1) average, O(N) worst-case.
     */
    bool remove(const K& key) {
        size_t idx = getBucketIndex(key, buckets.size());
        Node* curr = buckets[idx];
        Node* prev = nullptr;
        while (curr != nullptr) {
            if (curr->key == key) {
                if (prev == nullptr) {
                    buckets[idx] = curr->next;
                } else {
                    prev->next = curr->next;
                }
                delete curr;
                --numElements;
                return true;
            }
            prev = curr;
            curr = curr->next;
        }
        return false;
    }

    /**
     * Removes all elements from the hash table.
     * Time Complexity: O(N + B)
     */
    void clear() {
        for (size_t i = 0; i < buckets.size(); ++i) {
            Node* curr = buckets[i];
            while (curr != nullptr) {
                Node* nextNode = curr->next;
                delete curr;
                curr = nextNode;
            }
            buckets[i] = nullptr;
        }
        numElements = 0;
    }

    /**
     * Returns the number of stored key-value pairs.
     * Time Complexity: O(1)
     */
    size_t size() const { return numElements; }

    /**
     * Returns the current number of buckets.
     * Time Complexity: O(1)
     */
    size_t bucketCount() const { return buckets.size(); }

    /**
     * Returns the current load factor (elements / buckets).
     * Time Complexity: O(1)
     */
    double loadFactor() const {
        if (buckets.empty()) return 0.0;
        return static_cast<double>(numElements) / static_cast<double>(buckets.size());
    }

    /**
     * Counts total collisions across all buckets (extra nodes beyond the first in each bucket).
     * Useful for Data Structures demo / insights.
     * Time Complexity: O(N + B)
     */
    size_t collisionCount() const {
        size_t collisions = 0;
        for (size_t i = 0; i < buckets.size(); ++i) {
            size_t countInBucket = 0;
            Node* curr = buckets[i];
            while (curr != nullptr) {
                ++countInBucket;
                curr = curr->next;
            }
            if (countInBucket > 1) {
                collisions += (countInBucket - 1);
            }
        }
        return collisions;
    }

    /**
     * Iterates over all stored values and calls fn(V&).
     * Time Complexity: O(N + B)
     */
    template <typename Func>
    void forEach(Func fn) {
        for (size_t i = 0; i < buckets.size(); ++i) {
            Node* curr = buckets[i];
            while (curr != nullptr) {
                Node* nextNode = curr->next; // safe even if fn inspects
                fn(curr->value);
                curr = nextNode;
            }
        }
    }

    /**
     * Const iteration over all stored values.
     * Time Complexity: O(N + B)
     */
    template <typename Func>
    void forEach(Func fn) const {
        for (size_t i = 0; i < buckets.size(); ++i) {
            Node* curr = buckets[i];
            while (curr != nullptr) {
                fn(curr->value);
                curr = curr->next;
            }
        }
    }

    /**
     * Removes entries matching a predicate pred(const V&).
     * Time Complexity: O(N + B)
     */
    template <typename Pred>
    size_t removeIf(Pred pred) {
        size_t removed = 0;
        for (size_t i = 0; i < buckets.size(); ++i) {
            Node* curr = buckets[i];
            Node* prev = nullptr;
            while (curr != nullptr) {
                Node* nextNode = curr->next;
                if (pred(curr->value)) {
                    if (prev == nullptr) {
                        buckets[i] = nextNode;
                    } else {
                        prev->next = nextNode;
                    }
                    delete curr;
                    --numElements;
                    ++removed;
                } else {
                    prev = curr;
                }
                curr = nextNode;
            }
        }
        return removed;
    }
};

#endif // HASHTABLE_H

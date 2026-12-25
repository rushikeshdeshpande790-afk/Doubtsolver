#include <cassert>
#include <iostream>
#include <string>
#include <vector>

#include "src/HashTable.h"
#include "src/Models.h"
#include "src/MaxHeap.h"
#include "src/sha256.h"
#include "src/Auth.h"

static int testsPassed = 0;

#define RUN_TEST(name) \
    do { \
        std::cout << "[TEST] " << #name << "... "; \
        test_##name(); \
        std::cout << "PASSED\n"; \
        ++testsPassed; \
    } while (0)

// 1. HashTable insert and find
void test_hash_insert_find() {
    HashTable<std::string, int> ht(8);
    ht.insert("alice", 10);
    ht.insert("bob", 20);
    assert(ht.size() == 2);
    int* a = ht.find("alice");
    int* b = ht.find("bob");
    int* c = ht.find("charlie");
    assert(a != nullptr && *a == 10);
    assert(b != nullptr && *b == 20);
    assert(c == nullptr);
}

// 2. HashTable update existing key
void test_hash_update() {
    HashTable<std::string, int> ht(8);
    ht.insert("alice", 10);
    assert(ht.update("alice", 99) == true);
    assert(ht.update("nobody", 50) == false);
    assert(*ht.find("alice") == 99);
    // Insert on existing key also updates
    ht.insert("alice", 123);
    assert(ht.size() == 1);
    assert(*ht.find("alice") == 123);
}

// 3. HashTable remove
void test_hash_remove() {
    HashTable<std::string, int> ht(8);
    ht.insert("a", 1);
    ht.insert("b", 2);
    ht.insert("c", 3);
    assert(ht.remove("b") == true);
    assert(ht.remove("b") == false);
    assert(ht.size() == 2);
    assert(ht.find("b") == nullptr);
    assert(*ht.find("a") == 1);
    assert(*ht.find("c") == 3);
}

// 4. HashTable auto-resize at load factor > 0.75
void test_hash_resize() {
    HashTable<std::string, int> ht(8);
    size_t initialBuckets = ht.bucketCount();
    for (int i = 0; i < 20; ++i) {
        ht.insert("user_" + std::to_string(i), i * 10);
    }
    assert(ht.size() == 20);
    assert(ht.bucketCount() > initialBuckets);
    assert(ht.loadFactor() <= 0.75);
    for (int i = 0; i < 20; ++i) {
        int* val = ht.find("user_" + std::to_string(i));
        assert(val != nullptr && *val == i * 10);
    }
}

// 5. HashTable collisions tracking
void test_hash_collisions() {
    // With 8 buckets and 6 items, pigeonhole or hash distribution may collide;
    // with 30 items in a table, we can check collisionCount() >= 0 and consistency
    HashTable<std::string, int> ht(8);
    for (int i = 0; i < 50; ++i) {
        ht.insert("key_" + std::to_string(i), i);
    }
    // collisionCount() returns total extra nodes in buckets with >1 item
    size_t col = ht.collisionCount();
    assert(col < ht.size());
}

// 6. MaxHeap insert and peek
void test_heap_insert_peek() {
    Participant a{"alice", "Alice", "Alice A", 2, 40, 20, -1, {}};
    Participant b{"bob", "Bob", "Bob B", 4, 100, 50, -1, {}};
    Participant c{"carol", "Carol", "Carol C", 3, 60, 30, -1, {}};

    MaxHeap heap;
    heap.insert(&a);
    heap.insert(&b);
    heap.insert(&c);

    assert(heap.size() == 3);
    assert(heap.peek() == &b);
    assert(a.heapIndex >= 0 && b.heapIndex == 0 && c.heapIndex >= 0);
}

// 7. MaxHeap extractMax order
void test_heap_extract_max() {
    Participant a{"alice", "Alice", "Alice A", 1, 10, 10, -1, {}};
    Participant b{"bob", "Bob", "Bob B", 3, 50, 30, -1, {}};
    Participant c{"carol", "Carol", "Carol C", 2, 20, 15, -1, {}};

    MaxHeap heap;
    heap.insert(&a);
    heap.insert(&b);
    heap.insert(&c);

    assert(heap.extractMax() == &b);
    assert(b.heapIndex == -1);
    assert(heap.extractMax() == &c);
    assert(heap.extractMax() == &a);
    assert(heap.extractMax() == nullptr);
}

// 8. MaxHeap updateKey sift UP (score increases)
void test_heap_update_key_up() {
    Participant a{"alice", "Alice", "Alice A", 1, 10, 10, -1, {}};
    Participant b{"bob", "Bob", "Bob B", 3, 50, 30, -1, {}};
    Participant c{"carol", "Carol", "Carol C", 2, 20, 15, -1, {}};

    MaxHeap heap;
    heap.insert(&a);
    heap.insert(&b);
    heap.insert(&c);
    assert(heap.peek() == &b);

    // Alice solves 4 problems -> becomes #1
    a.problemsSolved = 4;
    a.totalPenalty = 80;
    a.lastAcceptedTime = 40;
    heap.updateKey(&a);

    assert(heap.peek() == &a);
    assert(a.heapIndex == 0);
}

// 9. MaxHeap updateKey sift DOWN (score decreases/resets)
void test_heap_update_key_down() {
    Participant a{"alice", "Alice", "Alice A", 4, 80, 40, -1, {}};
    Participant b{"bob", "Bob", "Bob B", 3, 50, 30, -1, {}};
    Participant c{"carol", "Carol", "Carol C", 2, 20, 15, -1, {}};

    MaxHeap heap;
    heap.insert(&a);
    heap.insert(&b);
    heap.insert(&c);
    assert(heap.peek() == &a);

    // Alice's score is reset to 0
    a.problemsSolved = 0;
    a.totalPenalty = 0;
    a.lastAcceptedTime = 0;
    heap.updateKey(&a);

    assert(heap.peek() == &b);
    assert(b.heapIndex == 0);
    assert(a.heapIndex > 0);
}

// 10. Tie-breaking rules (solved -> penalty -> lastAccepted -> username A-Z)
void test_tie_breaking() {
    // Same solved (2), different penalty
    Participant p1{"zoe", "Zoe", "Zoe", 2, 30, 20, -1, {}};
    Participant p2{"amy", "Amy", "Amy", 2, 50, 10, -1, {}};
    assert(isBetterParticipant(p1, p2) == true);

    // Same solved & penalty, different lastAcceptedTime
    Participant p3{"ben", "Ben", "Ben", 2, 50, 15, -1, {}};
    assert(isBetterParticipant(p2, p3) == true); // 10 < 15

    // Identical solved, penalty, lastAcceptedTime -> alphabetical key
    Participant p4{"carl", "Carl", "Carl", 2, 50, 15, -1, {}};
    assert(isBetterParticipant(p3, p4) == true); // "ben" < "carl"
}

// 11. getTopK does NOT destroy original heap or corrupt heapIndex
void test_heap_get_top_k_preserves_original() {
    Participant a{"alice", "Alice", "Alice", 5, 100, 30, -1, {}};
    Participant b{"bob", "Bob", "Bob", 3, 60, 25, -1, {}};
    Participant c{"carol", "Carol", "Carol", 4, 80, 28, -1, {}};
    Participant d{"dave", "Dave", "Dave", 1, 20, 10, -1, {}};

    MaxHeap heap;
    heap.insert(&a);
    heap.insert(&b);
    heap.insert(&c);
    heap.insert(&d);

    auto top2 = heap.getTopK(2);
    assert(top2.size() == 2);
    assert(top2[0] == &a);
    assert(top2[1] == &c);

    // Original heap must still have size 4 and valid heapIndex
    assert(heap.size() == 4);
    assert(heap.peek() == &a);
    assert(a.heapIndex == 0);

    // Edge cases: k > size and k <= 0
    assert(heap.getTopK(100).size() == 4);
    assert(heap.getTopK(0).empty());
    assert(heap.getTopK(-5).empty());
}

// 12. MaxHeap removeAt
void test_heap_remove_at() {
    Participant a{"alice", "Alice", "Alice", 5, 100, 30, -1, {}};
    Participant b{"bob", "Bob", "Bob", 3, 60, 25, -1, {}};
    Participant c{"carol", "Carol", "Carol", 4, 80, 28, -1, {}};

    MaxHeap heap;
    heap.insert(&a);
    heap.insert(&b);
    heap.insert(&c);

    heap.removeAt(a.heapIndex);
    assert(a.heapIndex == -1);
    assert(heap.size() == 2);
    assert(heap.peek() == &c);
}

// 13. SHA-256 known test vector ("abc")
void test_sha256_vector() {
    std::string h = SHA256::hashHex("abc");
    assert(h == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
}

// 14. Password hashing: same password + different salts -> different hashes; constantTimeEquals
void test_password_hashing_salts() {
    std::string salt1 = Auth::generateSalt();
    std::string salt2 = Auth::generateSalt();
    assert(salt1.size() == 32);
    assert(salt1 != salt2);

    std::string h1 = Auth::hashPassword(salt1, "SecretPass123");
    std::string h2 = Auth::hashPassword(salt2, "SecretPass123");
    std::string h1_again = Auth::hashPassword(salt1, "SecretPass123");

    assert(h1 != h2);
    assert(Auth::constantTimeEquals(h1, h1_again) == true);
    assert(Auth::constantTimeEquals(h1, h2) == false);
}

// 15. Scoring rules: penalty calculation (20 * prior WA, ignore submissions after AC)
void test_scoring_rules() {
    Participant p;
    p.key = "alice";
    p.username = "Alice";
    p.submissions = {
        {"P1", "wrong1", "WA", 5},
        {"P1", "wrong2", "WA", 10},
        {"P1", "42",     "AC", 15}, // penalty += 15 + 20*2 = 55
        {"P1", "wrong3", "WA", 20}, // already solved -> ignored!
        {"P2", "wrong",  "WA", 25}, // unsolved -> does NOT add penalty yet
        {"P3", "hello",  "AC", 30}  // penalty += 30 + 0 = 30
    };
    recomputeParticipantScore(p);

    assert(p.problemsSolved == 2);
    assert(p.totalPenalty == 85); // 55 + 30
    assert(p.lastAcceptedTime == 30);
}

// 16. Validation & session expiry rules
void test_auth_validation_and_session() {
    std::string err;
    assert(Auth::isValidUsername("ab", err) == false);
    assert(Auth::isValidUsername("valid_user_1", err) == true);
    assert(Auth::isValidUsername("bad user!", err) == false);

    assert(Auth::isValidPassword("short1", err) == false);
    assert(Auth::isValidPassword("onlyletters", err) == false);
    assert(Auth::isValidPassword("12345678", err) == false);
    assert(Auth::isValidPassword("Pass1234", err) == true);

    HashTable<std::string, Session> sessions(8);
    long long now = Auth::nowEpoch();
    sessions.insert("expired_tok", {"expired_tok", "alice", "participant", now - 10});
    sessions.insert("valid_tok", {"valid_tok", "bob", "admin", now + 3600});

    assert(Auth::validateSession(sessions, "expired_tok") == nullptr);
    assert(sessions.contains("expired_tok") == false); // auto-removed on lookup
    Session* s = Auth::validateSession(sessions, "valid_tok");
    assert(s != nullptr && s->userKey == "bob");
}

int main() {
    std::cout << "=== Coding Contest Leaderboard Unit Tests ===\n";
    RUN_TEST(hash_insert_find);
    RUN_TEST(hash_update);
    RUN_TEST(hash_remove);
    RUN_TEST(hash_resize);
    RUN_TEST(hash_collisions);
    RUN_TEST(heap_insert_peek);
    RUN_TEST(heap_extract_max);
    RUN_TEST(heap_update_key_up);
    RUN_TEST(heap_update_key_down);
    RUN_TEST(tie_breaking);
    RUN_TEST(heap_get_top_k_preserves_original);
    RUN_TEST(heap_remove_at);
    RUN_TEST(sha256_vector);
    RUN_TEST(password_hashing_salts);
    RUN_TEST(scoring_rules);
    RUN_TEST(auth_validation_and_session);
    std::cout << "\nAll " << testsPassed << " tests passed successfully!\n";
    return 0;
}

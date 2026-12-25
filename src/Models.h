#ifndef MODELS_H
#define MODELS_H

#include <string>
#include <vector>
#include <cctype>
#include <algorithm>

/**
 * Normalizes a username or identifier to lowercase for case-insensitive keys.
 */
inline std::string toLowerKey(const std::string& s) {
    std::string out = s;
    for (char& c : out) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return out;
}

/**
 * Trims leading and trailing whitespace from a string.
 */
inline std::string trimString(const std::string& s) {
    size_t start = 0;
    while (start < s.size() && std::isspace(static_cast<unsigned char>(s[start]))) {
        ++start;
    }
    size_t end = s.size();
    while (end > start && std::isspace(static_cast<unsigned char>(s[end - 1]))) {
        --end;
    }
    return s.substr(start, end - start);
}

struct User {
    std::string username;       // Display name (original casing)
    std::string key;            // Lowercase username (unique key)
    std::string role;           // "admin" or "participant"
    std::string fullName;
    std::string salt;           // 32 hex chars (16 random bytes)
    std::string passwordHash;   // SHA-256 iterated 1000 times
    long long createdAt = 0;
    int failedLogins = 0;
    long long lockedUntil = 0;
};

struct Submission {
    std::string problemId;
    std::string answer;
    std::string verdict;        // "AC" or "WA"
    int minute = 0;             // Minutes since contest start
};

struct Doubt {
    std::string id;
    std::string subject;
    std::string question;
    std::string answer;
    std::string status = "open";
    long long createdAt = 0;
};

struct Participant {
    std::string key;            // Lowercase username
    std::string username;       // Display name
    std::string fullName;
    int problemsSolved = 0;
    int totalPenalty = 0;
    int lastAcceptedTime = 0;
    int heapIndex = -1;         // Synced by MaxHeap on every swap
    std::vector<Submission> submissions;
    std::vector<Doubt> doubts;
    long long lastSubmitEpoch = 0; // For 3-second rate limiting
};

struct Problem {
    std::string id;
    std::string title;
    std::string statement;
    std::string correctAnswer;  // Never sent to participants
    int points = 100;           // Optional, display only
};

struct Contest {
    std::string name = "DoubtSolver";
    std::string status = "not_started"; // "not_started" | "running" | "ended"
    long long startTimeEpoch = 0;
    int durationMinutes = 60;
};

struct Session {
    std::string token;
    std::string userKey;
    std::string role;
    long long expiresAt = 0;
};

/**
 * SINGLE tie-breaking comparison function used everywhere (Heap & Rank checks).
 * Returns true if Participant `a` ranks strictly HIGHER (better) than `b`.
 *
 * Tie-breaking order:
 *  (a) More problems solved
 *  (b) Less total penalty
 *  (c) Earlier last-accepted time
 *  (d) Username A-Z (alphabetically smaller lowercase key wins)
 *
 * Time Complexity: O(L) where L is username length (O(1) in typical contests).
 */
inline bool isBetterParticipant(const Participant& a, const Participant& b) {
    if (a.problemsSolved != b.problemsSolved) {
        return a.problemsSolved > b.problemsSolved;
    }
    if (a.totalPenalty != b.totalPenalty) {
        return a.totalPenalty < b.totalPenalty;
    }
    if (a.lastAcceptedTime != b.lastAcceptedTime) {
        return a.lastAcceptedTime < b.lastAcceptedTime;
    }
    return a.key < b.key;
}

/**
 * Recomputes a participant's problemsSolved, totalPenalty, and lastAcceptedTime
 * from their raw submission history.
 *
 * Rules:
 * - AC on unsolved problem: solved +1, penalty += minute + 20 * (earlier WA count on that problem),
 *   lastAcceptedTime = max(lastAcceptedTime, minute) (or minute of that AC).
 * - WA on unsolved problem: counted for later penalty if solved later.
 * - Any submission on an already-solved problem: saved in history, score unchanged.
 *
 * Note: Uses linear scan over a small vector of solved/WA problem IDs instead of
 * std::map/std::unordered_map to strictly obey the no-STL-map rule.
 *
 * Time Complexity: O(S * P) where S is submissions and P is distinct problems attempted.
 */
inline void recomputeParticipantScore(Participant& p) {
    p.problemsSolved = 0;
    p.totalPenalty = 0;
    p.lastAcceptedTime = 0;

    struct ProblemStat {
        std::string problemId;
        bool solved = false;
        int waCount = 0;
    };
    std::vector<ProblemStat> stats;

    for (const Submission& sub : p.submissions) {
        ProblemStat* st = nullptr;
        for (auto& item : stats) {
            if (item.problemId == sub.problemId) {
                st = &item;
                break;
            }
        }
        if (st == nullptr) {
            stats.push_back({sub.problemId, false, 0});
            st = &stats.back();
        }

        if (st->solved) {
            // Already solved: score unchanged
            continue;
        }

        if (sub.verdict == "AC") {
            st->solved = true;
            p.problemsSolved += 1;
            p.totalPenalty += sub.minute + 20 * st->waCount;
            if (sub.minute > p.lastAcceptedTime) {
                p.lastAcceptedTime = sub.minute;
            }
        } else {
            st->waCount += 1;
        }
    }
}

#endif // MODELS_H

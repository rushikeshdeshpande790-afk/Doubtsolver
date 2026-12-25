#ifndef STORAGE_H
#define STORAGE_H

#include "HashTable.h"
#include "MaxHeap.h"
#include "Models.h"
#include "third_party/json.hpp"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

namespace fs = std::filesystem;
using json = nlohmann::json;

/**
 * Handles JSON persistence for data/users.json and data/contest.json.
 * Uses safe atomic-style saving: write to <file>.tmp, flush/close, then
 * std::filesystem::rename() to replace the target file.
 */
class Storage {
private:
    std::string dataDir;

    std::string usersPath() const { return dataDir + "/users.json"; }
    std::string contestPath() const { return dataDir + "/contest.json"; }

    /**
     * Safely writes JSON to targetPath by writing to targetPath + ".tmp" first
     * and renaming. Creates data directory if it was deleted while running.
     */
    bool safeWriteJson(const std::string& targetPath, const json& j) const {
        try {
            fs::create_directories(dataDir);
            std::string tmpPath = targetPath + ".tmp";
            {
                std::ofstream out(tmpPath, std::ios::binary | std::ios::trunc);
                if (!out.is_open()) {
                    std::cerr << "[Storage] Failed to open temp file: " << tmpPath << "\n";
                    return false;
                }
                out << j.dump(2) << "\n";
                out.flush();
                if (!out.good()) {
                    std::cerr << "[Storage] Failed while writing: " << tmpPath << "\n";
                    return false;
                }
            }
            std::error_code ec;
            fs::rename(tmpPath, targetPath, ec);
            if (ec) {
                // Fallback for Windows if rename over existing fails on older runtimes
                fs::remove(targetPath, ec);
                ec.clear();
                fs::rename(tmpPath, targetPath, ec);
                if (ec) {
                    std::cerr << "[Storage] Rename failed: " << ec.message() << "\n";
                    return false;
                }
            }
            return true;
        } catch (const std::exception& e) {
            std::cerr << "[Storage] Exception during safeWriteJson: " << e.what() << "\n";
            return false;
        }
    }

public:
    explicit Storage(const std::string& dir = "data") : dataDir(dir) {}

    /**
     * Loads users from data/users.json into userTable.
     * Missing or corrupted file -> starts empty without crashing.
     */
    void loadUsers(HashTable<std::string, User>& userTable) const {
        userTable.clear();
        std::string path = usersPath();
        if (!fs::exists(path)) {
            return;
        }
        try {
            std::ifstream in(path);
            if (!in.is_open()) return;
            json j = json::parse(in);
            if (!j.is_array()) return;

            for (const auto& item : j) {
                if (!item.is_object()) continue;
                User u;
                u.username = item.value("username", "");
                u.key = toLowerKey(item.value("key", u.username));
                u.role = item.value("role", "participant");
                u.fullName = item.value("fullName", "");
                u.salt = item.value("salt", "");
                u.passwordHash = item.value("passwordHash", "");
                u.createdAt = item.value("createdAt", 0LL);
                u.failedLogins = item.value("failedLogins", 0);
                u.lockedUntil = item.value("lockedUntil", 0LL);

                if (!u.key.empty() && !u.passwordHash.empty()) {
                    userTable.insert(u.key, u);
                }
            }
        } catch (const std::exception& e) {
            std::cerr << "[Storage] Warning: users.json corrupted or unreadable ("
                      << e.what() << "). Starting with empty users.\n";
            userTable.clear();
        }
    }

    /**
     * Saves all users from userTable to data/users.json safely.
     */
    bool saveUsers(const HashTable<std::string, User>& userTable) const {
        json arr = json::array();
        userTable.forEach([&arr](const User& u) {
            arr.push_back({
                {"username", u.username},
                {"key", u.key},
                {"role", u.role},
                {"fullName", u.fullName},
                {"salt", u.salt},
                {"passwordHash", u.passwordHash},
                {"createdAt", u.createdAt},
                {"failedLogins", u.failedLogins},
                {"lockedUntil", u.lockedUntil}
            });
        });
        return safeWriteJson(usersPath(), arr);
    }

    /**
     * Loads contest, problems, and participants from data/contest.json.
     * Rebuilds problemTable, participantTable, and leaderboardHeap.
     * Always recomputes participant scores from raw submissions instead of trusting saved totals.
     */
    void loadContest(Contest& contest,
                     HashTable<std::string, Problem>& problemTable,
                     std::vector<std::string>& problemOrder,
                     HashTable<std::string, Participant>& participantTable,
                     MaxHeap& leaderboardHeap) const {
        problemTable.clear();
        problemOrder.clear();
        participantTable.clear();
        leaderboardHeap.clear();
        contest = Contest{};

        std::string path = contestPath();
        if (!fs::exists(path)) {
            return;
        }
        try {
            std::ifstream in(path);
            if (!in.is_open()) return;
            json j = json::parse(in);
            if (!j.is_object()) return;

            if (j.contains("contest") && j["contest"].is_object()) {
                const auto& c = j["contest"];
                contest.name = c.value("name", "Coding Contest");
                contest.status = c.value("status", "not_started");
                contest.startTimeEpoch = c.value("startTimeEpoch", 0LL);
                contest.durationMinutes = c.value("durationMinutes", 60);
            }

            if (j.contains("problems") && j["problems"].is_array()) {
                for (const auto& pItem : j["problems"]) {
                    if (!pItem.is_object()) continue;
                    Problem p;
                    p.id = pItem.value("id", "");
                    p.title = pItem.value("title", "");
                    p.statement = pItem.value("statement", "");
                    p.correctAnswer = pItem.value("correctAnswer", "");
                    p.points = pItem.value("points", 100);
                    if (!p.id.empty() && !problemTable.contains(p.id)) {
                        problemTable.insert(p.id, p);
                        problemOrder.push_back(p.id);
                    }
                }
            }

            if (j.contains("participants") && j["participants"].is_array()) {
                for (const auto& partItem : j["participants"]) {
                    if (!partItem.is_object()) continue;
                    Participant part;
                    part.username = partItem.value("username", "");
                    part.key = toLowerKey(partItem.value("key", part.username));
                    part.fullName = partItem.value("fullName", "");
                    part.heapIndex = -1;

                    if (partItem.contains("submissions") && partItem["submissions"].is_array()) {
                        for (const auto& sItem : partItem["submissions"]) {
                            if (!sItem.is_object()) continue;
                            Submission sub;
                            sub.problemId = sItem.value("problemId", "");
                            sub.answer = sItem.value("answer", "");
                            sub.verdict = sItem.value("verdict", "WA");
                            sub.minute = sItem.value("minute", 0);
                            part.submissions.push_back(sub);
                        }
                    }
                    if (partItem.contains("doubts") && partItem["doubts"].is_array()) {
                        for (const auto& dItem : partItem["doubts"]) {
                            if (!dItem.is_object()) continue;
                            Doubt doubt;
                            doubt.id = dItem.value("id", "");
                            doubt.subject = dItem.value("subject", "");
                            doubt.question = dItem.value("question", "");
                            doubt.answer = dItem.value("answer", "");
                            doubt.status = dItem.value("status", "open");
                            doubt.createdAt = dItem.value("createdAt", 0LL);
                            part.doubts.push_back(doubt);
                        }
                    }

                    // Recompute scores from submissions rather than trusting saved totals
                    recomputeParticipantScore(part);

                    if (!part.key.empty()) {
                        participantTable.insert(part.key, part);
                        Participant* storedPtr = participantTable.find(part.key);
                        if (storedPtr != nullptr) {
                            leaderboardHeap.insert(storedPtr);
                        }
                    }
                }
            }
        } catch (const std::exception& e) {
            std::cerr << "[Storage] Warning: contest.json corrupted or unreadable ("
                      << e.what() << "). Starting fresh.\n";
            problemTable.clear();
            problemOrder.clear();
            participantTable.clear();
            leaderboardHeap.clear();
            contest = Contest{};
        }
    }

    /**
     * Saves contest, problems (preserving order), and participants safely.
     */
    bool saveContest(const Contest& contest,
                     const HashTable<std::string, Problem>& problemTable,
                     const std::vector<std::string>& problemOrder,
                     const HashTable<std::string, Participant>& participantTable) const {
        json j;
        j["contest"] = {
            {"name", contest.name},
            {"status", contest.status},
            {"startTimeEpoch", contest.startTimeEpoch},
            {"durationMinutes", contest.durationMinutes}
        };

        json probs = json::array();
        for (const std::string& pid : problemOrder) {
            const Problem* p = problemTable.find(pid);
            if (p != nullptr) {
                probs.push_back({
                    {"id", p->id},
                    {"title", p->title},
                    {"statement", p->statement},
                    {"correctAnswer", p->correctAnswer},
                    {"points", p->points}
                });
            }
        }
        j["problems"] = probs;

        json parts = json::array();
        participantTable.forEach([&parts](const Participant& part) {
            json subs = json::array();
            for (const Submission& s : part.submissions) {
                subs.push_back({
                    {"problemId", s.problemId},
                    {"answer", s.answer},
                    {"verdict", s.verdict},
                    {"minute", s.minute}
                });
            }
            json doubts = json::array();
            for (const Doubt& d : part.doubts) {
                doubts.push_back({
                    {"id", d.id},
                    {"subject", d.subject},
                    {"question", d.question},
                    {"answer", d.answer},
                    {"status", d.status},
                    {"createdAt", d.createdAt}
                });
            }
            parts.push_back({
                {"key", part.key},
                {"username", part.username},
                {"fullName", part.fullName},
                {"problemsSolved", part.problemsSolved},
                {"totalPenalty", part.totalPenalty},
                {"lastAcceptedTime", part.lastAcceptedTime},
                {"submissions", subs},
                {"doubts", doubts}
            });
        });
        j["participants"] = parts;

        return safeWriteJson(contestPath(), j);
    }
};

#endif // STORAGE_H

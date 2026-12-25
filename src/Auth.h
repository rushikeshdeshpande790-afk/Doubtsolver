#ifndef AUTH_H
#define AUTH_H

#include "HashTable.h"
#include "Models.h"
#include "sha256.h"

#include <cctype>
#include <ctime>
#include <iomanip>
#include <random>
#include <sstream>
#include <string>

/**
 * Authentication, password hashing, validation, and session management.
 */
namespace Auth {

    inline long long nowEpoch() {
        return static_cast<long long>(std::time(nullptr));
    }

    /**
     * Generates `numBytes` cryptographically-seeded random bytes as lowercase hex.
     * For 16-byte salt -> 32 hex chars.
     * For 16-byte session token -> 32 hex chars.
     * Time Complexity: O(numBytes)
     */
    inline std::string randomHex(size_t numBytes) {
        std::random_device rd;
        std::mt19937_64 gen(
            (static_cast<uint64_t>(rd()) << 32) ^ static_cast<uint64_t>(rd())
        );
        std::uniform_int_distribution<unsigned int> dist(0, 255);

        std::ostringstream oss;
        oss << std::hex << std::setfill('0');
        for (size_t i = 0; i < numBytes; ++i) {
            oss << std::setw(2) << dist(gen);
        }
        return oss.str();
    }

    /**
     * Generates a random 16-byte salt (32 hex characters).
     */
    inline std::string generateSalt() {
        return randomHex(16);
    }

    /**
     * Generates a random 32-hex-character session token.
     */
    inline std::string generateToken() {
        return randomHex(16);
    }

    /**
     * Generates a random password for the initial admin account.
     */
    inline std::string generateRandomPassword(size_t length = 14) {
        const std::string chars =
            "ABCDEFGHJKLMNPQRSTUVWXYZabcdefghijkmnopqrstuvwxyz23456789!@#$";
        std::random_device rd;
        std::mt19937_64 gen(
            (static_cast<uint64_t>(rd()) << 32) ^ static_cast<uint64_t>(rd())
        );
        std::uniform_int_distribution<size_t> dist(0, chars.size() - 1);
        std::string pwd;
        pwd.reserve(length);
        for (size_t i = 0; i < length; ++i) {
            pwd.push_back(chars[dist(gen)]);
        }
        return pwd;
    }

    /**
     * Hashes (salt + password) using SHA-256 repeated 1000 times (key stretching).
     * Time Complexity: O(1000 * L) -> O(1) for bounded password lengths.
     */
    inline std::string hashPassword(const std::string& salt, const std::string& password) {
        std::string h = SHA256::hashHex(salt + password);
        for (int i = 1; i < 1000; ++i) {
            h = SHA256::hashHex(h);
        }
        return h;
    }

    /**
     * Constant-time string comparison to prevent timing side-channel attacks.
     * Time Complexity: O(N)
     */
    inline bool constantTimeEquals(const std::string& a, const std::string& b) {
        if (a.size() != b.size()) return false;
        unsigned char diff = 0;
        for (size_t i = 0; i < a.size(); ++i) {
            diff |= static_cast<unsigned char>(a[i]) ^ static_cast<unsigned char>(b[i]);
        }
        return diff == 0;
    }

    /**
     * Validates username: 3-20 chars, letters, digits, or underscore only.
     */
    inline bool isValidUsername(const std::string& username, std::string& errOut) {
        if (username.size() < 3 || username.size() > 20) {
            errOut = "Username must be between 3 and 20 characters.";
            return false;
        }
        for (unsigned char c : username) {
            if (!std::isalnum(c) && c != '_') {
                errOut = "Username may only contain letters, digits, and underscores.";
                return false;
            }
        }
        return true;
    }

    /**
     * Validates password: min 8 chars (max 128), at least 1 letter and 1 digit.
     */
    inline bool isValidPassword(const std::string& password, std::string& errOut) {
        if (password.size() < 8) {
            errOut = "Password must be at least 8 characters long.";
            return false;
        }
        if (password.size() > 128) {
            errOut = "Password must be at most 128 characters long.";
            return false;
        }
        bool hasLetter = false;
        bool hasDigit = false;
        for (unsigned char c : password) {
            if (std::isalpha(c)) hasLetter = true;
            if (std::isdigit(c)) hasDigit = true;
        }
        if (!hasLetter || !hasDigit) {
            errOut = "Password must contain at least 1 letter and 1 digit.";
            return false;
        }
        return true;
    }

    /**
     * Validates full name: non-empty after trim, max 50 chars.
     */
    inline bool isValidFullName(const std::string& fullName, std::string& errOut) {
        std::string trimmed = trimString(fullName);
        if (trimmed.empty()) {
            errOut = "Full name is required.";
            return false;
        }
        if (trimmed.size() > 50) {
            errOut = "Full name must be at most 50 characters.";
            return false;
        }
        return true;
    }

    /**
     * Looks up a session by token. Automatically removes expired sessions.
     * Returns pointer to Session if valid, nullptr otherwise.
     * Time Complexity: O(1) average.
     */
    inline Session* validateSession(HashTable<std::string, Session>& sessions,
                                    const std::string& token) {
        if (token.empty()) return nullptr;
        Session* s = sessions.find(token);
        if (s == nullptr) return nullptr;
        if (nowEpoch() >= s->expiresAt) {
            sessions.remove(token);
            return nullptr;
        }
        return s;
    }

} // namespace Auth

#endif // AUTH_H

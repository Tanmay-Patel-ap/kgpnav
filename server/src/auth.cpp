#ifdef _WIN32
#define _CRT_RAND_S
#endif
#include "auth.h"
#include "sha256.h"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <random>
#endif

using json = nlohmann::json;

static constexpr int PBKDF2_ITERATIONS = 100000;
static constexpr time_t SESSION_TTL_SECONDS = 7 * 24 * 3600;
static constexpr size_t MAX_EMAIL_LEN = 254;
static constexpr size_t MAX_PASSWORD_LEN = 128;

static std::string trim(const std::string& s) {
    size_t start = 0;
    while (start < s.size() && std::isspace(static_cast<unsigned char>(s[start]))) ++start;
    size_t end = s.size();
    while (end > start && std::isspace(static_cast<unsigned char>(s[end - 1]))) --end;
    return s.substr(start, end - start);
}

static std::string toLowerAscii(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

static bool secureRandomBytes(uint8_t* out, size_t len) {
#ifdef _WIN32
    size_t pos = 0;
    while (pos < len) {
        unsigned int val = 0;
        if (rand_s(&val) != 0) return false;
        size_t chunk = std::min(sizeof(val), len - pos);
        std::memcpy(out + pos, &val, chunk);
        pos += chunk;
    }
    return true;
#else
    std::ifstream urandom("/dev/urandom", std::ios::in | std::ios::binary);
    if (urandom.is_open()) {
        urandom.read(reinterpret_cast<char*>(out), static_cast<std::streamsize>(len));
        if (urandom.gcount() == static_cast<std::streamsize>(len)) return true;
    }
    std::random_device rd;
    for (size_t i = 0; i < len; ++i) out[i] = static_cast<uint8_t>(rd() & 0xFF);
    return true;
#endif
}

static std::string randomToken(size_t len) {
    static const char chars[] = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";
    static constexpr size_t base = sizeof(chars) - 1;
    static constexpr uint8_t limit = static_cast<uint8_t>(256 - (256 % base));

    std::string out;
    out.reserve(len);
    uint8_t buf[64];
    while (out.size() < len) {
        if (!secureRandomBytes(buf, sizeof(buf))) return "";
        for (size_t i = 0; i < sizeof(buf) && out.size() < len; ++i) {
            if (buf[i] < limit) out += chars[buf[i] % base];
        }
    }
    return out;
}

static std::string issueSession(std::unordered_map<std::string, Session>& sessions, const std::string& username) {
    cleanupExpiredSessions(sessions);
    std::string token = randomToken(32);
    if (token.empty()) return "";
    while (sessions.count(token)) {
        token = randomToken(32);
        if (token.empty()) return "";
    }
    sessions[token] = Session{username, std::time(nullptr) + SESSION_TTL_SECONDS};
    return token;
}

static bool hasDuplicate(
    const std::vector<User>& users,
    const std::string& emailLower,
    const std::string& userLower,
    std::string& err,
    int& statusCode)
{
    for (const auto& u : users) {
        if (toLowerAscii(u.email) == emailLower) {
            statusCode = 409;
            err = "Email already registered";
            return true;
        }
        if (toLowerAscii(u.username) == userLower) {
            statusCode = 409;
            err = "Username already taken";
            return true;
        }
    }
    return false;
}

bool loadUsers(const std::string& path, std::vector<User>& users) {
    std::ifstream f(path);
    if (!f.is_open()) {
        std::cout << "[auth] No users file at " << path << "\n";
        return true;
    }
    try {
        json j;
        f >> j;
        if (!j.is_array()) return false;
        for (const auto& u : j) {
            if (!u.is_object()) continue;
            users.push_back({
                u.value("email", ""),
                u.value("username", ""),
                u.value("salt", ""),
                u.value("hash", ""),
                u.value("algo", ""),
                u.value("iterations", 0)
            });
        }
        std::cout << "[auth] " << users.size() << " user(s)\n";
        return true;
    } catch (...) {
        std::cerr << "[auth] Failed to parse users file\n";
        return false;
    }
}

bool saveUsers(const std::string& path, const std::vector<User>& users) {
    json j = json::array();
    for (const auto& u : users) {
        json rec = {
            {"email", u.email},
            {"username", u.username},
            {"salt", u.salt},
            {"hash", u.hash}
        };
        if (!u.algo.empty()) {
            rec["algo"] = u.algo;
            rec["iterations"] = u.iterations;
        }
        j.push_back(std::move(rec));
    }

    std::string tmpPath = path + ".tmp";
    {
        std::ofstream f(tmpPath, std::ios::out | std::ios::trunc | std::ios::binary);
        if (!f.is_open()) return false;
        f << j.dump(2);
        f.flush();
        if (!f.good()) return false;
    }

#ifdef _WIN32
    if (!MoveFileExA(tmpPath.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        std::remove(tmpPath.c_str());
        return false;
    }
#else
    if (std::rename(tmpPath.c_str(), path.c_str()) != 0) {
        std::remove(tmpPath.c_str());
        return false;
    }
#endif
    return true;
}

bool isValidEmail(const std::string& email) {
    if (email.empty() || email.size() > MAX_EMAIL_LEN) return false;
    size_t at = email.find('@');
    if (at == std::string::npos || at == 0 || at == email.size() - 1) return false;
    if (email.find('@', at + 1) != std::string::npos) return false;
    size_t dot = email.find('.', at + 1);
    if (dot == std::string::npos || dot == at + 1 || email.back() == '.') return false;
    if (email.find("..") != std::string::npos) return false;
    for (unsigned char c : email) {
        if (std::isspace(c)) return false;
    }
    return true;
}

bool isValidUsername(const std::string& username) {
    if (username.size() < 3 || username.size() > 20) return false;
    char first = username[0];
    if (!((first >= 'a' && first <= 'z') || (first >= 'A' && first <= 'Z'))) return false;
    for (size_t i = 1; i < username.size(); ++i) {
        char c = username[i];
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
              (c >= '0' && c <= '9') || c == '_' || c == '.')) return false;
    }
    return true;
}

std::string registerUser(
    std::vector<User>& users,
    std::unordered_map<std::string, Session>& sessions,
    std::mutex& authMutex,
    const std::string& usersPath,
    const std::string& rawEmail,
    const std::string& rawUsername,
    const std::string& password,
    std::string& err,
    int& statusCode)
{
    std::string email = trim(rawEmail);
    std::string username = trim(rawUsername);

    if (!isValidEmail(email)) {
        statusCode = 400;
        err = "Invalid email format";
        return "";
    }
    if (!isValidUsername(username)) {
        statusCode = 400;
        err = "Invalid username (3-20 chars, start with letter)";
        return "";
    }
    if (password.size() < 8) {
        statusCode = 400;
        err = "Password too short (min 8 chars)";
        return "";
    }
    if (password.size() > MAX_PASSWORD_LEN) {
        statusCode = 400;
        err = "Password too long (max 128 chars)";
        return "";
    }

    std::string emailLower = toLowerAscii(email);
    std::string userLower = toLowerAscii(username);

    {
        std::lock_guard<std::mutex> lock(authMutex);
        if (hasDuplicate(users, emailLower, userLower, err, statusCode)) return "";
    }

    std::string salt = randomToken(16);
    if (salt.empty()) {
        statusCode = 500;
        err = "Failed to generate salt";
        return "";
    }
    std::string hash = pbkdf2_sha256_hex(password, salt, PBKDF2_ITERATIONS);

    std::lock_guard<std::mutex> lock(authMutex);
    if (hasDuplicate(users, emailLower, userLower, err, statusCode)) return "";

    users.push_back({email, username, salt, hash, "pbkdf2-sha256", PBKDF2_ITERATIONS});
    if (!saveUsers(usersPath, users)) {
        users.pop_back();
        statusCode = 500;
        err = "Failed to persist user account";
        return "";
    }

    std::string token = issueSession(sessions, username);
    if (token.empty()) {
        statusCode = 500;
        err = "Failed to generate session token";
        return "";
    }

    statusCode = 200;
    return token;
}

std::string loginUser(
    std::vector<User>& users,
    std::mutex& authMutex,
    const std::string& usersPath,
    const std::string& rawLogin,
    const std::string& password,
    std::unordered_map<std::string, Session>& sessions,
    std::string& outUsername,
    std::string& err)
{
    std::string login = trim(rawLogin);
    if (login.empty() || password.empty() || password.size() > MAX_PASSWORD_LEN) {
        err = "Invalid credentials";
        return "";
    }

    std::string loginLower = toLowerAscii(login);
    User snapshot;
    bool found = false;
    {
        std::lock_guard<std::mutex> lock(authMutex);
        for (const auto& u : users) {
            if (toLowerAscii(u.email) == loginLower || toLowerAscii(u.username) == loginLower) {
                snapshot = u;
                found = true;
                break;
            }
        }
    }
    if (!found) {
        err = "Invalid email/username or password";
        return "";
    }

    bool ok = false;
    bool upgrade = false;
    if (snapshot.algo == "pbkdf2-sha256" && snapshot.iterations > 0) {
        ok = constantTimeEqual(pbkdf2_sha256_hex(password, snapshot.salt, snapshot.iterations), snapshot.hash);
    } else if (snapshot.algo.empty()) {
        ok = constantTimeEqual(legacy_rolling_hash_hex(snapshot.salt + password), snapshot.hash);
        upgrade = ok;
    }

    if (!ok) {
        err = "Invalid email/username or password";
        return "";
    }

    std::string newSalt, newHash;
    if (upgrade) {
        newSalt = randomToken(16);
        if (!newSalt.empty()) newHash = pbkdf2_sha256_hex(password, newSalt, PBKDF2_ITERATIONS);
    }

    std::lock_guard<std::mutex> lock(authMutex);
    if (upgrade && !newSalt.empty()) {
        for (auto& u : users) {
            if (u.username == snapshot.username && u.algo.empty()) {
                User backup = u;
                u.salt = newSalt;
                u.hash = newHash;
                u.algo = "pbkdf2-sha256";
                u.iterations = PBKDF2_ITERATIONS;
                if (!saveUsers(usersPath, users)) u = backup;
                break;
            }
        }
    }

    std::string token = issueSession(sessions, snapshot.username);
    if (token.empty()) {
        err = "Failed to generate session token";
        return "";
    }

    outUsername = snapshot.username;
    return token;
}

bool validateToken(
    std::unordered_map<std::string, Session>& sessions,
    const std::string& token,
    std::string& username)
{
    auto it = sessions.find(token);
    if (it == sessions.end()) return false;
    if (std::time(nullptr) > it->second.expires_at) {
        sessions.erase(it);
        return false;
    }
    username = it->second.username;
    return true;
}

void removeSession(std::unordered_map<std::string, Session>& sessions, const std::string& token) {
    sessions.erase(token);
}

void cleanupExpiredSessions(std::unordered_map<std::string, Session>& sessions) {
    time_t now = std::time(nullptr);
    for (auto it = sessions.begin(); it != sessions.end(); ) {
        if (now > it->second.expires_at) it = sessions.erase(it);
        else ++it;
    }
}

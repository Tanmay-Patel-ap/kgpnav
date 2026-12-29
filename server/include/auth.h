#pragma once
#include <ctime>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

struct User {
    std::string email;
    std::string username;
    std::string salt;
    std::string hash;
    std::string algo;
    int iterations = 0;
};

struct Session {
    std::string username;
    time_t expires_at;
};

bool loadUsers(const std::string& path, std::vector<User>& users);
bool saveUsers(const std::string& path, const std::vector<User>& users);

std::string registerUser(
    std::vector<User>& users,
    std::unordered_map<std::string, Session>& sessions,
    std::mutex& authMutex,
    const std::string& usersPath,
    const std::string& email,
    const std::string& username,
    const std::string& password,
    std::string& err,
    int& statusCode
);

std::string loginUser(
    std::vector<User>& users,
    std::mutex& authMutex,
    const std::string& usersPath,
    const std::string& login,
    const std::string& password,
    std::unordered_map<std::string, Session>& sessions,
    std::string& outUsername,
    std::string& err
);

bool validateToken(
    std::unordered_map<std::string, Session>& sessions,
    const std::string& token,
    std::string& username
);

void removeSession(
    std::unordered_map<std::string, Session>& sessions,
    const std::string& token
);

void cleanupExpiredSessions(std::unordered_map<std::string, Session>& sessions);
bool isValidEmail(const std::string& email);
bool isValidUsername(const std::string& username);

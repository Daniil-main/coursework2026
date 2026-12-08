#pragma once
#include <string>

class User {
public:
    int id;
    std::string login;
    std::string passwordHash;
    int role; // 1 - админ, 0 - пользователь

    User() : id(0), role(0) {}

    // Вспомогательная функция для хеширования
    static std::string hashPassword(const std::string& password);
};
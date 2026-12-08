#include "../include/User.h"
#include <functional>
#include <sstream>
#include <iomanip>

std::string User::hashPassword(const std::string& password) {
    // Используем std::hash, как вы и просили
    std::hash<std::string> hasher;
    size_t hashValue = hasher(password);

    // Переводим в hex-строку для красивого хранения
    std::stringstream ss;
    ss << std::hex << hashValue;
    return ss.str();
}
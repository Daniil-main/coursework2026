#include "../include/Server.h"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <locale>
#include <string>
#include <ctime>
#include <windows.h>

namespace fs = std::filesystem;

std::string cp1251_to_utf8(const std::string& str) {
    if (str.empty()) return str;
    int size_needed = MultiByteToWideChar(1251, 0, str.c_str(), (int)str.size(), NULL, 0);
    std::wstring wstrTo(size_needed, 0);
    MultiByteToWideChar(1251, 0, str.c_str(), (int)str.size(), &wstrTo[0], size_needed);

    int size_needed_utf8 = WideCharToMultiByte(CP_UTF8, 0, wstrTo.c_str(), (int)wstrTo.size(), NULL, 0, NULL, NULL);
    std::string strTo(size_needed_utf8, 0);
    WideCharToMultiByte(CP_UTF8, 0, wstrTo.c_str(), (int)wstrTo.size(), &strTo[0], size_needed_utf8, NULL, NULL);
    return strTo;
}

std::string escapeJson(const std::string& input) {
    std::ostringstream ss;
    for (char c : input) {
        switch (c) {
        case '"':  ss << "\\\""; break;
        case '\\': ss << "\\\\"; break;
        case '\b': ss << "\\b"; break;
        case '\f': ss << "\\f"; break;
        case '\n': ss << "\\n"; break;
        case '\r': ss << "\\r"; break;
        case '\t': ss << "\\t"; break;
        default:   ss << c; break;
        }
    }
    return ss.str();
}

bool safeStoi(const std::string& str, int& outValue) {
    try {
        if (str.empty()) return false;
        size_t pos = 0;
        outValue = std::stoi(str, &pos);
        return pos == str.size();
    }
    catch (...) { return false; }
}

bool safeStod(const std::string& str, double& outValue) {
    try {
        if (str.empty() || str.find(' ') != std::string::npos) return false;
        std::string s = str;
        std::replace(s.begin(), s.end(), ',', '.');

        std::istringstream iss(s);
        iss.imbue(std::locale::classic());
        iss >> outValue;

        return !iss.fail() && iss.eof();
    }
    catch (...) { return false; }
}

bool isValidDate(const std::string& dateStr) {
    if (dateStr.length() != 10 || dateStr[2] != '.' || dateStr[5] != '.') return false;
    for (int i = 0; i < 10; ++i) {
        if (i == 2 || i == 5) continue;
        if (!isdigit(static_cast<unsigned char>(dateStr[i]))) return false;
    }
    int d = std::stoi(dateStr.substr(0, 2));
    int m = std::stoi(dateStr.substr(3, 2));
    int y = std::stoi(dateStr.substr(6, 4));

    if (m < 1 || m > 12 || d < 1 || d > 31 || y < 1900 || y > 2100) return false;

    int daysInMonth[] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
    bool isLeapYear = ((y % 4 == 0 && y % 100 != 0) || (y % 400 == 0));
    if (isLeapYear) daysInMonth[1] = 29;
    if (d > daysInMonth[m - 1]) return false;

    time_t t = time(nullptr);
    std::tm currentTm;
    localtime_s(&currentTm, &t);
    int currentY = currentTm.tm_year + 1900;
    int currentM = currentTm.tm_mon + 1;
    int currentD = currentTm.tm_mday;

    if (y > currentY) return false;
    if (y == currentY && m > currentM) return false;
    if (y == currentY && m == currentM && d > currentD) return false;

    return true;
}

// Валидация имени файла БД (защита от выхода за пределы каталога)
bool normalizeDbFilename(std::string& filename) {
    if (filename.empty()) return false;
    if (filename.find('/') != std::string::npos ||
        filename.find('\\') != std::string::npos ||
        filename.find("..") != std::string::npos) {
        return false;
    }
    if (filename.size() < 3 || filename.substr(filename.size() - 3) != ".db") {
        filename += ".db";
    }
    return filename.size() > 3;
}

WebServer::WebServer(Database& database) : db(database) {
    setupStaticFiles();

    // --- API: Авторизация ---
    svr.Post("/api/login", [this](const httplib::Request& req, httplib::Response& res) {
        std::string login = req.get_param_value("login");
        std::string password = req.get_param_value("password");

        User user;
        if (db.getUserByLogin(login, user) && user.passwordHash == User::hashPassword(password)) {
            res.set_content("{\"success\": true, \"role\": " + std::to_string(user.role) + "}", "application/json; charset=utf-8");
        }
        else {
            std::string msg = cp1251_to_utf8("Неверный логин или пароль!");
            res.set_content("{\"success\": false, \"message\": \"" + msg + "\"}", "application/json; charset=utf-8");
        }
        });

    // --- API: Получить все товары ---
    svr.Get("/api/products", [this](const httplib::Request& req, httplib::Response& res) {
        auto products = db.getAllProducts();
        std::string json = "[";

        for (size_t i = 0; i < products.size(); ++i) {
            std::ostringstream priceStream;
            priceStream.imbue(std::locale::classic());
            priceStream << products[i].price;

            json += "{\"id\":" + std::to_string(products[i].id) +
                ",\"name\":\"" + escapeJson(products[i].name) + "\"," +
                "\"quantity\":" + std::to_string(products[i].quantity) + "," +
                "\"price\":" + priceStream.str() + "," +
                "\"date\":\"" + escapeJson(products[i].arrivalDate) + "\"," +
                "\"registered\":\"" + escapeJson(products[i].registeredBy) + "\"}";

            if (i < products.size() - 1) json += ",";
        }
        json += "]";

        res.set_content(json, "application/json; charset=utf-8");
        });

    // --- API: Добавить товар ---
    svr.Post("/api/products/add", [this](const httplib::Request& req, httplib::Response& res) {
        try {
            Product p;
            p.name = req.get_param_value("name");
            p.registeredBy = req.get_param_value("registered");

            if (p.name.empty() || p.registeredBy.empty()) {
                std::string msg = cp1251_to_utf8("Заполните наименование и ФИО зарегистрировавшего!");
                res.set_content("{\"success\": false, \"message\": \"" + msg + "\"}", "application/json; charset=utf-8");
                return;
            }

            int qty;
            double price;
            std::string priceStr = req.get_param_value("price");

            if (!safeStoi(req.get_param_value("quantity"), qty) || !safeStod(priceStr, price)) {
                std::string msg = cp1251_to_utf8("Некорректный формат чисел!");
                res.set_content("{\"success\": false, \"message\": \"" + msg + "\"}", "application/json; charset=utf-8");
                return;
            }

            if (price <= 0 || qty < 1) {
                std::string msg = cp1251_to_utf8("Цена и количество должны быть больше нуля!");
                res.set_content("{\"success\": false, \"message\": \"" + msg + "\"}", "application/json; charset=utf-8");
                return;
            }

            p.quantity = qty;
            p.price = price;
            p.arrivalDate = req.get_param_value("date");

            if (!isValidDate(p.arrivalDate)) {
                std::string msg = cp1251_to_utf8("Некорректная дата! Введите реальную дату не из будущего (ДД.ММ.ГГГГ).");
                res.set_content("{\"success\": false, \"message\": \"" + msg + "\"}", "application/json; charset=utf-8");
                return;
            }

            if (db.addProduct(p)) {
                std::string msg = cp1251_to_utf8("Товар успешно добавлен!");
                res.set_content("{\"success\": true, \"message\": \"" + msg + "\"}", "application/json; charset=utf-8");
            }
            else {
                std::string msg = cp1251_to_utf8("Ошибка базы данных при добавлении.");
                res.set_content("{\"success\": false, \"message\": \"" + msg + "\"}", "application/json; charset=utf-8");
            }
        }
        catch (const std::exception&) {
            res.status = 500;
            std::string msg = cp1251_to_utf8("Внутренняя ошибка сервера.");
            res.set_content("{\"success\": false, \"message\": \"" + msg + "\"}", "application/json; charset=utf-8");
        }
        });

    // --- API: Обновить товар ---
    svr.Post("/api/products/update", [this](const httplib::Request& req, httplib::Response& res) {
        try {
            Product p;
            int id;

            if (!safeStoi(req.get_param_value("id"), id)) {
                std::string msg = cp1251_to_utf8("Некорректный ID товара.");
                res.set_content("{\"success\": false, \"message\": \"" + msg + "\"}", "application/json; charset=utf-8");
                return;
            }
            p.id = id;
            p.name = req.get_param_value("name");
            p.registeredBy = req.get_param_value("registered");

            if (p.name.empty() || p.registeredBy.empty()) {
                std::string msg = cp1251_to_utf8("Заполните наименование и ФИО зарегистрировавшего!");
                res.set_content("{\"success\": false, \"message\": \"" + msg + "\"}", "application/json; charset=utf-8");
                return;
            }

            int qty;
            double price;
            std::string priceStr = req.get_param_value("price");

            if (!safeStoi(req.get_param_value("quantity"), qty) || !safeStod(priceStr, price)) {
                std::string msg = cp1251_to_utf8("Некорректный формат чисел!");
                res.set_content("{\"success\": false, \"message\": \"" + msg + "\"}", "application/json; charset=utf-8");
                return;
            }

            if (price <= 0 || qty < 1) {
                std::string msg = cp1251_to_utf8("Цена и количество должны быть больше нуля!");
                res.set_content("{\"success\": false, \"message\": \"" + msg + "\"}", "application/json; charset=utf-8");
                return;
            }

            p.quantity = qty;
            p.price = price;
            p.arrivalDate = req.get_param_value("date");

            if (!isValidDate(p.arrivalDate)) {
                std::string msg = cp1251_to_utf8("Некорректная дата! Введите реальную дату не из будущего (ДД.ММ.ГГГГ).");
                res.set_content("{\"success\": false, \"message\": \"" + msg + "\"}", "application/json; charset=utf-8");
                return;
            }

            if (db.updateProduct(p)) {
                std::string msg = cp1251_to_utf8("Товар успешно обновлен!");
                res.set_content("{\"success\": true, \"message\": \"" + msg + "\"}", "application/json; charset=utf-8");
            }
            else {
                std::string msg = cp1251_to_utf8("Товар не найден или данные не изменились.");
                res.set_content("{\"success\": false, \"message\": \"" + msg + "\"}", "application/json; charset=utf-8");
            }
        }
        catch (const std::exception&) {
            res.status = 500;
            std::string msg = cp1251_to_utf8("Внутренняя ошибка сервера.");
            res.set_content("{\"success\": false, \"message\": \"" + msg + "\"}", "application/json; charset=utf-8");
        }
        });

    // --- API: Удалить товар ---
    svr.Post("/api/products/delete", [this](const httplib::Request& req, httplib::Response& res) {
        int id;
        if (!safeStoi(req.get_param_value("id"), id)) {
            std::string msg = cp1251_to_utf8("Некорректный ID!");
            res.set_content("{\"success\": false, \"message\": \"" + msg + "\"}", "application/json; charset=utf-8");
            return;
        }

        if (db.deleteProduct(id)) {
            std::string msg = cp1251_to_utf8("Товар успешно удален!");
            res.set_content("{\"success\": true, \"message\": \"" + msg + "\"}", "application/json; charset=utf-8");
        }
        else {
            std::string msg = cp1251_to_utf8("Товар не найден.");
            res.set_content("{\"success\": false, \"message\": \"" + msg + "\"}", "application/json; charset=utf-8");
        }
        });

    // --- API: Получить всех пользователей ---
    svr.Get("/api/users", [this](const httplib::Request& req, httplib::Response& res) {
        auto users = db.getAllUsers();
        std::string json = "[";
        for (size_t i = 0; i < users.size(); ++i) {
            json += "{\"id\":" + std::to_string(users[i].id) +
                ",\"login\":\"" + escapeJson(users[i].login) + "\"," +
                "\"role\":" + std::to_string(users[i].role) + "}";
            if (i < users.size() - 1) json += ",";
        }
        json += "]";
        res.set_content(json, "application/json; charset=utf-8");
        });

    // --- API: Добавить пользователя ---
    svr.Post("/api/users/add", [this](const httplib::Request& req, httplib::Response& res) {
        User u;
        u.login = req.get_param_value("login");
        std::string password = req.get_param_value("password");

        int role;
        if (!safeStoi(req.get_param_value("role"), role)) {
            std::string msg = cp1251_to_utf8("Некорректная роль!");
            res.set_content("{\"success\": false, \"message\": \"" + msg + "\"}", "application/json; charset=utf-8");
            return;
        }

        if (u.login.empty() || password.empty()) {
            std::string msg = cp1251_to_utf8("Логин и пароль не могут быть пустыми!");
            res.set_content("{\"success\": false, \"message\": \"" + msg + "\"}", "application/json; charset=utf-8");
            return;
        }

        if (role != 0 && role != 1) {
            std::string msg = cp1251_to_utf8("Недопустимое значение роли!");
            res.set_content("{\"success\": false, \"message\": \"" + msg + "\"}", "application/json; charset=utf-8");
            return;
        }

        u.passwordHash = User::hashPassword(password);
        u.role = role;

        User existing;
        if (db.getUserByLogin(u.login, existing)) {
            std::string msg = cp1251_to_utf8("Логин уже занят!");
            res.set_content("{\"success\": false, \"message\": \"" + msg + "\"}", "application/json; charset=utf-8");
            return;
        }

        if (db.addUser(u)) {
            std::string msg = cp1251_to_utf8("Пользователь успешно добавлен!");
            res.set_content("{\"success\": true, \"message\": \"" + msg + "\"}", "application/json; charset=utf-8");
        }
        else {
            std::string msg = cp1251_to_utf8("Ошибка базы данных при добавлении пользователя.");
            res.set_content("{\"success\": false, \"message\": \"" + msg + "\"}", "application/json; charset=utf-8");
        }
        });

    // --- API: Редактировать пользователя (логин, пароль, роль) ---
    svr.Post("/api/users/update", [this](const httplib::Request& req, httplib::Response& res) {
        int id, role;
        std::string login = req.get_param_value("login");
        std::string password = req.get_param_value("password");

        if (!safeStoi(req.get_param_value("id"), id) ||
            !safeStoi(req.get_param_value("role"), role) ||
            login.empty() || (role != 0 && role != 1)) {
            std::string msg = cp1251_to_utf8("Некорректные данные пользователя!");
            res.set_content("{\"success\": false, \"message\": \"" + msg + "\"}", "application/json; charset=utf-8");
            return;
        }

        // Проверка уникальности логина среди других пользователей
        User existing;
        if (db.getUserByLogin(login, existing) && existing.id != id) {
            std::string msg = cp1251_to_utf8("Этот логин уже используется другим пользователем!");
            res.set_content("{\"success\": false, \"message\": \"" + msg + "\"}", "application/json; charset=utf-8");
            return;
        }

        // Защита от снятия прав у последнего администратора
        auto users = db.getAllUsers();
        int adminCount = 0;
        bool wasAdmin = false;
        for (const auto& u : users) {
            if (u.role == 1) {
                adminCount++;
                if (u.id == id) wasAdmin = true;
            }
        }
        if (wasAdmin && role == 0 && adminCount <= 1) {
            std::string msg = cp1251_to_utf8("Нельзя снять права у последнего администратора!");
            res.set_content("{\"success\": false, \"message\": \"" + msg + "\"}", "application/json; charset=utf-8");
            return;
        }

        std::string newHash = password.empty() ? "" : User::hashPassword(password);
        if (db.updateUser(id, login, newHash, role)) {
            std::string msg = cp1251_to_utf8("Учетная запись успешно обновлена!");
            res.set_content("{\"success\": true, \"message\": \"" + msg + "\"}", "application/json; charset=utf-8");
        }
        else {
            std::string msg = cp1251_to_utf8("Ошибка при обновлении учетной записи.");
            res.set_content("{\"success\": false, \"message\": \"" + msg + "\"}", "application/json; charset=utf-8");
        }
        });

    // --- API: Удалить пользователя ---
    svr.Post("/api/users/delete", [this](const httplib::Request& req, httplib::Response& res) {
        int id;
        if (!safeStoi(req.get_param_value("id"), id)) {
            std::string msg = cp1251_to_utf8("Некорректный ID!");
            res.set_content("{\"success\": false, \"message\": \"" + msg + "\"}", "application/json; charset=utf-8");
            return;
        }

        auto users = db.getAllUsers();
        int adminCount = 0;
        bool isTargetAdmin = false;
        for (const auto& u : users) {
            if (u.role == 1) {
                adminCount++;
                if (u.id == id) isTargetAdmin = true;
            }
        }

        if (isTargetAdmin && adminCount <= 1) {
            std::string msg = cp1251_to_utf8("Нельзя удалить последнего администратора!");
            res.set_content("{\"success\": false, \"message\": \"" + msg + "\"}", "application/json; charset=utf-8");
            return;
        }

        if (db.deleteUser(id)) {
            std::string msg = cp1251_to_utf8("Пользователь успешно удален!");
            res.set_content("{\"success\": true, \"message\": \"" + msg + "\"}", "application/json; charset=utf-8");
        }
        else {
            std::string msg = cp1251_to_utf8("Пользователь не найден.");
            res.set_content("{\"success\": false, \"message\": \"" + msg + "\"}", "application/json; charset=utf-8");
        }
        });

    // --- API: Изменить роль пользователя ---
    svr.Post("/api/users/role", [this](const httplib::Request& req, httplib::Response& res) {
        int id, role;
        if (!safeStoi(req.get_param_value("id"), id) ||
            !safeStoi(req.get_param_value("role"), role) ||
            (role != 0 && role != 1)) {
            std::string msg = cp1251_to_utf8("Некорректные данные!");
            res.set_content("{\"success\": false, \"message\": \"" + msg + "\"}", "application/json; charset=utf-8");
            return;
        }

        auto users = db.getAllUsers();
        int adminCount = 0;
        bool wasAdmin = false;
        for (const auto& u : users) {
            if (u.role == 1) {
                adminCount++;
                if (u.id == id) wasAdmin = true;
            }
        }
        if (wasAdmin && role == 0 && adminCount <= 1) {
            std::string msg = cp1251_to_utf8("Нельзя снять права у последнего администратора!");
            res.set_content("{\"success\": false, \"message\": \"" + msg + "\"}", "application/json; charset=utf-8");
            return;
        }

        if (db.updateUserRole(id, role)) {
            std::string msg = cp1251_to_utf8("Роль успешно изменена!");
            res.set_content("{\"success\": true, \"message\": \"" + msg + "\"}", "application/json; charset=utf-8");
        }
        else {
            std::string msg = cp1251_to_utf8("Пользователь не найден.");
            res.set_content("{\"success\": false, \"message\": \"" + msg + "\"}", "application/json; charset=utf-8");
        }
        });

    // --- API: Информация о файлах БД ---
    svr.Get("/api/db/info", [this](const httplib::Request& req, httplib::Response& res) {
        std::vector<std::string> files;
        for (const auto& entry : fs::directory_iterator(".")) {
            if (entry.is_regular_file() && entry.path().extension() == ".db") {
                files.push_back(entry.path().filename().string());
            }
        }
        std::string json = "{\"current\":\"" + escapeJson(db.getDbName()) + "\",\"files\":[";
        for (size_t i = 0; i < files.size(); ++i) {
            json += "\"" + escapeJson(files[i]) + "\"";
            if (i < files.size() - 1) json += ",";
        }
        json += "]}";
        res.set_content(json, "application/json; charset=utf-8");
        });

    // --- API: Создать новый файл БД ---
    svr.Post("/api/db/create", [this](const httplib::Request& req, httplib::Response& res) {
        std::string filename = req.get_param_value("filename");
        if (!normalizeDbFilename(filename)) {
            std::string msg = cp1251_to_utf8("Некорректное имя файла!");
            res.set_content("{\"success\": false, \"message\": \"" + msg + "\"}", "application/json; charset=utf-8");
            return;
        }
        if (fs::exists(filename)) {
            std::string msg = cp1251_to_utf8("Файл с таким именем уже существует!");
            res.set_content("{\"success\": false, \"message\": \"" + msg + "\"}", "application/json; charset=utf-8");
            return;
        }
        if (db.switchDatabase(filename)) {
            std::string msg = cp1251_to_utf8("Файл БД успешно создан и открыт!");
            res.set_content("{\"success\": true, \"message\": \"" + msg + "\"}", "application/json; charset=utf-8");
        }
        else {
            std::string msg = cp1251_to_utf8("Не удалось создать файл БД.");
            res.set_content("{\"success\": false, \"message\": \"" + msg + "\"}", "application/json; charset=utf-8");
        }
        });

    // --- API: Открыть существующий файл БД ---
    svr.Post("/api/db/open", [this](const httplib::Request& req, httplib::Response& res) {
        std::string filename = req.get_param_value("filename");
        if (!normalizeDbFilename(filename) || !fs::exists(filename)) {
            std::string msg = cp1251_to_utf8("Файл БД не найден!");
            res.set_content("{\"success\": false, \"message\": \"" + msg + "\"}", "application/json; charset=utf-8");
            return;
        }
        if (db.switchDatabase(filename)) {
            std::string msg = cp1251_to_utf8("Файл БД успешно открыт!");
            res.set_content("{\"success\": true, \"message\": \"" + msg + "\"}", "application/json; charset=utf-8");
        }
        else {
            std::string msg = cp1251_to_utf8("Ошибка открытия файла БД.");
            res.set_content("{\"success\": false, \"message\": \"" + msg + "\"}", "application/json; charset=utf-8");
        }
        });

    // --- API: Удалить файл БД ---
    svr.Post("/api/db/delete", [this](const httplib::Request& req, httplib::Response& res) {
        std::string filename = req.get_param_value("filename");
        if (!normalizeDbFilename(filename) || !fs::exists(filename)) {
            std::string msg = cp1251_to_utf8("Файл БД не найден!");
            res.set_content("{\"success\": false, \"message\": \"" + msg + "\"}", "application/json; charset=utf-8");
            return;
        }
        if (filename == db.getDbName()) {
            std::string msg = cp1251_to_utf8("Нельзя удалить активный файл БД! Сначала откройте другой файл.");
            res.set_content("{\"success\": false, \"message\": \"" + msg + "\"}", "application/json; charset=utf-8");
            return;
        }
        std::error_code ec;
        if (fs::remove(filename, ec)) {
            std::string msg = cp1251_to_utf8("Файл БД успешно удален!");
            res.set_content("{\"success\": true, \"message\": \"" + msg + "\"}", "application/json; charset=utf-8");
        }
        else {
            std::string msg = cp1251_to_utf8("Не удалось удалить файл БД.");
            res.set_content("{\"success\": false, \"message\": \"" + msg + "\"}", "application/json; charset=utf-8");
        }
        });

    // --- API: Сброс текущей БД ---
    svr.Post("/api/db/reset", [this](const httplib::Request& req, httplib::Response& res) {
        sqlite3_exec(db.getRawHandle(), "DELETE FROM products;", nullptr, nullptr, nullptr);
        sqlite3_exec(db.getRawHandle(), "DELETE FROM users WHERE id > 1;", nullptr, nullptr, nullptr);
        db.createDefaultAdmin();
        std::string msg = cp1251_to_utf8("База данных успешно очищена!");
        res.set_content("{\"success\": true, \"message\": \"" + msg + "\"}", "application/json; charset=utf-8");
        });
}

void WebServer::setupStaticFiles() {
    svr.Get("/", [](const httplib::Request& req, httplib::Response& res) {
        std::ifstream file("web/index.html");
        std::stringstream buffer;
        buffer << file.rdbuf();
        res.set_content(buffer.str(), "text/html");
        });

    svr.set_mount_point("/", "web");
}

void WebServer::run() {
    svr.listen("0.0.0.0", 8080);
}
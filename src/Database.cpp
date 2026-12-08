#include "../include/Database.h"
#include <iostream>

static std::string safeColumnText(sqlite3_stmt* stmt, int col) {
    const unsigned char* text = sqlite3_column_text(stmt, col);
    return text ? reinterpret_cast<const char*>(text) : "";
}

Database::Database(const std::string& name) : dbName(name), db(nullptr) {}

Database::~Database() {
    close();
}

bool Database::open() {
    int rc = sqlite3_open(dbName.c_str(), &db);
    if (rc) {
        std::cerr << "Ошибка открытия БД: " << sqlite3_errmsg(db) << std::endl;
        return false;
    }
    return true;
}

void Database::close() {
    if (db) {
        sqlite3_close(db);
        db = nullptr;
    }
}

bool Database::switchDatabase(const std::string& newName) {
    close();
    dbName = newName;
    if (!open() || !initTables()) {
        return false;
    }
    createDefaultAdmin();
    return true;
}

bool Database::initTables() {
    const char* sqlUsers = "CREATE TABLE IF NOT EXISTS users ("
        "id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "login TEXT UNIQUE NOT NULL,"
        "password_hash TEXT NOT NULL,"
        "role INTEGER NOT NULL DEFAULT 0);";

    const char* sqlProducts = "CREATE TABLE IF NOT EXISTS products ("
        "id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "name TEXT NOT NULL,"
        "quantity INTEGER NOT NULL,"
        "price REAL NOT NULL,"
        "arrival_date TEXT NOT NULL,"
        "registered_by TEXT NOT NULL);";

    char* errMsg = nullptr;
    if (sqlite3_exec(db, sqlUsers, nullptr, nullptr, &errMsg) != SQLITE_OK) {
        std::cerr << "Ошибка создания таблицы users: " << errMsg << std::endl;
        sqlite3_free(errMsg);
        return false;
    }
    if (sqlite3_exec(db, sqlProducts, nullptr, nullptr, &errMsg) != SQLITE_OK) {
        std::cerr << "Ошибка создания таблицы products: " << errMsg << std::endl;
        sqlite3_free(errMsg);
        return false;
    }
    return true;
}

bool Database::createDefaultAdmin() {
    const char* checkSql = "SELECT COUNT(*) FROM users WHERE role = 1;";
    sqlite3_stmt* stmt;
    int adminCount = 0;

    if (sqlite3_prepare_v2(db, checkSql, -1, &stmt, nullptr) == SQLITE_OK) {
        if (sqlite3_step(stmt) == SQLITE_ROW) {
            adminCount = sqlite3_column_int(stmt, 0);
        }
        sqlite3_finalize(stmt);
    }

    if (adminCount > 0) return true;

    User admin;
    admin.login = "admin";
    admin.passwordHash = User::hashPassword("admin123");
    admin.role = 1;

    if (addUser(admin)) {
        std::cout << "Создана учетная запись администратора по умолчанию (admin / admin123)." << std::endl;
        return true;
    }
    return false;
}

bool Database::addUser(const User& user) {
    const char* sql = "INSERT INTO users (login, password_hash, role) VALUES (?, ?, ?);";
    sqlite3_stmt* stmt;

    if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK) return false;

    sqlite3_bind_text(stmt, 1, user.login.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 2, user.passwordHash.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_int(stmt, 3, user.role);

    bool success = (sqlite3_step(stmt) == SQLITE_DONE);
    sqlite3_finalize(stmt);
    return success;
}

bool Database::getUserByLogin(const std::string& login, User& outUser) {
    const char* sql = "SELECT id, login, password_hash, role FROM users WHERE login = ?;";
    sqlite3_stmt* stmt;

    if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK) return false;

    sqlite3_bind_text(stmt, 1, login.c_str(), -1, SQLITE_TRANSIENT);

    bool found = false;
    if (sqlite3_step(stmt) == SQLITE_ROW) {
        outUser.id = sqlite3_column_int(stmt, 0);
        outUser.login = safeColumnText(stmt, 1);
        outUser.passwordHash = safeColumnText(stmt, 2);
        outUser.role = sqlite3_column_int(stmt, 3);
        found = true;
    }

    sqlite3_finalize(stmt);
    return found;
}

bool Database::addProduct(const Product& product) {
    const char* sql = "INSERT INTO products (name, quantity, price, arrival_date, registered_by) VALUES (?, ?, ?, ?, ?);";
    sqlite3_stmt* stmt;

    if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK) return false;

    sqlite3_bind_text(stmt, 1, product.name.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_int(stmt, 2, product.quantity);
    sqlite3_bind_double(stmt, 3, product.price);
    sqlite3_bind_text(stmt, 4, product.arrivalDate.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 5, product.registeredBy.c_str(), -1, SQLITE_TRANSIENT);

    bool success = (sqlite3_step(stmt) == SQLITE_DONE);
    sqlite3_finalize(stmt);
    return success;
}

std::vector<Product> Database::getAllProducts() {
    std::vector<Product> products;
    const char* sql = "SELECT id, name, quantity, price, arrival_date, registered_by FROM products;";
    sqlite3_stmt* stmt;

    if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK) return products;

    while (sqlite3_step(stmt) == SQLITE_ROW) {
        Product p;
        p.id = sqlite3_column_int(stmt, 0);
        p.name = safeColumnText(stmt, 1);
        p.quantity = sqlite3_column_int(stmt, 2);
        p.price = sqlite3_column_double(stmt, 3);
        p.arrivalDate = safeColumnText(stmt, 4);
        p.registeredBy = safeColumnText(stmt, 5);
        products.push_back(p);
    }

    sqlite3_finalize(stmt);
    return products;
}

bool Database::deleteProduct(int id) {
    const char* sql = "DELETE FROM products WHERE id = ?;";
    sqlite3_stmt* stmt;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK) return false;

    sqlite3_bind_int(stmt, 1, id);
    bool stepOk = (sqlite3_step(stmt) == SQLITE_DONE);
    bool changed = (sqlite3_changes(db) > 0);
    sqlite3_finalize(stmt);
    return stepOk && changed;
}

std::vector<User> Database::getAllUsers() {
    std::vector<User> users;
    const char* sql = "SELECT id, login, password_hash, role FROM users;";
    sqlite3_stmt* stmt;

    if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK) return users;

    while (sqlite3_step(stmt) == SQLITE_ROW) {
        User u;
        u.id = sqlite3_column_int(stmt, 0);
        u.login = safeColumnText(stmt, 1);
        u.passwordHash = safeColumnText(stmt, 2);
        u.role = sqlite3_column_int(stmt, 3);
        users.push_back(u);
    }

    sqlite3_finalize(stmt);
    return users;
}

bool Database::deleteUser(int id) {
    const char* sql = "DELETE FROM users WHERE id = ?;";
    sqlite3_stmt* stmt;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK) return false;

    sqlite3_bind_int(stmt, 1, id);
    bool stepOk = (sqlite3_step(stmt) == SQLITE_DONE);
    bool changed = (sqlite3_changes(db) > 0);
    sqlite3_finalize(stmt);
    return stepOk && changed;
}

bool Database::updateUserRole(int id, int newRole) {
    const char* sql = "UPDATE users SET role = ? WHERE id = ?;";
    sqlite3_stmt* stmt;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK) return false;

    sqlite3_bind_int(stmt, 1, newRole);
    sqlite3_bind_int(stmt, 2, id);
    bool stepOk = (sqlite3_step(stmt) == SQLITE_DONE);
    sqlite3_finalize(stmt);
    return stepOk;
}

bool Database::updateUser(int id, const std::string& login, const std::string& passwordHash, int role) {
    sqlite3_stmt* stmt;
    if (passwordHash.empty()) {
        const char* sql = "UPDATE users SET login = ?, role = ? WHERE id = ?;";
        if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK) return false;
        sqlite3_bind_text(stmt, 1, login.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_int(stmt, 2, role);
        sqlite3_bind_int(stmt, 3, id);
    }
    else {
        const char* sql = "UPDATE users SET login = ?, password_hash = ?, role = ? WHERE id = ?;";
        if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK) return false;
        sqlite3_bind_text(stmt, 1, login.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(stmt, 2, passwordHash.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_int(stmt, 3, role);
        sqlite3_bind_int(stmt, 4, id);
    }

    bool stepOk = (sqlite3_step(stmt) == SQLITE_DONE);
    sqlite3_finalize(stmt);
    return stepOk;
}

bool Database::updateProduct(const Product& product) {
    const char* sql = "UPDATE products SET name = ?, quantity = ?, price = ?, arrival_date = ?, registered_by = ? WHERE id = ?;";
    sqlite3_stmt* stmt;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK) return false;

    sqlite3_bind_text(stmt, 1, product.name.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_int(stmt, 2, product.quantity);
    sqlite3_bind_double(stmt, 3, product.price);
    sqlite3_bind_text(stmt, 4, product.arrivalDate.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 5, product.registeredBy.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_int(stmt, 6, product.id);

    bool stepOk = (sqlite3_step(stmt) == SQLITE_DONE);
    bool changed = (sqlite3_changes(db) > 0);
    sqlite3_finalize(stmt);
    return stepOk && changed;
}